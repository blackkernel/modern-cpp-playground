// =============================================================================
// 06_move_only_types_and_patterns.cpp
// Topic: Move-Only Types, Sink Parameters, and Real-World Patterns
//
// A move-only type:
//   - Deletes the copy constructor and copy assignment.
//   - Provides a move constructor and move assignment.
//   - Used for resources that have a single logical owner but whose
//     ownership can be transferred (file handles, sockets, unique_ptr, threads).
//
// Common patterns shown here:
//   1. The "sink" parameter — accept by value, move into member
//   2. Move-only builder pattern — constructing complex objects piece by piece
//   3. Returning move-only types from factories
//   4. Storing move-only types in containers
//   5. std::function with move-only captures (C++14 lambda capture by move)
//
// Theme: AgentSession — the live connection between a phone agent and the
//        dispatch system. Sessions own a TCP-like handle (file descriptor
//        stand-in), a queue of pending callbacks, and a log buffer.
//        Sessions cannot be copied — only transferred between owners.
// =============================================================================

#include <iostream>
#include <string>
#include <vector>
#include <functional>   // std::function
#include <utility>      // std::move, std::exchange
#include <memory>       // std::make_unique

// ---------------------------------------------------------------------------
// SocketHandle — simulates a non-copyable OS resource (file descriptor).
//   Copying a socket handle would mean two code paths could close the same
//   fd — undefined behaviour. Move-only enforces single ownership.
// ---------------------------------------------------------------------------
class SocketHandle
{
public:
    static constexpr int INVALID = -1;

    explicit SocketHandle(int fd) : fd_(fd)
    {
        std::cout << "  [Socket] opened fd=" << fd_ << "\n";
    }

    // Move-only: no copy
    SocketHandle(const SocketHandle&) = delete;
    SocketHandle& operator=(const SocketHandle&) = delete;

    SocketHandle(SocketHandle&& o) noexcept
        : fd_(std::exchange(o.fd_, INVALID))
    {
        std::cout << "  [Socket] moved fd=" << fd_ << "\n";
    }

    SocketHandle& operator=(SocketHandle&& o) noexcept
    {
        if (this != &o) {
            close_internal();
            fd_ = std::exchange(o.fd_, INVALID);
        }
        return *this;
    }

    ~SocketHandle() { close_internal(); }

    bool  valid() const { return fd_ != INVALID; }
    int   fd()    const { return fd_; }

private:
    void close_internal() {
        if (fd_ != INVALID) {
            std::cout << "  [Socket] closed fd=" << fd_ << "\n";
            fd_ = INVALID;
        }
    }
    int fd_;
};

// ---------------------------------------------------------------------------
// CallbackQueue — a queue of pending work items (callbacks).
//   Each item is a std::function capturing agent-specific context.
//   Move-only: moving the queue transfers all pending work.
// ---------------------------------------------------------------------------
class CallbackQueue
{
public:
    CallbackQueue() = default;

    // Move-only (vector is already movable; we just = delete copy)
    CallbackQueue(const CallbackQueue&) = delete;
    CallbackQueue& operator=(const CallbackQueue&) = delete;

    CallbackQueue(CallbackQueue&&) noexcept = default;
    CallbackQueue& operator=(CallbackQueue&&) noexcept = default;

    void enqueue(std::function<void()> fn)
    {
        items_.push_back(std::move(fn));
    }

    void flush()
    {
        std::cout << "  [Queue] flushing " << items_.size() << " callbacks\n";
        for (auto& fn : items_) fn();
        items_.clear();
    }

    std::size_t size() const { return items_.size(); }

private:
    std::vector<std::function<void()>> items_;
};

// ===========================================================================
// AgentSession — the main move-only type
// ===========================================================================
class AgentSession
{
public:
    // ------------------------------------------------------------------
    // Constructor: takes ownership of a SocketHandle (sink parameter).
    //   The caller must move the handle in.
    // ------------------------------------------------------------------
    AgentSession(std::string agent_name, SocketHandle socket, int session_id)
        : name_(std::move(agent_name))     // sink: move string in
        , socket_(std::move(socket))       // sink: take ownership of socket
        , session_id_(session_id)
    {
        std::cout << "[Session ctor] #" << session_id_
                  << " agent=" << name_
                  << " fd=" << socket_.fd() << "\n";
    }

