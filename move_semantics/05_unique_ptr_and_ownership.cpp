// =============================================================================
// 05_unique_ptr_and_ownership.cpp
// Topic: std::unique_ptr — Move-Only Ownership and Resource Transfer
//
// std::unique_ptr<T> is the canonical C++11 "move-only" type.
//   - It owns a heap object exclusively (no ref-counting).
//   - Its copy constructor and copy assignment are DELETED.
//   - Ownership is transferred via move only.
//   - On destruction (or reset()) the owned object is deleted.
//
// unique_ptr is the primary lesson in "move-only" types:
//   types where copying makes no semantic sense but moving is fine.
//
// std::shared_ptr is also introduced briefly for contrast.
//
// Theme: DispatchSystem — the central coordinator that owns technician
//        records, active jobs, and agent sessions. Ownership is explicit
//        and non-shared unless we explicitly choose shared_ptr.
// =============================================================================

#include <iostream>
#include <memory>       // unique_ptr, shared_ptr, make_unique, make_shared
#include <vector>
#include <string>
#include <utility>      // std::move
#include <algorithm>    // std::find_if

// ---------------------------------------------------------------------------
// Technician — represents a field technician.
//   Owned exclusively by the DispatchSystem via unique_ptr.
// ---------------------------------------------------------------------------
struct Technician
{
    int         id;
    std::string name;
    std::string specialty;    // "Plumbing", "Electrical", "HVAC"
    bool        available;

    Technician(int tid, std::string tname, std::string spec)
        : id(tid), name(std::move(tname)), specialty(std::move(spec))
        , available(true)
    {
        std::cout << "[Technician ctor] #" << id << " " << this->name << "\n";
    }

    ~Technician()
    {
        std::cout << "[Technician dtor] #" << id << " " << name << "\n";
    }

    // No copy — technicians are unique resources managed by the system.
    Technician(const Technician&) = delete;
    Technician& operator=(const Technician&) = delete;
};

// ---------------------------------------------------------------------------
// ServiceTicket — an active job assigned to a technician.
//   Holds a non-owning raw pointer to its assigned tech (the DispatchSystem
//   owns the Technician; the ticket just references it).
// ---------------------------------------------------------------------------
struct ServiceTicket
{
    int          ticket_id;
    std::string  client_name;
    std::string  issue;
    Technician*  assigned_tech;   // non-owning — raw ptr is fine here

    ServiceTicket(int tid, std::string client, std::string desc, Technician* tech)
        : ticket_id(tid)
        , client_name(std::move(client))
        , issue(std::move(desc))
        , assigned_tech(tech)
    {
        std::cout << "[Ticket ctor] #" << ticket_id
                  << " -> " << (tech ? tech->name : "unassigned") << "\n";
    }
    ~ServiceTicket() { std::cout << "[Ticket dtor] #" << ticket_id << "\n"; }

    void print() const {
        std::cout << "  Ticket #" << ticket_id
                  << " | " << client_name
                  << " | " << issue
                  << " | tech: " << (assigned_tech ? assigned_tech->name : "none")
                  << "\n";
    }
};

// ===========================================================================
// SECTION 1: Basic unique_ptr ownership
// ===========================================================================
void demo_basic_unique_ptr()
{
    std::cout << "\n=== 1. unique_ptr basics ===\n";

    // make_unique is preferred over `new` — exception-safe, no raw new/delete.
    // Returns a unique_ptr<Technician>; the unique_ptr owns the object.
    std::unique_ptr<Technician> tech =
        std::make_unique<Technician>(1, "Elena Voss", "Plumbing");

    std::cout << "  tech->name = " << tech->name << "\n";
    std::cout << "  tech.get() = " << tech.get() << "  (raw ptr, no ownership)\n";

    // unique_ptr<T>::operator bool() — safe null check
    if (tech) {
        std::cout << "  tech is not null\n";
    }

    // Cannot copy — the copy constructor is deleted:
    // auto tech2 = tech;   // COMPILE ERROR: use of deleted function

    // Can move — transfers ownership:
    std::unique_ptr<Technician> tech2 = std::move(tech);
    std::cout << "  After move: tech.get()=" << tech.get()      // nullptr
              << "  tech2->name=" << tech2->name << "\n";

    // tech goes out of scope — it's null, nothing to delete.
    // tech2 goes out of scope — deletes the Technician.
    std::cout << "  (scope end — tech2 destructs the Technician)\n";
}

