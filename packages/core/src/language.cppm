// The types that the compiler itself looks for in namespace `std`. See "The std exception"
// in the README. Nothing else may be added here.
export module core:language;

export extern "C++" {

// Placement new: constructs an object in memory that already exists.
inline constexpr void* operator new(decltype(sizeof(0)), void* place) noexcept { return place; }
inline constexpr void operator delete(void*, void*) noexcept {}

namespace std {

using size_t = decltype(sizeof(0));

enum class align_val_t : size_t {};

// {1, 2, 3}
template <class T>
class initializer_list {
public:
    constexpr initializer_list() noexcept = default;
    constexpr size_t size() const noexcept { return size_; }
    constexpr const T* begin() const noexcept { return begin_; }
    constexpr const T* end() const noexcept { return begin_ + size_; }

private:
    // The compiler fills in these two, in this order.
    const T* begin_ = nullptr;
    size_t size_ = 0;
};

// The results of <=>. They can be compared only with a literal 0.

struct ZeroOnly {
    consteval ZeroOnly(int zero) {
        if (zero != 0)
            __builtin_unreachable();  // an error, since this runs in the compiler
    }
};

class weak_ordering;
class strong_ordering;

class partial_ordering {
public:
    static const partial_ordering less, equivalent, greater, unordered;

    friend constexpr bool operator==(partial_ordering, partial_ordering) = default;
    friend constexpr bool operator==(partial_ordering a, ZeroOnly) { return a.value_ == 0; }
    friend constexpr bool operator<(partial_ordering a, ZeroOnly) { return a.value_ == -1; }
    friend constexpr bool operator>(partial_ordering a, ZeroOnly) { return a.value_ == 1; }
    friend constexpr bool operator<=(partial_ordering a, ZeroOnly) { return a.value_ <= 0; }
    friend constexpr bool operator>=(partial_ordering a, ZeroOnly) {
        return a.value_ == 0 || a.value_ == 1;
    }
    friend constexpr partial_ordering operator<=>(partial_ordering a, ZeroOnly) { return a; }
    friend constexpr partial_ordering operator<=>(ZeroOnly, partial_ordering a) {
        return partial_ordering(a.value_ == 2 ? 2 : -a.value_);
    }

private:
    constexpr explicit partial_ordering(int value) : value_(static_cast<signed char>(value)) {}
    friend weak_ordering;
    friend strong_ordering;
    signed char value_;  // 2 means unordered
};

inline constexpr partial_ordering partial_ordering::less{-1};
inline constexpr partial_ordering partial_ordering::equivalent{0};
inline constexpr partial_ordering partial_ordering::greater{1};
inline constexpr partial_ordering partial_ordering::unordered{2};

class weak_ordering {
public:
    static const weak_ordering less, equivalent, greater;

    constexpr operator partial_ordering() const { return partial_ordering(value_); }

    friend constexpr bool operator==(weak_ordering, weak_ordering) = default;
    friend constexpr bool operator==(weak_ordering a, ZeroOnly) { return a.value_ == 0; }
    friend constexpr bool operator<(weak_ordering a, ZeroOnly) { return a.value_ < 0; }
    friend constexpr bool operator>(weak_ordering a, ZeroOnly) { return a.value_ > 0; }
    friend constexpr bool operator<=(weak_ordering a, ZeroOnly) { return a.value_ <= 0; }
    friend constexpr bool operator>=(weak_ordering a, ZeroOnly) { return a.value_ >= 0; }
    friend constexpr weak_ordering operator<=>(weak_ordering a, ZeroOnly) { return a; }
    friend constexpr weak_ordering operator<=>(ZeroOnly, weak_ordering a) {
        return weak_ordering(-a.value_);
    }

private:
    constexpr explicit weak_ordering(int value) : value_(static_cast<signed char>(value)) {}
    friend strong_ordering;
    signed char value_;
};

inline constexpr weak_ordering weak_ordering::less{-1};
inline constexpr weak_ordering weak_ordering::equivalent{0};
inline constexpr weak_ordering weak_ordering::greater{1};

class strong_ordering {
public:
    static const strong_ordering less, equal, equivalent, greater;

    constexpr operator partial_ordering() const { return partial_ordering(value_); }
    constexpr operator weak_ordering() const { return weak_ordering(value_); }

    friend constexpr bool operator==(strong_ordering, strong_ordering) = default;
    friend constexpr bool operator==(strong_ordering a, ZeroOnly) { return a.value_ == 0; }
    friend constexpr bool operator<(strong_ordering a, ZeroOnly) { return a.value_ < 0; }
    friend constexpr bool operator>(strong_ordering a, ZeroOnly) { return a.value_ > 0; }
    friend constexpr bool operator<=(strong_ordering a, ZeroOnly) { return a.value_ <= 0; }
    friend constexpr bool operator>=(strong_ordering a, ZeroOnly) { return a.value_ >= 0; }
    friend constexpr strong_ordering operator<=>(strong_ordering a, ZeroOnly) { return a; }
    friend constexpr strong_ordering operator<=>(ZeroOnly, strong_ordering a) {
        return strong_ordering(-a.value_);
    }

private:
    constexpr explicit strong_ordering(int value) : value_(static_cast<signed char>(value)) {}
    signed char value_;
};

inline constexpr strong_ordering strong_ordering::less{-1};
inline constexpr strong_ordering strong_ordering::equal{0};
inline constexpr strong_ordering strong_ordering::equivalent{0};
inline constexpr strong_ordering strong_ordering::greater{1};

// Coroutines

template <class R, class... Args>
struct coroutine_traits {
    using promise_type = typename R::promise_type;
};

template <class Promise = void>
class coroutine_handle;

template <>
class coroutine_handle<void> {
public:
    constexpr coroutine_handle() noexcept = default;
    static constexpr coroutine_handle from_address(void* address) noexcept {
        coroutine_handle result;
        result.frame_ = address;
        return result;
    }
    constexpr void* address() const noexcept { return frame_; }
    constexpr explicit operator bool() const noexcept { return frame_ != nullptr; }
    inline bool done() const noexcept { return __builtin_coro_done(frame_); }
    inline void resume() const { __builtin_coro_resume(frame_); }
    inline void operator()() const { resume(); }
    inline void destroy() const { __builtin_coro_destroy(frame_); }

protected:
    void* frame_ = nullptr;
};

template <class Promise>
class coroutine_handle : public coroutine_handle<void> {
public:
    constexpr coroutine_handle() noexcept = default;
    static constexpr coroutine_handle from_address(void* address) noexcept {
        coroutine_handle result;
        result.frame_ = address;
        return result;
    }
    static coroutine_handle from_promise(Promise& promise) noexcept {
        return from_address(__builtin_coro_promise(
            const_cast<char*>(reinterpret_cast<const volatile char*>(__builtin_addressof(promise))),
            alignof(Promise), true));
    }
    Promise& promise() const noexcept {
        return *static_cast<Promise*>(__builtin_coro_promise(frame_, alignof(Promise), false));
    }
};

}  // namespace std
}  // extern "C++"
