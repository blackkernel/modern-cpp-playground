// =============================================================================
// 03_std_move_and_forwarding.cpp
// Topic: std::move, std::forward, and Perfect Forwarding
//
// The two most misunderstood utilities in C++11:
//
//   std::move(x)
//     - Does NOT move anything. It is purely a cast: static_cast<T&&>(x).
//     - It converts an lvalue expression into an rvalue reference expression,
//       enabling the compiler to pick a move overload.
//     - After std::move(x), treat x as "valid but unspecified" — don't read it.
//
//   std::forward<T>(x)
//     - Used exclusively inside template functions to "perfectly forward"
//       a parameter: if it arrived as an lvalue, forward it as an lvalue;
//       if it arrived as an rvalue, forward it as an rvalue.
//     - Without std::forward, named parameters are always lvalues, so you
//       would always copy even when the caller passed an rvalue.
//
// Theme: CallRouter — a template dispatcher that takes any kind of job record
//        and routes it to the appropriate service queue without unnecessary
//        copying. Agents create job records with different lifetimes; the
//        router must preserve the value category of whatever it receives.
// =============================================================================

#include <iostream>
#include <string>
#include <vector>
#include <utility>      // std::move, std::forward

// ---------------------------------------------------------------------------
// ServiceJob — a movable job record with a visible copy/move cost.
// ---------------------------------------------------------------------------
struct ServiceJob
{
    std::string description;   // std::string is already move-aware (C++11)
    int         job_id;
    bool        urgent;

    ServiceJob(std::string desc, int id, bool is_urgent = false)
        : description(std::move(desc))   // <-- move the incoming string
        , job_id(id)
        , urgent(is_urgent)
    {
        std::cout << "[Job ctor]  #" << job_id
                  << " \"" << description << "\"\n";
    }

    // Explicitly defaulted — compiler generates efficient move ops
    // because all members (std::string, int, bool) are already movable.
    ServiceJob(const ServiceJob& o)
        : description(o.description), job_id(o.job_id), urgent(o.urgent)
    { std::cout << "[Job copy]  #" << job_id << "\n"; }

    ServiceJob(ServiceJob&& o) noexcept
        : description(std::move(o.description))
        , job_id(std::exchange(o.job_id, -1))
        , urgent(o.urgent)
    { std::cout << "[Job move]  #" << job_id << "\n"; }

    ~ServiceJob() { std::cout << "[Job dtor]  #" << job_id << "\n"; }
};

// ---------------------------------------------------------------------------
// ServiceQueue — destination for routed jobs.
//   Has two push overloads to make lvalue vs rvalue visible.
// ---------------------------------------------------------------------------
struct ServiceQueue
{
    std::string           name;
    std::vector<ServiceJob> jobs;

    explicit ServiceQueue(std::string n) : name(std::move(n)) {}

    // Takes an lvalue: must copy
    void push(const ServiceJob& job)
    {
        std::cout << "  [Queue::push copy] -> " << name << "\n";
        jobs.push_back(job);          // copy
    }

    // Takes an rvalue: moves in O(1)
    void push(ServiceJob&& job)
    {
        std::cout << "  [Queue::push move] -> " << name << "\n";
        jobs.push_back(std::move(job));  // move
    }

    void print() const
    {
        std::cout << "Queue '" << name << "' (" << jobs.size() << " jobs):\n";
        for (auto& j : jobs)
            std::cout << "  #" << j.job_id << " " << j.description << "\n";
    }
};

// ============================================================================
// PART A: What std::move really is
// ============================================================================

// This function shows that std::move is just a cast.
// It does not call any move constructor by itself.
void demonstrate_std_move()
{
    std::cout << "\n--- std::move is just a cast ---\n";
    ServiceJob job("Boiler not firing", 1001);

    // 'job' is an lvalue. Without std::move, push(const ServiceJob&) is called.
    ServiceQueue q_copy("copy-queue");
    q_copy.push(job);       // lvalue -> copy overload
    std::cout << "job still valid: #" << job.job_id << "\n";

    // std::move casts 'job' to ServiceJob&&.
    // Now push(ServiceJob&&) is chosen -> move, not copy.
    ServiceQueue q_move("move-queue");
    q_move.push(std::move(job));   // rvalue -> move overload
    // job.job_id is now -1 (moved-from state we set in move ctor)
    std::cout << "job.job_id after move: " << job.job_id << "\n";
}

// ============================================================================
// PART B: The forwarding problem — why std::forward exists
// ============================================================================

// A "bad" wrapper: always copies because named params are lvalues.
void route_bad(ServiceJob job, ServiceQueue& dest)
{
    // 'job' is a named variable here — it's an lvalue even if the caller
    // passed an rvalue. Without std::move, we COPY into the queue.
    dest.push(job);         // always calls copy overload — BAD
}

// A "good" wrapper: moves when it received an rvalue.
void route_good(ServiceJob job, ServiceQueue& dest)
{
    // We own 'job' (passed by value), so we can move it into the queue.
    dest.push(std::move(job));   // move overload chosen — GOOD
}

void demonstrate_named_param_problem()
{
    std::cout << "\n--- Named parameter is always lvalue ---\n";

    ServiceQueue q("dispatch");

    std::cout << "route_bad (will copy into queue):\n";
    route_bad(ServiceJob("Sewer backup", 2001), q);

    std::cout << "route_good (will move into queue):\n";
    route_good(ServiceJob("Gas smell reported", 2002), q);
}

