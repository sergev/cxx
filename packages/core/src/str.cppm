// Text that belongs to someone else.
export module core:str;

import :language;
import :types;
import :panic;

export namespace core {

// A view of UTF-8 text: a pointer and a size in bytes. It does not own the text, which must
// outlive it. There is no zero byte at the end.
class Str {
public:
    constexpr Str() = default;
    constexpr Str(const char* data, usize size) : data_(data), size_(size) {}

    // From a string literal.
    template <usize n>
    constexpr Str(const char (&literal)[n]) : data_(literal), size_(n - 1) {
        if (literal[n - 1] != '\0')
            panic(Str("the array is not a string literal", 33));
    }

    // `condition ? "a" : "bcd"` has this type, because the literals have different ones.
    template <class T> requires(Same<T, const char*> || Same<T, char*>)
    constexpr Str(const T&) =
        delete("write Str(\"...\") around one of the literals, or use Str::from_c for text from C");
    // From text that ends with a zero byte, as in C.
    static constexpr Str from_c(const char* text) { return {text, __builtin_strlen(text)}; }

    constexpr const char* data() const { return data_; }
    constexpr usize size() const { return size_; }
    constexpr bool is_empty() const { return size_ == 0; }

    // The byte at an index. Panics if it is out of range.
    constexpr char operator[](usize index, Location at = Location::here()) const {
        if (index >= size_)
            panic_index(index, size_, at);
        return data_[index];
    }

    // The part from byte `start` up to, but not including, `end`. Panics if out of range.
    constexpr Str slice(usize start, usize end, Location at = Location::here()) const {
        if (end > size_)
            panic_index(end, size_, at);
        if (start > end)
            panic_index(start, end, at);
        return {data_ + start, end - start};
    }
    constexpr Str slice_from(usize start, Location at = Location::here()) const {
        return slice(start, size_, at);
    }

    // The bytes, not the characters.
    constexpr const char* begin() const { return data_; }
    constexpr const char* end() const { return data_ + size_; }

    friend constexpr bool operator==(Str a, Str b) {
        return a.size_ == b.size_ && compare(a, b, a.size_) == 0;
    }
    // The order of the bytes, which is also the order of the character codes.
    friend constexpr Ordering operator<=>(Str a, Str b) {
        int difference = compare(a, b, min(a.size_, b.size_));
        return difference != 0 ? difference <=> 0 : a.size_ <=> b.size_;
    }

private:
    static constexpr int compare(Str a, Str b, usize size) {
        return size == 0 ? 0 : __builtin_memcmp(a.data_, b.data_, size);
    }

    const char* data_ = nullptr;
    usize size_ = 0;
};

constexpr void check(bool condition, const Str& message, Location at) {
    if (!condition)
        panic(message, at);
}

}  // namespace core
