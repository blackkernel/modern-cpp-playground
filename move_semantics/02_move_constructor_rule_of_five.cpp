// =============================================================================
// 02_move_constructor_rule_of_five.cpp
// Topic: Rule of Five — When and How to Write All Five Special Members
//
// C++98 Rule of Three:
//   If a class needs a custom destructor, copy constructor, or copy assignment
//   operator — it needs all three (it owns a resource).
//
// C++11 Rule of Five:
//   Add the move constructor and move assignment operator to the set.
//   If you own a resource, write all five (or use = default / = delete).
//
// The compiler WILL implicitly generate move operations only when:
//   - You have not declared a destructor, copy ctor, or copy assignment.
//   If you declare any of those three, implicit moves are suppressed.
//   Forgetting to add move ops means every "move" silently falls back to copy.
//
// Theme: AppointmentSlot — holds a dynamically-allocated service window
//        (date string + technician name) and a list of attached notes.
//        We manage two separately owned resources to show how the Rule of
//        Five interacts with multiple resource members.
// =============================================================================

#include <iostream>
#include <cstring>
#include <cassert>
#include <utility>   // std::move, std::exchange

// ---------------------------------------------------------------------------
// Small heap-string wrapper to make allocation visible.
// ---------------------------------------------------------------------------
struct HeapString
{
    char* data = nullptr;

    HeapString() = default;

    explicit HeapString(const char* s)
    {
        data = new char[std::strlen(s) + 1];
        std::strcpy(data, s);
    }

    // We'll use this inside AppointmentSlot; we deliberately do NOT implement
    // the full Rule of Five here — AppointmentSlot owns HeapString members
    // and will handle them itself.

    void free_data() { delete[] data; data = nullptr; }

    const char* c_str() const { return data ? data : "(null)"; }
};

// ---------------------------------------------------------------------------
// NoteList — a trivial growable array of heap strings.
// Represents the "notes" an agent attaches to a call: parking instructions,
// gate codes, callback numbers, etc.
// ---------------------------------------------------------------------------
struct NoteList
{
    char**       items    = nullptr;
    std::size_t  count    = 0;
    std::size_t  capacity = 0;

    NoteList() = default;

    void push(const char* note)
    {
        if (count == capacity) {
            capacity = capacity == 0 ? 2 : capacity * 2;
            char** tmp = new char*[capacity];
            for (std::size_t i = 0; i < count; ++i) tmp[i] = items[i];
            delete[] items;
            items = tmp;
        }
        items[count] = new char[std::strlen(note) + 1];
        std::strcpy(items[count], note);
        ++count;
    }

    void free_all()
    {
        for (std::size_t i = 0; i < count; ++i) delete[] items[i];
        delete[] items;
        items = nullptr; count = 0; capacity = 0;
    }

    void print(const char* label) const
    {
        std::cout << "  " << label << " notes (" << count << "):\n";
        for (std::size_t i = 0; i < count; ++i)
            std::cout << "    - " << items[i] << "\n";
    }
};

// ---------------------------------------------------------------------------
// class AppointmentSlot — the central example
//   Resources owned:
//     1. window_  — heap string like "2024-07-15 14:00"
//     2. tech_    — heap string like "Carlos Mendez"
//     3. notes_   — NoteList (its own heap array + sub-strings)
// ---------------------------------------------------------------------------
class AppointmentSlot
{
public:
    // ------------------------------------------------------------------
    // Constructor
    // ------------------------------------------------------------------
    AppointmentSlot(const char* window, const char* tech)
        : window_(window)
        , tech_(tech)
    {
        std::cout << "[Slot ctor]  " << window_.c_str()
                  << " / " << tech_.c_str() << "\n";
    }

    void add_note(const char* note) { notes_.push(note); }

