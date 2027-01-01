// After ec_prime_i31.c of BearSSL.
module crypto;

import core;

// The size of each number is in the form of `integer`.
static constexpr u32 p256_p[] = {
    0x00000108, 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x00000007, 0x00000000, 0x00000000,
    0x00000040, 0x7fffff80, 0x000000ff};
static constexpr u32 p256_r_squared[] = {
    0x00000108, 0x00014000, 0x00018000, 0x00000000, 0x7ff40000, 0x7fefffff, 0x7ff7ffff,
    0x7fafffff, 0x005fffff, 0x00000000};
static constexpr u32 p256_b[] = {
    0x00000108, 0x6fee1803, 0x6229c4bd, 0x21b139be, 0x327150aa, 0x3567802e, 0x3f7212ed,
    0x012e4355, 0x782dd38d, 0x0000000e};
static constexpr u8 p256_order[] = {
    0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xbc, 0xe6, 0xfa, 0xad, 0xa7, 0x17, 0x9e, 0x84, 0xf3, 0xb9, 0xca, 0xc2, 0xfc, 0x63, 0x25, 0x51};
static constexpr u8 p256_generator[] = {
    0x04, 0x6b, 0x17, 0xd1, 0xf2, 0xe1, 0x2c, 0x42, 0x47, 0xf8, 0xbc, 0xe6, 0xe5, 0x63, 0xa4, 0x40,
    0xf2, 0x77, 0x03, 0x7d, 0x81, 0x2d, 0xeb, 0x33, 0xa0, 0xf4, 0xa1, 0x39, 0x45, 0xd8, 0x98, 0xc2,
    0x96, 0x4f, 0xe3, 0x42, 0xe2, 0xfe, 0x1a, 0x7f, 0x9b, 0x8e, 0xe7, 0xeb, 0x4a, 0x7c, 0x0f, 0x9e,
    0x16, 0x2b, 0xce, 0x33, 0x57, 0x6b, 0x31, 0x5e, 0xce, 0xcb, 0xb6, 0x40, 0x68, 0x37, 0xbf, 0x51,
    0xf5};

static constexpr u32 p384_p[] = {
    0x0000018c, 0x7fffffff, 0x00000001, 0x00000000, 0x7ffffff8, 0x7fffffef, 0x7fffffff,
    0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x7fffffff, 0x00000fff};
static constexpr u32 p384_r_squared[] = {
    0x0000018c, 0x00000000, 0x00000080, 0x7ffffe00, 0x000001ff, 0x00000800, 0x00000000,
    0x7fffe000, 0x00001fff, 0x00008000, 0x00008000, 0x00000000, 0x00000000, 0x00000000};
static constexpr u32 p384_b[] = {
    0x0000018c, 0x6e666840, 0x070d0392, 0x5d810231, 0x7651d50c, 0x17e218d6, 0x1b192002,
    0x44efe441, 0x3a524e2b, 0x2719ba5f, 0x41f02209, 0x36c5643e, 0x5813effe, 0x000008a5};
static constexpr u8 p384_order[] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xc7, 0x63, 0x4d, 0x81, 0xf4, 0x37, 0x2d, 0xdf,
    0x58, 0x1a, 0x0d, 0xb2, 0x48, 0xb0, 0xa7, 0x7a, 0xec, 0xec, 0x19, 0x6a, 0xcc, 0xc5, 0x29, 0x73};
static constexpr u8 p384_generator[] = {
    0x04, 0xaa, 0x87, 0xca, 0x22, 0xbe, 0x8b, 0x05, 0x37, 0x8e, 0xb1, 0xc7, 0x1e, 0xf3, 0x20, 0xad,
    0x74, 0x6e, 0x1d, 0x3b, 0x62, 0x8b, 0xa7, 0x9b, 0x98, 0x59, 0xf7, 0x41, 0xe0, 0x82, 0x54, 0x2a,
    0x38, 0x55, 0x02, 0xf2, 0x5d, 0xbf, 0x55, 0x29, 0x6c, 0x3a, 0x54, 0x5e, 0x38, 0x72, 0x76, 0x0a,
    0xb7, 0x36, 0x17, 0xde, 0x4a, 0x96, 0x26, 0x2c, 0x6f, 0x5d, 0x9e, 0x98, 0xbf, 0x92, 0x92, 0xdc,
    0x29, 0xf8, 0xf4, 0x1d, 0xbd, 0x28, 0x9a, 0x14, 0x7c, 0xe9, 0xda, 0x31, 0x13, 0xb5, 0xf0, 0xb8,
    0xc0, 0x0a, 0x60, 0xb1, 0xce, 0x1d, 0x7e, 0x81, 0x9d, 0x7a, 0x43, 0x1d, 0x7c, 0x90, 0xea, 0x0e,
    0x5f};

