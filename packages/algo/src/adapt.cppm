// Ranges made from other ranges. They do their work only when someone goes through them.
export module algo:adapt;

import core;
import :range;

// The source of an adapted range. A variable is used by reference and must outlive the result;
// a temporary is moved into it. So R is a reference or not, as in a forwarding parameter.
template <class R>
struct Source {
    R range;
};

export namespace algo {

// The integers from `start` up to, but not including, `end`. Nothing if `end` is less.
template <core::Integer T>
class Numbers {
public:
    class Iterator {
    public:
        constexpr explicit Iterator(T value) : value_(value) {}
        constexpr T operator*() const { return value_; }
        constexpr Iterator& operator++() {
            value_++;
            return *this;
        }
        friend constexpr bool operator==(Iterator, Iterator) = default;

    private:
        T value_;
    };

    constexpr Numbers(T start, T end) : start_(start), end_(end < start ? start : end) {}
    constexpr Iterator begin() const { return Iterator(start_); }
    constexpr Iterator end() const { return Iterator(end_); }

private:
    T start_, end_;
};
template <core::Integer T>
constexpr Numbers<T> numbers(core::Identity<T> start, T end) { return {start, end}; }
template <core::Integer T>
constexpr Numbers<T> numbers(T end) { return {0, end}; }

template <Range R, class F>
class Mapped {
public:
    class Iterator {
    public:
        constexpr Iterator(IteratorOf<R> position, F& function)
            : position_(position), function_(&function) {}
        constexpr decltype(auto) operator*() const { return (*function_)(*position_); }
        constexpr Iterator& operator++() {
            ++position_;
            return *this;
        }
        friend constexpr bool operator==(const Iterator& a, const EndOf<R>& b) {
            return a.position_ == b;
        }

    private:
        IteratorOf<R> position_;
        F* function_;
    };

    constexpr Mapped(R&& range, F function)
        : source_{core::forward<R>(range)}, function_(core::move(function)) {}
    constexpr Iterator begin() { return {begin_of(source_.range), function_}; }
    constexpr EndOf<R> end() { return end_of(source_.range); }

private:
    Source<R> source_;
    F function_;
};
// The results of a function for all elements.
template <Range R, class F>
constexpr auto map(R&& range, F function) {
    return Mapped<R, F>(core::forward<R>(range), core::move(function));
}

template <Range R, class F>
class Filtered {
public:
    class Iterator {
    public:
        constexpr Iterator(IteratorOf<R> position, EndOf<R> end, F& condition)
            : position_(position), end_(end), condition_(&condition) {
            skip();
        }
        constexpr decltype(auto) operator*() const { return *position_; }
        constexpr Iterator& operator++() {
            ++position_;
            skip();
            return *this;
        }
        friend constexpr bool operator==(const Iterator& a, const EndOf<R>& b) {
            return a.position_ == b;
        }

    private:
        constexpr void skip() {
            while (!(position_ == end_) && !(*condition_)(*position_))
                ++position_;
        }
        IteratorOf<R> position_;
        EndOf<R> end_;
        F* condition_;
    };

    constexpr Filtered(R&& range, F condition)
        : source_{core::forward<R>(range)}, condition_(core::move(condition)) {}
    constexpr Iterator begin() {
        return {begin_of(source_.range), end_of(source_.range), condition_};
    }
    constexpr EndOf<R> end() { return end_of(source_.range); }

private:
    Source<R> source_;
    F condition_;
};
// Only the elements for which the condition is true.
template <Range R, class F>
constexpr auto filter(R&& range, F condition) {
    return Filtered<R, F>(core::forward<R>(range), core::move(condition));
}

template <class T>
struct Numbered {
    usize index;
    T value;
};

template <Range R>
class Enumerated {
public:
    class Iterator {
    public:
        constexpr explicit Iterator(IteratorOf<R> position) : position_(position) {}
        constexpr Numbered<ItemOf<R>> operator*() const { return {index_, *position_}; }
        constexpr Iterator& operator++() {
            ++position_;
            index_++;
            return *this;
        }
        friend constexpr bool operator==(const Iterator& a, const EndOf<R>& b) {
            return a.position_ == b;
        }

    private:
        IteratorOf<R> position_;
        usize index_ = 0;
    };

