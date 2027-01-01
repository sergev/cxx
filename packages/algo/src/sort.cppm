// Sorting.
export module algo:sort;

import core;
import :range;
import :slice;

using core::Span, core::usize;

// Inserts each element into the sorted ones before it. The fastest way for a few elements.
template <class T, class F>
constexpr void insertion_sort(T* data, usize size, F& less) {
    for (usize i = 1; i < size; i++) {
        if (!less(data[i], data[i - 1]))
            continue;
        T value = core::move(data[i]);
        usize place = i;
        do {
            data[place] = core::move(data[place - 1]);
            place--;
        } while (place > 0 && less(value, data[place - 1]));
        data[place] = core::move(value);
    }
}

// Moves the element at `root` down until no child is greater.
template <class T, class F>
constexpr void sift_down(T* data, usize root, usize size, F& less) {
    for (;;) {
        usize child = 2 * root + 1;
        if (child >= size)
            return;
        if (child + 1 < size && less(data[child], data[child + 1]))
            child++;
        if (!less(data[root], data[child]))
            return;
        core::swap(data[root], data[child]);
        root = child;
    }
}

template <class T, class F>
constexpr void heap_sort(T* data, usize size, F& less) {
    for (usize i = size / 2; i-- > 0;)
        sift_down(data, i, size, less);
    for (usize i = size; i-- > 1;) {
        core::swap(data[0], data[i]);
        sift_down(data, 0, i, less);
    }
}

// Puts the middle one of three elements first.
template <class T, class F>
constexpr void choose_pivot(T* data, usize a, usize b, usize c, F& less) {
    if (less(data[b], data[a]))
        core::swap(a, b);  // only the numbers
    if (less(data[c], data[b]))
        b = less(data[c], data[a]) ? a : c;
    if (b != 0)
        core::swap(data[0], data[b]);
}

// Quicksort. When it makes too little progress, heap sort does the rest, so that the time never
// grows with the square of the size.
template <class T, class F>
constexpr void quick_sort(T* data, usize size, int depth, F& less) {
    while (size > 20) {
        if (depth-- == 0)
            return heap_sort(data, size, less);
        choose_pivot(data, 0, size / 2, size - 1, less);
        // Elements equal to the pivot go to both sides, which keeps them balanced. Since the
        // functions stop at the pivot and at elements exchanged before, only `j` needs a check.
        usize i = 0, j = size;
        for (;;) {
            do
                i++;
            while (i < size && less(data[i], data[0]));
            do
                j--;
            while (less(data[0], data[j]));
            if (i >= j)
                break;
            core::swap(data[i], data[j]);
        }
        if (j != 0)
            core::swap(data[0], data[j]);
        // Recursion for the smaller part, so that the stack stays small.
        usize right = size - j - 1;
        if (j < right) {
            quick_sort(data, j, depth, less);
            data += j + 1;
            size = right;
        } else {
            quick_sort(data + j + 1, right, depth, less);
            size = j;
        }
    }
    insertion_sort(data, size, less);
}

// Merges two sorted parts without more memory: cuts both where the halves of the result meet,
// exchanges the inner pieces, and does the same with the halves.
template <class T, class F>
constexpr void merge(T* data, usize middle, usize size, F& less) {
    while (middle > 0 && middle < size) {
        if (!less(data[middle], data[middle - 1]))
            return;  // in order already
        if (size == 2) {
            core::swap(data[0], data[1]);
            return;
        }
        usize first, second;  // where to cut
        Span left(data, middle), right(data + middle, size - middle);
        if (left.size() > right.size()) {
            first = middle / 2;
            second = algo::lower_bound(right, data[first], less);
        } else {
            second = right.size() / 2;
            first = algo::upper_bound(left, right.data()[second], less);
        }
        algo::rotate(Span(data + first, middle - first + second), middle - first);
        usize half = first + second;
        merge(data, first, half, less);
        data += half;
        size -= half;
        middle -= first;
    }
}

export namespace algo {

// Sorts the elements, the smallest first. `less(a, b)` tells whether a comes before b; normally
// this is a < b. Equal elements may change places; use `stable_sort` if that matters.
template <Contiguous C, class F = Less>
constexpr void sort(C&& elements, F&& less = {}) {
    Span s(elements);
    int depth = 2 * (64 - __builtin_clzll(s.size() | 1));
    quick_sort(s.data(), s.size(), depth, less);
}

// Keeps the order of equal elements. Slower than `sort`.
template <Contiguous C, class F = Less>
constexpr void stable_sort(C&& elements, F&& less = {}) {
    Span s(elements);
    constexpr usize block = 16;
    for (usize i = 0; i < s.size(); i += block)
        insertion_sort(s.data() + i, core::min(block, s.size() - i), less);
    for (usize width = block; width < s.size(); width *= 2)
        for (usize i = 0; i + width < s.size(); i += 2 * width)
            merge(s.data() + i, width, core::min(2 * width, s.size() - i), less);
}

// Sorts by a property of the elements, keeping the order of those where it is equal:
//
//     algo::sort_by_key(people, [](const Person& p) { return p.age; });
template <Contiguous C, class F>
constexpr void sort_by_key(C&& elements, F&& key) {
    stable_sort(elements, [&](const auto& a, const auto& b) { return key(a) < key(b); });
}

template <Contiguous C, class F = Less>
constexpr bool is_sorted(C&& elements, F&& less = {}) {
    Span s(elements);
    for (usize i = 1; i < s.size(); i++)
        if (less(s.data()[i], s.data()[i - 1]))
            return false;
    return true;
}

}  // namespace algo
