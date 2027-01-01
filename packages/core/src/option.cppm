// A value that may be absent.
export module core:option;

import :language;
import :types;
import :panic;
import :str;

export namespace core {

// The absent value of every `Option`.
struct None {
    friend constexpr bool operator==(None, None) { return true; }
};
inline constexpr None none;

// Either a value of type T or nothing. T may be a reference.
template <class T>
class [[nodiscard]] Option {
public:
    using Value = T;

    constexpr Option() : empty_() {}
    constexpr Option(None) : empty_() {}
    template <class U = T>
        requires ConvertibleTo<U, T> && (!Same<Plain<U>, Option>) && (!Same<Plain<U>, None>)
    constexpr Option(U&& value) : value_(forward<U>(value)), has_value_(true) {}

    // Copying and destroying an Option of a simple type is as cheap as copying the type.
    constexpr Option(const Option&) requires TriviallyCopyable<T> = default;
    constexpr Option(const Option& other) requires(Copyable<T> && !TriviallyCopyable<T>)
        : empty_() {
        if (other.has_value_)
            emplace(other.value_);
    }
    constexpr Option(Option&&) requires TriviallyCopyable<T> = default;
    constexpr Option(Option&& other) requires(!TriviallyCopyable<T>) : empty_() {
        if (other.has_value_)
            emplace(move(other.value_));
    }
    constexpr Option& operator=(const Option&) requires TriviallyCopyable<T> = default;
    constexpr Option& operator=(const Option& other)
        requires(Copyable<T> && !TriviallyCopyable<T>)
    {
        if (this != &other) {
            reset();
            if (other.has_value_)
                emplace(other.value_);
        }
        return *this;
    }
    constexpr Option& operator=(Option&&) requires TriviallyCopyable<T> = default;
    constexpr Option& operator=(Option&& other) requires(!TriviallyCopyable<T>) {
        if (this != &other) {
            reset();
            if (other.has_value_)
                emplace(move(other.value_));
        }
        return *this;
    }
    constexpr ~Option() requires TriviallyDestructible<T> = default;
    constexpr ~Option() requires(!TriviallyDestructible<T>) { reset(); }

    constexpr explicit operator bool() const { return has_value_; }

    // The value. Panics if there is none; `value()` also tells where it was called.
    template <class Self>
    constexpr auto&& value(this Self&& self, Location at = Location::here()) {
        check(self.has_value_, "the Option has no value", at);
        return forward<Self>(self).value_;
    }
    template <class Self>
    constexpr auto&& operator*(this Self&& self) {
        check(self.has_value_, "the Option has no value");
        return forward<Self>(self).value_;
    }
    template <class Self>
    constexpr auto* operator->(this Self&& self) {
        check(self.has_value_, "the Option has no value");
        return __builtin_addressof(self.value_);
    }

    template <class Self>
    constexpr T value_or(this Self&& self, Identity<T> other) {
        return self.has_value_ ? static_cast<T>(forward<Self>(self).value_) : move(other);
    }

    // Replaces the value with one constructed from `args`.
    template <class... Args>
    constexpr T& emplace(Args&&... args) {
        reset();
        T* value = ::new (static_cast<void*>(__builtin_addressof(value_))) T(forward<Args>(args)...);
        has_value_ = true;
        return *value;
    }

    constexpr void reset() {
        if (has_value_) {
            has_value_ = false;
            value_.~T();
        }
    }

    // Returns the value and leaves the Option empty.
    constexpr Option take() {
        Option result = move(*this);
        reset();
        return result;
    }

    // For values that cannot be copied in the usual way.
    constexpr Option clone() const requires(!Copyable<T> && Cloneable<T>) {
        if (!has_value_)
            return none;
        return core::clone(value_);
    }

    // Applies a function to the value, if there is one.
    template <class Self, class F>
    constexpr auto map(this Self&& self, F&& f) -> Option<decltype(f(forward<Self>(self).value_))> {
        if (!self.has_value_)
            return none;
        return f(forward<Self>(self).value_);
    }
    // The same for a function that returns an Option.
    template <class Self, class F>
    constexpr auto and_then(this Self&& self, F&& f) -> decltype(f(forward<Self>(self).value_)) {
        if (!self.has_value_)
            return none;
        return f(forward<Self>(self).value_);
    }

private:
    union {
        char empty_;
        T value_;
    };
    bool has_value_ = false;
};

// Option(x) is an Option of the type of x.
template <class T> Option(T) -> Option<T>;

template <class T>
class [[nodiscard]] Option<T&> {
public:
    using Value = T&;

    constexpr Option() = default;
    constexpr Option(None) {}
    constexpr Option(T& value) : pointer_(__builtin_addressof(value)) {}
    Option(T&&) = delete;  // the temporary would be gone

    constexpr explicit operator bool() const { return pointer_ != nullptr; }
    constexpr T& value(Location at = Location::here()) const {
        check(pointer_ != nullptr, "the Option has no value", at);
        return *pointer_;
    }
    constexpr T& operator*() const { return value(); }
    constexpr T* operator->() const { return &value(); }
    constexpr T& value_or(T& other) const { return pointer_ ? *pointer_ : other; }
    constexpr void reset() { pointer_ = nullptr; }
    constexpr Option take() { return exchange(*this, Option()); }

    template <class F>
    constexpr auto map(F&& f) const -> Option<decltype(f(declared<T&>()))> {
        if (!pointer_)
            return none;
        return f(*pointer_);
    }
    template <class F>
    constexpr auto and_then(F&& f) const -> decltype(f(declared<T&>())) {
        if (!pointer_)
            return none;
        return f(*pointer_);
    }

private:
    T* pointer_ = nullptr;
};

template <class T, class U> requires Equatable<T, U>
constexpr bool operator==(const Option<T>& a, const Option<U>& b) {
    return bool(a) == bool(b) && (!a || *a == *b);
}
template <class T>
constexpr bool operator==(const Option<T>& a, None) { return !a; }
template <class T, class U> requires Equatable<T, U>
constexpr bool operator==(const Option<T>& a, const U& b) { return a && *a == b; }

}  // namespace core
