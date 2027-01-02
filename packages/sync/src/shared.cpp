module sync;

import core;
import sys;

using core::u32, core::u64;
using sync::Order;

void SharedLock::lock_shared_slowly() {
    u64 old = state_.update([](u64 state) {
        return state & writer ? state + waiting : state + reader;
    });
    if (!(old & writer))
        return;
    // The writer counts this thread as a reader when it ends. Nobody can write again before this
    // thread has read, so one bit is enough to see that the turn is over.
    const u32 old_bit = old & turn ? 1 : 0;
    for (u32 now; ((now = turns_.load()) & 1) == old_bit;)
        turns_.wait(now);
}

void SharedLock::wake_writer() {
    finished_.add(1);
    finished_.wake_one();
}

void SharedLock::lock() {
    writers_.lock();
    if (!(state_.bit_or(writer) & all_readers))
        return;
    for (;;) {
        u32 old = finished_.load();
        if (!(state_.load() & all_readers))
            return;
        finished_.wait(old);
    }
}

bool SharedLock::try_lock() {
    if (!writers_.try_lock())
        return false;
    u64 state = state_.load(Order::relaxed);
    while (!(state & all_readers))
        if (state_.compare_exchange(state, state | writer))
            return true;
    writers_.unlock();
    return false;
}

void SharedLock::unlock() {
    // Everyone who waits to read does so now.
    u64 old = state_.update([](u64 state) {
        return ((state & turn) ^ turn) | ((state & all_waiting) >> 32);
    });
    turns_.add(1);
    if (old & all_waiting)
        turns_.wake_all();
    // Only now may the next one write, because `turns_` must follow the state.
    writers_.unlock();
}
