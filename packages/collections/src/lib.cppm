// Package `collections`: containers that own their elements.
//
//     collections::Vec<i32>       an array that can grow
//     collections::Deque<i32>     a queue with two ends
//     collections::Map<Str, i32>  finds values by their keys
//     collections::Set<Str>       finds out whether something is in it
//
// Map and Set are hash tables, but always remember the order in which the elements were added.
// So a program that prints them gives the same result every time.
//
// Containers cannot be copied by accident: use `clone()`. Moving is cheap and leaves an empty
// container. All functions that add elements panic if there is no memory. They may move the
// other elements, so references and iterators are valid only until the next change.
export module collections;

import :memory;
export import :vec;
export import :deque;
export import :map;
export import :set;
