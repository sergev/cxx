// Getting and returning memory.
export module alloc:heap;

import core;

export namespace alloc {

using core::usize;

// A source of memory. Whoever returns memory must know its size and alignment, so an
// allocator does not have to remember them.
class Allocator {
public:
    // Returns memory with unspecified contents, or null if there is none left. `size` may
    // be 0. `align` must be a power of two.
    virtual void* allocate(usize size, usize align) = 0;
    // Returns memory to the allocator. Does nothing if `memory` is null.
    virtual void release(void* memory, usize size, usize align) = 0;
    // Changes the size. The contents are kept, up to the smaller of both sizes, but may move
    // to another place. On failure returns null, and the old memory remains valid.
    virtual void* resize(void* memory, usize old_size, usize new_size, usize align);

protected:
    ~Allocator() = default;  // not virtual: nobody owns an Allocator through this type
};

// The allocator that everything uses by default. Several threads may use it at once, and one
// may return what another one got.
//
// Small requests are rounded up to one of a few sizes and carved out of larger blocks.
// Returned memory is used again for the same size. Requests above 32 KiB get pages of their
// own, which go back to the system when they are released.
Allocator& heap();

// Gets memory from the heap. Panics if there is none left.
void* allocate(usize size, usize align, core::Location at = core::Location::here());
void* resize(void* memory, usize old_size, usize new_size, usize align,
             core::Location at = core::Location::here());
void release(void* memory, usize size, usize align);

}  // namespace alloc