    // MOVE-ONLY: copying a live session makes no sense (two owners of one socket)
    AgentSession(const AgentSession&) = delete;
    AgentSession& operator=(const AgentSession&) = delete;

    AgentSession(AgentSession&& o) noexcept
        : name_(std::move(o.name_))
        , socket_(std::move(o.socket_))
        , callbacks_(std::move(o.callbacks_))
        , log_(std::move(o.log_))
        , session_id_(std::exchange(o.session_id_, -1))
        , active_(std::exchange(o.active_, false))
    {
        std::cout << "[Session move] #" << session_id_ << "\n";
    }

    AgentSession& operator=(AgentSession&& o) noexcept
    {
        if (this != &o) {
            name_       = std::move(o.name_);
            socket_     = std::move(o.socket_);
            callbacks_  = std::move(o.callbacks_);
            log_        = std::move(o.log_);
            session_id_ = std::exchange(o.session_id_, -1);
            active_     = std::exchange(o.active_, false);
        }
        return *this;
    }

    ~AgentSession()
    {
        if (session_id_ != -1)
            std::cout << "[Session dtor] #" << session_id_ << "\n";
    }

    void enqueue_callback(std::function<void()> fn)
    {
        callbacks_.enqueue(std::move(fn));
    }

    void log(const std::string& msg)
    {
        log_.push_back("[" + name_ + "] " + msg);
    }

    void flush_callbacks() { callbacks_.flush(); }

    void print_log() const {
        std::cout << "Session #" << session_id_ << " log:\n";
        for (auto& l : log_) std::cout << "  " << l << "\n";
    }

    bool        active()     const { return active_; }
    int         id()         const { return session_id_; }
    const std::string& name()  const { return name_; }

private:
    std::string   name_;
    SocketHandle  socket_;
    CallbackQueue callbacks_;
    std::vector<std::string> log_;
    int           session_id_ = -1;
    bool          active_     = true;
};

// ===========================================================================
// PATTERN 1: Builder for AgentSession
//   Uses move semantics to construct a complex object step-by-step,
//   then "consume" the builder into the final object.
// ===========================================================================
class SessionBuilder
{
public:
    explicit SessionBuilder(int session_id) : session_id_(session_id) {}

    // Each setter returns *this by reference — fluent API.
    SessionBuilder& with_agent(std::string name)
    {
        agent_name_ = std::move(name);
        return *this;
    }

    SessionBuilder& with_socket(int fd)
    {
        socket_fd_ = fd;
        return *this;
    }

    // ------------------------------------------------------------------
    // build() — consumes the builder, returns the finished session.
    //   Returns by value; NRVO or move applies.
    //   After build(), the builder is in an unspecified state.
    // ------------------------------------------------------------------
    AgentSession build()
    {
        return AgentSession(
            std::move(agent_name_),           // move string into session
            SocketHandle(socket_fd_),         // temporary — moves into session
            session_id_
        );
    }

private:
    std::string agent_name_;
    int         socket_fd_  = -1;
    int         session_id_ = 0;
};

// ===========================================================================
// PATTERN 2: Sink parameter — function that takes ownership
//   "If you want me to own it, move it in."
//   This makes ownership transfer explicit and visible at the call site.
// ===========================================================================
class SessionPool
{
public:
    // Takes ownership of the session. Caller must std::move.
    void register_session(AgentSession session)
    {
        std::cout << "  [Pool] registered session #" << session.id() << "\n";
        sessions_.push_back(std::move(session));
    }

    // Returns ownership to the caller. The pool no longer holds the session.
    AgentSession take_session(int id)
    {
        for (std::size_t i = 0; i < sessions_.size(); ++i) {
            if (sessions_[i].id() == id) {
                AgentSession s = std::move(sessions_[i]);
                sessions_.erase(sessions_.begin() + static_cast<long>(i));
                return s;   // NRVO or implicit move
            }
        }
        throw std::runtime_error("Session not found");
    }

    std::size_t count() const { return sessions_.size(); }

private:
    std::vector<AgentSession> sessions_;
};

