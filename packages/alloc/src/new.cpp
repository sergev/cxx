// The global `new` and `delete`. Since `delete` does not always know the size, it is stored
// in front of the object.
module alloc;

import core;

using core::usize;

static usize header_size(usize align) {
    return core::max(align, usize(16));
}

static void* allocate_with_header(usize size, usize align) {
    usize header = header_size(align);
    core::check(size <= core::max_of<usize> - header, "out of memory");
    char* start = static_cast<char*>(alloc::allocate(size + header, header));
    char* memory = start + header;
    reinterpret_cast<usize*>(memory)[-1] = size;
    return memory;
}

static void release_with_header(void* memory, usize align) {
    if (!memory)
        return;
    usize header = header_size(align);
    usize size = static_cast<usize*>(memory)[-1];
    alloc::release(static_cast<char*>(memory) - header, size + header, header);
}

extern "C++" {

void* operator new(usize size) { return allocate_with_header(size, 16); }
void* operator new[](usize size) { return allocate_with_header(size, 16); }
void* operator new(usize size, std::align_val_t align) {
    return allocate_with_header(size, static_cast<usize>(align));
}
void* operator new[](usize size, std::align_val_t align) {
    return allocate_with_header(size, static_cast<usize>(align));
}

void operator delete(void* p) noexcept { release_with_header(p, 16); }
void operator delete[](void* p) noexcept { release_with_header(p, 16); }
void operator delete(void* p, usize) noexcept { release_with_header(p, 16); }
void operator delete[](void* p, usize) noexcept { release_with_header(p, 16); }
void operator delete(void* p, std::align_val_t align) noexcept {
    release_with_header(p, static_cast<usize>(align));
}
void operator delete[](void* p, std::align_val_t align) noexcept {
    release_with_header(p, static_cast<usize>(align));
}
void operator delete(void* p, usize, std::align_val_t align) noexcept {
    release_with_header(p, static_cast<usize>(align));
}
void operator delete[](void* p, usize, std::align_val_t align) noexcept {
    release_with_header(p, static_cast<usize>(align));
}

}  // extern "C++"
