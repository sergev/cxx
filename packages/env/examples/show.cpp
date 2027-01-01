// Prints the value of each variable that is named as an argument, or else some usual ones.
//
//     cxx run --example show -- HOME EDITOR
import core;
import env;
import io;

static void show(core::Str name) {
    if (auto value = env::variable(name))
        io::println("{} = {}", name, *value);
    else
        io::println("{} is not set", name);
}

int main() {
    for (core::Str name : env::arguments())
        show(name);
    if (env::arguments().is_empty())
        for (core::Str name : {core::Str("SHELL"), core::Str("LANG")})
            show(name);
}