    constexpr explicit Enumerated(R&& range) : source_{core::forward<R>(range)} {}
    constexpr Iterator begin() { return Iterator(begin_of(source_.range)); }
    constexpr EndOf<R> end() { return end_of(source_.range); }

private:
    Source<R> source_;
};
// The elements with their numbers, from 0: for (auto [i, name] : algo::enumerate(names))
template <Range R>
constexpr auto enumerate(R&& range) {
    return Enumerated<R>(core::forward<R>(range));
}

template <class A, class B>
struct Pair {
    A first;
    B second;
};

// The end of a range whose iterators know it themselves.
struct End {};

template <Range A, Range B>
class Zipped {
public:
    class Iterator {
    public:
        constexpr Iterator(IteratorOf<A> a, EndOf<A> a_end, IteratorOf<B> b, EndOf<B> b_end)
            : a_(a), a_end_(a_end), b_(b), b_end_(b_end) {}
        constexpr Pair<ItemOf<A>, ItemOf<B>> operator*() const { return {*a_, *b_}; }
        constexpr Iterator& operator++() {
            ++a_;
            ++b_;
            return *this;
        }
        friend constexpr bool operator==(const Iterator& i, End) {
            return i.a_ == i.a_end_ || i.b_ == i.b_end_;
        }

    private:
        IteratorOf<A> a_;
        EndOf<A> a_end_;
        IteratorOf<B> b_;
        EndOf<B> b_end_;
    };

    constexpr Zipped(A&& a, B&& b) : a_{core::forward<A>(a)}, b_{core::forward<B>(b)} {}
    constexpr Iterator begin() {
        return {begin_of(a_.range), end_of(a_.range), begin_of(b_.range), end_of(b_.range)};
    }
    constexpr End end() { return {}; }

private:
    Source<A> a_;
    Source<B> b_;
};
// The elements of two ranges side by side, as long as both have one.
template <Range A, Range B>
constexpr auto zip(A&& a, B&& b) {
    return Zipped<A, B>(core::forward<A>(a), core::forward<B>(b));
}

template <Range R>
class Taken {
public:
    class Iterator {
    public:
        constexpr Iterator(IteratorOf<R> position, EndOf<R> end, usize count)
            : position_(position), end_(end), count_(count) {}
        constexpr decltype(auto) operator*() const { return *position_; }
        constexpr Iterator& operator++() {
            // Do not touch the element behind the last one: getting it may take long.
            if (--count_ > 0)
                ++position_;
            return *this;
        }
        friend constexpr bool operator==(const Iterator& i, End) {
            return i.count_ == 0 || i.position_ == i.end_;
        }

    private:
        IteratorOf<R> position_;
        EndOf<R> end_;
        usize count_;
    };

    constexpr Taken(R&& range, usize count) : source_{core::forward<R>(range)}, count_(count) {}
    constexpr Iterator begin() {
        return {begin_of(source_.range), end_of(source_.range), count_};
    }
    constexpr End end() { return {}; }

private:
    Source<R> source_;
    usize count_;
};
// The first `count` elements, or all if there are fewer.
template <Range R>
constexpr auto take(R&& range, usize count) {
    return Taken<R>(core::forward<R>(range), count);
}

template <Range R>
class Skipped {
public:
    constexpr Skipped(R&& range, usize count) : source_{core::forward<R>(range)}, count_(count) {}
    constexpr IteratorOf<R> begin() {
        auto position = begin_of(source_.range);
        auto end = end_of(source_.range);
        for (usize i = 0; i < count_ && !(position == end); i++)
            ++position;
        return position;
    }
    constexpr EndOf<R> end() { return end_of(source_.range); }

private:
    Source<R> source_;
    usize count_;
};
// Everything after the first `count` elements.
template <Range R>
constexpr auto skip(R&& range, usize count) {
    return Skipped<R>(core::forward<R>(range), count);
}

template <class R> concept Indexable = requires(core::RemoveReference<R>& r) {
    r[usize(0)];
    { r.size() } -> core::ConvertibleTo<usize>;
};

template <class R>
class Reversed {
public:
    class Iterator {
    public:
        constexpr Iterator(core::RemoveReference<R>& range, usize rest)
            : range_(&range), rest_(rest) {}
        constexpr decltype(auto) operator*() const { return (*range_)[rest_ - 1]; }
        constexpr Iterator& operator++() {
            rest_--;
            return *this;
        }
        friend constexpr bool operator==(const Iterator& i, End) { return i.rest_ == 0; }

    private:
        core::RemoveReference<R>* range_;
        usize rest_;
    };

    constexpr explicit Reversed(R&& range) : source_{core::forward<R>(range)} {}
    constexpr Iterator begin() { return {source_.range, source_.range.size()}; }
    constexpr End end() { return {}; }

private:
    Source<R> source_;
};
// The elements from the last to the first, without changing anything. For ranges with an index.
template <Indexable R>
constexpr auto reversed(R&& range) {
    return Reversed<R>(core::forward<R>(range));
}
template <class T, usize n>
constexpr auto reversed(T (&array)[n]) {
    return Reversed<Span<T>>(Span<T>(array));
}

}  // namespace algo
