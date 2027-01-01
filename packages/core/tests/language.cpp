import core;
import test;

static int sum(std::initializer_list<int> numbers) {
    int total = 0;
    for (int n : numbers)
        total += n;
    return total;
}

static test::Case braced_lists{"braced lists", [] {
    test::equal(sum({1, 2, 3}), 6);
    test::equal(sum({}), 0);
}};

namespace {

struct Point {
    int x, y;
    auto operator<=>(const Point&) const = default;
};

}  // namespace
static_assert(Point{1, 2} < Point{1, 3} && Point{2, 0} > Point{1, 9} && Point{1, 2} == Point{1, 2});
static_assert((1 <=> 2) == core::Ordering::less && (0 > (1 <=> 2)));

namespace {

struct Reading {
    double value;
    auto operator<=>(const Reading&) const = default;
};

}  // namespace

static test::Case unordered_values{"comparison with NaN", [] {
    Reading nan{__builtin_nan("")}, one{1};
    test::check((nan <=> one) == core::PartialOrdering::unordered);
    test::check(!(nan < one) && !(nan > one) && !(nan <= one) && !(nan >= one));
}};

// A coroutine whose frame is in a fixed buffer, since there is no heap here.
alignas(16) static char frame[1024];

namespace {

struct Counter {
    struct Pause {
        constexpr bool await_ready() noexcept { return false; }
        constexpr void await_suspend(std::coroutine_handle<>) noexcept {}
        constexpr void await_resume() noexcept {}
    };
    struct promise_type {
        int value = 0;
        static void* operator new(core::usize size) {
            test::check(size <= sizeof frame);
            return frame;
        }
        static void operator delete(void*) {}
        Counter get_return_object() {
            return {std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        Pause initial_suspend() noexcept { return {}; }
        Pause final_suspend() noexcept { return {}; }
        Pause yield_value(int v) {
            value = v;
            return {};
        }
        void return_void() {}
        void unhandled_exception() {}
    };
    std::coroutine_handle<promise_type> handle;
};

}  // namespace

static Counter count_to(int last) {
    for (int i = 1; i <= last; i++)
        co_yield i;
}

static test::Case coroutines{"coroutines", [] {
    Counter counter = count_to(4);
    int total = 0;
    for (counter.handle.resume(); !counter.handle.done(); counter.handle.resume())
        total += counter.handle.promise().value;
    counter.handle.destroy();
    test::equal(total, 10);
}};

static test::Case placement_new{"placement new", [] {
    alignas(Point) char memory[sizeof(Point)];
    Point* p = new (memory) Point{3, 4};
    test::equal(p->y, 4);
}};
