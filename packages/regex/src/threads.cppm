// Nothing here is exported. The slow machine, which also finds the groups.
//
// It goes through the text once, with one thread for each step where the program can be. Each
// thread has its own places of the groups. This needs more time for each byte, but never more than
// the number of steps.
export module regex:threads;

import core;
import collections;
import :program;
import :states;

class ThreadMachine {
public:
    static constexpr usize nowhere = core::max_of<usize>;

    explicit ThreadMachine(const Program& program) : program_(program) {}

    // Finds the first match that begins at `from`, or also later, and ends at `end` at the latest.
    // Then `slots` has the start and the end of each group, or `nowhere`.
    bool find(Str text, usize from, usize end, bool is_anchored);
    Vec<usize> slots;

private:
    struct Threads {
        StepSet steps;
        Vec<usize> slots;  // for each step
    };
    struct Task {
        u32 step;    // where to go on; or if `slot` is valid, this must be restored
        u32 slot;
        usize value;
    };
    static constexpr u32 no_slot = core::max_of<u32>;

    void add(Threads& threads, u32 step, Str text, usize position);

    const Program& program_;
    Option<Threads> current_, next_;  // made when they are needed
    Vec<usize> places_;
    Vec<Task> tasks_;
};
