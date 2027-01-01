// Nothing here is exported. Memory for elements that may not exist yet.
export module collections:memory;

import core;
import alloc;

using core::Location, core::usize;

template <class T, class... Args>
T& construct(T* place, Args&&... args) {
    return *::new (const_cast<void*>(static_cast<const volatile void*>(place)))
        T(core::forward<Args>(args)...);
}

template <class T>
void destroy_all(T* elements, usize count) {
    if constexpr (!core::TriviallyDestructible<T>)
        for (usize i = 0; i < count; i++)
            elements[i].~T();
}

// Moves elements to another place, which may overlap the old one. Afterwards there are no
// objects in the part of the old place outside the new one.
template <class T>
void relocate(T* to, T* from, usize count) {
    if (count == 0 || to == from)
        return;
    if constexpr (core::TriviallyCopyable<T>) {
        __builtin_memmove(static_cast<void*>(to), from, count * sizeof(T));
    } else if (to < from) {
        for (usize i = 0; i < count; i++) {
            construct(to + i, core::move(from[i]));
            from[i].~T();
        }
    } else {
        for (usize i = count; i-- > 0;) {
            construct(to + i, core::move(from[i]));
            from[i].~T();
        }
    }
}

template <class T>
usize bytes_for(usize count) {
    core::check(count <= core::max_of<usize> / 4 / sizeof(T), "out of memory");
    return count * sizeof(T);
}

template <class T>
T* allocate_elements(usize count) {
    return count == 0 ? nullptr : static_cast<T*>(alloc::allocate(bytes_for<T>(count), alignof(T)));
}

template <class T>
void release_elements(T* elements, usize count) {
    alloc::release(const_cast<void*>(static_cast<const volatile void*>(elements)),
                   count * sizeof(T), alignof(T));
}

// How much room to get when `needed` elements do not fit. Growing by half or more keeps the time
// per added element constant.
inline usize grown_capacity(usize capacity, usize needed) {
    return core::max(needed, core::max(capacity + capacity / 2, 4));
}
