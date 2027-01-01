// Package `text`: UTF-8 strings, searching, splitting and parsing of numbers.
//
// `String` owns text and can grow. Everything else works on `Str`, the view from `core`, to
// which a String converts by itself. Positions and sizes are in bytes.
export module text;

export import :utf8;
export import :string;
export import :search;
export import :number;
