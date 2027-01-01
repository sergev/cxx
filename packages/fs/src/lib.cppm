// Package `fs`: files, directories and paths.
//
//     auto settings = fs::read_text("settings.toml");
//     if (!settings)
//         io::eprintln("cannot read the settings: {}", settings.error());
//
// Paths are ordinary text with `/` between the parts. Relative ones start in the current
// directory. Functions that only work with the text, and do not look at the disk, are in
// partition `path`.
export module fs;

export import :path;
export import :file;
export import :directory;
export import :temporary;
