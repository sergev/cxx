import core;
import fs;
import cxx;
import test;
import text;

using namespace cxx;

// Package `a`, which depends on `b` but not on `c`.
static Vec<Package> two_packages() {
    Vec<Package> packages;
    for (Str name : {Str("b"), Str("a")}) {
        Package package{.directory = text::concat("/w/", name)};
        package.manifest.file = text::concat("/w/", name, "/cxx.toml");
        package.manifest.name = String(name);
        package.sources.push({SourceKind::library, String("src/lib.cppm")});
        package.sources.push({SourceKind::program, String("src/main.cpp")});
        packages.push(core::move(package));
    }
    packages[1].manifest.dependencies.push({.name = String("b")});
    return packages;
}

static Unit unit(usize package, SourceKind kind, Str path, Str provides,
                 std::initializer_list<Str> imports = {}) {
    return {.package = package, .kind = kind, .path = String(path),
            .module = {String(provides), strings(imports)}};
}

static test::Case listing{"list_units", [] {
    auto packages = two_packages();
    packages[0].label = String("b-1.0.0");
    packages[0].features = strings({"default", "fast_io"});
    auto units = list_units(packages);
    test::equal(units.size(), 3u);
    // absolute for a package from a repository, otherwise relative
    test::equal(units[0].path, fs::join(packages[0].directory, "src/lib.cppm"));
    test::equal(units[0].shown, "b-1.0.0/src/lib.cppm");
    test::check(units[0].flags == strings({"-DCXX_FEATURE_FAST_IO=1"}));
    test::equal(units[1].path, "src/lib.cppm");
    test::equal(units[2].path, "src/main.cpp");
    packages[0].label = String();
    test::equal(list_units(packages)[0].path, "../b/src/lib.cppm");
}};

static test::Case members{"list_units of a workspace", [] {
    auto packages = two_packages();
    for (Package& package : packages)
        package.is_member = true;
    auto units = list_units(packages);
    test::equal(units[0].path, "/w/b/src/lib.cppm");
    test::equal(units[0].shown, "b/src/lib.cppm");
    // The library is the same for everybody, and the program is only for us.
    test::equal(units[1].path, "/w/a/src/lib.cppm");
    test::equal(units[1].shown, "src/lib.cppm");
    test::equal(units[2].path, "src/main.cpp");
}};

static test::Case paths{"set_path_flags", [] {
    using enum SourceKind;
    auto packages = two_packages();
    auto set = [&] {
        auto units = Vec<Unit>::of(unit(0, library, "/w/b/src/lib.cppm", "b"), unit(1, library, "/w/a/src/lib.cppm", "a"),
                                   unit(1, program, "src/main.cpp", ""));
        units[1].dependencies.push(0);
        units[2].dependencies.push(1);
        set_path_flags(packages, units);
        return units;
    };
    auto units = set();
    test::check(!units[0].is_portable && !units[1].is_portable && !units[2].is_portable);
    test::check(units[0].path_flags == strings({"-fmacro-prefix-map=/w/a/="}));

    packages[0].is_member = packages[1].is_member = true;
    units = set();
    test::check(units[0].is_portable && units[1].is_portable && !units[2].is_portable);
    // Only what the file needs, so that it does not matter who uses it.
    test::check(units[0].path_flags == strings({"-fdebug-compilation-dir=/", "-fmacro-prefix-map=/w/b/=b/"}));
    test::check(units[1].path_flags == strings({"-fdebug-compilation-dir=/", "-fmacro-prefix-map=/w/a/=a/",
                                                "-fmacro-prefix-map=/w/b/=b/"}));
    test::check(units[2].path_flags == strings({"-fmacro-prefix-map=/w/a/=", "-fmacro-prefix-map=/w/a/=a/",
                                                "-fmacro-prefix-map=/w/b/=b/"}));

    // What imports something from the project belongs to the project.
    packages[0].is_member = false;
    units = set();
    test::check(!units[0].is_portable && !units[1].is_portable);
}};

