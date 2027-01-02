// Nothing here is exported. The numbers of TLS, and reading and writing its messages.
export module tls:wire;

import core;
import collections;
import crypto;
import :error;

using collections::Vec;
using core::Option, core::Span, core::Str, core::u16, core::u32, core::u64, core::u8, core::usize;

enum class Content : u8 { change_cipher_spec = 20, alert = 21, handshake = 22, application = 23 };

enum class Message : u8 {
    hello_request = 0,
    client_hello = 1,
    server_hello = 2,
    new_session_ticket = 4,
    encrypted_extensions = 8,
    certificate = 11,
    server_key_exchange = 12,
    certificate_request = 13,
    server_hello_done = 14,
    certificate_verify = 15,
    client_key_exchange = 16,
    finished = 20,
    key_update = 24,
    message_hash = 254,
};

enum class Alert : u8 {
    close_notify = 0,
    unexpected_message = 10,
    bad_record_mac = 20,
    record_overflow = 22,
    handshake_failure = 40,
    bad_certificate = 42,
    unsupported_certificate = 43,
    certificate_expired = 45,
    illegal_parameter = 47,
    unknown_ca = 48,
    decode_error = 50,
    decrypt_error = 51,
    protocol_version = 70,
    user_canceled = 90,
    no_renegotiation = 100,
    missing_extension = 109,
    unsupported_extension = 110,
    no_application_protocol = 120,
};

enum class Extension : u16 {
    server_name = 0,
    supported_groups = 10,
    point_formats = 11,
    signature_algorithms = 13,
    protocols = 16,  // ALPN
    extended_master_secret = 23,
    pre_shared_key = 41,
    early_data = 42,
    supported_versions = 43,
    cookie = 44,
    key_share = 51,
    renegotiation_info = 0xff01,
};

constexpr u16 version_12 = 0x0303, version_13 = 0x0304;

// The random number of a request to start again (RFC 8446, section 4.1.3)
constexpr u8 retry_random[32] = {0xcf, 0x21, 0xad, 0x74, 0xe5, 0x9a, 0x61, 0x11,
                                 0xbe, 0x1d, 0x8c, 0x02, 0x1e, 0x65, 0xb8, 0x91,
                                 0xc2, 0xa2, 0x11, 0x16, 0x7a, 0xbb, 0x8c, 0x5e,
                                 0x07, 0x9e, 0x09, 0xe2, 0xc8, 0xa8, 0x33, 0x9c};

struct Suite {
    u16 number;
    bool is_13;
    bool is_rsa;  // for TLS 1.2: the kind of key in the certificate
    crypto::CipherKind cipher;
    crypto::HashKind hash;
};
// In the order in which we like them, except that the client hello begins with those of AES if the
// processor has instructions for it. Without them, ChaCha20 is the fastest.
constexpr Suite suites[] = {
    {0x1303, true, false, crypto::CipherKind::chacha20_poly1305, crypto::HashKind::sha256},
    {0x1301, true, false, crypto::CipherKind::aes_128_gcm, crypto::HashKind::sha256},
    {0x1302, true, false, crypto::CipherKind::aes_256_gcm, crypto::HashKind::sha384},
    {0xcca9, false, false, crypto::CipherKind::chacha20_poly1305, crypto::HashKind::sha256},
    {0xcca8, false, true, crypto::CipherKind::chacha20_poly1305, crypto::HashKind::sha256},
    {0xc02b, false, false, crypto::CipherKind::aes_128_gcm, crypto::HashKind::sha256},
    {0xc02f, false, true, crypto::CipherKind::aes_128_gcm, crypto::HashKind::sha256},
    {0xc02c, false, false, crypto::CipherKind::aes_256_gcm, crypto::HashKind::sha384},
    {0xc030, false, true, crypto::CipherKind::aes_256_gcm, crypto::HashKind::sha384},
};

struct NamedGroup {
    u16 number;
    crypto::Group group;
    bool is_only_13 = false;
    bool is_first = false;  // the first message has a key for it
};
// In the order in which we like them. X25519MLKEM768 is from draft-ietf-tls-ecdhe-mlkem. Nearly
// all servers without it know X25519, so with keys for both, a second attempt is rare.
constexpr NamedGroup groups[] = {
    {4588, crypto::Group::x25519_mlkem768, true, true},
    {29, crypto::Group::x25519, false, true},
    {23, crypto::Group::p256},
    {24, crypto::Group::p384},
};

