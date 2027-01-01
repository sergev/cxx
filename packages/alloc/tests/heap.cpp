import core;
import alloc;
import test;

using namespace core;

static test::Case reuse{"released memory is used again", [] {
    void* a = alloc::allocate(100, 8);
    void* b = alloc::allocate(100, 8);
    test::check(a != b);
    alloc::release(a, 100, 8);
    test::equal(alloc::allocate(110, 8), a);  // the same class
    alloc::release(a, 110, 8);
    alloc::release(b, 100, 8);
    alloc::release(nullptr, 5, 8);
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
