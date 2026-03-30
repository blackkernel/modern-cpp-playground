// =============================================================================
// 04_move_semantics_stl_containers.cpp
// Topic: Move Semantics with STL Containers
//
// The standard library was rewritten for C++11 to exploit move semantics
// throughout. Understanding this changes how you design APIs:
//
//   std::vector<T>   — reallocation moves elements (if noexcept), not copies
//   std::string      — short-string optimised but still movable cheaply
//   emplace_back     — constructs in-place, avoids any copy/move of T itself
//   push_back(T&&)   — moves the object in, vs push_back(const T&) which copies
//
// Theme: AgentRoster — manages a live list of phone agents working a shift.
//        Each Agent record owns a string name and a log of handled calls.
//        We measure how many copies vs moves happen as we fill containers,
//        realloc, and transfer ownership of entire rosters.
// =============================================================================

#include <iostream>
#include <vector>
#include <string>
#include <algorithm>   // std::find_if
#include <utility>     // std::move

// ---------------------------------------------------------------------------
// Global counters so we can see the difference in operations.
// ---------------------------------------------------------------------------
struct Stats {
    int constructs = 0;
    int copies     = 0;
    int moves      = 0;
    int destructs  = 0;

    void reset() { *this = {}; }

    void print(const char* label) const {
        std::cout << "  [" << label << "] "
                  << "ctor=" << constructs
                  << " copy=" << copies
                  << " move=" << moves
                  << " dtor=" << destructs << "\n";
    }
} g_stats;

// ---------------------------------------------------------------------------
// Agent — represents one live phone agent.
//   Owns: name (std::string) and a call_log (std::vector<std::string>).
//   Both members are already move-aware in C++11.
// ---------------------------------------------------------------------------
struct Agent
{
    std::string              name;
    std::vector<std::string> call_log;   // grows as agent handles calls
    int                      agent_id;

    Agent(std::string n, int id)
        : name(std::move(n))    // move the string arg in — avoids a copy
        , agent_id(id)
    { ++g_stats.constructs; }

    // User-declared copy/move so we can count them.
    Agent(const Agent& o)
        : name(o.name)
        , call_log(o.call_log)
        , agent_id(o.agent_id)
    { ++g_stats.copies; }

    Agent(Agent&& o) noexcept
        : name(std::move(o.name))
        , call_log(std::move(o.call_log))
        , agent_id(std::exchange(o.agent_id, -1))
    { ++g_stats.moves; }

    Agent& operator=(const Agent& o) {
        name = o.name; call_log = o.call_log; agent_id = o.agent_id;
        ++g_stats.copies;
        return *this;
    }
    Agent& operator=(Agent&& o) noexcept {
        name = std::move(o.name);
        call_log = std::move(o.call_log);
        agent_id = std::exchange(o.agent_id, -1);
        ++g_stats.moves;
        return *this;
    }

    ~Agent() { ++g_stats.destructs; }

    void log_call(const std::string& summary) { call_log.push_back(summary); }

    void print() const {
        std::cout << "  Agent #" << agent_id << " '" << name
                  << "' (" << call_log.size() << " calls)\n";
    }
};

// ---------------------------------------------------------------------------
// Roster — a thin wrapper around vector<Agent>
// ---------------------------------------------------------------------------
struct Roster
{
    std::string         shift_name;
    std::vector<Agent>  agents;

    explicit Roster(std::string name) : shift_name(std::move(name)) {}

    void print() const {
        std::cout << "Roster '" << shift_name << "' ("
                  << agents.size() << " agents):\n";
        for (auto& a : agents) a.print();
    }
};

// ===========================================================================
// SECTION 1: push_back copy vs move
// ===========================================================================
void demo_push_back()
{
    std::cout << "\n=== push_back: copy vs move ===\n";

    Roster r("Morning");
    r.agents.reserve(4);   // pre-allocate so realloc doesn't muddy the count

    Agent a1("Maria Santos", 1);
    a1.log_call("Plumbing — broken toilet flush");
    a1.log_call("HVAC — AC not cooling");

    std::cout << "push_back lvalue (copy):\n";
    g_stats.reset();
    r.agents.push_back(a1);            // copy — a1 still usable
    g_stats.print("push_back copy");
    std::cout << "  a1 still valid: " << a1.name << "\n";

    std::cout << "push_back rvalue / std::move (move):\n";
    g_stats.reset();
    r.agents.push_back(std::move(a1)); // move — a1 gutted
    g_stats.print("push_back move");
    std::cout << "  a1.name after move: '" << a1.name << "'\n"; // empty string

    // Direct temporary — always a move
    std::cout << "push_back temporary (move):\n";
    g_stats.reset();
    r.agents.push_back(Agent("Derek Kim", 3));
    g_stats.print("push_back temp");
}

