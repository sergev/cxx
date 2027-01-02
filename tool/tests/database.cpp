import core;
import cxx;
import fs;
import json;
import test;
import text;

using namespace cxx;

static Plan plan_with(Str path, Str result) {
    Plan plan{.directory = String("build/debug")};
    Unit library{.path = String("src/lib.cppm")};
    library.module.provides = String("a");
    library.result = String("a/lib-1");
    plan.units.push(core::move(library));
    Unit other{.path = String(path)};
    other.dependencies.push(0);
    other.result = String(result);
    plan.units.push(core::move(other));
    return plan;
}

// The arguments for a file, or "" if it is not in the text.
static String arguments_of(Str database, Str file) {
    auto root = json::parse(database);
    test::check(bool(root));
    String result;
    for (const json::Value& entry : root->items)
        if (entry.find("file")->string == file)
            for (const json::Value& argument : entry.find("arguments")->items)
                result.append(text::concat(argument.string, " "));
    return result;
}

static test::Case database{"generate_database", [] {
    auto directory = fs::TemporaryDirectory::create();
    Str root = directory->path();
    test::check(bool(os::make_directories(fs::join(root, "build/debug/obj/a"))));
    test::check(bool(os::make_directories(fs::join(root, "src"))));
    String module_file = fs::join(root, "build/debug/obj/a/lib-1.pcm");
    test::check(bool(os::write_file(module_file, "")));
    for (Str file : {Str("src/main.cpp"), Str("src/t \"1\".cpp")})
        test::check(bool(os::write_file(fs::join(root, file), "")));

    Toolchain toolchain{.clang = String("/llvm/clang++")};
    String first = generate_database(plan_with("src/t \"1\".cpp", "a/t-1"), toolchain, root, "");
    String t = arguments_of(first, "src/t \"1\".cpp");
    test::check(text::starts_with(t, "/llvm/clang++ "));
    test::check(text::contains(t, " -fmodule-file=a=build/debug/obj/a/lib-1.pcm "));

    // A file that is not in this build stays. Nothing changes the second time.
    Plan plan = plan_with("src/main.cpp", "a/main-1");
    String second = generate_database(plan, toolchain, root, first);
    test::equal(arguments_of(second, "src/t \"1\".cpp"), t);
    test::check(!arguments_of(second, "src/main.cpp").is_empty());
    test::equal(generate_database(plan, toolchain, root, second), second);

    // The new module could not be compiled: the others keep the old one.
    plan.units[0].result = String("a/lib-2");
    String failed = generate_database(plan, toolchain, root, second);
    test::equal(arguments_of(failed, "src/main.cpp"), arguments_of(second, "src/main.cpp"));

    // The old one is gone: now only what is in the plan is useful.
    test::check(bool(os::remove_file(module_file)));
    String last = generate_database(plan, toolchain, root, failed);
    test::check(text::contains(arguments_of(last, "src/main.cpp"), "a/lib-2.pcm"));
    test::equal(arguments_of(last, "src/t \"1\".cpp"), "");

    String fresh = generate_database(plan, toolchain, root, "nonsense");
    test::check(!arguments_of(fresh, "src/lib.cppm").is_empty());
}};
