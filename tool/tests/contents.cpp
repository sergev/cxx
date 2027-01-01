import core;
import cxx;
import fs;
import test;
import text;

using namespace cxx;
namespace os = cxx::os;

static void write(Str file, Str text) {
    *os::make_directories(*fs::parent(file));
    *os::write_file(file, text);
}

static test::Case license{"has_license", [] {
    for (Str name : std::initializer_list<Str>{"LICENSE", "license.txt", "LICENCE-MIT", "COPYING",
                                               "LICENSES/MIT.txt"})
        test::check(has_license(Vec<String>::of(String("cxx.toml"), String(name))));
    test::check(!has_license(Vec<String>::of(String("cxx.toml"), String("src/LICENSE"))));
    test::check(!has_license({}));
}};

static test::Case contents{"the files of a package", [] {
    auto temporary = *fs::TemporaryDirectory::create();
    String directory = temporary.join("p"), copy = temporary.join("copy");
    for (Str name : std::initializer_list<Str>{"cxx.toml", "src/lib.cppm", "src/build/x", "src.txt",
                                               "cxx.lock", "build/y", ".git/config", "src/.hidden"})
        write(fs::join(directory, name), name);
    test::equal(text::join(*package_files(directory), " "), "cxx.toml src.txt src/build/x src/lib.cppm");

    // the same as `sha256sum cxx.toml src.txt ... | sha256sum`
    auto reference = *os::capture(
        "/bin/sh", strings({"-c", "s=sha256sum; command -v $s >/dev/null || s='shasum -a 256'; "
                                  "$s cxx.toml src.txt src/build/x src/lib.cppm | $s | cut -c1-64"}),
        directory);
    String checksum = *package_checksum(directory);
    test::equal(text::concat(checksum, "\n"), text::concat("sha256:", reference.out));

    test::equal(*copy_package(directory, copy), checksum);
    test::equal(*package_checksum(copy), checksum);
    test::check(!fs::exists(fs::join(copy, "cxx.lock")));
    test::check(!copy_package(directory, copy));

    // a file that is not text
    *os::write_file(fs::join(directory, "src/lib.cppm"), core::bytes_of("\xff"));
    test::not_equal(*package_checksum(directory), checksum);
    *fs::make_link("/etc", fs::join(directory, "link"));
    test::equal(package_files(directory).error().message, "a package cannot contain symbolic links");
}};
