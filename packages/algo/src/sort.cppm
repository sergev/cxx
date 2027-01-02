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

// Whether moving an element costs so little that it can be done for nothing.
template <class T>
inline constexpr bool is_cheap = core::TriviallyCopyable<T> && sizeof(T) <= 16;

// Puts the elements for which the function is true first, and returns how many there are. Has no
// jump that depends on the elements: for the processor, this would be a coin that it has to guess.
template <class T, class F>
constexpr usize partition_cheap(T* data, usize size, F&& is_first) {
    usize count = 0;
    for (usize i = 0; i < size; i++) {
        T value = data[i];
        data[i] = data[count];
        data[count] = value;
        count += is_first(value);
    }
    return count;
}

// Brings the pivot, which is the first element, to its final place, and returns this. Elements
// before it are not greater, and those after it not less. `previous` is the element before all of
// them, if there is one: an older pivot, which is not greater than any of them.
template <class T, class F>
constexpr usize partition(T* data, usize size, const T* previous, F& less) {
    if constexpr (is_cheap<T>) {
        const T pivot = data[0];
        usize place;
        // Many equal elements must not all go to the same side each time. If the pivot is the same
        // as the previous one, all its equals are put first, and are then finished.
        if (previous && !less(*previous, pivot))
            place = partition_cheap(data + 1, size - 1,
                                    [&](const T& value) { return !less(pivot, value); });
        else
            place = partition_cheap(data + 1, size - 1,
                                    [&](const T& value) { return less(value, pivot); });
        core::swap(data[0], data[place]);
        return place;
    } else {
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
        return j;
    }
}

// Quicksort. When it makes too little progress, heap sort does the rest, so that the time never
// grows with the square of the size.
template <class T, class F>
constexpr void quick_sort(T* data, usize size, const T* previous, int depth, F& less) {
    while (size > 20) {
        if (depth-- == 0)
            return heap_sort(data, size, less);
        choose_pivot(data, 0, size / 2, size - 1, less);
        const bool is_repeated = is_cheap<T> && previous && !less(*previous, data[0]);
        const usize j = partition(data, size, previous, less);
        // Recursion for the smaller part, so that the stack stays small.
        usize right = size - j - 1;
        if (j < right) {
            if (!is_repeated)
                quick_sort(data, j, previous, depth, less);
            previous = data + j;
            data += j + 1;
            size = right;
        } else {
            quick_sort(data + j + 1, right, data + j, depth, less);
            if (is_repeated)
                return;
            size = j;
        }
    }
    insertion_sort(data, size, less);
}

// The same with room for copies of the smaller part.
template <class T, class F>
void merge_with_buffer(T* data, usize middle, usize size, T* buffer, F& less) {
    const usize right_size = size - middle;
    if (middle <= right_size) {
        __builtin_memcpy(static_cast<void*>(buffer), data, middle * sizeof(T));
        const T *left = buffer, *left_end = buffer + middle;
        const T *right = data + middle, *end = data + size;
        while (left != left_end && right != end) {
            const bool takes_right = less(*right, *left);
            *data++ = takes_right ? *right : *left;
            right += takes_right;
            left += !takes_right;
        }
        // What is left of the right part is in its place already.
        __builtin_memcpy(static_cast<void*>(data), left,
                         static_cast<usize>(left_end - left) * sizeof(T));
    } else {
        __builtin_memcpy(static_cast<void*>(buffer), data + middle, right_size * sizeof(T));
        usize left = middle, right = right_size;  // how many are not in their place yet
        while (left > 0 && right > 0) {
            const bool takes_left = less(buffer[right - 1], data[left - 1]);
            data[left + right - 1] = takes_left ? data[left - 1] : buffer[right - 1];
            left -= takes_left;
            right -= !takes_left;
        }
        __builtin_memcpy(static_cast<void*>(data), buffer, right * sizeof(T));
    }
}

// Merges two sorted parts without more memory: cuts both where the halves of the result meet,
// exchanges the inner pieces, and does the same with the halves.
template <class T, class F>
constexpr void merge(T* data, usize middle, usize size, F& less, T* buffer, usize buffer_size) {
    while (middle > 0 && middle < size) {
        if (!less(data[middle], data[middle - 1]))
            return;  // in order already
        if constexpr (core::TriviallyCopyable<T>)
            if (core::min(middle, size - middle) <= buffer_size)
                return merge_with_buffer(data, middle, size, buffer, less);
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
        merge(data, first, half, less, buffer, buffer_size);
        data += half;
        size -= half;
        middle -= first;
    }
}

export namespace algo {

template <Contiguous C, class F = Less>
constexpr bool is_sorted(C&& elements, F&& less = {}) {
    Span s(elements);
    for (usize i = 1; i < s.size(); i++)
        if (less(s.data()[i], s.data()[i - 1]))
            return false;
    return true;
}

// Sorts the elements, the smallest first. `less(a, b)` tells whether a comes before b; normally
// this is a < b. Equal elements may change places; use `stable_sort` if that matters.
template <Contiguous C, class F = Less>
constexpr void sort(C&& elements, F&& less = {}) {
    Span s(elements);
    if (is_sorted(s, less))
        return;
    int depth = 2 * (64 - __builtin_clzll(s.size() | 1));
    quick_sort(s.data(), s.size(), static_cast<const typename decltype(s)::Value*>(nullptr), depth,
               less);
}

// Keeps the order of equal elements. Slower than `sort`.
template <Contiguous C, class F = Less>
constexpr void stable_sort(C&& elements, F&& less = {}) {
    Span s(elements);
    constexpr usize block = 16;
    for (usize i = 0; i < s.size(); i += block)
        insertion_sort(s.data() + i, core::min(block, s.size() - i), less);
    auto merge_all = [&](auto* buffer, usize buffer_size) {
        for (usize width = block; width < s.size(); width *= 2)
            for (usize i = 0; i + width < s.size(); i += 2 * width)
                merge(s.data() + i, width, core::min(2 * width, s.size() - i), less, buffer,
                      buffer_size);
    };
    // A few KB on the stack save most of the work.
    using T = typename decltype(s)::Value;
    if constexpr (core::TriviallyCopyable<T> && sizeof(T) <= 64) {
        if !consteval {
            alignas(T) core::u8 buffer[8192];
            return merge_all(reinterpret_cast<T*>(buffer), sizeof buffer / sizeof(T));
        }
    }
    merge_all(static_cast<T*>(nullptr), 0);
}

// Sorts by a property of the elements, keeping the order of those where it is equal:
//
//     algo::sort_by_key(people, [](const Person& p) { return p.age; });
template <Contiguous C, class F>
constexpr void sort_by_key(C&& elements, F&& key) {
    stable_sort(elements, [&](const auto& a, const auto& b) { return key(a) < key(b); });
}

}  // namespace algo