// ===========================================================================
// SECTION 2: Storing unique_ptrs in a vector — the DispatchSystem
// ===========================================================================

class DispatchSystem
{
public:
    // ------------------------------------------------------------------
    // Add a new technician — takes ownership via unique_ptr.
    // The caller must std::move into this function.
    // ------------------------------------------------------------------
    void add_technician(std::unique_ptr<Technician> tech)
    {
        std::cout << "  [System] registered tech #" << tech->id << "\n";
        technicians_.push_back(std::move(tech));  // move into vector
    }

    // ------------------------------------------------------------------
    // Convenience: create-and-add in one step using perfect forwarding.
    // ------------------------------------------------------------------
    template<typename... Args>
    Technician* emplace_technician(Args&&... args)
    {
        technicians_.push_back(
            std::make_unique<Technician>(std::forward<Args>(args)...)
        );
        return technicians_.back().get();
    }

    // ------------------------------------------------------------------
    // Create a ticket and assign the first available technician of a
    // given specialty.  Returns unique_ptr — caller owns the ticket.
    // ------------------------------------------------------------------
    std::unique_ptr<ServiceTicket>
    create_ticket(int tid, const std::string& client, const std::string& issue,
                  const std::string& specialty)
    {
        Technician* tech = find_available(specialty);
        if (tech) tech->available = false;

        return std::make_unique<ServiceTicket>(tid, client, issue, tech);
        // Returning a unique_ptr: NRVO or implicit move — no copy.
    }

    // ------------------------------------------------------------------
    // Accept a completed ticket back and free the technician.
    //   Takes unique_ptr by value — caller MUST move it in.
    //   When the function returns, the ticket is destroyed.
    // ------------------------------------------------------------------
    void complete_ticket(std::unique_ptr<ServiceTicket> ticket)
    {
        std::cout << "  [System] completing ticket #" << ticket->ticket_id << "\n";
        if (ticket->assigned_tech)
            ticket->assigned_tech->available = true;
        // ticket goes out of scope here — ServiceTicket destructor runs.
    }

    void print_techs() const {
        std::cout << "Technicians:\n";
        for (auto& t : technicians_)
            std::cout << "  #" << t->id << " " << t->name
                      << " [" << (t->available ? "free" : "busy") << "]\n";
    }

private:
    // vector of unique_ptrs — stable pointers even during realloc because
    // the pointer itself (not the Technician) moves inside the vector.
    std::vector<std::unique_ptr<Technician>> technicians_;

    Technician* find_available(const std::string& spec) {
        for (auto& t : technicians_)
            if (t->specialty == spec && t->available)
                return t.get();
        return nullptr;
    }
};

void demo_dispatch_system()
{
    std::cout << "\n=== 2. DispatchSystem — unique_ptr ownership chain ===\n";
    DispatchSystem sys;

    // Three ways to add technicians:
    // a) Create externally, then transfer ownership
    {
        auto tech = std::make_unique<Technician>(1, "Marcus Bell", "Plumbing");
        sys.add_technician(std::move(tech));   // move ownership into system
        // tech is now null — system owns it
    }

    // b) Create directly inside system (preferred)
    sys.emplace_technician(2, "Elena Voss", "Electrical");
    sys.emplace_technician(3, "Sam Torres", "HVAC");
    sys.emplace_technician(4, "Jay Patel",  "Plumbing");

    sys.print_techs();

    std::cout << "\n--- Creating and dispatching tickets ---\n";
    auto t1 = sys.create_ticket(101, "Linda Green",  "No hot water",    "Plumbing");
    auto t2 = sys.create_ticket(102, "Bob Nguyen",   "Outlet sparking", "Electrical");
    auto t3 = sys.create_ticket(103, "Carla Reyes",  "AC not cooling",  "HVAC");
    auto t4 = sys.create_ticket(104, "Mike Dawson",  "Slab leak",       "Plumbing");
    // t4 gets nullptr tech — all plumbers busy

    t1->print();
    t2->print();
    t3->print();
    t4->print();

    sys.print_techs();

    std::cout << "\n--- Completing ticket #101 ---\n";
    sys.complete_ticket(std::move(t1));   // transfer ownership; t1 = null after
    // t1 is now null; ticket was destroyed inside complete_ticket.

    std::cout << "  t1 after move: " << (t1 ? "has ticket" : "null") << "\n";
    sys.print_techs();   // Marcus Bell should be available again

    // Remaining tickets (t2, t3, t4) destroyed when they go out of scope.
    std::cout << "\n--- Scope end: remaining tickets destroyed ---\n";
}