struct SignatureScheme {
    u16 number;
    enum class Kind : u8 { ecdsa, pss, pkcs1 } kind;
    crypto::HashKind hash;
};
constexpr SignatureScheme schemes[] = {
    {0x0403, SignatureScheme::Kind::ecdsa, crypto::HashKind::sha256},
    {0x0503, SignatureScheme::Kind::ecdsa, crypto::HashKind::sha384},
    {0x0804, SignatureScheme::Kind::pss, crypto::HashKind::sha256},
    {0x0805, SignatureScheme::Kind::pss, crypto::HashKind::sha384},
    {0x0806, SignatureScheme::Kind::pss, crypto::HashKind::sha512},
    {0x0401, SignatureScheme::Kind::pkcs1, crypto::HashKind::sha256},
    {0x0501, SignatureScheme::Kind::pkcs1, crypto::HashKind::sha384},
    {0x0601, SignatureScheme::Kind::pkcs1, crypto::HashKind::sha512},
};

// The element with a number, if it is one of those that we offer.
template <class T, usize n>
const T* find_number(const T (&all)[n], u16 number) {
    for (const T& element : all)
        if (element.number == number)
            return &element;
    return nullptr;
}

// Takes values from the start of a message. After a failure everything is empty or 0, and `is_good`
// is false. So it is enough to ask once at the end, before the values are used.
class Input {
public:
    explicit Input(Span<const u8> data) : rest_(data) {}

    Span<const u8> bytes(usize size) {
        if (size > rest_.size()) {
            is_good_ = false;
            rest_ = {};
            return {};
        }
        auto result = rest_.slice(0, size);
        rest_ = rest_.slice_from(size);
        return result;
    }
    u32 number(usize size) {
        u32 result = 0;
        for (u8 byte : bytes(size))
            result = result << 8 | byte;
        return result;
    }
    u8 u8_() { return static_cast<u8>(number(1)); }
    u16 u16_() { return static_cast<u16>(number(2)); }
    // Bytes that come after their size, which has so many bytes itself.
    Span<const u8> block(usize size_of_size) { return bytes(number(size_of_size)); }

    Span<const u8> all() { return bytes(rest_.size()); }

    bool is_empty() const { return rest_.is_empty(); }
    bool is_good() const { return is_good_; }
    // Whether everything was right, and nothing is left.
    bool is_complete() const { return is_good_ && rest_.is_empty(); }

private:
    Span<const u8> rest_;
    bool is_good_ = true;
};

// Puts a message together.
class Output {
public:
    Output& number(u32 value, usize size) {
        for (usize i = size; i-- > 0;)
            data_.push(static_cast<u8>(value >> 8 * i));
        return *this;
    }
    Output& u8_(u8 value) { return number(value, 1); }
    Output& u16_(u16 value) { return number(value, 2); }
    Output& bytes(Span<const u8> bytes) {
        data_.append(bytes);
        return *this;
    }
    // Writes what the function writes, and before that its size.
    template <class F>
    Output& block(usize size_of_size, F&& function) {
        const usize start = data_.size();
        number(0, size_of_size);
        function();
        const usize size = data_.size() - start - size_of_size;
        core::check(size >> 8 * size_of_size == 0, "a part of a message is too long");
        for (usize i = 0; i < size_of_size; i++)
            data_[start + i] = static_cast<u8>(size >> 8 * (size_of_size - 1 - i));
        return *this;
    }
    template <class F>
    Output& extension(Extension type, F&& function) {
        u16_(static_cast<u16>(type));
        return block(2, function);
    }
    template <class F>
    static Output message(Message type, F&& function) {
        Output result;
        result.u8_(static_cast<u8>(type));
        result.block(3, [&] { function(result); });
        return result;
    }

    Span<const u8> data() const { return data_; }

private:
    Vec<u8> data_;
};

// Which side we are.
enum class Side : u8 { client, server };

// What the other side means with an alert that ends the connection.
inline tls::Error error_of_alert(Side side, u8 alert) {
    auto refused = [](Str text) { return tls::Error(tls::ErrorKind::refused, text); };
    if (side == Side::server) {
        switch (alert) {
        case 40:
        case 47:
        case 70: return refused("the client refuses the connection: nothing that both sides support");
        case 42:
        case 43:
        case 46: return refused("the client refuses the connection: it does not accept the certificate");
        case 45: return refused("the client refuses the connection: the certificate has expired");
        case 48: return refused("the client refuses the connection: it does not know who has signed the certificate");
        }
        return refused("the client refuses the connection");
    }
    switch (alert) {
    case 40: return refused("the server refuses the connection: nothing that both sides support");
    case 70: return refused("the server refuses the connection: it has no TLS 1.2 or 1.3");
    case 71: return refused("the server refuses the connection: it demands other ciphers");
    case 80: return refused("the server refuses the connection: it has an internal problem");
    case 112: return refused("the server refuses the connection: it does not know this name");
    case 116: return refused("the server refuses the connection: it demands a certificate");
    case 120: return refused("the server refuses the connection: it has no common protocol");
    }
    return refused("the server refuses the connection");
}