static test::Case modules{"check_modules", [] {
    using enum SourceKind;
    auto b = [] { return unit(0, library, "../b/src/lib.cppm", "b"); };
    auto a = [] { return unit(1, library, "src/lib.cppm", "a", {"b", "a:x"}); };
    auto x = [] { return unit(1, partition, "src/x.cppm", "a:x"); };
    auto error = [](auto... units) {
        auto r = check_modules(two_packages(), Vec<Unit>::of(core::move(units)...));
        return r ? String("no error") : r.error().message.clone();
    };
    test::equal(error(b(), a(), x(), unit(1, implementation, "src/i.cpp", "", {"a", "b"}),
                      unit(1, program, "src/main.cpp", "", {"a", "b"})),
                "no error");
    test::equal(error(b(), a()), "module 'a' has no partition ':x'");
    test::equal(error(b(), unit(1, program, "src/main.cpp", "", {"a", "b"})),
                "this package has no library to import");
    test::equal(error(b(), a(), x(), x()), "module 'a:x' is also defined in 'src/x.cppm'");
    test::equal(error(unit(1, library, "", "z")), "the library of package 'a' must be the module 'a'");
    test::equal(error(unit(1, partition, "", "b:x")), "this file must be a partition of the module 'a'");
    test::equal(error(unit(1, implementation, "", "", {"b"})), "this file must belong to the module 'a'");
    test::equal(error(unit(1, program, "", "m")), "src/main.cpp cannot define a module");
    test::equal(error(unit(1, test, "", "m")), "tests and examples cannot define a module");
    test::equal(error(b(), unit(1, program, "", "", {"b", "c"})),
                "module 'c' is imported, but is not in [dependencies]");
    test::equal(error(unit(0, library, "", "b", {"a"})),
                "module 'a' is imported, but is not in [dependencies]");
}};

static test::Case lines{"find_line", [] {
    Str text = "module;\nexport module a;\n  import b:x;\nexport import  b ;\nimport :p;\n";
    test::equal(find_line(text, "module", ""), 2);
    test::equal(find_line(text, "import", "b"), 4);
    test::equal(find_line(text, "import", ":p"), 5);
    test::equal(find_line(text, "import", "c"), 0);
    test::equal(find_line("import bb;\nimport b;", "import", "b"), 2);
    test::equal(find_line("import b.c;\nimport b : x;\nimport b // why\n;", "import", "b"), 3);
    test::equal(find_line("// import b;\nimporting b;\n\texport\timport\tb;\r\n", "import", "b"), 3);
    test::equal(find_line("modules m;\nmodule", "module", ""), 2);
}};

static test::Case sorting{"sort_units", [] {
    using enum SourceKind;
    auto make = [](std::initializer_list<Str> imports_of_y) {
        return Vec<Unit>::of(unit(0, library, "a", "a", {"a:x", "a:y"}), unit(0, program, "m", "", {"a"}),
                             unit(0, partition, "x", "a:x", {"a:y"}), unit(0, partition, "y", "a:y", imports_of_y));
    };
    auto sorted = *sort_units(make({}), "/w");
    String order;
    for (const Unit& u : sorted)
        order.append(u.path);
    test::equal(order, "yxam");
    test::check(sorted[2].dependencies == Vec<usize>{1, 0});

    auto cycle = sort_units(make({"a:x"}), "/w");
    test::equal(cycle.error().message, "modules import each other: a:x -> a:y -> a:x");
    test::equal(cycle.error().file, "/w/x");
}};

static test::Case results{"name_results", [] {
    using enum SourceKind;
    auto names = [](Str compiler, Str b_hash) {
        auto units = Vec<Unit>::of(unit(0, library, "../b/src/lib.cppm", ""),
                                   unit(1, implementation, "src/x/i.cpp", ""), unit(1, program, "src/main.cpp", ""));
        units[0].hash = String(b_hash);
        units[2].dependencies.push(0);
        name_results(two_packages(), units, compiler);
        return units;
    };
    auto first = names("clang", "1"), edited = names("clang", "2"), other = names("gcc", "1");
    test::check(text::starts_with(first[0].result, "b/lib-"));
    test::check(text::starts_with(first[1].result, "a/i-") && first[1].result.size() == 4 + 16);
    test::not_equal(first[0].result, edited[0].result);
    test::equal(first[1].result, edited[1].result);
    test::not_equal(first[2].result, edited[2].result);
    for (usize i = 0; i < 3; i++)
        test::not_equal(first[i].result, other[i].result);
}};
