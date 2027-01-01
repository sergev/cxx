import core;
import cxx;
import fs;
import test;

using namespace cxx;

static test::Case output{"parse_scan", [] {
    auto r = *parse_scan(*fs::read_text("tests/data/p1689.json"));
    test::equal(r.size(), 4u);
    test::equal(r[0].output, "greet-parse.o");
    test::equal(r[0].module.provides, "greet:parse");
    test::check(r[0].module.imports.is_empty());
    test::equal(r[3].module.provides, "");
    test::equal(r[3].module.imports.size(), 2u);
    test::equal(r[3].module.imports[0], "hello");
    test::equal(parse_scan("{}").error().message, "unexpected output from clang-scan-deps");
    test::equal(parse_scan("{").error().message,
                "unexpected output from clang-scan-deps: expected a string at offset 1");
}};

static test::Case files{"scan", [] {
    auto toolchain = find_toolchain();
    if (!toolchain)
        return test::fail(toolchain.error().message);
    auto directory = *fs::TemporaryDirectory::create();
    *fs::make_directory(directory.join("my dir"));
    *fs::write_text(directory.join("b.cpp"), "module a;\nimport c;\n");
    *fs::write_text(directory.join("my dir/a.cppm"), "export module a;\nexport import :b;\n"
                                                     "#ifdef MORE\nimport d;\n#endif\n");
    auto flags = strings({"-DMORE"});
    Vec<ScanFile> files;
    files.push({"my dir/a.cppm", flags});
    files.push({"b.cpp"});
    auto r = scan(*toolchain, directory.path(), files, directory.join("db.json"));
    if (!r)
        return test::fail(r.error().message);
    test::equal((*r)[0].provides, "a");
    test::check((*r)[0].imports == strings({"a:b", "d"}));
    test::equal((*r)[1].provides, "");
    test::equal((*r)[1].imports.size(), 2u);
}};
