// Shows a directory with everything below it: cxx run --example tree -- <directory>
import algo;
import core;
import env;
import fs;
import io;
import text;

int main() {
    core::Str directory = env::arguments().is_empty() ? core::Str("src") : env::arguments()[0];
    auto entries = fs::list_tree(directory);
    if (!entries) {
        io::eprintln("{}: {}", directory, entries.error());
        return 1;
    }
    io::println("{}", directory);
    for (const fs::Entry& entry : *entries) {
        for ([[maybe_unused]] core::Str above : algo::skip(text::split(entry.name, "/"), 1))
            io::print("    ");
        bool is_directory = entry.kind == fs::FileKind::directory;
        io::println("    {}{}", fs::file_name(entry.name), is_directory ? core::Str("/") : core::Str());
    }
    return 0;
}
