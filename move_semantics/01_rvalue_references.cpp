// =============================================================================
// 01_rvalue_references.cpp
// Topic: Rvalue References — The Foundation of Move Semantics
//
// Background (C++98 refresher):
//   In C++98, references (T&) could only bind to lvalues — named objects with
//   a persistent address. Temporaries (rvalues) could only bind to const T&.
//   This meant you could never "steal" the guts of a temporary; you always had
//   to copy.
//
// C++11 adds: T&&  — the rvalue reference.
//   An rvalue reference binds *only* to rvalues (temporaries, std::move'd
//   objects). This lets us write overloads that say "I know this object is
//   about to die — I can take its resources instead of copying them."
//
// Theme: DispatchCall — a record of one incoming client call captured by a
//         phone answering agent. A call record owns a heap-allocated transcript
//         buffer, so copying is expensive. Moving is free.
// =============================================================================

#include <iostream>
#include <cstring>   // std::strlen, std::strcpy
#include <utility>   // std::move

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static int s_alloc_count = 0;   // counts heap allocations so we can see them

void* operator new(std::size_t n)
{
    ++s_alloc_count;
    return std::malloc(n);
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

// ---------------------------------------------------------------------------
// class DispatchCall
//   Owns a dynamically-allocated char buffer holding the call transcript.
//   We implement all five special members manually so you can see exactly
//   what happens during copy vs. move.
// ---------------------------------------------------------------------------
class DispatchCall
{
public:
    // ------------------------------------------------------------------
    // Constructor: allocates and copies the transcript string
    // ------------------------------------------------------------------
    explicit DispatchCall(const char* transcript, int call_id)
        : call_id_(call_id)
        , transcript_(nullptr)
    {
        std::size_t len = std::strlen(transcript) + 1;
        transcript_ = new char[len];          // heap allocation
        std::strcpy(transcript_, transcript);
        std::cout << "[DispatchCall ctor]  id=" << call_id_
                  << "  allocated buffer\n";
    }

    // ------------------------------------------------------------------
    // Copy constructor (C++98 style)
    //   Must deep-copy the buffer — the source keeps its own copy.
    //   Cost: O(n) allocation + O(n) memcpy.
    // ------------------------------------------------------------------
    DispatchCall(const DispatchCall& other)
        : call_id_(other.call_id_)
        , transcript_(nullptr)
    {
        std::size_t len = std::strlen(other.transcript_) + 1;
        transcript_ = new char[len];          // expensive!
        std::strcpy(transcript_, other.transcript_);
        std::cout << "[DispatchCall copy]  id=" << call_id_
                  << "  deep-copied buffer\n";
    }

    // ------------------------------------------------------------------
    // Move constructor (C++11)
    //   'other' is an rvalue — it's either a temporary or an object the
    //   caller has explicitly said it no longer needs (via std::move).
    //   We simply steal the pointer instead of allocating new memory.
    //   Cost: O(1) — just pointer swap + null out source.
    //
    //   The parameter type T&& (rvalue reference) ensures this overload is
    //   chosen only when the source is movable.
    // ------------------------------------------------------------------
    DispatchCall(DispatchCall&& other) noexcept   // <-- T&& is the rvalue ref
        : call_id_(other.call_id_)
        , transcript_(other.transcript_)           // steal the pointer
    {
        other.transcript_ = nullptr;               // leave source in valid state
        other.call_id_    = -1;
        std::cout << "[DispatchCall move]  id=" << call_id_
                  << "  stole buffer (no alloc)\n";
    }

    // ------------------------------------------------------------------
    // Copy assignment  (C++98 style)
    // ------------------------------------------------------------------
    DispatchCall& operator=(const DispatchCall& other)
    {
        if (this == &other) return *this;
        delete[] transcript_;
        std::size_t len = std::strlen(other.transcript_) + 1;
        transcript_ = new char[len];
        std::strcpy(transcript_, other.transcript_);
        call_id_ = other.call_id_;
        std::cout << "[DispatchCall copy=] id=" << call_id_
                  << "  deep-copied buffer\n";
        return *this;
    }

    // ------------------------------------------------------------------
    // Move assignment (C++11)
    //   Same idea as the move constructor — steal instead of copy.
    // ------------------------------------------------------------------
    DispatchCall& operator=(DispatchCall&& other) noexcept
    {
        if (this == &other) return *this;
        delete[] transcript_;          // free what we currently own
        transcript_       = other.transcript_;
        call_id_          = other.call_id_;
        other.transcript_ = nullptr;
        other.call_id_    = -1;
        std::cout << "[DispatchCall move=] id=" << call_id_
                  << "  stole buffer (no alloc)\n";
        return *this;
    }

    ~DispatchCall()
    {
        delete[] transcript_;
        std::cout << "[DispatchCall dtor]  id=" << call_id_ << "\n";
    }

    int         id()         const { return call_id_; }
    const char* transcript() const { return transcript_ ? transcript_ : "(moved-from)"; }

private:
    int   call_id_;
    char* transcript_;
};

// ---------------------------------------------------------------------------
// make_call() — factory that returns a temporary (rvalue)
//   In C++98 this would trigger a copy into the caller's variable.
//   In C++11 the move constructor is chosen instead (or NRVO elides entirely).
// ---------------------------------------------------------------------------
DispatchCall make_call(int id)
{
    // Local variable — will be moved (or NRVO'd) on return, not copied.
    DispatchCall c("Client called about burst pipe in basement.", id);
    return c;
}

// ---------------------------------------------------------------------------
// process_call() — takes by value
//   If you pass an lvalue, you get a copy then a move into the parameter.
//   If you pass an rvalue (or std::move'd lvalue), you get just a move.
// ---------------------------------------------------------------------------
void process_call(DispatchCall call)
{
    std::cout << "  Processing call #" << call.id()
              << ": \"" << call.transcript() << "\"\n";
}

// ---------------------------------------------------------------------------
// demo: distinguishing lvalue vs rvalue references
//   These two overloads coexist — the compiler picks based on value category.
// ---------------------------------------------------------------------------
void accept(DispatchCall& c)  // binds to lvalues only
{
    std::cout << "  [lvalue overload] got call #" << c.id() << "\n";
}
void accept(DispatchCall&& c) // binds to rvalues only
{
    std::cout << "  [rvalue overload] got call #" << c.id() << "\n";
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    std::cout << "=== 1. Factory return (rvalue) — move or NRVO ===\n";
    {
        int before = s_alloc_count;
        DispatchCall c = make_call(101);   // move ctor (or NRVO — no alloc)
        std::cout << "  Allocs since make_call: " << (s_alloc_count - before) << "\n";
        // Either 1 (NRVO) or 2 (move): in both cases NOT 2 costly copies.
    }

    std::cout << "\n=== 2. Explicit copy vs. move ===\n";
    {
        DispatchCall original("AC unit not cooling, client in Phoenix.", 202);

        // Copy: both objects live, source unchanged.
        DispatchCall copied = original;
        std::cout << "  original still valid: \"" << original.transcript() << "\"\n";

        // Move: source is gutted. Use std::move() to cast lvalue -> rvalue ref.
        // std::move does NOT move anything — it's just a cast.
        // The actual move happens in the move constructor.
        DispatchCall moved = std::move(original);
        std::cout << "  original after move:  \"" << original.transcript() << "\"\n";
        std::cout << "  moved transcript:     \"" << moved.transcript() << "\"\n";
    }

    std::cout << "\n=== 3. Overload resolution: lvalue vs rvalue ref ===\n";
    {
        DispatchCall c("Electrical panel sparking.", 303);
        accept(c);                        // lvalue  -> accept(DispatchCall&)
        accept(std::move(c));             // rvalue  -> accept(DispatchCall&&)
        accept(make_call(304));           // rvalue  -> accept(DispatchCall&&)
    }

    std::cout << "\n=== 4. Pass-by-value sink pattern ===\n";
    {
        DispatchCall c("Water heater leaking.", 404);
        std::cout << "  Passing lvalue (causes copy then move-into-param):\n";
        process_call(c);                  // copy    ctor -> process_call's param

        std::cout << "  Passing rvalue (one move only):\n";
        process_call(std::move(c));       // move    ctor -> process_call's param
        // 'c' is now in a valid-but-unspecified state; don't use it.
    }

    return 0;
}

// =============================================================================
// KEY TAKEAWAYS
// -----------------------------------------------------------------------------
// 1. T&  (lvalue ref)  — binds only to named, persistent objects.
// 2. T&& (rvalue ref)  — binds only to temporaries / std::move'd objects.
// 3. std::move(x) is just a cast to T&&. No data is moved at that point.
// 4. Actual moving happens inside the move constructor / move assignment.
// 5. After a move, the source must be left in a *valid but unspecified* state.
//    Typically: null out pointers, zero scalars.
// 6. Mark move operations noexcept — the standard library uses this to decide
//    whether it's safe to move elements during container reallocation.
// =============================================================================
