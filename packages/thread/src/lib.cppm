// Package `thread`: starting threads and waiting for them.
//
//     auto sum = thread::spawn([&] { return algo::sum(numbers); });
//     other_work();
//     io::println("{}", sum.join());
//
// The package `sync` helps threads to share data.
//
// A variable that is `thread_local` exists once in every thread. That is a part of the language
// and needs no package. Such variables are destroyed when their thread ends, before `join`
// returns.
//
// A panic in any thread ends the whole program.
export module thread;

import core;
import alloc;
import sync;
import sys;

// What a thread and its owner share. The thread destroys the function with everything that it owns,
// such as connections, which must not stay open until somebody joins the thread.
template <class F, class R>
struct Task {
    core::Option<F> function;
    core::Option<R> result;
    sync::Atomic<bool> finished;

    void run() {
        result.emplace((*function)());
        function.reset();
    }
};
template <class F>
struct Task<F, void> {
    core::Option<F> function;
    sync::Atomic<bool> finished;

    void run() {
        (*function)();
        function.reset();
    }
};

export namespace thread {

using core::usize;

struct Options {
    // Rounded up to whole pages. Memory is used only for the part that is needed.
    usize stack_size = 2 * 1024 * 1024;
};

// A thread whose function returns an R, which may be void.
//
// The destructor waits for the end of the thread. So its function may use variables that were
// created before the Thread, such as those of the function that started it. What the function itself
// owns is destroyed when it has ended.
template <class R>
class [[nodiscard]] Thread {
public:
    Thread(Thread&& other)
        : thread_(other.thread_),
          task_(core::exchange(other.task_, nullptr)),
          operations_(other.operations_) {}
    Thread& operator=(Thread&& other) {
        Thread old = core::move(other);
        core::swap(thread_, old.thread_);
        core::swap(task_, old.task_);
        core::swap(operations_, old.operations_);
        return *this;
    }
    ~Thread() {
        if (task_) {
            sys::join_thread(thread_);
            operations_->destroy(task_);
        }
    }

    // Waits for the end of the thread, and returns the result of its function. Panics if this was
    // done before.
    R join(core::Location at = core::Location::here()) {
        core::check(task_ != nullptr, "the thread was joined before", at);
        sys::join_thread(thread_);
        void* task = core::exchange(task_, nullptr);
        if constexpr (core::Void<R>) {
            operations_->destroy(task);
        } else {
            R result = core::move(*operations_->result(task));
            operations_->destroy(task);
            return result;
        }
    }
    // Whether `join` would return at once.
    bool is_finished() const { return !task_ || operations_->is_finished(task_); }

private:
    template <class F> friend auto try_spawn(F function, Options options)
        -> core::Result<Thread<core::CallResult<F&>>, sys::Error>;

    // The type of the function is known only where the thread is started.
    struct Operations {
        void (*destroy)(void* task);
        bool (*is_finished)(const void* task);
        R* (*result)(void* task);
    };
    template <class T> static constexpr Operations operations_for = {
        [](void* task) { (void)alloc::Box<T>::from_leaked(static_cast<T*>(task)); },
        [](const void* task) {
            return static_cast<const T*>(task)->finished.load(sync::Order::acquire);
        },
        [](void* task) -> R* {
            if constexpr (core::Void<R>)
                return nullptr;
            else
                return &*static_cast<T*>(task)->result;
        },
    };
    Thread(sys::Thread thread, void* task, const Operations& operations)
        : thread_(thread), task_(task), operations_(&operations) {}

    sys::Thread thread_;
    void* task_;
    const Operations* operations_;
};

// Calls a function in a new thread. Fails if the system does not allow more threads.
template <class F>
auto try_spawn(F function, Options options = {})
    -> core::Result<Thread<core::CallResult<F&>>, sys::Error> {
    using R = core::CallResult<F&>;
    using T = Task<F, R>;
    auto task = alloc::Box<T>::from_leaked(
        ::new (alloc::allocate(sizeof(T), alignof(T))) T{.function = {}});
    task->function.emplace(core::move(function));
    auto started = sys::start_thread(
        [](void* argument) {
            T& task = *static_cast<T*>(argument);
            task.run();
            task.finished.store(true, sync::Order::release);
        },
        &*task, options.stack_size);
    if (!started)
        return started.error();
    return Thread<R>(*started, task.leak(), Thread<R>::template operations_for<T>);
}

// The same, but panics if the system does not allow more threads.
template <class F>
auto spawn(F function, core::Location at = core::Location::here()) {
    auto result = try_spawn(core::move(function));
    core::check(bool(result), "the system does not allow more threads", at);
    return *core::move(result);
}

// Calls function(0), function(1) and so on up to count - 1, each in a thread of its own, and
// waits for all of them. The last one is the current thread.
template <class F>
void parallel(usize count, F&& function) {
    if (count == 0)
        return;
    // A list of threads on the stack, without a container
    struct Starter {
        static void run(usize index, usize count, core::RemoveReference<F>& function) {
            if (index + 1 == count)
                return function(index);
            auto thread = spawn([index, &function] { function(index); });
            run(index + 1, count, function);
        }
    };
    Starter::run(0, count, function);
}

// The number of the current thread. Different for all threads of this program, and never 0.
inline core::u32 id() { return sys::thread_id(); }
// How many threads can really run at the same time. At least 1.
inline usize processor_count() { return sys::processor_count(); }
// Lets another thread run, if one is waiting for a processor.
inline void yield() { sys::yield_thread(); }

}  // namespace thread