// ===========================================================================
// PATTERN 3: Lambda capture by move (C++14)
//   std::function callbacks often need to own movable state.
//   C++14 generalised lambda capture: [x = std::move(y)]
// ===========================================================================
void demo_lambda_capture()
{
    std::cout << "\n=== Lambda capture by move (C++14) ===\n";

    // Suppose we build a ticket object and need a callback that owns it.
    auto ticket_data = std::make_unique<std::string>(
        "Ticket #201: Burst pipe — 3 Main St"
    );

    std::cout << "  Before capture: ticket_data is "
              << (ticket_data ? "valid" : "null") << "\n";

    // Capture unique_ptr by move — lambda takes ownership.
    // Without move capture, this wouldn't compile (unique_ptr is not copyable).
    auto callback = [data = std::move(ticket_data)]() {
        std::cout << "  [Callback] dispatching: " << *data << "\n";
    };

    std::cout << "  After capture: ticket_data is "
              << (ticket_data ? "valid" : "null") << "\n";  // null now

    callback();   // executes the callback, data is alive inside the lambda
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    std::cout << "=== 1. Basic move-only SocketHandle ===\n";
    {
        SocketHandle h1(42);
        // SocketHandle h2 = h1;           // COMPILE ERROR: copy deleted
        SocketHandle h2 = std::move(h1);   // OK: move
        std::cout << "  h1.valid()=" << h1.valid()
                  << "  h2.fd()=" << h2.fd() << "\n";
    }

    std::cout << "\n=== 2. Builder pattern ===\n";
    {
        AgentSession session =
            SessionBuilder(1001)
                .with_agent("Rosa Diaz")
                .with_socket(5)
                .build();

        session.log("Received call: AC unit making grinding noise");
        session.log("Scheduled tech Elena Voss for tomorrow 9am");
        session.print_log();
    }

    std::cout << "\n=== 3. Sink parameter / SessionPool ===\n";
    {
        SessionPool pool;

        // Three sessions built and moved into pool
        pool.register_session(
            SessionBuilder(2001).with_agent("Jake Moore").with_socket(10).build()
        );
        pool.register_session(
            SessionBuilder(2002).with_agent("Aisha Grant").with_socket(11).build()
        );

        std::cout << "  Pool size: " << pool.count() << "\n";

        // Take a session back — pool gives up ownership
        AgentSession taken = pool.take_session(2001);
        std::cout << "  Took session #" << taken.id()
                  << " (" << taken.name() << ")\n";
        std::cout << "  Pool size after take: " << pool.count() << "\n";
    }

    demo_lambda_capture();

    std::cout << "\n=== 5. Move-only type in vector ===\n";
    {
        std::vector<AgentSession> sessions;
        sessions.reserve(3);   // avoid realloc; AgentSession IS movable so realloc
                               // would use the move ctor anyway — but cleaner here.

        sessions.push_back(
            SessionBuilder(3001).with_agent("Tom Breck").with_socket(20).build()
        );
        sessions.emplace_back(
            SessionBuilder(3002).with_agent("Yuki Tanaka").with_socket(21).build()
        );

        // Iterate — sessions are still owned by vector
        for (auto& s : sessions)
            std::cout << "  In vector: session #" << s.id()
                      << " (" << s.name() << ")\n";
    }

    return 0;
}

// =============================================================================
// KEY TAKEAWAYS
// -----------------------------------------------------------------------------
// Move-only types:
//   - Delete copy ctor and copy assignment (= delete)
//   - Provide move ctor and move assignment (optionally = default if members movable)
//   - Use for: file handles, sockets, locks, unique_ptr, threads, std::promise
//   - Signals: "there is exactly one owner at all times"
//
// Sink parameter pattern:
//   void store(MyResource res)          // takes ownership; caller must move
//   { member_ = std::move(res); }
//   Caller: store(std::move(my_res));   // explicit at call site
//
// Builder + move:
//   - Build complex objects using a builder that moves members into the final object
//   - builder.build() consumes the builder; NRVO gives you the object cheaply
//
// Lambda capture by move (C++14):
//   [x = std::move(y)]  — lambda owns y's resource; y is null/empty after capture
//   - Required for capturing move-only types (unique_ptr, sockets, etc.)
//
// vector<MoveOnlyType>:
//   - push_back only works with rvalue (or emplace_back)
//   - realloc uses move ctor (if noexcept) — mark it noexcept!
// =============================================================================
