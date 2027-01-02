// A program with commands, which only says what it would do. Try:
//
//   pack --help
//   pack create --help
//   pack -v create -j8 --level best backup.zip src docs
import core;
import cli;
import collections;
import io;
import text;

int main() {
    int level = 6, verbosity = 0;
    core::u32 threads = 4;
    text::String archive;
    collections::Vec<text::String> files;

    cli::Parser parser("pack", "Makes and unpacks archives.");
    parser.version("1.0");
    parser.flag("-v, --verbose", verbosity, "Show more; twice shows everything");

    auto& create = parser.command("create", "Make an archive");
    create.option("-j, --threads <n>", cli::between(threads, 1, 64), "How many files at once");
    create.option("-l, --level <level>",
                  cli::choice(level, {{"fast", 1}, {"medium", 6}, {"best", 9}}),
                  "How much time to spend");
    create.argument("<archive>", archive, "The file to make");
    create.argument("<file>...", files, "What to put into it");

    auto& list = parser.command("list", "Show what is in an archive");
    list.argument("<archive>", archive);

    if (auto status = parser.run())
        return *status;
    if (create.is_chosen())
        io::println("create {} from {} with level {} and {} threads", archive, files, level,
                    threads);
    else
        io::println("list {}", archive);
}
