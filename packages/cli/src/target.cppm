// Where the values of options and arguments go.
export module cli:target;

import core;
import alloc;
import collections;
import fmt;
import text;
import :error;

namespace cli {

using collections::Vec;
using core::Option;

template <class T> inline constexpr bool is_option = false;
template <class T> inline constexpr bool is_option<Option<T>> = true;
template <class T> inline constexpr bool is_vec = false;
template <class T> inline constexpr bool is_vec<Vec<T>> = true;

// Such as time::Date.
template <class T>
concept HasParse = requires(Str text) {
    { *T::parse(text) } -> core::ConvertibleTo<T>;
    { T::parse(text).error().message() } -> core::ConvertibleTo<Str>;
};

template <class T>
concept Value = ((core::Integer<T> || core::Float<T>) && !core::Same<T, bool>) ||
                core::Same<T, String> || core::Same<T, Str> || HasParse<T>;

// An error says what is wrong with a value, such as "not a number".
using Taken = core::Result<void, String>;

// Passes the value to a function.
template <Value T, class Use> Taken read(Str text, Use use) {
    if constexpr (core::Same<T, String> || core::Same<T, Str>) {
        use(T(text));
    } else if constexpr (HasParse<T>) {
        auto value = T::parse(text);
        if (!value)
            return String(value.error().message());
        use(*core::move(value));
    } else {
        auto value = text::parse<T>(text);
        if (!value) {
            if constexpr (core::Integer<T>)
                if (value.error().kind == text::ParseErrorKind::out_of_range)
                    return fmt::format("not a number from {} to {}", core::min_of<T>,
                                       core::max_of<T>);
            return String("not a number");
        }
        use(*value);
    }
    return {};
}

// Takes what the user has written. For a flag, this is "".
class Handler {
public:
    virtual ~Handler() = default;
    virtual Taken take(Str text) = 0;

    bool takes_many = false;
    String choices;   // "a, b or c"
    String standard;  // the value without the option, or ""
};

template <class T> String standard_of(const T& value) {
    if constexpr (fmt::Formattable<T>)
        return fmt::format("{}", value);
    else
        return String();
}

template <class T> class ValueHandler : public Handler {
public:
    explicit ValueHandler(T& target) : target_(target) {
        if constexpr (is_vec<T>)
            takes_many = true;
        else if constexpr (!is_option<T>)
            standard = standard_of(target);
    }
    Taken take(Str text) override {
        if constexpr (is_vec<T>)
            return read<core::Plain<decltype(*target_.data())>>(
                text, [&](auto&& value) { target_.push(core::move(value)); });
        else if constexpr (is_option<T>)
            return read<core::Plain<typename T::Value>>(
                text, [&](auto&& value) { target_ = core::move(value); });
        else
            return read<T>(text, [&](auto&& value) { target_ = core::move(value); });
    }

private:
    T& target_;
};

template <class T> class FlagHandler : public Handler {
public:
    explicit FlagHandler(T& target) : target_(target) {}
    Taken take(Str) override {
        if constexpr (core::Same<T, bool>)
            target_ = true;
        else if (target_ < core::max_of<T>)
            target_++;
        return {};
    }

private:
    T& target_;
};

template <class F> class FunctionHandler : public Handler {
public:
    explicit FunctionHandler(F function) : function_(core::move(function)) { takes_many = true; }
    Taken take(Str text) override {
        if constexpr (requires { function_(text); }) {
            return function_(text);
        } else {
            function_();
            return {};
        }
    }

private:
    F function_;
};

}  // namespace cli

