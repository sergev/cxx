module thread;

import core;
import alloc;
import collections;
import sync;

namespace thread {

using core::u32;

// The Pool whose function the current thread calls.
static thread_local const Pool* current_pool = nullptr;

void Work::release() {
    if (owners_.subtract(1, sync::Order::acquire_release) == 1)
        (void)alloc::Box<Work>::from_leaked(this);
}

// Whether the current thread is the first one, and must call the function.
bool Work::begin() {
    u32 expected = waiting;
    return progress_.compare_exchange(expected, running);
}

void Work::run() {
    const Pool* outer = core::exchange(current_pool, &pool_);
    call();
    current_pool = outer;
    if (progress_.exchange(done) == awaited)
        progress_.wake_all();
}

void Work::finish() {
    if (begin()) {
        // It stays in the queue, where a thread of the Pool will find that it is done.
        Pool& pool = pool_;
        run();
        Pool::count_finished(*pool.state_.lock(), pool.finished_);
        return;
    }
    for (u32 now; (now = progress_.load()) != done;)
        if (now == awaited || progress_.compare_exchange(now, awaited))
            progress_.wait(awaited);
}

Pool::Pool() : Pool(processor_count()) {}

Pool::Pool(usize threads, Options options, core::Location at) : limit_(threads), options_(options) {
    core::check(threads > 0, "a Pool needs at least one thread", at);
}

Pool::~Pool() {
    wait();
    collections::Vec<Thread<void>> threads;
    auto state = state_.lock();
    state->is_ending = true;
    threads = core::move(state->threads);
    added_.wake_all();
    // First this thread returns the lock, and then the Vec waits for the threads.
}

void Pool::wait(core::Location at) {
    core::check(current_pool != this, "a function of a Pool cannot wait for the whole Pool", at);
    auto state = state_.lock();
    finished_.wait(state, [](const State& s) { return s.unfinished == 0; });
}

void Pool::add_work(Work& work, core::Location at) {
    auto state = state_.lock();
    (state->last ? state->last->next_ : state->first) = &work;
    state->last = &work;
    state->queued++;
    state->unfinished++;
    if (state->idle > 0)
        added_.wake_one();
    if (state->queued > state->idle && state->threads.size() < limit_) {
        auto thread = try_spawn([this] { serve(); }, options_);
        if (thread)
            state->threads.push(*core::move(thread));
        else
            core::check(!state->threads.is_empty(), "the system does not allow more threads", at);
    }
}

// What each thread does.
void Pool::serve() {
    auto state = state_.lock();
    for (;;) {
        if (!state->first) {
            if (state->is_ending)
                return;
            state->idle++;
            added_.wait(state, [](const State& s) { return s.first || s.is_ending; });
            state->idle--;
            continue;
        }
        Work* work = state->first;
        state->first = work->next_;
        if (!state->first)
            state->last = nullptr;
        state->queued--;
        { auto unlocked = core::move(state); }
        // Otherwise a `join` was faster, and counts it.
        bool is_first = work->begin();
        if (is_first)
            work->run();
        work->release();
        state = state_.lock();
        if (is_first)
            count_finished(*state, finished_);
    }
}

void Pool::count_finished(State& state, sync::Condition& finished) {
    if (--state.unfinished == 0)
        finished.wake_all();
}

}  // namespace thread
