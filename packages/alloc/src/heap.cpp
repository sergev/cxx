module alloc;

import core;
import sys;

using core::u8;

namespace alloc {

void* Allocator::resize(void* memory, usize old_size, usize new_size, usize align) {
    void* result = allocate(new_size, align);
    if (result && memory) {
        __builtin_memcpy(result, memory, core::min(old_size, new_size));
        release(memory, old_size, align);
    }
    return result;
}

#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)

// The sanitizers only know the memory from `malloc`. They find out if it is used after it was
// returned, or beyond its end. So here, and only here, this package calls the system itself.
extern "C" int posix_memalign(void** memory, usize align, usize size);
extern "C" void free(void* memory);

class Heap final : public Allocator {
public:
    void* allocate(usize size, usize align) override {
        core::check(align != 0 && (align & (align - 1)) == 0, "the alignment is not a power of two");
        // The sanitizers stop the program if somebody wants too much.
        if (size > usize(1) << 38 || align > usize(1) << 30)
            return nullptr;
        void* memory = nullptr;
        if (posix_memalign(&memory, core::max(align, sizeof(void*)), core::max(size, 1)) != 0)
            return nullptr;
        return memory;
    }

    void release(void* memory, usize, usize) override { free(memory); }
};

#else

// Small sizes: multiples of 16 up to 128, and from there four steps between powers of two:
// 160, 192, 224, 256, 320, ... 32768. At most a fifth of the memory is lost by rounding up.
static constexpr usize max_small = 32768;
static constexpr usize class_count = 8 + 4 * 8;
static constexpr usize max_small_align = 4096;

// Larger blocks have the same steps, up to 16 MiB. Getting such memory from the system is slow, and
// using it for the first time even more. So some of it is kept after it was returned.
static constexpr usize max_kept = usize(1) << 24;
static constexpr usize kept_class_count = 9 * 4;
static constexpr usize kept_limit = usize(1) << 25;  // for all such blocks together

static constexpr usize class_of(usize size) {
    if (size <= 128)
        return size == 0 ? 0 : (size - 1) / 16;
    usize power = 63 - __builtin_clzll(size - 1);  // 2^power < size <= 2^(power + 1)
    usize step = (size - 1 - (usize(1) << power)) >> (power - 2);
    return 8 + (power - 7) * 4 + step;
}

static constexpr usize class_size(usize index) {
    if (index < 8)
        return (index + 1) * 16;
    usize power = 7 + (index - 8) / 4, step = (index - 8) % 4;
    return (usize(1) << power) + ((step + 1) << (power - 2));
}

static_assert(class_of(max_small) == class_count - 1 && class_size(class_count - 1) == max_small);
static_assert([] {
    for (usize size = 1; size <= max_small; size++) {
        usize index = class_of(size);
        if (class_size(index) < size || (index > 0 && class_size(index - 1) >= size))
            return false;
    }
    return true;
}());

static constexpr usize round_up(usize size, usize unit) {
    return (size + unit - 1) & ~(unit - 1);
}

class Heap final : public Allocator {
public:
    void* allocate(usize size, usize align) override {
        core::check(align != 0 && (align & (align - 1)) == 0, "the alignment is not a power of two");
        if (!is_small(size, align))
            return is_kept(size, align) ? allocate_kept(size) : allocate_pages(size, align);
        usize index = class_of(small_size(size, align));
        sys::Locked locked(locks_[index]);
        if (!free_[index] && !refill(index))
            return nullptr;
        Free* memory = free_[index];
        free_[index] = memory->next;
        return memory;
    }

    void release(void* memory, usize size, usize align) override {
        if (!memory)
            return;
        if (!is_small(size, align)) {
            if (is_kept(size, align))
                release_kept(memory, size);
            else
                sys::unmap_memory(memory, page_bytes(size));
            return;
        }
        usize index = class_of(small_size(size, align));
        sys::Locked locked(locks_[index]);
        free_[index] = ::new (memory) Free{free_[index]};
    }

    void* resize(void* memory, usize old_size, usize new_size, usize align) override {
        if (memory && block_bytes(old_size, align) == block_bytes(new_size, align))
            return memory;
        return Allocator::resize(memory, old_size, new_size, align);
    }

private:
    // A piece of memory that is not used. It holds the list of such pieces.
    struct Free {
        Free* next;
    };

