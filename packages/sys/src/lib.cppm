// Package `sys`: the only one that talks to the operating system.
//
// The interface is the same on every system and mentions none of their types or constants.
// It is low-level on purpose: nothing here is buffered or uses the heap. Most programs use
// the packages above it, such as `io`.
export module sys;

export import :error;
export import :file;
export import :memory;
export import :process;
export import :program;
export import :signal;
export import :socket;
export import :target;
export import :thread;
export import :time;
