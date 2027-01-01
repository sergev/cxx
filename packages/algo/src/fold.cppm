// One result from all elements of a range.
export module algo:fold;

import core;
import :range;

export namespace algo {

// Applies result = function(result, element) to each element.
template <class T, Range R, class F>
constexpr T fold(R&& range, T start, F&& function) {
    for (auto&& item : range)
        start = function(core::move(start), core::forward<decltype(item)>(item));
    return start;
}

// The sum of the elements. 0 if there are none.
template <Range R>
constexpr auto sum(R&& range) {
    core::Plain<ItemOf<R>> result{};
    for (auto&& item : range)
        result = result + item;
    return result;
}

template <Range R>
constexpr usize count(R&& range) {
    usize result = 0;
    for ([[maybe_unused]] auto&& item : range)
        result++;
    return result;
}
template <Range R, class F>
constexpr usize count_if(R&& range, F&& condition) {
    usize result = 0;
    for (auto&& item : range)
        if (condition(item))
            result++;
    return result;
}

// Whether the condition is true for at least one element, or for all. They stop as soon as they
// know the answer.
template <Range R, class F>
constexpr bool any(R&& range, F&& condition) {
    for (auto&& item : range)
        if (condition(item))
            return true;
    return false;
}
template <Range R, class F>
constexpr bool all(R&& range, F&& condition) {
    for (auto&& item : range)
        if (!condition(item))
            return false;
    return true;
}

template <Range R, class T>
constexpr bool contains(R&& range, const T& value) {
    return any(range, [&](const auto& item) { return item == value; });
}

// The number of the first element that is equal to the value, or for which the condition is
// true.
template <Range R, class F>
constexpr Option<usize> position_if(R&& range, F&& condition) {
    usize index = 0;
    for (auto&& item : range) {
        if (condition(item))
            return index;
        index++;
    }
    return core::none;
}
template <Range R, class T>
constexpr Option<usize> position_of(R&& range, const T& value) {
    return position_if(range, [&](const auto& item) { return item == value; });
}

// The first element for which the condition is true. A reference if the range has one.
template <Range R, class F>
constexpr auto find_if(R&& range, F&& condition) -> Option<ItemOf<R>> {
    for (auto&& item : range)
        if (condition(item))
            return static_cast<ItemOf<R>>(item);
    return core::none;
}

// The smallest and the largest element; the first one, if several are equal.
template <Range R, class F = Less>
constexpr auto smallest(R&& range, F&& less = {}) -> Option<core::Plain<ItemOf<R>>> {
    auto position = begin_of(range);
    auto end = end_of(range);
    if (position == end)
        return core::none;
    auto best = position;
    while (!(++position == end))
        if (less(*position, *best))
            best = position;
    return core::clone(*best);
}
template <Range R, class F = Less>
constexpr auto largest(R&& range, F&& less = {}) -> Option<core::Plain<ItemOf<R>>> {
    return smallest(range, [&](const auto& a, const auto& b) { return less(b, a); });
}

// Whether both have equal elements in the same order.
template <Range A, Range B>
constexpr bool equal(A&& a, B&& b) {
    auto i = begin_of(a);
    auto i_end = end_of(a);
    auto j = begin_of(b);
    auto j_end = end_of(b);
    for (; !(i == i_end) && !(j == j_end); ++i, ++j)
        if (!(*i == *j))
            return false;
    return i == i_end && j == j_end;
}
// Like the words in a dictionary: the first difference decides, and a shorter range comes
// before a longer one that starts with it.
template <Range A, Range B>
constexpr auto compare(A&& a, B&& b) -> decltype(*begin_of(a) <=> *begin_of(b)) {
    auto i = begin_of(a);
    auto i_end = end_of(a);
    auto j = begin_of(b);
    auto j_end = end_of(b);
    for (; !(i == i_end) && !(j == j_end); ++i, ++j)
        if (auto order = *i <=> *j; order != 0)
            return order;
    return !(j == j_end) ? core::Ordering::less
           : i == i_end  ? core::Ordering::equal
                         : core::Ordering::greater;
}

// Puts all elements into a new container: algo::collect<Vec<i32>>(algo::numbers(10)). It must
// have a function `push` or `insert`.
template <class C, Range R>
constexpr C collect(R&& range) {
    C result;
    for (auto&& item : range) {
        if constexpr (requires { result.push(core::forward<decltype(item)>(item)); })
            result.push(core::forward<decltype(item)>(item));
        else
            result.insert(core::forward<decltype(item)>(item));
    }
    return result;
}

}  // namespace algo
