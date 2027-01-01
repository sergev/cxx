// A sequence of values that belongs to someone else.
export module core:span;

import :language;
import :types;
import :panic;
import :str;

export namespace core {

// A view of values that lie next to each other in memory. It does not own them; they must
// outlive it. Use Span<const T> if the values are only read.
template <class T>
class Span {
public:
    using Value = T;

    constexpr Span() = default;
    constexpr Span(T* data, usize size) : data_(data), size_(size) {}
    template <usize n>
    constexpr Span(T (&array)[n]) : data_(array), size_(n) {}
    // From anything that has data() and size(): a container or a Span of non-const values.
    template <class C>
        requires(!Same<Plain<C>, Span>) && requires(C& c) {
            { c.data() } -> ConvertibleTo<T*>;
            { c.size() } -> ConvertibleTo<usize>;
        } && Same<RemoveConst<RemoveReference<decltype(*declared<C&>().data())>>, RemoveConst<T>>
    constexpr Span(C&& container) : data_(container.data()), size_(container.size()) {}

    constexpr T* data() const { return data_; }
    constexpr usize size() const { return size_; }
    constexpr bool is_empty() const { return size_ == 0; }

    // Panics if the index is out of range.
    constexpr T& operator[](usize index, Location at = Location::here()) const {
        if (index >= size_)
            panic_index(index, size_, at);
        return data_[index];
    }

    // The part from `start` up to, but not including, `end`. Panics if out of range.
    constexpr Span slice(usize start, usize end, Location at = Location::here()) const {
        if (end > size_)
            panic_index(end, size_, at);
        if (start > end)
            panic_index(start, end, at);
        return {data_ + start, end - start};
    }
    constexpr Span slice_from(usize start, Location at = Location::here()) const {
        return slice(start, size_, at);
    }

    constexpr T* begin() const { return data_; }
    constexpr T* end() const { return data_ + size_; }

private:
    T* data_ = nullptr;
    usize size_ = 0;
};

template <class T, usize n> Span(T (&)[n]) -> Span<T>;
template <class C> Span(C&& container) -> Span<RemoveReference<decltype(*container.data())>>;

template <class T, class U> requires Equatable<T, U>
constexpr bool operator==(Span<T> a, Span<U> b) {
    if (a.size() != b.size())
        return false;
    for (usize i = 0; i < a.size(); i++)
        if (!(a.data()[i] == b.data()[i]))
            return false;
    return true;
}

// The bytes of a text.
constexpr Span<const u8> bytes_of(Str text) {
    return {reinterpret_cast<const u8*>(text.data()), text.size()};
}

}  // namespace core
