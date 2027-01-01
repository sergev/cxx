// What can be wrong with a certificate.
export module x509:error;

import core;

export namespace x509 {

using core::i64, core::Option, core::Span, core::Str, core::u16, core::u32, core::u8, core::usize;

enum class ErrorKind : u8 {
    malformed,         // does not follow the rules for its contents
    unsupported,       // demands something that this package does not know
    unknown_issuer,    // nobody who is trusted has signed it, directly or through others
    bad_signature,     // the signature of a trusted or an intermediate authority is wrong
    expired,           // the time of a certificate is over
    not_yet_valid,     // or has not begun; often the clock is wrong
    wrong_name,        // it is for another server
    wrong_purpose,     // it is not for servers
    weak,              // its key or signature is of a kind that is not accepted
    forbidden_name,    // the authority may not sign certificates for this name
    too_complex,       // the chain is too long, or there are too many possible ones
};

struct Error {
    ErrorKind kind;

    constexpr Error(ErrorKind kind) : kind(kind) {}

    // A few words, such as "the certificate has expired".
    constexpr Str message() const {
        switch (kind) {
        case ErrorKind::malformed: return "the certificate is not valid";
        case ErrorKind::unsupported: return "the certificate demands something that is not supported";
        case ErrorKind::unknown_issuer: return "the certificate is not signed by a known authority";
        case ErrorKind::bad_signature: return "the signature of the certificate is wrong";
        case ErrorKind::expired: return "the certificate has expired";
        case ErrorKind::not_yet_valid: return "the certificate is not valid yet";
        case ErrorKind::wrong_name: return "the certificate is for another name";
        case ErrorKind::wrong_purpose: return "the certificate is not for servers";
        case ErrorKind::weak: return "the certificate uses a key or signature that is not accepted";
        case ErrorKind::forbidden_name:
            return "the certificate is signed by an authority that is not responsible for this name";
        case ErrorKind::too_complex: return "the chain of certificates is too complex";
        }
        return "unknown error";
    }

    friend constexpr bool operator==(const Error&, const Error&) = default;
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace x509