// ===========================================================================
// SECTION 2: emplace_back — construct in-place, zero copy/move of Agent
// ===========================================================================
void demo_emplace_back()
{
    std::cout << "\n=== emplace_back: in-place construction ===\n";

    Roster r("Afternoon");
    r.agents.reserve(2);

    // emplace_back forwards arguments directly to Agent's constructor.
    // No temporary Agent is created — it's built *inside* the vector's storage.
    g_stats.reset();
    r.agents.emplace_back("Fatima Malik", 10);
    g_stats.print("emplace_back");
    // Result: constructs=1, copies=0, moves=0

    g_stats.reset();
    r.agents.push_back(Agent("Tom Okafor", 11));  // for comparison
    g_stats.print("push_back(temp)");
    // Result: constructs=1, moves=1, copies=0
    // push_back has to move the temporary into the vector;
    // emplace_back skips that step entirely.
}

// ===========================================================================
// SECTION 3: Vector reallocation — why noexcept matters
//
// When a vector grows beyond its capacity it must move elements to new memory.
// BUT: it will only move if the element's move constructor is noexcept.
// If move can throw, vector falls back to copying (for strong exception safety).
// Mark your move constructors noexcept!
// ===========================================================================
void demo_realloc()
{
    std::cout << "\n=== Vector realloc: noexcept determines move vs copy ===\n";

    // Agent's move ctor IS noexcept — realloc will move.
    std::vector<Agent> v;

    g_stats.reset();
    // Push without reserve — forces multiple reallocations
    v.emplace_back("Lena Park", 20);
    v.emplace_back("Chris Brown", 21);
    v.emplace_back("Ana Gomez", 22);
    v.emplace_back("James Wu", 23);
    v.emplace_back("Sara Chen", 24);
    g_stats.print("5 emplace_backs (reallocing)");
    std::cout << "  moves>=copies means noexcept move was used during realloc\n";
    // You'll see moves but NOT copies during reallocation because
    // Agent's move ctor is marked noexcept.
}

// ===========================================================================
// SECTION 4: Moving entire containers
// ===========================================================================
void demo_container_move()
{
    std::cout << "\n=== Moving an entire Roster (container move) ===\n";

    Roster morning("Morning");
    morning.agents.emplace_back("Kelly Jones", 30);
    morning.agents.emplace_back("Pete Rivera", 31);
    morning.agents[0].log_call("Electrical — outlet sparking");
    morning.agents[1].log_call("Plumbing — slab leak detected");
    morning.print();

    g_stats.reset();
    // Move the entire roster into evening — O(1), just pointer swap.
    // The vector's internal buffer is transferred, no Agent is copied or moved.
    Roster evening("Evening Transfer");
    evening.agents = std::move(morning.agents);
    g_stats.print("move entire vector");
    // copies=0, moves=0 !  The vector itself moved its buffer pointer.
    // Individual Agent move ctors are NOT called.

    std::cout << "morning now has " << morning.agents.size() << " agents\n";
    evening.print();
}

// ===========================================================================
// SECTION 5: std::string as a movable resource inside structs
// ===========================================================================
void demo_string_move()
{
    std::cout << "\n=== std::string move semantics ===\n";

    // Strings beyond the SSO (short-string optimization) threshold are heap-
    // allocated. Moving them is O(1) pointer steal.
    std::string long_transcript(200, 'A');  // definitely heap-allocated

    std::cout << "Before move: size=" << long_transcript.size() << "\n";
    std::string stolen = std::move(long_transcript);
    std::cout << "After move:  original size=" << long_transcript.size()
              << "  stolen size=" << stolen.size() << "\n";

    // Constructor sink pattern: accept std::string by value, then move in.
    // Callers who pass an lvalue pay one copy (into the param), then one move.
    // Callers who pass an rvalue (or std::move) pay only one move.
    struct CallSummary {
        std::string text;
        explicit CallSummary(std::string t) : text(std::move(t)) {}
    };

    std::string summary_text = "Clogged main line, need hydro-jet";
    CallSummary s1(summary_text);            // copy into param, then move to member
    CallSummary s2(std::move(summary_text)); // move into param, then move to member
    std::cout << "s1.text: " << s1.text << "\n";
    std::cout << "s2.text: " << s2.text << "\n";
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    demo_push_back();
    demo_emplace_back();
    demo_realloc();
    demo_container_move();
    demo_string_move();
    return 0;
}

// =============================================================================
// KEY TAKEAWAYS
// -----------------------------------------------------------------------------
// push_back(lvalue)     -> copy constructor called
// push_back(rvalue)     -> move constructor called
// push_back(std::move(x)) -> move constructor called, x gutted
// emplace_back(args...) -> constructor called in-place, no copy or move of T
//
// Vector realloc:
//   - Uses move if T's move ctor is noexcept, copy otherwise
//   - ALWAYS mark move ctors noexcept for types stored in containers
//
// Moving a container (e.g. vector<T>):
//   - Transfers the internal buffer pointer in O(1)
//   - Individual T elements are NOT moved/copied
//   - This is different from moving elements one by one
//
// Constructor sink pattern for string members:
//   Widget(std::string s) : member_(std::move(s)) {}
//   -- one allocation whether caller passes lvalue or rvalue
// =============================================================================
