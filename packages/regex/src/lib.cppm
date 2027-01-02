// Package `regex`: regular expressions, whose time grows only linearly with the text.
//
//     auto date = regex::Regex::compile("(\\d{4})-(\\d\\d)-(\\d\\d)");
//     if (!date)
//         io::eprintln("position {}: {}", date.error().position, date.error());
//     if (auto parts = date->captures("on 2026-12-31"))
//         io::println("the year {}", (*parts)[1]->text);
//     for (const regex::Match& match : date->find_all(text))
//         io::println("{} at {}", match.text, match.position);
//
// The patterns are mostly those of Perl. What could need exponential time is not possible:
// references to groups, and conditions for the text before or after a match.
export module regex;

import :syntax;
import :program;
import :states;
import :threads;
export import :error;
export import :regex;