const Curve curve_p256{32, p256_p, p256_r_squared, p256_b, p256_order, p256_generator};
const Curve curve_p384{48, p384_p, p384_r_squared, p384_b, p384_order, p384_generator};

namespace {

struct Number {
    u32 e[curve_elements];
};

// Calculates with coordinates.
struct Field {
    const u32* p;

    void add(Number& a, const Number& b) const {
        u32 carry = add_if(1, a.e, b.e);
        subtract_if(carry | not_(subtract_if(0, a.e, p)), a.e, p);
    }
    void subtract(Number& a, const Number& b) const {
        add_if(subtract_if(1, a.e, b.e), a.e, p);
    }
    Number multiply(const Number& a, const Number& b) const {
        Number result{};
        montgomery_multiply(result.e, a.e, b.e, p, 1);
        return result;
    }
    Number one() const {  // not in the Montgomery form
        Number result{};
        result.e[0] = p[0];
        result.e[1] = 1;
        return result;
    }
};

// The point (x / z^2, y / z^3). It is infinite if z is 0. The numbers are in the Montgomery form.
struct Point {
    Number x, y, z;
};
static_assert(sizeof(Point) == 3 * sizeof(Number) && alignof(Point) == alignof(u32));

void assign_if(u32 condition, Point& to, const Point& from) {
    copy_if(condition, to.x.e, from.x.e, curve_elements);
    copy_if(condition, to.y.e, from.y.e, curve_elements);
    copy_if(condition, to.z.e, from.z.e, curve_elements);
}

}  // namespace

// Right for all points, also for the infinite one.
//
//   s = 4 * x * y^2
//   m = 3 * (x + z^2) * (x - z^2)
//   x' = m^2 - 2 * s
//   y' = m * (s - x') - 8 * y^4
//   z' = 2 * y * z
static void double_point(Point& a, const Field& f) {
    Number z2 = f.multiply(a.z, a.z), difference = a.x;
    f.subtract(difference, z2);
    f.add(z2, a.x);
    const Number third = f.multiply(z2, difference);
    Number m = third;
    f.add(m, third);
    f.add(m, third);

    Number y2 = f.multiply(a.y, a.y);
    f.add(y2, y2);  // 2 * y^2
    Number s = f.multiply(a.x, y2);
    f.add(s, s);

    a.x = f.multiply(m, m);
    f.subtract(a.x, s);
    f.subtract(a.x, s);

    a.z = f.multiply(a.y, a.z);
    f.add(a.z, a.z);

    f.subtract(s, a.x);
    a.y = f.multiply(m, s);
    const Number y4 = f.multiply(y2, y2);  // 4 * y^4
    f.subtract(a.y, y4);
    f.subtract(a.y, y4);
}

// Adds two points.
//
//   u1 = x1 * z2^2    s1 = y1 * z2^3    h = u2 - u1
//   u2 = x2 * z1^2    s2 = y2 * z1^3    r = s2 - s1
//   x3 = r^2 - h^3 - 2 * u1 * h^2
//   y3 = r * (u1 * h^2 - x3) - s1 * h^3
//   z3 = h * z1 * z2
//
// The result is wrong if exactly one point is infinite, or if both are the same. In the second case
// it is infinite and this returns 0. If it is infinite and this returns 1, that is right.
static u32 add_point(Point& a, const Point& b, const Field& f) {
    const Number bz2 = f.multiply(b.z, b.z), az2 = f.multiply(a.z, a.z);
    const Number u1 = f.multiply(a.x, bz2), s1 = f.multiply(a.y, f.multiply(b.z, bz2));
    Number h = f.multiply(b.x, az2), r = f.multiply(b.y, f.multiply(a.z, az2));
    f.subtract(h, u1);
    f.subtract(r, s1);
    const u32 is_different = not_(is_zero(r.e));

    const Number h2 = f.multiply(h, h), h3 = f.multiply(h2, h);
    Number u1h2 = f.multiply(u1, h2);
    a.x = f.multiply(r, r);
    f.subtract(a.x, h3);
    f.subtract(a.x, u1h2);
    f.subtract(a.x, u1h2);

    f.subtract(u1h2, a.x);
    a.y = f.multiply(r, u1h2);
    f.subtract(a.y, f.multiply(h3, s1));

    a.z = f.multiply(f.multiply(a.z, b.z), h);
    return is_different;
}

