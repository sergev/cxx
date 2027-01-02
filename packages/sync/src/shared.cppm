// Values that many threads may read at the same time, but only one may change.
export module sync:shared;

import core;
import sys;
import :atomic;

// The lock of a SharedMutex.
//
// A thread that wants to write lets the present readers finish, but lets no more in. When it has
// finished, all readers that came in the meantime are next. So neither side waits forever.
class SharedLock {
public:
    inline void lock_shared() {
        if (!try_lock_shared())
            lock_shared_slowly();
    }
    inline bool try_lock_shared() {
        core::u64 state = state_.load(sync::Order::relaxed);
        while (!(state & writer))
            if (state_.compare_exchange(state, state + reader, sync::Order::acquire))
                return true;
        return false;
    }
    inline void unlock_shared() {
        core::u64 old = state_.subtract(reader, sync::Order::release);
        if ((old & writer) && (old & all_readers) == reader)
            wake_writer();
    }

    void lock();
    bool try_lock();
    void unlock();

private:
    void lock_shared_slowly();
    void wake_writer();

    // The parts of the state
    static constexpr core::u64 reader = 1;                // for each thread that reads
    static constexpr core::u64 all_readers = 0xffff'ffff;
    static constexpr core::u64 waiting = 1ull << 32;      // for each that waits to read
    static constexpr core::u64 all_waiting = 0x3fff'ffffull << 32;
    static constexpr core::u64 turn = 1ull << 62;         // changes whenever a writer ends
    static constexpr core::u64 writer = 1ull << 63;       // one writes, or waits for the readers

    sync::Atomic<core::u64> state_;
    sync::Atomic<core::u32> turns_;     // its lowest bit follows `turn`; readers wait for it
    sync::Atomic<core::u32> finished_;  // the writer waits for it
    sys::Lock writers_;                 // for one writer at a time
};

export namespace sync {

template <class T> class SharedMutex;

// The permission to read the value of a SharedMutex. Returns it at its end.
template <class T>
class [[nodiscard]] ReadGuard {
public:
    ReadGuard(ReadGuard&& other) : mutex_(core::exchange(other.mutex_, nullptr)) {}
    ReadGuard& operator=(ReadGuard&& other) {
        ReadGuard old = core::move(other);
        core::swap(mutex_, old.mutex_);
        return *this;
    }
    ~ReadGuard() {
        if (mutex_)
            mutex_->lock_.unlock_shared();
    }

    // Panic if this was moved from.
    const T& operator*() const { return checked().value_; }
    const T* operator->() const { return __builtin_addressof(checked().value_); }

private:
    friend class SharedMutex<T>;
    explicit ReadGuard(SharedMutex<T>& mutex) : mutex_(&mutex) {}
    SharedMutex<T>& checked() const {
        core::check(mutex_ != nullptr, "the ReadGuard is empty");
        return *mutex_;
    }

    SharedMutex<T>* mutex_;
};

// The permission to change the value of a SharedMutex. Returns it at its end.
template <class T>
class [[nodiscard]] WriteGuard {
public:
    WriteGuard(WriteGuard&& other) : mutex_(core::exchange(other.mutex_, nullptr)) {}
    WriteGuard& operator=(WriteGuard&& other) {
        WriteGuard old = core::move(other);
        core::swap(mutex_, old.mutex_);
        return *this;
    }
    ~WriteGuard() {
        if (mutex_)
            mutex_->lock_.unlock();
    }

    // Panic if this was moved from.
    T& operator*() const { return checked().value_; }
    T* operator->() const { return __builtin_addressof(checked().value_); }

private:
    friend class SharedMutex<T>;
    explicit WriteGuard(SharedMutex<T>& mutex) : mutex_(&mutex) {}
    SharedMutex<T>& checked() const {
        core::check(mutex_ != nullptr, "the WriteGuard is empty");
        return *mutex_;
    }

    SharedMutex<T>* mutex_;
};

// A value that many threads can read at the same time, or one can change.
//
// It is faster than a Mutex only if threads read much more often than they write, and need some
// time for it.
template <class T>
class SharedMutex {
public:
    constexpr SharedMutex() = default;
    constexpr explicit SharedMutex(T value) : value_(core::move(value)) {}
    SharedMutex(const SharedMutex&) = delete;
    SharedMutex& operator=(const SharedMutex&) = delete;

    // Waits until no other thread changes the value or waits for doing so. A thread that reads the
    // value already may wait forever.
    ReadGuard<T> read() {
        lock_.lock_shared();
        return ReadGuard<T>(*this);
    }
    // Waits until no other thread has the value. A thread that has it already waits forever.
    WriteGuard<T> write() {
        lock_.lock();
        return WriteGuard<T>(*this);
    }
    // Do not wait.
    core::Option<ReadGuard<T>> try_read() {
        if (!lock_.try_lock_shared())
            return core::none;
        return ReadGuard<T>(*this);
    }
    core::Option<WriteGuard<T>> try_write() {
        if (!lock_.try_lock())
            return core::none;
        return WriteGuard<T>(*this);
    }
    // The value without a lock, for when no other thread can have the SharedMutex.
    T& unshared() { return value_; }

private:
    friend class ReadGuard<T>;
    friend class WriteGuard<T>;
    SharedLock lock_;
    T value_{};
};

}  // namespace sync
