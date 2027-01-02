// An array that can grow.
export module collections:vec;

import core;
import alloc;
import :memory;

export namespace collections {

using core::Location, core::Option, core::Span, core::usize;

// Elements next to each other on the heap. Converts to Span, so functions should take that. T
// may be an incomplete type, such as the one that the Vec is a member of.
template <class T>
class [[nodiscard]] Vec {
public:
    using Value = T;

    constexpr Vec() = default;
    // Vec<i32>{1, 2, 3}. The elements are copied.
    Vec(std::initializer_list<T> elements) { append({elements.begin(), elements.size()}); }
    // The same for elements that can only be moved: Vec<String>::of(move(a), move(b)).
    template <class... Args>
    static Vec of(Args&&... elements) {
        Vec result;
        result.reserve(sizeof...(Args));
        (result.emplace(core::forward<Args>(elements)), ...);
        return result;
    }
    static Vec with_capacity(usize capacity) {
        Vec result;
        result.reserve(capacity);
        return result;
    }
    // `size` elements with the same value.
    static Vec filled(usize size, const T& value) {
        Vec result;
        result.resize(size, value);
        return result;
    }

    Vec(Vec&& other)
        : data_(core::exchange(other.data_, nullptr)),
          size_(core::exchange(other.size_, 0)),
          capacity_(core::exchange(other.capacity_, 0)) {}
    Vec& operator=(Vec&& other) {
        Vec old = core::move(other);
        core::swap(data_, old.data_);
        core::swap(size_, old.size_);
        core::swap(capacity_, old.capacity_);
        return *this;
    }
    ~Vec() {
        destroy_all(data_, size_);
        release_elements(data_, capacity_);
    }

    Vec clone() const requires core::Cloneable<T> {
        Vec result;
        result.append(*this);
        return result;
    }

    T* data() { return data_; }
    const T* data() const { return data_; }
    usize size() const { return size_; }
    bool is_empty() const { return size_ == 0; }
    // How many elements fit without getting more memory.
    usize capacity() const { return capacity_; }

    T* begin() { return data_; }
    T* end() { return data_ + size_; }
    const T* begin() const { return data_; }
    const T* end() const { return data_ + size_; }

    // Panics if the index is out of range.
    T& operator[](usize index, Location at = Location::here()) {
        if (index >= size_)
            core::panic_index(index, size_, at);
        return data_[index];
    }
    const T& operator[](usize index, Location at = Location::here()) const {
        if (index >= size_)
            core::panic_index(index, size_, at);
        return data_[index];
    }

    // The part from `start` up to, but not including, `end`. Panics if out of range.
    Span<T> slice(usize start, usize end, Location at = Location::here()) {
        return Span<T>(data_, size_).slice(start, end, at);
    }
    Span<const T> slice(usize start, usize end, Location at = Location::here()) const {
        return Span<const T>(data_, size_).slice(start, end, at);
    }
    Span<T> slice_from(usize start, Location at = Location::here()) {
        return slice(start, size_, at);
    }
    Span<const T> slice_from(usize start, Location at = Location::here()) const {
        return slice(start, size_, at);
    }

    Option<T&> first() { return at_or_none(0); }
    Option<const T&> first() const { return at_or_none(0); }
    Option<T&> last() { return at_or_none(size_ - 1); }
    Option<const T&> last() const { return at_or_none(size_ - 1); }

    // Adds an element at the end, and returns it.
    T& push(T value) { return emplace(core::move(value)); }
    // The same, constructing it from `args`. They may refer to elements of this Vec.
    template <class... Args>
    T& emplace(Args&&... args) {
        if (size_ < capacity_)
            return construct(data_ + size_++, core::forward<Args>(args)...);
        // Construct the new element before the others move, since `args` may refer to one.
        usize capacity = grown_capacity(capacity_, size_ + 1);
        T* data = allocate_elements<T>(capacity);
        T& result = construct(data + size_, core::forward<Args>(args)...);
        relocate(data, data_, size_);
        release_elements(data_, capacity_);
        data_ = data;
        capacity_ = capacity;
        size_++;
        return result;
    }
    // Adds copies of all elements. They may be a part of this Vec.
    void append(Span<const T> elements) {
        usize offset = reinterpret_cast<usize>(elements.data()) - reinterpret_cast<usize>(data_);
        bool inside = data_ && offset < size_ * sizeof(T);
        reserve(elements.size());
        const T* from = inside ? data_ + offset / sizeof(T) : elements.data();
        if constexpr (core::TriviallyCopyable<T>) {
            if (!elements.is_empty())
                __builtin_memcpy(static_cast<void*>(data_ + size_), from,
                                 elements.size() * sizeof(T));
            size_ += elements.size();
        } else {
            for (usize i = 0; i < elements.size(); i++, size_++)
                construct(data_ + size_, core::clone(from[i]));
        }
    }
    // Moves all elements of another Vec to the end of this one.
    void append(Vec&& other) {
        core::check(this != &other, "a Vec cannot be moved into itself");
        reserve(other.size_);
        relocate(data_ + size_, other.data_, other.size_);
        size_ += core::exchange(other.size_, 0);
    }
    // Inserts before the element at `index`, which may also be the size. Panics if it is more.
    T& insert(usize index, T value, Location at = Location::here()) {
        if (index > size_)
            core::panic_index(index, size_, at);
        reserve(1);
        relocate(data_ + index + 1, data_ + index, size_ - index);
        size_++;
        return construct(data_ + index, core::move(value));
    }

