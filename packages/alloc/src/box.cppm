// An object on the heap with one owner.
export module alloc:box;

import core;
import :heap;

export namespace alloc {

using core::Location;

// Owns an object on the heap. Cannot be copied; moving it does not move the object and leaves
// an empty Box behind, which may only be destroyed or assigned to.
//
// A Box<Derived> converts to Box<Base> if Base has a virtual destructor.
template <class T>
class [[nodiscard]] Box {
public:
    // Constructs the object from `args`. Panics if there is no memory.
    template <class... Args>
    static Box make(Args&&... args) {
        Box result;
        if constexpr (by_delete)
            result.object_ = new T(core::forward<Args>(args)...);
        else
            result.object_ =
                ::new (allocate(sizeof(T), alignof(T))) T(core::forward<Args>(args)...);
        return result;
    }

    Box(Box&& other) : object_(core::exchange(other.object_, nullptr)) {}
    template <class U>
        requires core::DerivedFrom<U, T> && (!core::Same<U, T>) && (__has_virtual_destructor(T))
    Box(Box<U>&& other) : object_(other.leak()) {}
    Box& operator=(Box&& other) {
        T* old = core::exchange(object_, core::exchange(other.object_, nullptr));
        destroy(old);
        return *this;
    }
    ~Box() { destroy(object_); }

    // Panic if the Box is empty because it was moved from.
    T& operator*() const { return *checked(); }
    T* operator->() const { return checked(); }

    // Whether it was moved from.
    bool is_empty() const { return object_ == nullptr; }

    // Gives up the ownership, so the object is never destroyed unless the pointer goes back
    // into `from_leaked`.
    [[nodiscard]] T* leak() { return core::exchange(object_, nullptr); }
    static Box from_leaked(T* object) {
        Box result;
        result.object_ = object;
        return result;
    }

private:
    // The size of an object behind a base class is known only to its virtual destructor.
    static constexpr bool by_delete = __has_virtual_destructor(T);

    Box() = default;

    T* checked() const {
        core::check(object_ != nullptr, "the Box is empty");
        return object_;
    }
    static void destroy(T* object) {
        if (!object)
            return;
        if constexpr (by_delete) {
            delete object;
        } else {
            object->~T();
            release(object, sizeof(T), alignof(T));
        }
    }

    T* object_ = nullptr;
};

}  // namespace alloc
