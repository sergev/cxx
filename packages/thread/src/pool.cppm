// A few threads for many functions.
export module thread:pool;

import core;
import alloc;
import collections;
import sync;
import :start;

export namespace thread {
class Pool;
template <class R> class Task;
}  // namespace thread

namespace thread {

// A function that waits for a thread of a Pool. The Pool is an owner, and so is its Task.
class Work {
public:
    explicit Work(Pool& pool, core::u32 owners) : pool_(pool), owners_(owners) {}
    Work(const Work&) = delete;
    virtual ~Work() = default;

    void release();
    // Returns after the end of the function. Calls it in this thread if no other has begun.
    void finish();
    bool is_finished() const { return progress_.load(sync::Order::acquire) == done; }

protected:
    // Calls the function, and destroys it with all that it owns.
    virtual void call() = 0;

private:
    friend class Pool;
    static constexpr core::u32 waiting = 0, running = 1, awaited = 2, done = 3;

    bool begin();
    void run();

    Pool& pool_;
    Work* next_ = nullptr;
    sync::Atomic<core::u32> owners_;
    sync::Atomic<core::u32> progress_{waiting};
};

template <class R>
class WorkWithResult : public Work {
public:
    using Work::Work;
    core::Option<R> result;
};
template <>
class WorkWithResult<void> : public Work {
public:
    using Work::Work;
};

template <class F, class R>
class WorkOf : public WorkWithResult<R> {
public:
    WorkOf(Pool& pool, core::u32 owners, F function)
        : WorkWithResult<R>(pool, owners), function_(core::move(function)) {}

protected:
    void call() override {
        if constexpr (core::Void<R>)
            (*function_)();
        else
            this->result.emplace((*function_)());
        function_.reset();
    }

private:
    core::Option<F> function_;
};

}  // namespace thread

export namespace thread {

// A function that a Pool calls, and its result of type R, which may be void.
//
// The destructor waits for the end of the function.
template <class R>
class [[nodiscard]] Task {
public:
    Task(Task&& other) : work_(core::exchange(other.work_, nullptr)) {}
    Task& operator=(Task&& other) {
        Task old = core::move(other);
        core::swap(work_, old.work_);
        return *this;
    }
    ~Task() {
        if (work_) {
            work_->finish();
            work_->release();
        }
    }

    // Waits for the end of the function, and returns its result. If no thread has begun with it,
    // the current one calls it. So functions in a Pool may wait for others there. Panics if this
    // was done before.
    R join(core::Location at = core::Location::here()) {
        core::check(work_ != nullptr, "the task was joined before", at);
        work_->finish();
        Task ended = core::move(*this);
        if constexpr (!core::Void<R>)
            return *core::move(ended.work_->result);
    }
    // Whether `join` would return at once.
    bool is_finished() const { return !work_ || work_->is_finished(); }

private:
    friend class Pool;
    explicit Task(WorkWithResult<R>* work) : work_(work) {}

    WorkWithResult<R>* work_;
};

// Calls functions in a limited number of threads, in the order in which they come. A thread is
// started when it is needed first, and then used again.
//
// The destructor waits for all functions. So they may use variables that were created before the
// Pool.
class Pool {
public:
    // With a thread for each processor.
    Pool();
    // With at most so many threads. Panics if it is 0.
    explicit Pool(usize threads, Options options = {}, core::Location at = core::Location::here());
    Pool(const Pool&) = delete;
    Pool& operator=(const Pool&) = delete;
    ~Pool();

    // Calls a function in one of the threads, as soon as one is free. The functions here panic if
    // the system does not allow even one thread. With less than wanted, they go on.
    template <class F>
    auto spawn(F function, core::Location at = core::Location::here()) {
        using R = core::CallResult<F&>;
        auto* work = alloc::Box<WorkOf<F, R>>::make(*this, 2u, core::move(function)).leak();
        add_work(*work, at);
        return Task<R>(work);
    }
    // The same for a function without a result, if nobody will wait for just this one.
    template <class F>
        requires core::Void<core::CallResult<F&>>
    void add(F function, core::Location at = core::Location::here()) {
        add_work(*alloc::Box<WorkOf<F, void>>::make(*this, 1u, core::move(function)).leak(), at);
    }

    // Calls function(0), function(1) and so on up to count - 1, and waits for all of them. The
    // current thread is one of at most `size` that do this. Each call should take a microsecond or
    // more; otherwise let it do several pieces of the work.
    template <class F>
    void parallel(usize count, F&& function, core::Location at = core::Location::here()) {
        sync::Atomic<usize> next;
        auto work = [&] {
            for (usize i; (i = next.add(1, sync::Order::relaxed)) < count;)
                function(i);
        };
        collections::Vec<Task<void>> helpers;
        for (usize i = 1; i < count && i < limit_; i++)
            helpers.push(spawn([&work] { work(); }, at));
        work();
    }

    // Waits until no function is left, also none that others have added. Panics if a function of
    // this Pool calls it, because that would wait for itself.
    void wait(core::Location at = core::Location::here());

    // The largest number of threads.
    usize size() const { return limit_; }

private:
    friend class Work;
    struct State {
        Work* first = nullptr;  // the queue
        Work* last = nullptr;
        usize queued = 0;
        usize unfinished = 0;  // in the queue or running
        usize idle = 0;        // threads that wait for work
        bool is_ending = false;
        collections::Vec<Thread<void>> threads{};
    };

    void add_work(Work& work, core::Location at);
    void serve();
    static void count_finished(State& state, sync::Condition& finished);

    usize limit_;
    Options options_;
    sync::Mutex<State> state_;
    sync::Condition added_, finished_;
};

}  // namespace thread
