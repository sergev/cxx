import core;
import sys;
import test;

using namespace core;

static test::Case memory{"memory pages", [] {
    usize page = sys::page_size();
    test::check(page >= 4096 && page % 4096 == 0);
    u8* p = static_cast<u8*>(*sys::map_memory(3 * page));
    test::equal(p[0], 0);
    test::equal(p[3 * page - 1], 0);
    p[0] = p[3 * page - 1] = 1;
    sys::unmap_memory(p + 2 * page, page);
    sys::unmap_memory(p, 2 * page);
    test::check(sys::map_memory(usize(1) << 60).error() == sys::ErrorKind::out_of_memory);
}};

static test::Case randomness{"random bytes", [] {
    static u8 a[1000], b[1000];
    sys::random_bytes(a);
    sys::random_bytes(b);
    bool used[256] = {};
    usize same = 0;
    for (usize i = 0; i < 1000; i++) {
        used[a[i]] = true;
        same += a[i] == b[i];
    }
    usize different = 0;
    for (bool u : used)
        different += u;
    test::check(different > 200 && same < 50);
}};

static test::Case clocks{"clocks", [] {
    i64 start = sys::steady_clock();
    test::check(start > 0);
    while (sys::steady_clock() == start) {
    }
    test::check(sys::steady_clock() > start);
    test::check(sys::wall_clock() > i64(1'700'000'000) * 1'000'000'000);  // after 2023
}};

static test::Case arguments{"arguments and environment", [] {
    test::check(sys::argument_count() >= 1);
    test::check(sys::argument(0).size() > 0);
    test::panics([] { (void)sys::argument(1000); }, "index 1000");
    bool has_path = false;
    for (usize i = 0; auto entry = sys::environment_entry(i); i++)
        has_path |= entry->size() > 5 && entry->slice(0, 5) == "PATH=";
    test::check(has_path);
}};

// The functions in runtime.cpp, and those in runtime.linux.cpp.

static int made;
[[gnu::noinline]] static int make() { return ++made; }
[[gnu::noinline]] static int make_once() {
    static int value = make();
    return value;
}
static int use_itself() {
    static int value = use_itself() + 1;
    return value;
}

namespace {

struct Shape {
    Shape() { describe(); }
    void describe() { (void)sides(); }
    virtual int sides() = 0;
};
struct Square : Shape {
    int sides() override { return 4; }
};

}  // namespace

static test::Case statics{"static variables and virtual functions", [] {
    test::equal(make_once() + make_once(), 2);
    test::equal(made, 1);
    test::panics([] { (void)use_itself(); }, "in its own initialization");
    test::panics([] { Square square; }, "a pure virtual function was called");
}};

// Hides a value from the optimizer.
template <class T> [[gnu::noinline]] static T hide(T value) {
    asm volatile("" : : "r"(&value) : "memory");
    return value;
}

static test::Case memory_functions{"memcpy and its relatives", [] {
    static u8 a[300], b[300];
    for (usize size : {0, 1, 7, 8, 9, 16, 31, 32, 33, 64, 100, 255}) {
        for (usize offset = 0; offset < 9; offset++) {
            for (usize i = 0; i < 300; i++)
                a[i] = u8(i * 7 + 1), b[i] = 0;
            __builtin_memcpy(b + offset, a + 3, hide(size));
            bool ok = true;
            for (usize i = 0; i < 300; i++)
                ok &= b[i] == (i >= offset && i < offset + size ? a[i - offset + 3] : 0);
            test::check(ok);
            test::equal(__builtin_memcmp(b + offset, a + 3, hide(size)), 0);

            // overlapping, in both directions
            __builtin_memmove(a + offset, a + 4, hide(size));
            for (usize i = 0; i < size; i++)
                ok &= a[offset + i] == u8((i + 4) * 7 + 1);
            test::check(ok);

            __builtin_memset(b + offset, 0xab, hide(size));
            for (usize i = offset; i < offset + size; i++)
                ok &= b[i] == 0xab;
            test::check(ok && b[offset + size] != 0xab);
        }
    }
    test::check(__builtin_memcmp("abcdefghij", "abcdefghik", hide(usize(10))) < 0);
    test::check(__builtin_memcmp("\xff", "\x01", hide(usize(1))) > 0);
    test::equal(__builtin_strlen(hide("hello")), 5u);
}};

static test::Case wide_integers{"128-bit arithmetic", [] {
    u128 a = (u128(0x123456789abcdef) << 64) | 42, b = 1000000007;
    test::check(hide(a) / hide(b) * b + hide(a) % hide(b) == a && hide(a) % hide(b) < b);
    test::check(hide(a) / hide(a - 1) == 1 && hide(a) % hide(a - 1) == 1);
    test::check(hide(b) / hide(a) == 0 && hide(a) / hide(u128(1)) == a);
    test::check(hide(i128(-7)) / hide(i128(2)) == -3 && hide(i128(-7)) % hide(i128(2)) == -1);
    test::check(hide(i128(7)) / hide(i128(-2)) == -3 && hide(i128(7)) % hide(i128(-2)) == 1);

    f64 big = 1.5 * f64(u64(1) << 63) * f64(u64(1) << 20);
    test::equal(f64(hide(i128(1) << 100)), f64(u64(1) << 50) * f64(u64(1) << 50));
    test::equal(f64(hide(-(i128(3) << 82))), -big);
    test::equal(f64(hide(max_of<u128>)), f64(u64(1) << 63) * 2 * f64(u64(1) << 63) * 2);
    // 2^53 + 1 is halfway between two values; the last bit of a wide number decides
    test::equal(f64(hide((u128((u64(1) << 53) + 1) << 60))), f64(u64(1) << 53) * f64(u64(1) << 60));
    test::equal(f64(hide((u128((u64(1) << 53) + 1) << 60) + 1)),
                f64((u64(1) << 53) + 2) * f64(u64(1) << 60));
    test::equal(f32(hide(u128(1) << 100)), f32(u64(1) << 50) * f32(u64(1) << 50));
    test::check(i128(hide(-big)) == -(i128(3) << 82) && u128(hide(big)) == u128(3) << 82);
    test::check(i128(hide(-1.9)) == -1 && u128(hide(0.9)) == 0);
    test::check(i128(hide(f32(-8.5))) == -8);
}};
