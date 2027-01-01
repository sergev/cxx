import core;
import test;

using namespace core;

static int sum(Span<const int> numbers) {
    int total = 0;
    for (int n : numbers)
        total += n;
    return total;
}

test::Case views{"Span", [] {
    int numbers[] = {1, 2, 3, 4};
    test::equal(sum(numbers), 10);
    Span span = numbers;
    static_assert(Same<decltype(span), Span<int>>);
    span[0] = 5;
    test::equal(numbers[0], 5);
    test::equal(sum(span), 14);  // Span<int> becomes Span<const int>
    test::equal(sum(span.slice(1, 3)), 5);
    test::equal(sum(span.slice_from(3)), 4);
    test::check(Span<int>().is_empty());
    test::check(span.slice(1, 3) == Span<const int>(numbers + 1, 2));
    test::check(!(span == span.slice(0, 3)));
}};

test::Case ranges{"Span out of range", [] {
    int numbers[3] = {};
    Span<int> span = numbers;
    test::check(test::panics([&] { (void)span[3]; }, "index 3 is out of range for size 3"));
    test::check(test::panics([&] { (void)span.slice(2, 4); }, "index 4"));
    test::check(test::panics([&] { (void)span.slice(2, 1); }, "index 2"));
}};