// Always does two doublings and one addition for two bits of the factor.
static void multiply(Point& point, Span<const u8> factor, const Field& f) {
    Point twice = point;
    double_point(twice, f);
    Point three_times = point;
    add_point(three_times, twice, f);

    Point result{};
    result.x.e[0] = result.y.e[0] = result.z.e[0] = f.p[0];
    u32 is_infinite = 1;  // adding does not work then
    for (u8 byte : factor) {
        for (int shift = 6; shift >= 0; shift -= 2) {
            double_point(result, f);
            double_point(result, f);
            const u32 bits = byte >> shift & 3, has_bits = is_different(bits, 0);
            Point added = point;
            assign_if(is_equal(bits, 2), added, twice);
            assign_if(is_equal(bits, 3), added, three_times);
            Point sum = result;
            add_point(sum, added, f);
            assign_if(has_bits & is_infinite, result, added);
            assign_if(has_bits & not_(is_infinite), result, sum);
            is_infinite &= not_(has_bits);
        }
    }
    point = result;
}

// Returns 0 if it is not a point of the curve.
static u32 decode_point(const Curve& curve, Point& point, Span<const u8> bytes) {
    const Field f{curve.p};
    Number x{}, y{}, r_squared{}, b{};
    if (bytes.size() != curve.point_size())
        return 0;
    u32 is_valid = is_equal(bytes[0], 4) &
                   decode_below(x.e, bytes.slice(1, 1 + curve.size), curve.p) &
                   decode_below(y.e, bytes.slice_from(1 + curve.size), curve.p);
    copy_bytes(r_squared.e, curve.r_squared, (length_of(curve.p) + 1) * sizeof(u32));
    copy_bytes(b.e, curve.b, (length_of(curve.p) + 1) * sizeof(u32));
    point.x = f.multiply(x, r_squared);
    point.y = f.multiply(y, r_squared);
    point.z = f.multiply(f.one(), r_squared);

    Number difference = f.multiply(point.x, f.multiply(point.x, point.x));
    for (int i = 0; i < 3; i++)
        f.subtract(difference, point.x);
    f.add(difference, b);
    f.subtract(difference, f.multiply(point.y, point.y));
    return is_valid & is_zero(difference.e);
}

// The point must not be infinite.
static void encode_point(const Curve& curve, Span<u8> bytes, const Point& point) {
    const Field f{curve.p};
    // Without `one`, the results would be in the Montgomery form. The inverse of a number of the
    // ordinary form has it too, so it goes away in the products.
    Number inverse = f.multiply(f.multiply(point.z, f.multiply(point.z, point.z)), f.one());
    Number t1, t2;
    invert(inverse.e, curve.p, 1, t1.e, t2.e);              // 1 / z^3
    const Number square = f.multiply(inverse, point.z);     // 1 / z^2
    bytes[0] = 4;
    encode(bytes.slice(1, 1 + curve.size), f.multiply(square, point.x).e);
    encode(bytes.slice_from(1 + curve.size), f.multiply(inverse, point.y).e);
}

u32 multiply_point(const Curve& curve, Span<u8> bytes, Span<const u8> factor) {
    Point point{};
    if (!decode_point(curve, point, bytes))
        return 0;
    multiply(point, factor, {curve.p});
    encode_point(curve, bytes, point);
    crypto::erase(&point, sizeof point);
    return 1;
}

u32 multiply_points(const Curve& curve, Span<u8> bytes, Span<const u8> factor1,
                    Span<const u8> factor2) {
    const Field f{curve.p};
    Point a{}, b{};
    if (!decode_point(curve, a, bytes) ||
        !decode_point(curve, b, {curve.generator, curve.point_size()}))
        return 0;
    multiply(a, factor1, f);
    multiply(b, factor2, f);
    // Nothing here is secret.
    if (is_zero(a.z.e)) {
        a = b;
    } else if (!is_zero(b.z.e)) {
        bool is_opposite = add_point(a, b, f);
        if (is_zero(a.z.e) && !is_opposite) {
            double_point(b, f);
            a = b;
        }
    }
    if (is_zero(a.z.e))
        return 0;
    encode_point(curve, bytes, a);
    return 1;
}
