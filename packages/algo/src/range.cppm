// What a range is.
export module algo:range;

import core;

export namespace algo {

using core::isize, core::Option, core::Span, core::usize;

// Overloads for arrays, which have no begin() and end() of their own.
template <class T, usize n> constexpr T* begin_of(T (&array)[n]) { return array; }
template <class T, usize n> constexpr T* end_of(T (&array)[n]) { return array + n; }
template <class R> requires requires(R& r) { r.begin(); }
constexpr auto begin_of(R& range) { return range.begin(); }
template <class R> requires requires(R& r) { r.end(); }
constexpr auto end_of(R& range) { return range.end(); }

template <class R> concept Range = requires(core::RemoveReference<R>& r) {
    *begin_of(r);
    ++core::declared<decltype(begin_of(r))&>();
    { begin_of(r) == end_of(r) } -> core::ConvertibleTo<bool>;
};

// What `*` of its iterator gives: often a reference.
template <Range R> using ItemOf =
    decltype(*begin_of(core::declared<core::RemoveReference<R>&>()));
template <Range R> using IteratorOf = decltype(begin_of(core::declared<core::RemoveReference<R>&>()));
template <Range R> using EndOf = decltype(end_of(core::declared<core::RemoveReference<R>&>()));

// Everything that converts to Span: elements next to each other in memory.
template <class C> concept Contiguous = requires(C& c) { Span(c); };
template <class C> using ElementOf = typename decltype(Span(core::declared<C&>()))::Value;

// Compares with < or ==.
struct Less {
    template <class A, class B>
    constexpr bool operator()(const A& a, const B& b) const { return a < b; }
};
struct Equal {
    template <class A, class B>
    constexpr bool operator()(const A& a, const B& b) const { return a == b; }
};

}  // namespace algo
