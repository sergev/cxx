// A queue with two ends.
export module collections:deque;

import core;
import alloc;
import :memory;

export namespace collections {

using core::Location, core::Option, core::usize;

// Elements that can be added and removed quickly at both ends. Index 0 is the front.
template <class T>
class [[nodiscard]] Deque {
public:
    using Value = T;

    template <class Owner, class Element>
    class Iterator {
    public:
        Iterator(Owner& owner, usize index) : owner_(&owner), index_(index) {}
        Element& operator*() const { return owner_->data_[owner_->place(index_)]; }
        Iterator& operator++() {
            index_++;
            return *this;
        }
        friend bool operator==(const Iterator& a, const Iterator& b) {
            return a.index_ == b.index_;
        }

    private:
        Owner* owner_;
        usize index_;
    };

    constexpr Deque() = default;
    Deque(std::initializer_list<T> elements) {
        reserve(elements.size());
        for (const T& element : elements)
            push(core::clone(element));
    }

    Deque(Deque&& other)
        : data_(core::exchange(other.data_, nullptr)),
          start_(core::exchange(other.start_, 0)),
          size_(core::exchange(other.size_, 0)),
          capacity_(core::exchange(other.capacity_, 0)) {}
    Deque& operator=(Deque&& other) {
        Deque old = core::move(other);
        core::swap(data_, old.data_);
        core::swap(start_, old.start_);
        core::swap(size_, old.size_);
        core::swap(capacity_, old.capacity_);
        return *this;
    }
    ~Deque() {
        clear();
        release_elements(data_, capacity_);
    }

    Deque clone() const requires core::Cloneable<T> {
        Deque result;
        result.reserve(size_);
        for (const T& element : *this)
            result.push(core::clone(element));
        return result;
    }

    usize size() const { return size_; }
    bool is_empty() const { return size_ == 0; }
    usize capacity() const { return capacity_; }

    auto begin() { return Iterator<Deque, T>(*this, 0); }
    auto end() { return Iterator<Deque, T>(*this, size_); }
    auto begin() const { return Iterator<const Deque, const T>(*this, 0); }
    auto end() const { return Iterator<const Deque, const T>(*this, size_); }

    // Panics if the index is out of range.
    T& operator[](usize index, Location at = Location::here()) {
        if (index >= size_)
            core::panic_index(index, size_, at);
        return data_[place(index)];
    }
    const T& operator[](usize index, Location at = Location::here()) const {
        if (index >= size_)
            core::panic_index(index, size_, at);
        return data_[place(index)];
    }

    Option<T&> first() { return at_or_none(*this, 0); }
    Option<const T&> first() const { return at_or_none(*this, 0); }
    Option<T&> last() { return at_or_none(*this, size_ - 1); }
    Option<const T&> last() const { return at_or_none(*this, size_ - 1); }

    // Without an end in the name, it is the back, as in a Vec.
    T& push(T value) {
        reserve(1);
        return construct(data_ + place(size_++), core::move(value));
    }
    T& push_front(T value) {
        reserve(1);
        start_ = start_ == 0 ? capacity_ - 1 : start_ - 1;
        size_++;
        return construct(data_ + start_, core::move(value));
    }
    Option<T> pop() {
        if (size_ == 0)
            return core::none;
        return take_at(place(--size_));
    }
    Option<T> pop_front() {
        if (size_ == 0)
            return core::none;
        usize old = start_;
        start_ = place(1);
        size_--;
        return take_at(old);
    }

    // Removes everything, but keeps the memory.
    void clear() {
        for (T& element : *this)
            element.~T();
        start_ = size_ = 0;
    }
    // Makes sure that `additional` more elements fit without getting more memory.
    void reserve(usize additional) {
        if (additional <= capacity_ - size_)
            return;
        core::check(additional <= core::max_of<usize> / 4, "out of memory");
        usize capacity = grown_capacity(capacity_, size_ + additional);
        T* data = allocate_elements<T>(capacity);
        usize first_part = core::min(size_, capacity_ - start_);
        relocate(data, data_ + start_, first_part);
        relocate(data + first_part, data_, size_ - first_part);
        release_elements(data_, capacity_);
        data_ = data;
        start_ = 0;
        capacity_ = capacity;
    }

    friend bool operator==(const Deque& a, const Deque& b) requires core::Equatable<T> {
        if (a.size_ != b.size_)
            return false;
        for (usize i = 0; i < a.size_; i++)
            if (!(a[i] == b[i]))
                return false;
        return true;
    }

private:
    // Where the element with this index is. The elements continue at the start of the memory
    // after its end.
    usize place(usize index) const {
        usize rest = capacity_ - start_;
        return index < rest ? start_ + index : index - rest;
    }
    template <class Self>
    static auto at_or_none(Self& self, usize index)
        -> Option<core::RemoveReference<decltype(self[0])>&> {
        if (index >= self.size_)
            return core::none;
        return self.data_[self.place(index)];
    }
    T take_at(usize position) {
        T result = core::move(data_[position]);
        data_[position].~T();
        return result;
    }

    T* data_ = nullptr;
    usize start_ = 0;
    usize size_ = 0;
    usize capacity_ = 0;
};

}  // namespace collections
