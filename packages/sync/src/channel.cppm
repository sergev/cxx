// A queue that hands values from some threads to others.
export module sync:channel;

import core;
import collections;
import time;
import :mutex;

export namespace sync {

using core::usize;

// Any number of threads can send and receive at the same time. Each value is received once, and
// the values of one sender stay in their order.
//
//     sync::Channel<Str> names;
//     auto printer = thread::spawn([&] {
//         while (auto name = names.receive())
//             io::println("{}", *name);
//     });
//     names.send("Ann");
//     names.close();                        // ends the loop, after the last name
template <class T>
class Channel {
public:
    // For any number of values that wait to be received.
    Channel() = default;
    // For at most so many, so that fast senders wait for slow receivers. Panics if it is 0.
    explicit Channel(usize capacity, core::Location at = core::Location::here())
        : capacity_(capacity) {
        core::check(capacity > 0, "a Channel needs room for at least one value", at);
    }
    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    // Waits until there is room. Returns false if the Channel is closed, and then nobody gets the
    // value.
    bool send(T value) {
        auto state = state_.lock();
        if (!has_room(*state)) {
            state->senders++;
            room_.wait(state, [this](const State& s) { return has_room(s); });
            state->senders--;
        }
        return add(*state, value);
    }
    // Does not wait. Returns false if there is no room or the Channel is closed. Then `value` is
    // unchanged, even if it was given with `core::move`.
    bool try_send(T&& value) {
        auto state = state_.lock();
        return has_room(*state) && add(*state, value);
    }
    bool try_send(const T& value) requires core::Copyable<T> { return try_send(T(value)); }

    // Waits for a value. Returns nothing if the Channel is closed and all values were received.
    Option<T> receive() {
        auto state = state_.lock();
        if (!has_news(*state)) {
            state->receivers++;
            news_.wait(state, has_news);
            state->receivers--;
        }
        return take(*state);
    }
    // Waits at most so long. Returns nothing then, too; `is_finished` tells the difference.
    Option<T> receive_for(time::Duration limit) {
        auto state = state_.lock();
        if (!has_news(*state)) {
            state->receivers++;
            news_.wait_for(state, limit, has_news);
            state->receivers--;
        }
        return take(*state);
    }
    // Does not wait.
    Option<T> try_receive() { return take(*state_.lock()); }

    // Nobody can send any more. What was sent before can still be received. May be called twice.
    void close() {
        auto state = state_.lock();
        state->is_closed = true;
        news_.wake_all();
        room_.wake_all();
    }

    bool is_closed() const { return state_.lock()->is_closed; }
    // Whether it is closed and all values were received.
    bool is_finished() const {
        auto state = state_.lock();
        return state->is_closed && state->values.is_empty();
    }
    // How many values wait to be received. Other threads may change it at any time.
    usize size() const { return state_.lock()->values.size(); }

private:
    struct State {
        collections::Deque<T> values{};
        usize senders = 0;    // that wait for room
        usize receivers = 0;  // that wait for a value
        bool is_closed = false;
    };
    static bool has_news(const State& state) { return state.is_closed || !state.values.is_empty(); }
    bool has_room(const State& state) const {
        return state.is_closed || state.values.size() < capacity_;
    }

    // These wake others while this thread has the lock. So whoever receives the last value can
    // destroy the Channel at once.
    bool add(State& state, T& value) {
        if (state.is_closed)
            return false;
        state.values.push(core::move(value));
        if (state.receivers > 0)
            news_.wake_one();
        return true;
    }
    Option<T> take(State& state) {
        auto value = state.values.pop_front();
        if (value && state.senders > 0)
            room_.wake_one();
        return value;
    }

    mutable Mutex<State> state_;
    Condition news_, room_;
    usize capacity_ = core::max_of<usize>;
};

}  // namespace sync