    static bool is_small(usize size, usize align) {
        return size <= max_small && align <= max_small_align;
    }

    static bool is_kept(usize size, usize align) {
        return size > max_small && size <= max_kept && align <= sys::page_size();
    }

    // What `size` bytes really take. The size tells where a block came from, so blocks of different
    // kinds must not have the same.
    static usize block_bytes(usize size, usize align) {
        return is_small(size, align)  ? class_size(class_of(small_size(size, align)))
               : is_kept(size, align) ? kept_bytes(size)
                                      : page_bytes(size);
    }

    static usize kept_bytes(usize size) {
        return round_up(class_size(class_of(size)), sys::page_size());
    }

    void* allocate_kept(usize size) {
        const usize bytes = kept_bytes(size);
        {
            sys::Locked locked(kept_lock_);
            Free*& first = kept_[class_of(size) - class_count];
            if (Free* memory = first) {
                first = memory->next;
                kept_size_ -= bytes;
                return memory;
            }
        }
        return allocate_pages(bytes, 1);
    }

    void release_kept(void* memory, usize size) {
        const usize bytes = kept_bytes(size);
        {
            sys::Locked locked(kept_lock_);
            if (kept_size_ + bytes <= kept_limit) {
                Free*& first = kept_[class_of(size) - class_count];
                first = ::new (memory) Free{first};
                kept_size_ += bytes;
                return;
            }
        }
        sys::unmap_memory(memory, bytes);
    }

    // Blocks start at a page, so a piece whose size is a power of two is aligned to it.
    static usize small_size(usize size, usize align) {
        if (align <= 16)
            return size;
        usize result = align;
        while (result < size)
            result *= 2;
        return result;
    }

    static usize page_bytes(usize size) {
        return round_up(core::max(size, 1), sys::page_size());
    }

    // Gets another block of memory and divides it into pieces. Needs the lock.
    bool refill(usize index) {
        usize size = class_size(index);
        usize block = round_up(core::max(size * 8, usize(65536)), sys::page_size());
        auto memory = sys::map_memory(block);
        if (!memory)
            return false;
        u8* start = static_cast<u8*>(*memory);
        // Link the pieces in such an order that the first one is used first.
        for (usize i = block / size; i-- > 0;)
            free_[index] = ::new (start + i * size) Free{free_[index]};
        return true;
    }

    static void* allocate_pages(usize size, usize align) {
        usize page = sys::page_size();
        if (size > core::max_of<usize> / 4 || align > core::max_of<usize> / 4)
            return nullptr;
        size = page_bytes(size);
        // For a larger alignment get more, and return what is in front and behind.
        usize extra = align > page ? align - page : 0;
        auto memory = sys::map_memory(size + extra);
        if (!memory)
            return nullptr;
        u8* start = static_cast<u8*>(*memory);
        if (extra == 0)
            return start;
        usize address = reinterpret_cast<usize>(start);
        usize front = round_up(address, align) - address;
        if (front > 0)
            sys::unmap_memory(start, front);
        if (extra > front)
            sys::unmap_memory(start + front + size, extra - front);
        return start + front;
    }

    // One lock for each size, so that threads rarely wait for each other.
    sys::Lock locks_[class_count];
    Free* free_[class_count] = {};

    sys::Lock kept_lock_;
    Free* kept_[kept_class_count] = {};
    usize kept_size_ = 0;
};

#endif

// Usable before any global variable is initialized, and never destroyed.
static constinit Heap global_heap;

Allocator& heap() {
    return global_heap;
}

void* allocate(usize size, usize align, core::Location at) {
    void* memory = global_heap.allocate(size, align);
    core::check(memory != nullptr, "out of memory", at);
    return memory;
}

void* resize(void* memory, usize old_size, usize new_size, usize align, core::Location at) {
    void* result = global_heap.resize(memory, old_size, new_size, align);
    core::check(result != nullptr, "out of memory", at);
    return result;
}

void release(void* memory, usize size, usize align) {
    global_heap.release(memory, size, align);
}

}  // namespace alloc
