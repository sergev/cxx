#include "contents.hpp"
#include "temporary.hpp"
#include "test.hpp"

TEST(contents_of_a_package) {
    Temporary t;
    const std::string dir = t.dir + "/p";
    for (auto name : {"cxx.toml", "src/lib.cppm", "src/build/x", "src.txt", "cxx.lock", "build/y",
                      ".git/config", "src/.hidden"})
        t.write(std::string("p/") + name, name);
    auto files = package_files(dir);
    CHECK(files);
    std::string all;
    for (const auto& file : *files)
        all += file + " ";
    CHECK_EQUAL(all, "cxx.toml src.txt src/build/x src/lib.cppm ");

    // the same as `sha256sum cxx.toml src.txt ... | sha256sum`
    auto reference = os::capture(
        {"/bin/sh", "-c",
         "s=sha256sum; command -v $s >/dev/null || s='shasum -a 256'; "
         "$s cxx.toml src.txt src/build/x src/lib.cppm | $s | cut -c1-64"},
        dir);
    auto checksum = package_checksum(dir);
    CHECK_EQUAL(*checksum + "\n", "sha256:" + reference->out);

    auto copied = copy_package(dir, t.dir + "/copy");
    CHECK_EQUAL(*copied, *checksum);
    CHECK_EQUAL(*package_checksum(t.dir + "/copy"), *checksum);
    CHECK(!os::exists(t.dir + "/copy/cxx.lock"));
    CHECK(!copy_package(dir, t.dir + "/copy"));

    t.write("p/src/lib.cppm", "changed");
    CHECK(*package_checksum(dir) != *checksum);

    (void)os::capture({"/bin/ln", "-s", "/etc", dir + "/link"});
    CHECK_EQUAL(package_files(dir).error().message, "a package cannot contain symbolic links");
}

TEST(removing_a_tree) {
    Temporary t;
    t.write("keep/file", "");
    t.write("tree/a/b/c", "");
    t.write("tree/.hidden", "");
    (void)os::capture({"/bin/ln", "-s", t.dir + "/keep", t.dir + "/tree/link"});
    CHECK(os::remove_tree(t.dir + "/tree"));
    CHECK(!os::exists(t.dir + "/tree") && os::exists(t.dir + "/keep/file"));
    CHECK(os::remove_tree(t.dir + "/tree"));
}
