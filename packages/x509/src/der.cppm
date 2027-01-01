// Reading DER (ITU-T X.690), the form of everything in a certificate.
export module x509:der;

import core;
import :error;

export namespace x509 {

// The first byte of a value.
namespace tag {
inline constexpr u8 boolean = 0x01, integer = 0x02, bit_string = 0x03, octet_string = 0x04,
                    null = 0x05, oid = 0x06, utf8_string = 0x0c, printable_string = 0x13,
                    utc_time = 0x17, generalized_time = 0x18, sequence = 0x30, set = 0x31;
// With a meaning that depends on the place.
constexpr u8 context(u8 number) { return 0x80 | number; }
constexpr u8 context_sequence(u8 number) { return 0xa0 | number; }

// Of alternative names
inline constexpr u8 dns_name = context(2), ip_address = context(7);
}  // namespace tag

struct DerValue {
    u8 tag;
    Span<const u8> content;
    Span<const u8> whole;  // with the tag and the size
};

// Takes one value after the other from some bytes. After a failure nothing was taken.
class DerReader {
public:
    explicit DerReader(Span<const u8> data) : rest_(data) {}

    bool is_empty() const { return rest_.is_empty(); }
    // Whether the next value has this tag.
    bool has(u8 tag) const { return !rest_.is_empty() && rest_[0] == tag; }

    // Any value. Nothing if the size is not in the shortest form, or larger than what is there.
    Option<DerValue> take();
    // The contents of a value with this tag.
    Option<Span<const u8>> take(u8 tag);
    Option<bool> take_boolean();
    // A number from 0 to 2^31 - 1.
    Option<u32> take_small_number();

private:
    Span<const u8> rest_;
};

}  // namespace x509
