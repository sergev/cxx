// What can be wrong with a certificate.
export module x509:error;

import core;
import fmt;

export namespace x509 {

using core::i64, core::Option, core::Span, core::Str, core::u16, core::u32, core::u8, core::usize;

enum class Error : u8 {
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

// A few words, such as "the certificate has expired".
constexpr Str message(Error error) {
    switch (error) {
    case Error::malformed: return "the certificate is not valid";
    case Error::unsupported: return "the certificate demands something that is not supported";
    case Error::unknown_issuer: return "the certificate is not signed by a known authority";
    case Error::bad_signature: return "the signature of the certificate is wrong";
    case Error::expired: return "the certificate has expired";
    case Error::not_yet_valid: return "the certificate is not valid yet";
    case Error::wrong_name: return "the certificate is for another name";
    case Error::wrong_purpose: return "the certificate is not for servers";
    case Error::weak: return "the certificate uses a key or signature that is not accepted";
    case Error::forbidden_name:
        return "the certificate is signed by an authority that is not responsible for this name";
    case Error::too_complex: return "the chain of certificates is too complex";
    }
    return "unknown error";
}

inline void format_to(fmt::Formatter& out, Error error) { out.write(message(error)); }

template <class T> using Result = core::Result<T, Error>;

}  // namespace x509
