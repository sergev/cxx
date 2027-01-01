// Formatting.
export module fmt:format;

import core;
import text;
import :spec;

export namespace fmt {

using text::String;

// Where formatted text goes.
struct Sink {
    void* target;
    void (*write)(void* target, Str text);
};

// Appends to a String.
inline Sink sink_for(String& string) {
    return {&string, [](void* target, Str text) { static_cast<String*>(target)->append(text); }};
}

template <class... Args> class Format;

// Receives the text of one argument. This is what `format_to` functions write to.
class Formatter {
public:
    Formatter(Sink sink, const Spec& spec) : sink_(sink), spec_(spec) {}

    inline void write(Str text) { sink_.write(sink_.target, text); }
    template <class... Args>
    void print(Format<core::Identity<Args>...> format, const Args&... args);

    // Writes text with the fill characters that the options ask for.
    void write_padded(Str text, Align normal_align = Align::left);
    inline const Spec& spec() const { return spec_; }

private:
    void fill(usize count);

    Sink sink_;
    Spec spec_;
};

}  // namespace fmt

// The basic types.
void write_value(fmt::Formatter& out, core::Str value);
void write_value(fmt::Formatter& out, char32_t value);
void write_value(fmt::Formatter& out, bool value);
void write_value(fmt::Formatter& out, core::f32 value);
void write_value(fmt::Formatter& out, core::f64 value);
void write_value(fmt::Formatter& out, const void* value);
void write_integer(fmt::Formatter& out, core::u128 magnitude, bool negative);

template <class T> concept HasFormatTo =
    requires(fmt::Formatter& out, const T& value) { format_to(out, value); };
// An error that describes itself.
template <class T> concept HasMessage =
    requires(const T& value) { { value.message() } -> core::Same<core::Str>; };
template <class T> concept TextLike = core::ConvertibleTo<const T&, core::Str>;
template <class T> concept Address =
    core::Same<T, decltype(nullptr)> ||
    (core::Pointer<T> && !core::Character<__remove_pointer(T)>);  // that would be text from C

template <class T> inline constexpr bool is_option = false;
template <class T> inline constexpr bool is_option<core::Option<T>> = true;

// Arrays, Vec, Span and everything else whose elements are next to each other, but not text.
template <class T> concept ListLike =
    !HasFormatTo<T> && !HasMessage<T> && !TextLike<T> && requires(const T& list) { core::Span(list); };
template <class T> using ElementOf =
    core::Plain<typename decltype(core::Span(core::declared<const T&>()))::Value>;

// Types that can be formatted. An Option can if its value can, and a list if its elements can.
template <class T> consteval bool can_format() {
    if constexpr (HasFormatTo<T> || HasMessage<T>)
        return true;
    else if constexpr (is_option<T>)
        return can_format<core::Plain<typename T::Value>>();
    else if constexpr (ListLike<T>)
        return can_format<ElementOf<T>>();
    else
        return TextLike<T> || core::Bool<T> || core::Character<T> || core::Number<T> || Address<T> ||
               core::Same<T, core::None>;
}
template <class T> inline constexpr bool is_formattable = can_format<T>();

template <class T> consteval Category category_of() {
    if constexpr (HasFormatTo<T> || HasMessage<T> || is_option<T> || ListLike<T> ||
                  core::Same<T, core::None>)
        return Category::custom;
    else if constexpr (TextLike<T>)
        return Category::text;
    else if constexpr (core::Bool<T>)
        return Category::boolean;
    else if constexpr (core::Character<T>)
        return Category::character;
    else if constexpr (core::Integer<T>)
        return Category::integer;
    else if constexpr (core::Float<T>)
        return Category::real;
    else
        return Category::pointer;
}

