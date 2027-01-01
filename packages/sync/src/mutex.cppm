// Values that only one thread uses at a time.
export module sync:mutex;

import core;
import sys;
import time;
import :atomic;

export namespace sync {

using core::Option;

template <class T> class Mutex;

// The permission to use the value of a Mutex. Returns it at its end.
template <class T>
class [[nodiscard]] Guard {
public:
    Guard(Guard&& other) : mutex_(core::exchange(other.mutex_, nullptr)) {}
    Guard& operator=(Guard&& other) {
        Guard old = core::move(other);
        core::swap(mutex_, old.mutex_);
        return *this;
    }
    ~Guard() {
        if (mutex_)
            mutex_->lock_.unlock();
    }

    // Panic if this was moved from.
    T& operator*() const { return checked().value_; }
    T* operator->() const { return __builtin_addressof(checked().value_); }

private:
    friend class Mutex<T>;
    friend class Condition;
    explicit Guard(Mutex<T>& mutex) : mutex_(&mutex) {}
    Mutex<T>& checked() const {
        core::check(mutex_ != nullptr, "the Guard is empty");
        return *mutex_;
    }

    Mutex<T>* mutex_;
};

// A value that only one thread at a time can use.
template <class T>
class Mutex {
public:
    constexpr Mutex() = default;
    constexpr explicit Mutex(T value) : value_(core::move(value)) {}
    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;

    // Waits until no other thread has the value. A thread that has it already waits forever.
    //
    //     auto names = mutex.lock();    // until the end of the block
    //     mutex.lock()->push("Ann");    // until the end of the line
    Guard<T> lock() {
        lock_.lock();
        return Guard<T>(*this);
    }
    // Does not wait.
    Option<Guard<T>> try_lock() {
        if (!lock_.try_lock())
            return core::none;
        return Guard<T>(*this);
    }
    // The value without a lock, for when no other thread can have the Mutex.
    T& unshared() { return value_; }

private:
    friend class Guard<T>;
    friend class Condition;
    sys::Lock lock_;
    T value_{};
};

// Lets threads wait until another one has changed the value of a Mutex.
//
//     auto queue = mutex.lock();
//     ready.wait(queue, [](const Queue& q) { return !q.is_empty(); });
class Condition {
public:
    constexpr Condition() = default;

    // Waits until the function returns true for the value. Other threads can use the value in
    // the meantime, but not while the function runs.
    template <class T, class F>
    void wait(Guard<T>& guard, F&& is_ready) {
        while (!is_ready(static_cast<const T&>(*guard))) {
            u32 old = changes_.load();
            guard.checked().lock_.unlock();
            (void)sys::wait_on(changes_.value_, old);
            guard.checked().lock_.lock();
        }
    }
    // At most so long. Returns the last result of the function.
    template <class T, class F>
    bool wait_for(Guard<T>& guard, time::Duration limit, F&& is_ready) {
        time::Instant end = time::Instant::now() + limit;
        while (!is_ready(static_cast<const T&>(*guard))) {
            i64 rest = (end - time::Instant::now()).to_nanoseconds();
            if (rest <= 0)
                return false;
            u32 old = changes_.load();
            guard.checked().lock_.unlock();
            (void)sys::wait_on(changes_.value_, old, rest);
            guard.checked().lock_.lock();
        }
        return true;
    }

    // Lets one or all waiting threads check again. Call this after changing the value.
    void wake_one() {
        changes_.add(1);
        sys::wake_one(changes_.value_);
    }
    void wake_all() {
        changes_.add(1);
        sys::wake_all(changes_.value_);
    }

private:
    Atomic<u32> changes_;  // so that no change is missed between checking and waiting
};

}  // namespace sync
