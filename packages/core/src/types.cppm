// Number types, type traits, concepts, and the functions that everything else is built on.
export module core:types;

import :language;

export namespace core {

using i8 = signed char;
using i16 = short;
using i32 = int;
using i64 = long long;
using i128 = __int128;
using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using u64 = unsigned long long;
using u128 = unsigned __int128;
using f32 = float;
using f64 = double;
using usize = decltype(sizeof(0));                                         // sizes and indexes
using isize = decltype(static_cast<char*>(nullptr) - static_cast<char*>(nullptr));  // differences

static_assert(sizeof(i16) == 2 && sizeof(i32) == 4 && sizeof(i64) == 8 && sizeof(usize) == 8);

// Results of <=>
using Ordering = std::strong_ordering;
using PartialOrdering = std::partial_ordering;

// Type traits

template <class T> using RemoveReference = __remove_reference_t(T);
template <class T> using RemoveConst = __remove_cv(T);
// The type without reference and const: what one would store.
template <class T> using Plain = __remove_cvref(T);
template <class T> using Decay = __decay(T);

template <bool condition, class A, class B> struct ConditionalType { using Type = A; };
template <class A, class B> struct ConditionalType<false, A, B> { using Type = B; };
template <bool condition, class A, class B>
using Conditional = typename ConditionalType<condition, A, B>::Type;

// T itself. As the type of a parameter, it stops the compiler from deducing T from it.
template <class T> struct IdentityType { using Type = T; };
template <class T> using Identity = typename IdentityType<T>::Type;

template <class T> using MakeUnsigned = __make_unsigned(T);
template <class T> using MakeSigned = __make_signed(T);

// Concepts

template <class A, class B> concept Same = __is_same(A, B) && __is_same(B, A);
template <class T> concept Reference = __is_reference(T);
template <class T> concept Void = __is_void(T);
template <class T> concept Enum = __is_enum(T);
template <class T> concept Pointer = __is_pointer(T);

template <class T> concept Bool = Same<RemoveConst<T>, bool>;
// char and its relatives. They hold text, so they are not `Integer`.
template <class T> concept Character =
    Same<RemoveConst<T>, char> || Same<RemoveConst<T>, char8_t> ||
    Same<RemoveConst<T>, char16_t> || Same<RemoveConst<T>, char32_t> ||
    Same<RemoveConst<T>, wchar_t>;
template <class T> concept Integer = (__is_integral(T) || Same<RemoveConst<T>, i128> ||
                                      Same<RemoveConst<T>, u128>) && !Bool<T> && !Character<T>;
template <class T> concept SignedInteger = Integer<T> && static_cast<RemoveConst<T>>(-1) < 0;
template <class T> concept UnsignedInteger = Integer<T> && !SignedInteger<T>;
template <class T> concept Float = Same<RemoveConst<T>, f32> || Same<RemoveConst<T>, f64>;
template <class T> concept Number = Integer<T> || Float<T>;

template <class T, class... Args> concept ConstructibleFrom = __is_constructible(T, Args...);
template <class From, class To> concept ConvertibleTo = __is_convertible(From, To);
template <class T> concept Copyable = __is_constructible(T, const T&) && __is_assignable(T&, const T&);
template <class T> concept Movable = __is_constructible(T, T&&) && __is_assignable(T&, T&&);
// Can be copied as plain bytes.
template <class T> concept TriviallyCopyable = __is_trivially_copyable(T);
template <class T> concept TriviallyDestructible = __is_trivially_destructible(T);
template <class Derived, class Base> concept DerivedFrom = __is_base_of(Base, Derived) &&
                                                           __is_convertible(Derived*, Base*);

template <class A, class B = A> concept Equatable =
    requires(const A& a, const B& b) { { a == b } -> ConvertibleTo<bool>; };
template <class A, class B = A> concept Ordered = requires(const A& a, const B& b) { a <=> b; };

// Functions

template <class T>
[[nodiscard]] constexpr RemoveReference<T>&& move(T&& value) noexcept {
    return static_cast<RemoveReference<T>&&>(value);
}

template <class T>
[[nodiscard]] constexpr T&& forward(RemoveReference<T>& value) noexcept {
    return static_cast<T&&>(value);
}
template <class T>
[[nodiscard]] constexpr T&& forward(RemoveReference<T>&& value) noexcept {
    static_assert(!__is_lvalue_reference(T), "forward would turn a temporary into an lvalue");
    return static_cast<T&&>(value);
}

// A value of type T for use inside decltype and requires. Never called.
template <class T> T&& declared() noexcept;

template <class F, class... Args> concept Callable =
    requires(F&& f, Args&&... args) { forward<F>(f)(forward<Args>(args)...); };
template <class F, class... Args> using CallResult = decltype(declared<F>()(declared<Args>()...));

template <class T> requires ConstructibleFrom<T, T&&>
constexpr void swap(T& a, T& b) {
    T old = move(a);
    a = move(b);
    b = move(old);
}

// Stores a new value and returns the old one.
template <class T, class U = T>
[[nodiscard]] constexpr T exchange(T& place, U&& value) {
    T old = move(place);
    place = forward<U>(value);
    return old;
}

template <class T> constexpr const T& min(const T& a, const Identity<T>& b) { return b < a ? b : a; }
template <class T> constexpr const T& max(const T& a, const Identity<T>& b) { return a < b ? b : a; }

// A copy of a value. Types that own memory cannot be copied by accident: they have a function
// `clone()`, which this calls. Everything else is just copied.
template <class T> concept Cloneable =
    requires(const T& value) { { value.clone() } -> Same<T>; } || __is_constructible(T, const T&);
template <Cloneable T>
[[nodiscard]] constexpr T clone(const T& value) {
    if constexpr (requires { { value.clone() } -> Same<T>; })
        return value.clone();
    else
        return value;
}

// The limits of an integer type.
template <Integer T> inline constexpr T max_of =
    SignedInteger<T> ? static_cast<T>(static_cast<MakeUnsigned<T>>(-1) >> 1) : static_cast<T>(-1);
template <Integer T> inline constexpr T min_of =
    SignedInteger<T> ? static_cast<T>(-max_of<T> - 1) : T(0);

}  // namespace core
