# math

Elementary functions, constants, rounding, integers without overflow, and operations on bits.

```toml
[dependencies]
math = "0.1"
```

```cpp
import core;
import io;
import math;

int main() {
    double side = math::hypot(3.0, 4.0);
    double angle = math::atan2(3.0, 4.0) * 180 / math::pi<double>;
    io::println("{} {:.2}", side, angle);
    io::println("{}", math::checked_multiply(2'000'000'000, 2));
}
```

```text
5.0 36.87
none
```

## Overview

| Group | Examples |
|---|---|
| [Elementary functions](#elementary-functions) | `exp`, `ln`, `pow`, `sqrt`, `sin`, `atan2` |
| [Constants](#constants) | `pi`, `infinity`, `epsilon` |
| [Rounding and parts](#rounding-and-parts) | `floor`, `round`, `abs`, `is_nan` |
| [Integers](#integers) | `checked_add`, `modulo`, `gcd` |
| [Bits](#bits) | `count_ones`, `rotate_left`, `swap_bytes` |

- The results are the same on every system, to the last bit.
- There are no errors. NaN gives NaN. Where a function is not defined or grows without limit, the
  result is NaN or infinite.
- Most functions for integers, bits and rounding are `constexpr`.

## Elementary functions

All exist for `f64` and `f32`. Angles are in radians.

| Call | Result |
|---|---|
| `exp(x)`, `exp2(x)` | e^x and 2^x |
| `exp_m1(x)` | e^x - 1, accurate also near 0 |
| `ln(x)`, `log2(x)`, `log10(x)` | The logarithm with the base e, 2 or 10 |
| `ln_1p(x)` | ln(1 + x), accurate also near 0 |
| `pow(x, y)` | x^y. NaN if `x` is negative and `y` is not an integer |
| `sqrt(x)`, `cbrt(x)` | The square root and the cube root |
| `hypot(x, y)` | The length of a vector |
| `sin(x)`, `cos(x)`, `tan(x)` | |
| `asin(x)`, `acos(x)`, `atan(x)` | |
| `atan2(y, x)` | The angle of the point (x, y), from -pi to pi. Note the order |
| `sinh(x)`, `cosh(x)`, `tanh(x)` | |
| `asinh(x)`, `acosh(x)`, `atanh(x)` | |

For `f64` the error is at most 0.51 ulp, where an ulp is the distance between two neighboring
numbers and 0.5 would be perfect. Results that can be exact are: `log10(1000.0)` is 3.

## Constants

They need the type: `math::pi<f64>`.

| Name | Value |
|---|---|
| `pi<T>`, `tau<T>` | The number pi, and twice as much |
| `e<T>`, `ln_2<T>`, `ln_10<T>`, `sqrt_2<T>` | |
| `infinity<T>`, `nan<T>` | |
| `max_finite<T>` | The largest finite number |
| `smallest_normal<T>` | The smallest positive number with full accuracy |
| `epsilon<T>` | The distance from 1 to the next larger number |

The limits of integers are in [`core`](../core/README.md#numbers).

## Rounding and parts

| Call | Result |
|---|---|
| `trunc(x)`, `floor(x)`, `ceil(x)` | The integer towards zero, below and above |
| `round(x)` | The nearest integer. In the middle, the one further from zero |
| `round_even(x)` | The same, but in the middle the even one |
| `abs(x)`, `copy_sign(x, sign)` | Without the sign; with the sign of another number |
| `fmod(a, b)` | What is left of `a` after taking away `b` as often as possible. Has the sign of `a` |
| `is_nan(x)`, `is_infinite(x)`, `is_finite(x)` | |
| `has_minus(x)` | Whether the sign is minus. Also -0.0 has one |
| `next_up(x)`, `next_down(x)` | The neighboring number |
| `split(x)` | `Parts` with a `fraction` from 0.5 up to 1 and an `exponent`: x = fraction * 2^exponent |
| `scale(x, exponent)` | x * 2^exponent |
| `to_bits(x)`, `from_bits(bits)` | The number as an integer with the same bits, and back |

The results of rounding are still floating-point numbers:

```cpp
io::println("{} {} {}", math::floor(-2.5), math::round(-2.5), math::round_even(-2.5));
int whole = static_cast<int>(math::round(7.6));
io::println("{}", whole);
```

```text
-3.0 -3.0 -2.0
8
```

## Integers

| Call | Result |
|---|---|
| `checked_add(a, b)`, `checked_subtract(a, b)`, `checked_multiply(a, b)` | An `Option`; nothing if the result does not fit the type |
| `checked_power(base, exponent)` | The same for a power |
| `saturating_add(a, b)`, `saturating_subtract(a, b)`, `saturating_multiply(a, b)` | The nearest value that fits |
| `floor_divide(a, b)`, `modulo(a, b)` | Division rounded down, and its rest. Panics if `b` is 0 |
| `magnitude(n)` | The distance from 0, as an unsigned number. Always fits |
| `sign(n)` | -1, 0 or 1 |
| `gcd(a, b)` | The greatest common divisor of unsigned numbers |
| `lcm(a, b)` | The least common multiple, as an `Option` |
| `integer_sqrt(n)` | The square root of an unsigned number, rounded down |

`/` and `%` of C++ round towards zero. `modulo` is what clocks and calendars need:

```cpp
io::println("{} {}", -1 % 7, math::modulo(-1, 7));
io::println("{} {}", math::saturating_add(core::u8(200), 100), math::gcd(12u, 18u));
```

```text
-1 6
255 6
```

## Bits

For unsigned integers.

| Call | Result |
|---|---|
| `bit_count<T>` | How many bits the type has |
| `count_ones(n)` | How many bits are 1 |
| `leading_zeros(n)`, `trailing_zeros(n)` | How many bits are before the highest 1, and after the lowest 1 |
| `bit_width(n)` | How many bits are needed to write the number |
| `rotate_left(n, count)`, `rotate_right(n, count)` | Moves the bits; those that leave come back at the other end |
| `swap_bytes(n)` | Turns the order of the bytes around |
| `is_power_of_two(n)` | |
| `next_power_of_two(n)` | The smallest one that is not less, as an `Option` |

```cpp
io::println("{} {} {}", math::count_ones(0b1011u), math::bit_width(1000u), math::next_power_of_two(1000u));
io::println("{:x}", math::swap_bytes(0x12345678u));
```

```text
3 10 1024
78563412
```

## See also

- [`core`](../core/README.md): number types, `min` and `max`
- [`random`](../random/README.md): random numbers
- [`algo`](../algo/README.md): sums of lists
