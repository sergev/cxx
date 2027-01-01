// One certificate.
export module x509:certificate;

import core;
import collections;
import crypto;
import text;
import :error;
import :der;

export namespace x509 {

using collections::Vec;

enum class KeyKind : u8 { rsa, p256, p384, unsupported };

// A public key. The bytes belong to the certificate.
struct PublicKey {
    KeyKind kind = KeyKind::unsupported;
    crypto::RsaKey rsa{};     // for an RSA key
    Span<const u8> point{};  // for the others
};

enum class SignatureKind : u8 { rsa_pkcs1, rsa_pss, ecdsa, unsupported };

// What the certificate allows an authority to sign. Each part is the contents of a list in DER.
struct NameConstraints {
    Option<Span<const u8>> permitted{}, excluded{};
};

// A certificate that could be read. This does not mean that anybody should trust it.
class Certificate {
public:
    // Fails if the data have another form, or if the certificate has a critical extension that is
    // not known here. Keys and signatures of unknown kinds are no errors.
    static Result<Certificate> parse(Span<const u8> der);

    Certificate(Certificate&&) = default;
    Certificate& operator=(Certificate&&) = default;
    Certificate clone() const { return *parse(bytes_); }

    Span<const u8> bytes() const { return bytes_; }
    // Names in DER. Compare them with `is_same_name`.
    Span<const u8> subject() const { return fields_.subject; }
    Span<const u8> issuer() const { return fields_.issuer; }
    const PublicKey& key() const { return fields_.key; }
    // In seconds since 1970. Both belong to the time.
    i64 valid_from() const { return fields_.valid_from; }
    i64 valid_until() const { return fields_.valid_until; }

    // From 1 to 3. Only version 3 has what follows.
    u32 version() const { return fields_.version; }
    // Whether it belongs to an authority, which can sign other certificates.
    bool is_authority() const { return fields_.is_authority; }
    // How many authorities may be between this one and the last certificate.
    Option<u32> path_limit() const { return fields_.path_limit; }
    bool can_sign_certificates() const;
    // Whether its key can be used for signing messages, and by a server.
    bool can_sign_messages() const;
    bool is_for_servers() const { return fields_.is_for_servers; }
    const NameConstraints& constraints() const { return fields_.constraints; }

    // Calls function(tag, name) for all alternative names of the owner.
    template <class F>
    void for_each_name(F&& function) const {
        DerReader names(fields_.names);
        while (auto name = names.take())
            function(name->tag, name->content);
    }

    // Whether the owner of this key has signed it.
    bool is_signed_by(const PublicKey& key) const;
    bool has_known_signature() const {
        return fields_.signature_kind != SignatureKind::unsupported;
    }

private:
    Certificate() = default;
    Result<void> read();
    Result<void> read_extensions(Span<const u8> extensions);

    struct Fields {
        u32 version = 1;
        Span<const u8> signed_part{}, subject{}, issuer{}, names{}, signature{};
        PublicKey key{};
        i64 valid_from = 0, valid_until = 0;
        SignatureKind signature_kind = SignatureKind::unsupported;
        crypto::HashKind signature_hash = crypto::HashKind::sha256;
        bool is_authority = false, is_for_servers = true;
        Option<u32> path_limit{};
        Option<u8> key_usage{};  // the first 8 bits, with the first one at the top
        NameConstraints constraints{};
    };
    Vec<u8> bytes_;  // moving it does not move its elements, to which the fields point
    Fields fields_;
};

// The tags of alternative names.
inline constexpr u8 dns_name = tag::context(2), ip_address = tag::context(7);

// Whether two names in DER are the same. Only some differences in the form are allowed, so the
// answer can be a wrong "no", but not a wrong "yes".
bool is_same_name(Span<const u8> a, Span<const u8> b);
// Whether two texts are the same, if upper and lower case ASCII letters count as equal.
bool is_same_ignoring_case(Span<const u8> a, Span<const u8> b);

}  // namespace x509
