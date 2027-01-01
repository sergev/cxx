// Values that change in one step.
export module sync:atomic;

import core;
import sys;
import time;

export namespace sync {

using core::i64, core::u32;

class Condition;

// What other threads can rely on. `sequential` is always correct; the others can be faster, and
// are for those who know them from other languages.
enum class Order : int {
    relaxed = __ATOMIC_RELAXED,                  // only this value
    acquire = __ATOMIC_ACQUIRE,                  // sees everything from before the `release`
    release = __ATOMIC_RELEASE,
    acquire_release = __ATOMIC_ACQ_REL,
    sequential = __ATOMIC_SEQ_CST,               // and all threads see the same order
};

// A value that several threads may read and change at the same time. T is a number, a pointer, a
// bool or another type of 1, 2, 4 or 8 bytes that can be copied as plain bytes.
template <class T>
class Atomic {
    static_assert(core::TriviallyCopyable<T>, "the type cannot be copied as plain bytes");
    static_assert(sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 8,
                  "the processor cannot change a value of this size in one step");
    static constexpr bool is_number = core::Integer<T>;

public:
    constexpr Atomic() : value_() {}
    constexpr Atomic(T value) : value_(value) {}
    Atomic(const Atomic&) = delete;
    Atomic& operator=(const Atomic&) = delete;

    T load(Order order = Order::sequential) const {
        T result;
        __atomic_load(&value_, &result, int(order));
        return result;
    }
    void store(T value, Order order = Order::sequential) {
        __atomic_store(&value_, &value, int(order));
    }
    // Stores a new value and returns the old one.
    T exchange(T value, Order order = Order::sequential) {
        T result;
        __atomic_exchange(&value_, &value, &result, int(order));
        return result;
    }
    // Stores `value` if the current value is `expected`. Otherwise stores nothing, and copies
    // the current value to `expected`. Returns whether it has stored.
    bool compare_exchange(T& expected, T value, Order order = Order::sequential) {
        Order failure = order == Order::acquire_release ? Order::acquire
                        : order == Order::release       ? Order::relaxed
                                                        : order;
        return __atomic_compare_exchange(&value_, &expected, &value, false, int(order),
                                         int(failure));
    }
    // Replaces the value by the result of a function, which may be called several times. Returns
    // the old value.
    template <class F>
    T update(F&& function) {
        T old = load(Order::relaxed);
        while (!compare_exchange(old, function(old))) {
        }
        return old;
    }

    // Change the number, and return the old one. Too large results start again from the smallest.
    T add(T value, Order order = Order::sequential) requires is_number {
        return __atomic_fetch_add(&value_, value, int(order));
    }
    T subtract(T value, Order order = Order::sequential) requires is_number {
        return __atomic_fetch_sub(&value_, value, int(order));
    }
    T bit_and(T value, Order order = Order::sequential) requires is_number {
        return __atomic_fetch_and(&value_, value, int(order));
    }
    T bit_or(T value, Order order = Order::sequential) requires is_number {
        return __atomic_fetch_or(&value_, value, int(order));
    }
    T bit_xor(T value, Order order = Order::sequential) requires is_number {
        return __atomic_fetch_xor(&value_, value, int(order));
    }

    // Waits while the value is the expected one. Whoever changes it must then call `wake_one` or
    // `wake_all`. Only for u32, which all systems support.
    void wait(T expected) const requires core::Same<T, u32> {
        while (load(Order::acquire) == expected)
            (void)sys::wait_on(value_, expected);
    }
    // At most so long. Returns whether the value has changed.
    bool wait_for(T expected, time::Duration limit) const requires core::Same<T, u32> {
        time::Instant end = time::Instant::now() + limit;
        while (load(Order::acquire) == expected) {
            i64 rest = (end - time::Instant::now()).to_nanoseconds();
            if (rest <= 0)
                return false;
            (void)sys::wait_on(value_, expected, rest);
        }
        return true;
    }
    void wake_one() const requires core::Same<T, u32> { sys::wake_one(value_); }
    void wake_all() const requires core::Same<T, u32> { sys::wake_all(value_); }

private:
    friend class Condition;
    alignas(sizeof(T)) T value_;
};

}  // namespace sync
