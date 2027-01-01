// Changing elements in place, and searching in sorted ones.
export module algo:slice;

import core;
import :range;

export namespace algo {

// Assigns the value to all elements.
template <Contiguous C, class T>
constexpr void fill(C&& elements, const T& value) {
    for (auto& element : Span(elements))
        element = value;
}

// Copies elements. Both must have the same number of them, and must not overlap.
template <Contiguous From, Contiguous To>
constexpr void copy(From&& from, To&& to, core::Location at = core::Location::here()) {
    Span source(from);
    Span target(to);
    core::check(source.size() == target.size(), "the sizes differ", at);
    for (usize i = 0; i < source.size(); i++)
        target.data()[i] = source.data()[i];
}

// Turns the order around.
template <Contiguous C>
constexpr void reverse(C&& elements) {
    Span s(elements);
    auto* data = s.data();
    for (usize i = 0, j = s.size(); i + 1 < j; i++)
        core::swap(data[i], data[--j]);
}

// Exchanges the part before `middle` with the rest, keeping the order within both.
template <Contiguous C>
constexpr void rotate(C&& elements, usize middle, core::Location at = core::Location::here()) {
    Span s(elements);
    reverse(s.slice(0, middle, at));
    reverse(s.slice_from(middle, at));
    reverse(s);
}

// Moves each element that differs from the one before it to the front, and returns how many
// there are. In sorted elements these are all the different ones:
//
//     algo::sort(names);
//     names.truncate(algo::unique(names));
template <Contiguous C, class F = Equal>
constexpr usize unique(C&& elements, F&& equal = {}) {
    Span s(elements);
    auto* data = s.data();
    if (s.is_empty())
        return 0;
    usize kept = 1;
    for (usize i = 1; i < s.size(); i++) {
        if (equal(data[kept - 1], data[i]))
            continue;
        if (kept != i)
            data[kept] = core::move(data[i]);
        kept++;
    }
    return kept;
}

// The number of elements at the start for which the condition is true. It must be false for all
// behind them.
template <Contiguous C, class F>
constexpr usize partition_point(C&& elements, F&& condition) {
    Span s(elements);
    usize start = 0, size = s.size();
    while (size > 0) {
        usize half = size / 2;
        if (condition(s.data()[start + half])) {
            start += half + 1;
            size -= half + 1;
        } else {
            size = half;
        }
    }
    return start;
}

// Where the first element is that is not less than the value, and where the first one is that
// is greater. The elements must be sorted in the same order.
template <Contiguous C, class T, class F = Less>
constexpr usize lower_bound(C&& sorted, const T& value, F&& less = {}) {
    return partition_point(sorted, [&](const auto& item) { return less(item, value); });
}
template <Contiguous C, class T, class F = Less>
constexpr usize upper_bound(C&& sorted, const T& value, F&& less = {}) {
    return partition_point(sorted, [&](const auto& item) { return !less(value, item); });
}
// The index of the value, or of the first one of several. The elements must be sorted.
template <Contiguous C, class T, class F = Less>
constexpr Option<usize> binary_search(C&& sorted, const T& value, F&& less = {}) {
    usize index = lower_bound(sorted, value, less);
    Span s(sorted);
    if (index == s.size() || less(value, s.data()[index]))
        return core::none;
    return index;
}

}  // namespace algo
