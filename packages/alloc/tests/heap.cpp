import core;
import alloc;
import sys;
import test;

using namespace core;

static test::Case reuse{"released memory is used again", [] {
    void* a = alloc::allocate(100, 8);
    void* b = alloc::allocate(100, 8);
    test::check(a != b);
    alloc::release(a, 100, 8);
    void* c = alloc::allocate(110, 8);  // the same class
#if !__has_feature(address_sanitizer) && !__has_feature(thread_sanitizer)
    test::equal(c, a);
#endif
    alloc::release(c, 110, 8);
    alloc::release(b, 100, 8);
    alloc::release(nullptr, 5, 8);
}};

static test::Case large{"large blocks", [] {
    // Some are kept, but they are used only once at the same time, and not too many.
    constexpr usize sizes[] = {32769,     40960,      100'000,   1'000'000,
                               10'000'000, 16'777'216, 16'777'217};
    for (int round = 0; round < 3; round++)
        for (usize size : sizes) {
            u8* blocks[5];
            for (int i = 0; i < 5; i++) {
                blocks[i] = static_cast<u8*>(alloc::allocate(size, 16));
                __builtin_memset(blocks[i], i + 1, size);
            }
            for (int i = 0; i < 5; i++) {
                test::check(blocks[i][0] == i + 1 && blocks[i][size / 2] == i + 1 &&
                            blocks[i][size - 1] == i + 1);
                alloc::release(blocks[i], size, 16);
            }
        }
#if !__has_feature(address_sanitizer) && !__has_feature(thread_sanitizer)
    void* first = alloc::allocate(100'000, 8);
    alloc::release(first, 100'000, 8);
    void* second = alloc::allocate(99'000, 8);
    test::equal(second, first);
    alloc::release(second, 99'000, 8);
#endif
}};

static test::Case many_sizes{"no two pieces overlap", [] {
    static struct {
        u8* memory;
        usize size, align;
    } pieces[2000];
    u64 random = 12345;
    for (int round = 0; round < 3; round++) {
        for (usize i = 0; i < 2000; i++) {
            auto& piece = pieces[i];
            if (piece.memory && i % 3 == usize(round))
                continue;  // keep some from the round before
            if (piece.memory) {
                alloc::release(piece.memory, piece.size, piece.align);
            }
            random = random * 6364136223846793005 + 1442695040888963407;
            piece.size = (random >> 33) % (i % 50 == 0 ? 200000 : 1000);
            piece.align = usize(1) << (random >> 50) % (i % 50 == 0 ? 17 : 8);
            piece.memory = static_cast<u8*>(alloc::allocate(piece.size, piece.align));
            test::check(reinterpret_cast<usize>(piece.memory) % piece.align == 0);
            __builtin_memset(piece.memory, int(i % 251), piece.size);
        }
        bool intact = true;
        for (usize i = 0; i < 2000; i++)
            for (usize j = 0; j < pieces[i].size; j++)
                intact &= pieces[i].memory[j] == i % 251;
        test::check(intact);
    }
    for (auto& piece : pieces)
        alloc::release(piece.memory, piece.size, piece.align);
}};

static test::Case resizing{"resize keeps the contents", [] {
    usize size = 10;
    u8* p = static_cast<u8*>(alloc::allocate(size, 1));
    for (usize i = 0; i < size; i++)
        p[i] = u8(i);
    for (usize next : {12, 500, 40000, 41000, 1000000, 300, 10}) {
        p = static_cast<u8*>(alloc::resize(p, size, next, 1));
        size = next;
        p[size - 1] = size > 10 ? 1 : 9;
        bool intact = true;
        for (usize i = 0; i < 9; i++)
            intact &= p[i] == i;
        test::check(intact);
    }
    alloc::release(p, size, 1);
}};

static test::Case no_memory{"out of memory", [] {
    test::equal(alloc::heap().allocate(usize(1) << 60, 8), nullptr);
    test::equal(alloc::heap().allocate(max_of<usize>, 8), nullptr);
    test::panics([] { alloc::allocate(usize(1) << 60, 8); }, "out of memory");
    test::panics([] { alloc::allocate(8, 3); }, "not a power of two");
}};

// Memory that one thread gets and another one returns.
// Runs a function in several threads at once, with the number of the thread, and waits for all.
template <class F> static void in_threads(F&& function) {
    struct Call {
        core::RemoveReference<F>* function;
        int number;
    } calls[8];
    sys::Thread threads[8];
    for (int i = 0; i < 8; i++) {
        calls[i] = {&function, i};
        threads[i] = *sys::start_thread([](void* c) {
            (*static_cast<Call*>(c)->function)(static_cast<Call*>(c)->number);
        }, &calls[i]);
    }
    for (auto& thread : threads)
        sys::join_thread(thread);
}

static test::Case threads{"the heap in several threads", [] {
    static u32* shared[64];
    for (u32*& place : shared)
        place = nullptr;
    in_threads([](int thread) {
        u32 random = u32(thread) + 1;
        for (int i = 0; i < 20000; i++) {
            random = random * 1103515245 + 12345;
            usize size = 4 + (random >> 16) % 50 * 4;
            auto* mine = static_cast<u32*>(alloc::allocate(size, 4));
            usize count = size / 4;
            mine[0] = u32(count);
            for (usize k = 1; k < count; k++)
                mine[k] = u32(thread);
            u32* other = __atomic_exchange_n(&shared[random >> 24 & 63], mine, __ATOMIC_ACQ_REL);
            if (!other)
                continue;
            for (usize k = 2; k < other[0]; k++)
                if (other[k] != other[1])
                    test::fail("two threads use the same memory");
            alloc::release(other, other[0] * 4, 4);
        }
    });
    for (u32* rest : shared)
        if (rest)
            alloc::release(rest, rest[0] * 4, 4);
}};
