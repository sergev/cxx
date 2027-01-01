// Package `fmt`: formatting of values as text.
//
//     fmt::format("{} of {:>4}", 3, "ten")     // "3 of  ten"
//
// Each `{}` stands for the next argument. `{{` and `}}` stand for single braces. The compiler
// checks the text against the types of the arguments. After a colon there may be options, in
// this order, all optional:
//
//     [[fill]align][+][0][width][.decimals][type]
//
//     fill       any character, used with an alignment; normally a space
//     align      < left, > right, ^ center; numbers are normally on the right, others left
//     +          write the sign of positive numbers too
//     0          fill with zeros after the sign
//     width      the smallest number of characters; {} takes it from the next argument
//     .decimals  digits after the point of a floating-point number
//     type       x, X, b, o: an integer in base 16, 16, 2, 8;  e: a number as 1.5e7
//
// An Option is written as its value or "none", and a list, such as a Vec or an array, as "[1, 2, 3]".
// For numbers of bytes there is `ByteCount`.
//
// Floating-point numbers are written with as many digits as are needed to read back the same
// number. An error is written as its message: everything that has a function `Str message()`.
// To format a type of your own, define this function next to it:
//
//     void format_to(fmt::Formatter& out, const Point& p) { out.print("({}, {})", p.x, p.y); }
export module fmt;

export import :spec;
export import :format;
