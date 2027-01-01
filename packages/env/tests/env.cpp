import core;
import env;
import test;
import text;

using core::Str;

static test::Case variables{"environment variables", [] {
    test::check(env::variable("PATH")->size() > 0);
    test::check(!env::variable("NO_SUCH_VARIABLE") && !env::variable("PAT"));
    core::usize count = 0;
    for (auto [name, value] : env::variables()) {
        count++;
        test::check(!text::contains(name, "="));
        if (name == "PATH")
            test::equal(value, *env::variable("PATH"));
    }
    test::check(count > 0);
}};

static test::Case directories{"directories", [] {
    test::check(text::ends_with(*env::current_directory(), "/env"));
    test::check(text::starts_with(env::temporary_directory(), "/"));
    test::equal(*env::home_directory(), *env::variable("HOME"));
}};

static test::Case arguments{"arguments", [] {
    test::check(text::ends_with(env::program_name(), "env-tests"));
    core::usize count = 0;
    for (Str argument : env::arguments())
        test::equal(argument, env::arguments()[count++]);
    test::equal(count, env::arguments().size());
    test::panics([] { (void)env::arguments()[1000]; }, "index 1000");
}};