// ============================================================================
// PART C: Perfect Forwarding with templates
//
// Scenario: CallRouter is a generic dispatcher. It needs to accept any
// ServiceJob — lvalue or rvalue — and pass it to the queue with the
// *same value category* the caller used. Without perfect forwarding,
// named template parameters are always lvalues.
//
// The pattern:
//   template<typename T>
//   void func(T&& param)               // "forwarding reference" (not rvalue ref!)
//   {
//       other(std::forward<T>(param));  // preserve value category
//   }
//
// Key insight: when T&& appears in a deduced context it is a *forwarding
// reference* (also called universal reference), NOT an rvalue reference.
//   - If called with lvalue X, T=X&  and T&&=X& (reference collapsing)
//   - If called with rvalue X, T=X   and T&&=X&&
// std::forward<T>(param) uses T to reconstruct the original value category.
// ============================================================================

struct CallRouter
{
    ServiceQueue plumbing_queue   { "Plumbing" };
    ServiceQueue electrical_queue { "Electrical" };
    ServiceQueue hvac_queue       { "HVAC" };

    // ------------------------------------------------------------------
    // route_to_plumbing — perfect forwarding to the plumbing queue.
    //
    // T&& here is a forwarding reference because T is deduced.
    // Compare this to DispatchCall&& in file 01 — that IS an rvalue ref
    // because DispatchCall is a concrete type, not a template parameter.
    // ------------------------------------------------------------------
    template<typename T>
    void route_to_plumbing(T&& job)
    {
        std::cout << "  [router -> plumbing]\n";
        // std::forward<T>(job): if T was deduced as ServiceJob&  -> lvalue cast
        //                       if T was deduced as ServiceJob   -> rvalue cast
        plumbing_queue.push(std::forward<T>(job));
    }

    template<typename T>
    void route_to_electrical(T&& job)
    {
        std::cout << "  [router -> electrical]\n";
        electrical_queue.push(std::forward<T>(job));
    }

    // ------------------------------------------------------------------
    // route_auto — variadic perfect forwarding to a named queue.
    //   Accepts the job plus any extra args the queue's push might need
    //   in a real system. Uses parameter pack + std::forward for each.
    // ------------------------------------------------------------------
    template<typename Job, typename... Args>
    void route_auto(ServiceQueue& q, Job&& job, Args&&... args)
    {
        // Forward job preserving its value category.
        // Forward each extra arg too (not used here but shows the pattern).
        q.push(std::forward<Job>(job));
        // If we needed to pass args: some_func(std::forward<Args>(args)...);
    }

    void print_all() const
    {
        plumbing_queue.print();
        electrical_queue.print();
        hvac_queue.print();
    }
};

void demonstrate_perfect_forwarding()
{
    std::cout << "\n--- Perfect forwarding ---\n";
    CallRouter router;

    // 1. Pass lvalue -> forwarded as lvalue -> copy into queue
    ServiceJob j1("Kitchen faucet dripping", 3001);
    std::cout << "Forwarding lvalue (should copy):\n";
    router.route_to_plumbing(j1);       // T=ServiceJob&, forward as lvalue
    std::cout << "j1 still valid: #" << j1.job_id << "\n";

    // 2. Pass rvalue -> forwarded as rvalue -> move into queue
    std::cout << "Forwarding rvalue (should move):\n";
    router.route_to_plumbing(ServiceJob("Main shutoff valve stuck", 3002));
    // temporary — no name, must be rvalue

    // 3. std::move lvalue then forward -> rvalue forwarded
    std::cout << "Forwarding std::move(lvalue) (should move):\n";
    ServiceJob j3("Sump pump failure", 3003);
    router.route_to_plumbing(std::move(j3));   // T=ServiceJob, forward as rvalue

    // 4. route_auto with variadic perfect forwarding
    std::cout << "route_auto with rvalue:\n";
    router.route_auto(
        router.electrical_queue,
        ServiceJob("Panel tripping breakers", 4001)
    );

    std::cout << "\nFinal queues:\n";
    router.print_all();
}

// ============================================================================
// PART D: Common mistake — std::forward in non-template code
// ============================================================================

// Don't use std::forward outside templates! It's meaningless there.
// Don't use std::move on a return value of a local — NRVO is better.

ServiceJob create_urgent_job(int id)
{
    ServiceJob j("Emergency: gas leak", id);
    j.urgent = true;
    return j;           // CORRECT: NRVO applies; don't write std::move(j) here!
    // return std::move(j);  // WRONG: defeats NRVO, forces a move instead of elision
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    demonstrate_std_move();
    demonstrate_named_param_problem();
    demonstrate_perfect_forwarding();

    std::cout << "\n--- NRVO vs std::move on return ---\n";
    ServiceJob urgent = create_urgent_job(9001);
    std::cout << "Urgent job: #" << urgent.job_id
              << " urgent=" << urgent.urgent << "\n";

    return 0;
}

// =============================================================================
// KEY TAKEAWAYS
// -----------------------------------------------------------------------------
// std::move(x):
//   - Cast only: static_cast<remove_reference_t<T>&&>(x)
//   - Enables move overload selection; does NOT itself move data
//   - Use when: you own an lvalue and want to surrender it to a callee
//
// std::forward<T>(x):
//   - Use ONLY inside template functions with deduced T
//   - Preserves the original value category (lvalue stays lvalue, rvalue stays rvalue)
//   - Without it, named params are always lvalues -> always copies
//
// Forwarding reference T&& vs rvalue reference MyType&&:
//   - T&& in deduced context = forwarding reference (lvalue OR rvalue)
//   - MyType&& with concrete type = rvalue reference only
//
// NRVO (Named Return Value Optimization):
//   - Compiler elides the copy/move entirely for local return values
//   - Don't write return std::move(local_var); — it disables NRVO
// =============================================================================