export namespace cli {

// A number with limits; see `between`.
template <class T> struct Between {
    T& target;
    T least, most;
};

// Accepts only numbers from `least` to `most`:
//
//     parser.option("-j, --threads <n>", cli::between(threads, 1, 100), "How many files at once");
template <class T>
    requires((core::Integer<T> || core::Float<T>) && !core::Same<T, bool>)
Between<T> between(T& target, core::Identity<T> least, core::Identity<T> most) {
    return {target, least, most};
}

template <class T> struct Choice {
    Str name;
    T value;
};

// One of several names; see `choice`.
template <class T> struct Choices {
    T& target;
    collections::Vec<Choice<T>> choices;
};

// Accepts only these names, and stores what belongs to them:
//
//     parser.option("--color <when>", cli::choice(color, {{"always", true}, {"never", false}}),
//                   "Whether to use colors");
template <class T>
Choices<T> choice(T& target, std::initializer_list<Choice<core::Identity<T>>> choices) {
    Choices<T> result{target, {}};
    for (const Choice<T>& choice : choices)
        result.choices.push({choice.name, core::clone(choice.value)});
    return result;
}

}  // namespace cli

namespace cli {

template <class T> class BetweenHandler : public Handler {
public:
    explicit BetweenHandler(const Between<T>& between) : between_(between) {
        // Something else has a special meaning, which the program can explain.
        if (is_good(between.target))
            standard = standard_of(between.target);
    }
    Taken take(Str text) override {
        auto value = text::parse<T>(text);
        if (!value || !is_good(*value))
            return fmt::format("not a number from {} to {}", between_.least, between_.most);
        between_.target = *value;
        return {};
    }

private:
    bool is_good(T value) const { return value >= between_.least && value <= between_.most; }
    Between<T> between_;
};

template <class T> class ChoiceHandler : public Handler {
public:
    explicit ChoiceHandler(Choices<T> choices) : choices_(core::move(choices)) {
        const usize size = choices_.choices.size();
        for (usize i = 0; i < size; i++) {
            const Choice<T>& choice = choices_.choices[i];
            this->choices.append(i == 0 ? Str() : i + 1 == size ? Str(" or ") : Str(", "));
            this->choices.append(choice.name);
            if (standard.is_empty() && choice.value == choices_.target)
                standard = String(choice.name);
        }
    }
    Taken take(Str text) override {
        for (const Choice<T>& choice : choices_.choices)
            if (choice.name == text) {
                choices_.target = core::clone(choice.value);
                return {};
            }
        return text::concat("not ", this->choices);
    }

private:
    Choices<T> choices_;
};

using HandlerBox = alloc::Box<Handler>;

template <class T> inline constexpr bool is_target = false;
template <Value T> inline constexpr bool is_target<T> = true;
template <Value T> inline constexpr bool is_target<Option<T>> = true;
template <Value T> inline constexpr bool is_target<Vec<T>> = true;

template <class F>
concept TakesValue = requires(F& function, Str text) {
    { function(text) } -> core::ConvertibleTo<Taken>;
};

template <class T> HandlerBox make_handler(T& target) {
    if constexpr (TakesValue<T>) {
        return alloc::Box<FunctionHandler<T>>::make(core::move(target));
    } else {
        static_assert(is_target<T>, "a value can go to a number, a String, a type with `parse`, an "
                                    "Option or a Vec of these, or to a function that takes a Str "
                                    "and returns core::Result<void, text::String>");
        return alloc::Box<ValueHandler<T>>::make(target);
    }
}
template <class T> HandlerBox make_handler(Between<T>& between) {
    return alloc::Box<BetweenHandler<T>>::make(between);
}
template <class T> HandlerBox make_handler(Choices<T>& choices) {
    return alloc::Box<ChoiceHandler<T>>::make(core::move(choices));
}

template <class T> HandlerBox make_flag_handler(T& target) {
    if constexpr (requires { target(); }) {
        return alloc::Box<FunctionHandler<T>>::make(core::move(target));
    } else {
        static_assert(core::Same<T, bool> || core::Integer<T>,
                      "a flag can set a bool, count in an integer, or call a function");
        return alloc::Box<FlagHandler<T>>::make(target);
    }
}

}  // namespace cli