    // ------------------------------------------------------------------
    // Destructor — RULE OF FIVE member 1
    //   We own heap memory, so we must clean up.
    //   Declaring the destructor suppresses implicit move generation!
    //   Without explicitly defining move ctor/assign below, every "move"
    //   would silently become a copy.
    // ------------------------------------------------------------------
    ~AppointmentSlot()
    {
        window_.free_data();
        tech_.free_data();
        notes_.free_all();
        std::cout << "[Slot dtor]  (slot destroyed)\n";
    }

    // ------------------------------------------------------------------
    // Copy constructor — RULE OF FIVE member 2
    //   Deep-copies all three owned resources.
    // ------------------------------------------------------------------
    AppointmentSlot(const AppointmentSlot& other)
        : window_(other.window_.c_str())
        , tech_(other.tech_.c_str())
    {
        for (std::size_t i = 0; i < other.notes_.count; ++i)
            notes_.push(other.notes_.items[i]);
        std::cout << "[Slot copy]  " << window_.c_str() << "\n";
    }

    // ------------------------------------------------------------------
    // Move constructor — RULE OF FIVE member 3
    //
    //   std::exchange(a, b) is a C++14 utility: assigns b to a, returns
    //   old a. It's the cleanest way to "steal and null out" in one step.
    //
    //   We steal the raw pointers from all three sub-resources and leave
    //   'other' in the null/empty state so its destructor is a no-op.
    // ------------------------------------------------------------------
    AppointmentSlot(AppointmentSlot&& other) noexcept
        : window_{ std::exchange(other.window_.data, nullptr) }   // steal
        , tech_  { std::exchange(other.tech_.data,   nullptr) }   // steal
        , notes_ {}                                                // start empty
    {
        // Steal the NoteList's internals wholesale.
        notes_.items    = std::exchange(other.notes_.items,    nullptr);
        notes_.count    = std::exchange(other.notes_.count,    0);
        notes_.capacity = std::exchange(other.notes_.capacity, 0);

        std::cout << "[Slot move]  " << window_.c_str()
                  << " (no alloc)\n";
    }

    // ------------------------------------------------------------------
    // Copy assignment — RULE OF FIVE member 4
    //   Copy-and-swap is the cleanest pattern: create a copy, then swap
    //   our internals with it. The copy's destructor cleans up old data.
    // ------------------------------------------------------------------
    AppointmentSlot& operator=(const AppointmentSlot& other)
    {
        if (this == &other) return *this;
        AppointmentSlot tmp(other);   // copy constructor does the deep copy
        swap(tmp);                    // swap our guts with the copy
        std::cout << "[Slot copy=] " << window_.c_str() << "\n";
        return *this;
        // tmp's destructor runs here, cleaning up the old data we just swapped out
    }

    // ------------------------------------------------------------------
    // Move assignment — RULE OF FIVE member 5
    //   Same copy-and-swap trick, but we move-construct tmp instead of
    //   copying — zero allocations.
    // ------------------------------------------------------------------
    AppointmentSlot& operator=(AppointmentSlot&& other) noexcept
    {
        if (this == &other) return *this;
        AppointmentSlot tmp(std::move(other));   // move constructor — O(1)
        swap(tmp);                               // swap, old data dies with tmp
        std::cout << "[Slot move=] " << window_.c_str() << "\n";
        return *this;
    }

    // ------------------------------------------------------------------
    // swap — helper used by both assignment operators.
    //   Never throws, uses std::exchange to swap each raw resource.
    // ------------------------------------------------------------------
    void swap(AppointmentSlot& other) noexcept
    {
        std::swap(window_.data,    other.window_.data);
        std::swap(tech_.data,      other.tech_.data);
        std::swap(notes_.items,    other.notes_.items);
        std::swap(notes_.count,    other.notes_.count);
        std::swap(notes_.capacity, other.notes_.capacity);
    }

    void print() const
    {
        std::cout << "  Slot: " << window_.c_str()
                  << " | Tech: " << tech_.c_str() << "\n";
        notes_.print("Attached");
    }

private:
    HeapString window_;
    HeapString tech_;
    NoteList   notes_;
};