    // Removes the last element.
    Option<T> pop() {
        if (size_ == 0)
            return core::none;
        return take_at(--size_);
    }
    // Removes an element and closes the gap. Panics if the index is out of range.
    T take(usize index, Location at = Location::here()) {
        if (index >= size_)
            core::panic_index(index, size_, at);
        T result = take_at(index);
        relocate(data_ + index, data_ + index + 1, size_ - index - 1);
        size_--;
        return result;
    }
    // Faster: puts the last element into the gap.
    T take_unordered(usize index, Location at = Location::here()) {
        if (index >= size_)
            core::panic_index(index, size_, at);
        T result = take_at(index);
        size_--;
        relocate(data_ + index, data_ + size_, index == size_ ? 0 : 1);
        return result;
    }
    // Removes the elements from `start` up to, but not including, `end`.
    void remove_range(usize start, usize end, Location at = Location::here()) {
        (void)slice(start, end, at);
        destroy_all(data_ + start, end - start);
        relocate(data_ + start, data_ + end, size_ - end);
        size_ -= end - start;
    }
    // Keeps only the elements for which the function returns true.
    template <class F>
    void retain(F&& keep) {
        usize kept = 0;
        for (usize i = 0; i < size_; i++) {
            if (keep(data_[i]))
                relocate(data_ + kept++, data_ + i, 1);
            else
                data_[i].~T();
        }
        size_ = kept;
    }

    // Removes all elements from index `size` on. Does nothing if there are fewer.
    void truncate(usize size) {
        if (size >= size_)
            return;
        destroy_all(data_ + size, size_ - size);
        size_ = size;
    }
    // Changes the size. New elements are copies of `value`.
    void resize(usize size, const T& value) {
        if (size <= size_)
            return truncate(size);
        T copy = core::clone(value);  // it may be an element of this Vec
        reserve(size - size_);
        if constexpr (core::TriviallyCopyable<T>) {
            // With a local pointer, the compiler knows that the elements do not change this Vec.
            T* data = data_;
            for (usize i = size_; i < size; i++)
                construct(data + i, copy);
            size_ = size;
        } else {
            while (size_ < size)
                construct(data_ + size_++, core::clone(copy));
        }
    }
    // Removes everything, but keeps the memory.
    void clear() { truncate(0); }
    // Makes sure that `additional` more elements fit without getting more memory.
    void reserve(usize additional) {
        if (additional <= capacity_ - size_)
            return;
        core::check(additional <= core::max_of<usize> / 4, "out of memory");
        usize capacity = grown_capacity(capacity_, size_ + additional);
        if constexpr (core::TriviallyCopyable<T>) {
            data_ = static_cast<T*>(alloc::resize(data_, capacity_ * sizeof(T),
                                                  bytes_for<T>(capacity), alignof(T)));
        } else {
            T* data = allocate_elements<T>(capacity);
            relocate(data, data_, size_);
            release_elements(data_, capacity_);
            data_ = data;
        }
        capacity_ = capacity;
    }

    friend bool operator==(const Vec& a, const Vec& b) requires core::Equatable<T> {
        return Span<const T>(a) == Span<const T>(b);
    }

private:
    Option<T&> at_or_none(usize index) {
        if (index >= size_)
            return core::none;
        return data_[index];
    }
    Option<const T&> at_or_none(usize index) const {
        if (index >= size_)
            return core::none;
        return data_[index];
    }
    // Moves an element out and leaves no object in its place.
    T take_at(usize index) {
        T result = core::move(data_[index]);
        data_[index].~T();
        return result;
    }

    T* data_ = nullptr;
    usize size_ = 0;
    usize capacity_ = 0;
};

}  // namespace collections
