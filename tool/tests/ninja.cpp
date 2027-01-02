import core;
import cxx;
import test;
import text;

using namespace cxx;

static test::Case file{"generate_ninja", [] {
    Toolchain toolchain{.clang = String("/llvm/clang++"), .sdk = String("/sdk")};
    auto unit = [](SourceKind kind, Str path, Str provides, Str import, Vec<usize> dependencies, Str result) {
        Unit unit{.kind = kind, .path = String(path)};
        unit.module = {String(provides), import.is_empty() ? Vec<String>() : strings({import})};
        unit.dependencies = core::move(dependencies);
        unit.result = String(result);
        return unit;
    };
    Plan plan{.directory = String("build/debug"), .program = String("build/debug/a")};
    plan.units.push(unit(SourceKind::library, "../b/src/lib.cppm", "b", "", {}, "b/lib-1"));
    plan.units.push(unit(SourceKind::partition, "src/x y.cppm", "a:x", "b", {0}, "a/x y-2"));
    plan.units.push(unit(SourceKind::library, "src/lib.cppm", "a", "a:x", {1}, "a/lib-3"));
    plan.units.push(unit(SourceKind::program, "src/$m.cpp", "", "a", {2}, "a/m-4"));
    String text = generate_ninja(plan, toolchain);
    auto contains = [&](const auto&... parts) { return text::contains(text, text::concat(parts...)); };

    String bo = object_path(plan, plan.units[0]), bm = module_path(plan, plan.units[0]),
           am = module_path(plan, plan.units[2]);
    test::equal(bo, "build/debug/obj/b/lib-1.o");
    test::check(contains("builddir = build/debug\n"));
    test::check(contains("build ", bo, " | ", bm, ": run || ../b/src/lib.cppm\n"));
    test::check(contains(": run | ", bm, " || src/x$ y.cppm\n"));
    test::check(contains("  command = /llvm/clang++ @$out.rsp\n"));
    test::check(contains("-c src/x\\ y.cppm"));
    test::check(contains("-c src/\\$$m.cpp"));
    // main.cpp imports only `a`, but needs the modules behind it
    test::check(contains("-fmodule-file=b=", bm, " -fmodule-file=a:x="));
    test::check(contains("-fmodule-file=a=", am, " -c src/\\$$m.cpp"));
    test::check(contains("build build/debug/a: run ", bo));
    test::check(contains(" -O0 -g "));

    // Shared results are somewhere else, and are only used if they are there.
    plan.units[0].place = String("/w/b/build/debug/obj");
    plan.units[0].path_flags = strings({"-DP"});
    text = generate_ninja(plan, toolchain);
    test::check(contains("build /w/b/build/debug/obj/b/lib-1.o | /w/b/build/debug/obj/b/lib-1.pcm: run"));
    test::check(contains(" -DP "));
    plan.units[0].is_done = true;
    text = generate_ninja(plan, toolchain);
    test::check(!contains("build /w/b/"));
    test::check(contains("-fmodule-file=b=/w/b/build/debug/obj/b/lib-1.pcm "));
    test::check(contains("build build/debug/a: run /w/b/build/debug/obj/b/lib-1.o "));
    plan.units[0].place = String();
    plan.units[0].is_done = false;

    toolchain.clang = String("/my 'own'/$c");
    test::check(text::contains(generate_ninja(plan, toolchain),
                               "  command = '/my '\\''own'\\''/$$c' @$out.rsp\n"));

    plan.program = String();
    plan.profile = {3, false};
    plan.flags = strings({"-DA='$x'"});
    text = generate_ninja(plan, toolchain);
    test::check(!contains("Linking"));
    test::check(contains(" -O3 ") && !contains(" -g "));
    test::check(contains(" -DA=\\'\\$$x\\' "));

    plan.only_checks = true;
    toolchain.version = String("clang version 23.1.8");
    text = generate_ninja(plan, toolchain);
    test::check(contains("build ", bm, ": run || ../b/src/lib.cppm\n"));
    test::check(contains(" --precompile-reduced-bmi ../b/src/lib.cppm -o ", bm, "\n"));
    test::check(contains("build ", object_path(plan, plan.units[3]), ": look | "));
    test::check(contains(" -fsyntax-only src/\\$$m.cpp\n"));
    test::check(contains("text = Checking ") && !contains("text = Compiling "));
    toolchain.version = String("clang version 21.1.8");
    test::check(text::contains(generate_ninja(plan, toolchain), " --precompile ../b/src/lib.cppm "));
}};