// ---------------------------------------------------------------------------
// Demonstration of what happens WITHOUT move ops (for contrast)
// ---------------------------------------------------------------------------
// Imagine this class — it has a user-declared destructor but no move ops.
// The compiler does NOT generate them, so moves fall back to copies.
class AppointmentSlotNaive
{
public:
    explicit AppointmentSlotNaive(const char* window)
    {
        data_ = new char[std::strlen(window) + 1];
        std::strcpy(data_, window);
    }
    ~AppointmentSlotNaive() { delete[] data_; }
    // No copy ctor, no copy assign, no move ctor, no move assign declared.
    // Compiler suppresses implicit moves because we have a user destructor.
    // Attempting to move this type will fail to compile (copy ctor is also
    // not user-provided, so the implicit copy ctor is used... but if we also
    // forgot copy, we'd get a double-free bug).
    //
    // THE LESSON: always complete the Rule of Five when you own a resource.

    const char* window() const { return data_; }
private:
    char* data_;
};

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    std::cout << "=== 1. Normal construction ===\n";
    AppointmentSlot slot1("2024-07-15 14:00", "Carlos Mendez");
    slot1.add_note("Gate code: 4821");
    slot1.add_note("Large German Shepherd — use side entrance");
    slot1.add_note("Call 10 min ahead");
    slot1.print();

    std::cout << "\n=== 2. Copy construction (deep copy) ===\n";
    AppointmentSlot slot2 = slot1;      // copy ctor
    slot2.add_note("Copy-specific note: bring extra parts");
    std::cout << "slot1 (original):\n"; slot1.print();
    std::cout << "slot2 (copy):\n";     slot2.print();

    std::cout << "\n=== 3. Move construction (O(1), no alloc) ===\n";
    AppointmentSlot slot3 = std::move(slot1);   // move ctor
    // slot1 is now in a valid-but-empty state — do NOT rely on its contents.
    std::cout << "slot3 (moved-into):\n"; slot3.print();

    std::cout << "\n=== 4. Move assignment ===\n";
    {
        AppointmentSlot tmp("2024-07-15 16:00", "Priya Nair");
        tmp.add_note("Tenant, not owner — call landlord first");
        slot2 = std::move(tmp);           // move assignment
        std::cout << "slot2 (after move-assign):\n"; slot2.print();
    } // tmp's dtor runs — nothing to free, it was moved-from

    std::cout << "\n=== 5. Copy assignment ===\n";
    {
        AppointmentSlot backup = slot3;   // copy ctor
        slot3.add_note("Added after backup");
        std::cout << "slot3 (modified):\n";  slot3.print();
        std::cout << "backup (unaffected):\n"; backup.print();
    }

    std::cout << "\n=== 6. Slots going out of scope ===\n";
    // Destructors run for slot2, slot3 here.

    return 0;
}

// =============================================================================
// KEY TAKEAWAYS
// -----------------------------------------------------------------------------
// Rule of Five members:
//   1. Destructor
//   2. Copy constructor
//   3. Copy assignment operator
//   4. Move constructor       <-- C++11
//   5. Move assignment operator <-- C++11
//
// Compiler suppression rules (memorize these):
//   - User-declared destructor    => no implicit move ctor/assign
//   - User-declared copy ctor     => no implicit move ctor/assign
//   - User-declared copy assign   => no implicit move ctor/assign
//   - User-declared move ctor     => no implicit copy ctor/assign (= deleted)
//   - User-declared move assign   => no implicit copy ctor/assign (= deleted)
//
// Best practices:
//   - Mark move ops noexcept — standard containers require this for O(1) moves
//   - Copy-and-swap gives exception-safe assignment with minimal code duplication
//   - std::exchange(a, b) is cleaner than "tmp=a; a=b; return tmp"
// =============================================================================