// ===========================================================================
// SECTION 3: unique_ptr as a return type — factory functions
// ===========================================================================
std::unique_ptr<Technician> hire_technician(int id, std::string name, std::string spec)
{
    // make_unique inside a function — caller receives ownership.
    // No raw new/delete anywhere in user code.
    return std::make_unique<Technician>(id, std::move(name), std::move(spec));
}

void demo_factory()
{
    std::cout << "\n=== 3. Factory returning unique_ptr ===\n";
    auto tech = hire_technician(99, "Nina Walsh", "Plumbing");
    std::cout << "  Hired: " << tech->name << " (" << tech->specialty << ")\n";
    // tech goes out of scope -> Technician deleted automatically
}

// ===========================================================================
// SECTION 4: shared_ptr — brief contrast
//   When multiple owners need to share a resource.
// ===========================================================================
void demo_shared_ptr()
{
    std::cout << "\n=== 4. shared_ptr contrast ===\n";

    // Imagine a CallRecord that both the agent session AND the billing system
    // need to reference. Shared ownership makes sense here.
    auto record = std::make_shared<std::string>("Call log: 07-15 14:03 — Roofing");
    std::cout << "  use_count after make_shared: " << record.use_count() << "\n";

    {
        std::shared_ptr<std::string> billing_ref = record;  // copy is OK for shared_ptr
        std::cout << "  use_count with billing_ref: " << record.use_count() << "\n";
        std::cout << "  billing_ref: " << *billing_ref << "\n";
    } // billing_ref released — count drops

    std::cout << "  use_count after billing_ref out of scope: "
              << record.use_count() << "\n";

    // Prefer unique_ptr by default. Use shared_ptr only when shared ownership
    // is genuinely required — it has overhead (atomic ref-count, control block).
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    demo_basic_unique_ptr();
    demo_dispatch_system();
    demo_factory();
    demo_shared_ptr();
    return 0;
}

// =============================================================================
// KEY TAKEAWAYS
// -----------------------------------------------------------------------------
// unique_ptr<T>:
//   - Sole owner of a heap object; deleted on destruction
//   - Copy is DELETED — ownership transfer requires std::move
//   - Moving a unique_ptr is O(1) — just pointer reassignment
//   - Use make_unique<T>(args) — no raw new, exception-safe
//   - Return from functions: NRVO or implicit move (no explicit std::move needed)
//   - As function parameter: unique_ptr<T> by value signals ownership transfer
//   - As function return: signals "caller takes ownership"
//   - .get() returns raw pointer WITHOUT transferring ownership (careful!)
//   - .release() returns raw pointer AND relinquishes ownership (use rarely)
//   - .reset() deletes current object and optionally takes a new one
//
// unique_ptr in containers:
//   - vector<unique_ptr<T>> is the C++11 replacement for vector of raw pointers
//   - Elements are moved (not copied) on realloc because unique_ptr move is noexcept
//   - Accessing via .get() gives stable raw pointer as long as vector isn't reallocing
//
// shared_ptr<T>:
//   - Multiple owners via atomic reference counting
//   - Copyable — each copy increments the ref count
//   - Default to unique_ptr; escalate to shared_ptr only when truly needed
// =============================================================================
