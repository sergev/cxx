// Handling secrets with care.
export module crypto:secret;

import core;

export namespace crypto {

using core::Span, core::Str, core::u32, core::u64, core::u8, core::usize;

// Overwrites a secret that is not needed any more. The compiler would leave out an ordinary
// assignment before the end of a variable.
inline void erase(void* data, usize size) {
    if (size == 0)
        return;
    __builtin_memset(data, 0, size);
    asm volatile("" : : "r"(data) : "memory");
}
inline void erase(Span<u8> data) { erase(data.data(), data.size()); }

// Whether two values are the same. The time depends only on their sizes, and does not tell where
// they differ.
inline bool is_same_secret(Span<const u8> a, Span<const u8> b) {
    if (a.size() != b.size())
        return false;
    u8 difference = 0;
    for (usize i = 0; i < a.size(); i++) {
        difference |= a.data()[i] ^ b.data()[i];
        asm("" : "+r"(difference));
    }
    return difference == 0;
}

// Fixed space for a secret of changing size. Erases it in the end.
template <usize limit>
class Secret {
public:
    Secret() = default;
    explicit Secret(Span<const u8> data) { assign(data); }
    Secret(const Secret&) = default;
    Secret& operator=(const Secret&) = default;
    ~Secret() { erase(bytes_, limit); }

    void assign(Span<const u8> data) {
        __builtin_memmove(resize(data.size()).data(), data.data(), data.size());
    }
    // Makes room, and returns it. Panics if it is too much.
    Span<u8> resize(usize size) {
        core::check(size <= limit, "the secret is too long");
        size_ = size;
        return {bytes_, size};
    }
    Span<const u8> bytes() const { return {bytes_, size_}; }
    usize size() const { return size_; }

private:
    u8 bytes_[limit] = {};
    usize size_ = 0;
};

}  // namespace crypto
