// Package `algo`: iterators, sorting and searching.
//
//     algo::sort(names);
//     for (auto [i, name] : algo::enumerate(names)) ...
//     i32 total = algo::sum(algo::map(orders, [](const Order& o) { return o.price; }));
//
// A *range* is everything that a range-for accepts: arrays, containers, Span, Str and the
// results of functions such as `map`. Functions that change the order of elements, or that
// search in sorted ones, need elements next to each other in memory: everything that converts
// to Span.
//
// Nothing here uses the heap.
export module algo;

export import :range;
export import :adapt;
export import :fold;
export import :slice;
export import :sort;