template <class T> void write_any(fmt::Formatter& out, const T& value) {
    if constexpr (HasFormatTo<T> || ListLike<T>) {
        if (out.spec().width > 0) {
            // Only the whole text can be aligned, so collect it first.
            text::String text;
            fmt::Formatter inner(fmt::sink_for(text), {});
            write_any(inner, value);
            out.write_padded(text);
        } else if constexpr (HasFormatTo<T>) {
            format_to(out, value);
        } else {
            core::Str separator = "[";
            for (const auto& element : core::Span(value)) {
                out.write(separator);
                write_any(out, element);
                separator = ", ";
            }
            out.write(separator.size() == 1 ? core::Str("[]") : core::Str("]"));
        }
    } else if constexpr (HasMessage<T>) {
        out.write_padded(value.message());
    } else if constexpr (is_option<T>) {
        if (value)
            write_any(out, *value);
        else
            out.write_padded("none");
    } else if constexpr (core::Same<T, core::None>) {
        out.write_padded("none");
    } else if constexpr (TextLike<T>) {
        write_value(out, static_cast<core::Str>(value));
    } else if constexpr (core::Character<T>) {
        write_value(out, static_cast<char32_t>(static_cast<core::MakeUnsigned<T>>(value)));
    } else if constexpr (core::Integer<T>) {
        bool negative = value < 0;
        auto wide = static_cast<core::u128>(value);
        write_integer(out, negative ? -wide : wide, negative);
    } else {
        write_value(out, value);  // bool, a floating-point number or a pointer
    }
}

// An argument whose type the code behind it does not know.
struct Argument {
    const void* value;
    void (*write)(fmt::Formatter& out, const void* value);
    Category category;
    core::u32 (*width)(const void* value);  // the value as a width, if it is an integer
};

template <class T> Argument make_argument(const T& value) {
    return {__builtin_addressof(value),
            [](fmt::Formatter& out, const void* p) { write_any(out, *static_cast<const T*>(p)); },
            category_of<T>(),
            [](const void* p) -> core::u32 {
                if constexpr (category_of<T>() == Category::integer) {
                    const T& width = *static_cast<const T*>(p);
                    return width < 0 ? 0 : static_cast<core::u32>(core::min(core::u128(width), core::u128(1) << 30));
                }
                return 0;
            }};
}

void format_arguments(fmt::Sink sink, core::Str format, core::Span<const Argument> arguments);

// Not constexpr, so a call while the compiler checks a format text is an error. It happens in
// another function because the compiler shows the arguments of that one: the message.
void not_a_constant();
constexpr void wrong_format([[maybe_unused]] const char* message) { not_a_constant(); }

export namespace fmt {

// A number of bytes for people: "999 bytes", "1.5 KB" or "20.0 MB". A KB is 1000 bytes.
struct ByteCount {
    core::u64 count;
};
void format_to(Formatter& out, const ByteCount& bytes);

template <class T> concept Formattable = is_formattable<core::RemoveConst<T>>;

// A text with `{}` for arguments of these types. Converts from a literal, and checks it.
template <class... Args>
class Format {
public:
    template <usize n>
    consteval Format(const char (&literal)[n]) : text_(literal) {
        constexpr Category categories[] = {category_of<Args>()..., Category::custom};
        usize used = 0;
        for (usize i = 0; i < text_.size();) {
            char c = literal[i++];
            if (c != '{' && c != '}')
                continue;
            if (literal[i] == c) {
                i++;
            } else if (c == '}') {
                wrong_format("'}' has no opening '{'; write '}}' for a single brace");
            } else if (used == sizeof...(Args)) {
                wrong_format("there are more '{}' than arguments");
            } else {
                ParsedSpec parsed = parse_spec(text_, i, categories[used++]);
                if (parsed.error)
                    wrong_format(parsed.error);
                if (parsed.has_width_argument) {
                    if (used == sizeof...(Args))
                        wrong_format("the argument for the width is missing");
                    if (categories[used++] != Category::integer)
                        wrong_format("the width must be an integer");
                }
                i = parsed.end;
            }
        }
        if (used != sizeof...(Args))
            wrong_format("there are more arguments than '{}'");
    }

    constexpr Str text() const { return text_; }

private:
    Str text_;
};

// Writes the formatted text piece by piece, without using the heap.
template <Formattable... Args>
void write(Sink sink, Format<core::Identity<Args>...> format, const Args&... args) {
    const Argument arguments[] = {make_argument(args)..., Argument{}};
    format_arguments(sink, format.text(), {arguments, sizeof...(Args)});
}

// Appends to a String.
template <Formattable... Args>
void append(String& string, Format<core::Identity<Args>...> format, const Args&... args) {
    write(sink_for(string), format, args...);
}

// Returns a new String.
template <Formattable... Args>
String format(Format<core::Identity<Args>...> format, const Args&... args) {
    String result;
    write(sink_for(result), format, args...);
    return result;
}

template <class... Args>
void Formatter::print(Format<core::Identity<Args>...> format, const Args&... args) {
    fmt::write(sink_, format, args...);
}

}  // namespace fmt
