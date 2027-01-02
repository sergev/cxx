// The secret key of a server, in a file.
export module x509:key;

import core;
import crypto;
import :error;

export namespace x509 {

enum class KeyErrorKind : u8 {
    missing,      // there is none in the file
    encrypted,    // it needs a password
    unsupported,  // it is not for P-256 or P-384, such as one for RSA
    malformed,
};

struct KeyError {
    KeyErrorKind kind;

    constexpr KeyError(KeyErrorKind kind) : kind(kind) {}
    constexpr Str message() const {
        switch (kind) {
        case KeyErrorKind::missing: return "there is no private key";
        case KeyErrorKind::encrypted: return "the private key is encrypted with a password";
        case KeyErrorKind::unsupported:
            return "the private key is of a kind that is not supported; it must be for P-256 or P-384";
        case KeyErrorKind::malformed: return "the private key is not valid";
        }
        return "unknown error";
    }
};

// Reads the first private key in the form PEM, which begins with "BEGIN PRIVATE KEY" (PKCS #8) or
// "BEGIN EC PRIVATE KEY". Everything else in the file is ignored.
core::Result<crypto::SigningKey, KeyError> parse_private_key(Span<const u8> file);

}  // namespace x509
