// Package `math`: bit operations, constants and elementary functions.
//
//     f64 side = math::hypot(3.0, 4.0);
//     f64 angle = math::atan2(3.0, 4.0) * 180 / math::pi<f64>;
//
// The functions in the partitions `elementary` and `real` give the same result on every system,
// down to the last bit. The comments state their accuracy in ulp, the distance between two
// neighboring floating-point numbers. 0.5 ulp would be the best possible.
//
// All functions follow the usual rules for special values: NaN gives NaN, and where a function
// grows without limit or is not defined, the result is infinite or NaN.
export module math;

export import :bits;
export import :constants;
export import :integer;
export import :real;
import :wide;
import :tables;
export import :elementary;
