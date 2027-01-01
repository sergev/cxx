// The outcome of an operation that can fail.
export module core:result;

import :language;
import :types;
import :panic;
import :str;
import :option;

// Holds a T, which may be a reference or void.
template <class T> struct Held {
    T value;
};
template <class T> struct Held<T&> {
    T& value;
};
template <> struct Held<void> {};

export namespace core {

// Either a value of type T or an error of type E. T may be a reference or void. Both convert
// by themselves, so a function just returns one or the other:
//
//     Result<i32, Error> half(i32 n) {
//         if (n % 2 != 0)
//             return Error("odd number");
//         return n / 2;
//     }
//
// Ignoring a Result gives a warning.
template <class T, class E>
class [[nodiscard]] Result {
    static_assert(!Same<Plain<T>, Plain<E>>, "the value and the error must have different types");
    static_assert(!Reference<E> && !Void<E>);
    static constexpr bool trivial = (Void<T> || Reference<T> || TriviallyCopyable<T>) &&
                                    TriviallyCopyable<E>;

public:
    using Value = T;
    using Error = E;

    // Success without a value.
    constexpr Result() requires Void<T> : held_(), has_value_(true) {}
    template <class U = T>
        requires(!Void<T>) && ConvertibleTo<U, T> && (!Same<Plain<U>, Result>) &&
                (!Same<Plain<U>, E>)
    constexpr Result(U&& value) : held_{static_cast<T>(forward<U>(value))}, has_value_(true) {}
    constexpr Result(const E& error) requires Copyable<E> : error_(error), has_value_(false) {}
    // Clones an error that owns memory, so that `return r.error();` passes on every error. Failures are
    // rare, so the cost does not matter.
    constexpr Result(const E& error) requires(!Copyable<E> && Cloneable<E>)
        : error_(clone(error)), has_value_(false) {}
    constexpr Result(E&& error) : error_(move(error)), has_value_(false) {}

    constexpr Result(const Result&) requires trivial = default;
    constexpr Result(Result&&) requires trivial = default;
    constexpr Result(const Result& other)
        requires(!trivial && (Void<T> || Reference<T> || Copyable<T>) && Copyable<E>)
        : empty_(), has_value_(other.has_value_) {
        construct(other);
    }
    constexpr Result(Result&& other) requires(!trivial) : empty_(), has_value_(other.has_value_) {
        construct(move(other));
    }
    constexpr Result& operator=(Result other) {
        destroy();
        has_value_ = other.has_value_;
        construct(move(other));
        return *this;
    }
    constexpr ~Result() requires trivial = default;
    constexpr ~Result() requires(!trivial) { destroy(); }

    // Whether there is a value.
    constexpr explicit operator bool() const { return has_value_; }

    // The value. Panics if there is an error; `value()` also tells where it was called.
    template <class Self>
    constexpr decltype(auto) value(this Self&& self, Location at = Location::here()) {
        check(self.has_value_, "the Result has an error, not a value", at);
        if constexpr (!Void<T>)
            return (forward<Self>(self).held_.value);
    }
    template <class Self>
    constexpr decltype(auto) operator*(this Self&& self) {
        return forward<Self>(self).value();
    }
    template <class Self>
    constexpr auto* operator->(this Self&& self) requires(!Void<T>) {
        return __builtin_addressof(self.value());
    }

    // The error. Panics if there is a value.
    template <class Self>
    constexpr auto&& error(this Self&& self, Location at = Location::here()) {
        check(!self.has_value_, "the Result has a value, not an error", at);
        return forward<Self>(self).error_;
    }

    template <class Self, class U = T>
    constexpr U value_or(this Self&& self, Identity<U> other) requires(!Void<T>) {
        return self.has_value_ ? static_cast<U>(forward<Self>(self).held_.value) : move(other);
    }

    // The value without the reason of a failure.
    template <class Self>
    constexpr Option<T> ok(this Self&& self) requires(!Void<T>) {
        if (!self.has_value_)
            return none;
        return forward<Self>(self).value();
    }

    // Applies a function to the value, or passes the error on.
    template <class Self, class F>
    constexpr auto map(this Self&& self, F&& f) requires(!Void<T>) {
        using U = decltype(f(forward<Self>(self).value()));
        if (!self.has_value_)
            return Result<U, E>(forward<Self>(self).error_);
        if constexpr (Void<U>) {
            f(forward<Self>(self).value());
            return Result<U, E>();
        } else {
            return Result<U, E>(f(forward<Self>(self).value()));
        }
    }
    // Converts the error, or passes the value on.
    template <class Self, class F>
    constexpr auto map_error(this Self&& self, F&& f) {
        using R = Result<T, decltype(f(forward<Self>(self).error_))>;
        if (!self.has_value_)
            return R(f(forward<Self>(self).error_));
        if constexpr (Void<T>)
            return R();
        else
            return R(forward<Self>(self).value());
    }

private:
    template <class Other>
    constexpr void construct(Other&& other) {
        if (has_value_)
            ::new (static_cast<void*>(__builtin_addressof(held_)))
                Held<T>(forward<Other>(other).held_);
        else
            ::new (static_cast<void*>(__builtin_addressof(error_))) E(forward<Other>(other).error_);
    }
    constexpr void destroy() {
        if (has_value_)
            held_.~Held<T>();
        else
            error_.~E();
    }

    union {
        char empty_;
        Held<T> held_;
        E error_;
    };
    bool has_value_;
};

}  // namespace core
