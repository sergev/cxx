// Package `env`: what the program gets from whoever starts it.
//
//     for (Str argument : env::arguments()) ...
//     Str editor = env::variable("EDITOR").value_or("vi");
//
// The system does not promise that these texts are UTF-8. They are passed on as they are; check
// them with `text::String::from_utf8` if it matters.
//
// A program cannot change its own environment, because other threads may be reading it. The
// package `process` sets variables for the programs that it starts.
export module env;

import core;
import sys;
import text;

export namespace env {

using core::Location, core::Option, core::Str, core::usize;

// What the program was compiled for: if (env::system == env::System::macos) ...
using sys::System, sys::system, sys::Processor, sys::processor;

// The arguments without the name of the program.
class Arguments {
public:
    class Iterator {
    public:
        constexpr explicit Iterator(usize index) : index_(index) {}
        Str operator*() const { return sys::argument(index_ + 1); }
        constexpr Iterator& operator++() {
            index_++;
            return *this;
        }
        friend constexpr bool operator==(Iterator, Iterator) = default;

    private:
        usize index_;
    };

    // A program may even be started without a name.
    usize size() const { return core::max(sys::argument_count(), 1) - 1; }
    bool is_empty() const { return size() == 0; }
    Str operator[](usize index, Location at = Location::here()) const {
        if (index >= size())
            core::panic_index(index, size(), at);
        return sys::argument(index + 1);
    }
    Iterator begin() const { return Iterator(0); }
    Iterator end() const { return Iterator(size()); }
};
inline Arguments arguments() { return {}; }

// The name under which the program was started. This is not always where its file is.
Str program_name();

struct Variable {
    Str name, value;
};

// All environment variables, for use in a range-for.
class Variables {
public:
    class Iterator {
    public:
        explicit Iterator(Option<Str> entry) : entry_(entry) {}
        Variable operator*() const;
        Iterator& operator++() {
            entry_ = sys::environment_entry(++index_);
            return *this;
        }
        friend bool operator==(const Iterator& a, const Iterator& b) {
            return bool(a.entry_) == bool(b.entry_);  // only used to compare with end()
        }

    private:
        usize index_ = 0;
        Option<Str> entry_;
    };

    Iterator begin() const { return Iterator(sys::environment_entry(0)); }
    Iterator end() const { return Iterator(core::none); }
};
inline Variables variables() { return {}; }

// The value of one variable, if it is set. The value may be empty.
Option<Str> variable(Str name);

// The user's own directory, from the variable HOME.
Option<Str> home_directory();
// Where temporary files belong: the variable TMPDIR, or else /tmp.
Str temporary_directory();
// The directory where relative paths start. Fails if it was removed in the meantime.
sys::Result<text::String> current_directory();

}  // namespace env
