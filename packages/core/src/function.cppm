// Functions as parameters.
export module core:function;

import :types;

export namespace core {

template <class Signature> class FunctionRef;

// Any function or lambda with these parameters and this result, for functions that are not
// templates: void for_each_line(Str text, FunctionRef<void(Str line)> use). It only refers to the
// function, which must outlive it. So do not store it.
template <class R, class... Args>
class FunctionRef<R(Args...)> {
public:
    template <class F>
        requires(!Same<Plain<F>, FunctionRef>) && (!__is_function(RemoveReference<F>)) &&
                requires(F& f, Args... args) {
            { f(static_cast<Args&&>(args)...) } -> ConvertibleTo<R>;
        }
    constexpr FunctionRef(F&& function)
        : function_(const_cast<void*>(
              static_cast<const volatile void*>(__builtin_addressof(function)))),
          call_([](void* f, Args... args) -> R {
              return (*static_cast<RemoveReference<F>*>(f))(static_cast<Args&&>(args)...);
          }) {}
    // A function that is not a lambda. It exists for ever.
    template <class F>
        requires(__is_function(F)) && requires(F& f, Args... args) {
            { f(static_cast<Args&&>(args)...) } -> ConvertibleTo<R>;
        }
    FunctionRef(F& function)
        : function_(reinterpret_cast<void*>(&function)), call_([](void* f, Args... args) -> R {
              return reinterpret_cast<F*>(f)(static_cast<Args&&>(args)...);
          }) {}

    R operator()(Args... args) const { return call_(function_, static_cast<Args&&>(args)...); }

private:
    void* function_;
    R (*call_)(void*, Args...);
};

}  // namespace core
