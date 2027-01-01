// Nothing here is exported. The elliptic curves P-256 and P-384 (FIPS 186-4).
export module crypto:curve;

import core;
import :bits;
import :integer;

constexpr usize curve_elements = 384 / 31 + 2;  // of a number
constexpr usize largest_point = 1 + 2 * 48;

struct Curve {
    usize size;           // of a number in bytes
    const u32* p;         // the modulus for coordinates; its Montgomery factor is 1
    const u32* r_squared; // R * R
    const u32* b;         // of the equation y^2 = x^3 - 3x + b, in the Montgomery form
    const u8* order;
    const u8* generator;  // as a point

    Span<const u8> order_bytes() const { return {order, size}; }
    usize point_size() const { return 1 + 2 * size; }
};
extern const Curve curve_p256, curve_p384;

// Points are a byte 4 and the coordinates x and y, with the highest byte first. Both functions
// return 0 if the sizes are wrong, or if a point is not on the curve.

// point = factor * point. The factor is secret, and must be from 1 to order - 1.
u32 multiply_point(const Curve& curve, Span<u8> point, Span<const u8> factor);
// point = factor1 * point + factor2 * generator. Also returns 0 if the result is infinite. The
// factors can be 0.
u32 multiply_points(const Curve& curve, Span<u8> point, Span<const u8> factor1,
                    Span<const u8> factor2);
