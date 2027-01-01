// Package `alloc`: the heap, and types that own objects on it.
//
// It also defines the global `operator new` and `operator delete`, so a program that contains
// this package can use `new`, virtual destructors and coroutines.
export module alloc;

export import :heap;
export import :box;
export import :rc;
