// Text that can grow.
export module text:string;

import core;
import :utf8;

export namespace text {

using core::Location;

// Bytes that are not valid UTF-8.
struct InvalidUtf8 {
    usize position;  // of the first wrong byte
    Str message() const { return "the text is not valid UTF-8"; }
    friend bool operator==(const InvalidUtf8&, const InvalidUtf8&) = default;
};

// UTF-8 text on the heap. Converts to Str, which stays valid until the String is changed or
// destroyed. Copying is explicit, with `clone()`. All functions that add text panic if there
// is no memory.
class [[nodiscard]] String {
public:
    String() = default;
    explicit String(Str text) { append(text); }
    String(String&& other)
        : data_(core::exchange(other.data_, nullptr)),
          size_(core::exchange(other.size_, 0)),
          capacity_(core::exchange(other.capacity_, 0)) {}
    String& operator=(String&& other);
    ~String();

    // Checks that the bytes are UTF-8.
    static core::Result<String, InvalidUtf8> from_utf8(core::Span<const core::u8> bytes);
    // Puts the replacement character in the place of each wrong byte. For text from other
    // programs that someone only wants to read.
    static String from_utf8_lossy(core::Span<const core::u8> bytes);

    String clone() const { return String(as_str()); }

    inline Str as_str() const { return {data_, size_}; }
    inline operator Str() const { return as_str(); }
    inline usize size() const { return size_; }
    inline bool is_empty() const { return size_ == 0; }
    // How much fits without getting more memory.
    inline usize capacity() const { return capacity_; }

    inline char operator[](usize index, Location at = Location::here()) const {
        return as_str()[index, at];
    }
    inline Str slice(usize start, usize end, Location at = Location::here()) const {
        return as_str().slice(start, end, at);
    }

    // `text` may be a part of this String.
    void append(Str text);
    // Appends a character. Panics if it is not a Unicode character.
    void push(char32_t character, Location at = Location::here());
    // Appends an ASCII character. Panics if it is not one.
    void push(char character, Location at = Location::here());
    // Inserts before the byte at `position`, which must be the start of a character.
    void insert(usize position, Str text, Location at = Location::here());

    // Removes everything from byte `size` on. It must be the start of a character or the end.
    void truncate(usize size, Location at = Location::here());
    // Removes everything, but keeps the memory.
    void clear() { size_ = 0; }
    // Makes sure that `additional` more bytes fit without getting more memory.
    void reserve(usize additional);

    friend bool operator==(const String& a, const String& b) { return a.as_str() == b.as_str(); }
    friend bool operator==(const String& a, Str b) { return a.as_str() == b; }
    friend core::Ordering operator<=>(const String& a, const String& b) {
        return a.as_str() <=> b.as_str();
    }
    friend core::Ordering operator<=>(const String& a, Str b) { return a.as_str() <=> b; }

private:
    void check_boundary(usize position, Location at) const;

    char* data_ = nullptr;
    usize size_ = 0;
    usize capacity_ = 0;
};

// Several pieces in one String.
template <class... Parts> requires(core::ConvertibleTo<const Parts&, Str> && ...)
String concat(const Parts&... parts) {
    String result;
    result.reserve((usize(0) + ... + static_cast<Str>(parts).size()));
    (result.append(parts), ...);
    return result;
}

// All texts of a range in one String: join(names, ", ") gives "a, b, c".
template <class R> requires(!core::ConvertibleTo<R&, Str>)
String join(R&& parts, Str separator) {
    String result;
    bool is_first = true;
    for (const auto& part : parts) {
        if (!is_first)
            result.append(separator);
        is_first = false;
        result.append(part);
    }
    return result;
}

// The text so many times, one after the other.
String repeat(Str text, usize count);

// With small or capital letters instead of the others. Changes only the letters of ASCII: for all
// languages this would need large tables, and would depend on the language.
String to_ascii_lower(Str text);
String to_ascii_upper(Str text);

// Two small hexadecimal digits for each byte.
String to_hex(core::Span<const core::u8> bytes);

}  // namespace text
