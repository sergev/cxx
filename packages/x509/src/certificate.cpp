// After x509.c and x509_crt.c of Mbed TLS.
module x509;

import core;
import collections;
import crypto;
import time;

namespace x509 {

// Identifiers, as the contents of a value in DER

static constexpr u8 rsa_encryption[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 1};
static constexpr u8 rsa_sha256[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 11};
static constexpr u8 rsa_sha384[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 12};
static constexpr u8 rsa_sha512[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 13};
static constexpr u8 rsa_pss[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 10};
static constexpr u8 mgf1[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 1, 1, 8};
static constexpr u8 ecdsa_sha256[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 4, 3, 2};
static constexpr u8 ecdsa_sha384[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 4, 3, 3};
static constexpr u8 ecdsa_sha512[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 4, 3, 4};
static constexpr u8 sha256[] = {0x60, 0x86, 0x48, 1, 0x65, 3, 4, 2, 1};
static constexpr u8 sha384[] = {0x60, 0x86, 0x48, 1, 0x65, 3, 4, 2, 2};
static constexpr u8 sha512[] = {0x60, 0x86, 0x48, 1, 0x65, 3, 4, 2, 3};
static constexpr u8 ec_public_key[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 2, 1};
static constexpr u8 curve_p256[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 3, 1, 7};
static constexpr u8 curve_p384[] = {0x2b, 0x81, 4, 0, 34};
static constexpr u8 key_usage[] = {0x55, 0x1d, 15};
static constexpr u8 subject_alt_name[] = {0x55, 0x1d, 17};
static constexpr u8 basic_constraints[] = {0x55, 0x1d, 19};
static constexpr u8 name_constraints[] = {0x55, 0x1d, 30};
static constexpr u8 certificate_policies[] = {0x55, 0x1d, 32};
static constexpr u8 extended_key_usage[] = {0x55, 0x1d, 37};
static constexpr u8 any_purpose[] = {0x55, 0x1d, 37, 0};
static constexpr u8 for_servers[] = {0x2b, 6, 1, 5, 5, 7, 3, 1};

template <usize n>
static bool is(Span<const u8> oid, const u8 (&known)[n]) {
    return oid == Span<const u8>(known);
}

// AlgorithmIdentifier ::= SEQUENCE { algorithm OBJECT IDENTIFIER, parameters ANY OPTIONAL }
struct Algorithm {
    Span<const u8> oid;
    Option<DerValue> parameters;

    bool has_no_parameters() const { return !parameters; }
    bool has_null() const { return parameters && parameters->tag == tag::null && parameters->content.is_empty(); }
};
static Option<Algorithm> parse_algorithm(Option<Span<const u8>> sequence) {
    if (!sequence)
        return core::none;
    DerReader reader(*sequence);
    auto oid = reader.take(tag::oid);
    if (!oid || oid->is_empty())
        return core::none;
    Algorithm result{*oid, core::none};
    if (!reader.is_empty()) {
        result.parameters = reader.take();
        if (!result.parameters || !reader.is_empty())
            return core::none;
    }
    return result;
}

static Option<crypto::HashKind> hash_of(const Algorithm& algorithm) {
    if (!algorithm.has_no_parameters() && !algorithm.has_null())
        return core::none;
    if (is(algorithm.oid, sha256))
        return crypto::HashKind::sha256;
    if (is(algorithm.oid, sha384))
        return crypto::HashKind::sha384;
    if (is(algorithm.oid, sha512))
        return crypto::HashKind::sha512;
    return core::none;
}

// RSASSA-PSS-params ::= SEQUENCE {
//     hashAlgorithm    [0], maskGenAlgorithm [1], saltLength [2], trailerField [3] DEFAULT 1 }
//
// Everything that is left out means SHA-1. Accepts only what TLS also allows: the same hash
// everywhere, and as many random bytes as the hash has.
static Option<crypto::HashKind> parse_pss(const Option<DerValue>& parameters) {
    if (!parameters || parameters->tag != tag::sequence)
        return core::none;
    DerReader reader(parameters->content);
    auto take = [&](u8 number) { return reader.take(tag::context_sequence(number)); };
    auto take_algorithm = [](Option<Span<const u8>> part) -> Option<Algorithm> {
        if (!part)
            return core::none;
        DerReader inner(*part);
        auto result = parse_algorithm(inner.take(tag::sequence));
        return inner.is_empty() ? result : Option<Algorithm>();
    };
    auto algorithm = take_algorithm(take(0));
    if (!algorithm)
        return core::none;
    auto hash = hash_of(*algorithm);
    auto mask = take_algorithm(take(1));
    if (!hash || !mask || !is(mask->oid, mgf1) || !mask->parameters ||
        mask->parameters->tag != tag::sequence)
        return core::none;
    auto mask_algorithm = parse_algorithm(mask->parameters->content);
    if (!mask_algorithm || hash_of(*mask_algorithm) != hash)
        return core::none;
    auto salt = take(2);
    if (!salt)
        return core::none;
    DerReader inner(*salt);
    auto size = inner.take_small_number();
    if (!size || !inner.is_empty() || *size != crypto::digest_size(*hash))
        return core::none;
    if (reader.has(tag::context_sequence(3))) {
        DerReader trailer(take(3).value_or({}));
        auto number = trailer.take_small_number();
        if (!number || *number != 1 || !trailer.is_empty())
            return core::none;
    }
    return reader.is_empty() ? hash : Option<crypto::HashKind>();
}

// SubjectPublicKeyInfo ::= SEQUENCE { algorithm AlgorithmIdentifier, subjectPublicKey BIT STRING }
static Result<PublicKey> parse_key(Option<Span<const u8>> sequence) {
    if (!sequence)
        return Error(ErrorKind::malformed);
    DerReader reader(*sequence);
    auto algorithm = parse_algorithm(reader.take(tag::sequence));
    auto bits = reader.take(tag::bit_string);
    if (!algorithm || !bits || !reader.is_empty() || bits->is_empty() || (*bits)[0] != 0)
        return Error(ErrorKind::malformed);  // the first byte counts the bits that do not matter
    const auto key = bits->slice_from(1);
    PublicKey result;
    if (is(algorithm->oid, rsa_encryption)) {
        // RSAPublicKey ::= SEQUENCE { modulus INTEGER, publicExponent INTEGER }
        DerReader outer(key);
        auto numbers = outer.take(tag::sequence);
        if (!algorithm->has_null() || !numbers || !outer.is_empty())
            return Error(ErrorKind::malformed);
        DerReader inner(*numbers);
        auto modulus = inner.take(tag::integer), exponent = inner.take(tag::integer);
        if (!modulus || !exponent || !inner.is_empty() || modulus->is_empty() ||
            exponent->is_empty() || (*modulus)[0] >= 0x80 || (*exponent)[0] >= 0x80)
            return Error(ErrorKind::malformed);
        result.kind = KeyKind::rsa;
        result.rsa = {*modulus, *exponent};
    } else if (is(algorithm->oid, ec_public_key)) {
        if (!algorithm->parameters || algorithm->parameters->tag != tag::oid)
            return result;  // the curve is described by its numbers; nobody should do this
        const auto curve = algorithm->parameters->content;
        result.kind = is(curve, curve_p256)   ? KeyKind::p256
                      : is(curve, curve_p384) ? KeyKind::p384
                                              : KeyKind::unsupported;
        result.point = key;
    }
    return result;
}

// Time ::= CHOICE { utcTime UTCTime, generalTime GeneralizedTime }
static Option<i64> parse_time(DerReader& reader) {
    auto value = reader.take();
    if (!value)
        return core::none;
    const usize year_digits = value->tag == tag::utc_time ? 2 : 4;
    if ((value->tag != tag::utc_time && value->tag != tag::generalized_time) ||
        value->content.size() != year_digits + 11 || value->content[year_digits + 10] != 'Z')
        return core::none;
    core::i32 pairs[7];
    const usize count = (year_digits + 10) / 2;
    for (usize i = 0; i < count; i++) {
        const u8 a = value->content[2 * i], b = value->content[2 * i + 1];
        if (a < '0' || a > '9' || b < '0' || b > '9')
            return core::none;
        pairs[i] = (a - '0') * 10 + b - '0';
    }
    const core::i32* rest = pairs + year_digits / 2;
    core::i32 year = year_digits == 4 ? pairs[0] * 100 + pairs[1]
                                      : pairs[0] + (pairs[0] < 50 ? 2000 : 1900);
    auto date = time::Date::make(year, rest[0], rest[1]);
    auto time = time::TimeOfDay::make(rest[2], rest[3], rest[4]);
    if (!date || !time)
        return core::none;
    return date->to_unix_days() * 86400 + time->since_midnight().to_seconds();
}

Result<Certificate> Certificate::parse(Span<const u8> der) {
    Certificate result;
    result.bytes_.append(der);
    if (auto r = result.read(); !r)
        return r.error();
    return result;
}

// Certificate ::= SEQUENCE {
//     tbsCertificate       TBSCertificate,
//     signatureAlgorithm   AlgorithmIdentifier,
//     signatureValue       BIT STRING }
//
// TBSCertificate ::= SEQUENCE {
//     version         [0]  INTEGER { v1(0), v2(1), v3(2) } DEFAULT v1,
//     serialNumber         INTEGER,
//     signature            AlgorithmIdentifier,
//     issuer               Name,
//     validity             SEQUENCE { notBefore Time, notAfter Time },
//     subject              Name,
//     subjectPublicKeyInfo SubjectPublicKeyInfo,
//     issuerUniqueID  [1]  IMPLICIT BIT STRING OPTIONAL,   -- version 2 or 3
//     subjectUniqueID [2]  IMPLICIT BIT STRING OPTIONAL,   -- version 2 or 3
//     extensions      [3]  SEQUENCE OF Extension OPTIONAL  -- version 3 }
Result<void> Certificate::read() {
    Fields& f = fields_;
    DerReader file(bytes_);
    auto outer = file.take(tag::sequence);
    if (!outer || !file.is_empty())
        return Error(ErrorKind::malformed);
    DerReader parts(*outer);
    if (!parts.has(tag::sequence))
        return Error(ErrorKind::malformed);
    auto signed_part = parts.take();
    auto signature_algorithm = parts.take(tag::sequence);
    auto signature = parts.take(tag::bit_string);
    if (!signed_part || !signature_algorithm || !signature || !parts.is_empty() ||
        signature->is_empty() || (*signature)[0] != 0)
        return Error(ErrorKind::malformed);
    f.signed_part = signed_part->whole;
    f.signature = signature->slice_from(1);

    DerReader reader(signed_part->content);
    if (reader.has(tag::context_sequence(0))) {
        auto version = reader.take(tag::context_sequence(0));
        if (!version)
            return Error(ErrorKind::malformed);
        DerReader inner(*version);
        auto number = inner.take_small_number();
        if (!number || *number > 2 || !inner.is_empty())
            return Error(ErrorKind::malformed);
        f.version = *number + 1;
    }
    auto serial = reader.take(tag::integer);
    auto algorithm = reader.take(tag::sequence);
    if (!serial || serial->is_empty() || !algorithm)
        return Error(ErrorKind::malformed);
    // The signature does not protect the second place.
    if (*algorithm != *signature_algorithm)
        return Error(ErrorKind::malformed);
    auto parsed = parse_algorithm(algorithm);
    if (!parsed)
        return Error(ErrorKind::malformed);
    auto set_signature = [&](SignatureKind kind, crypto::HashKind hash) {
        f.signature_kind = kind;
        f.signature_hash = hash;
    };
    if (is(parsed->oid, rsa_pss)) {
        if (auto hash = parse_pss(parsed->parameters))
            set_signature(SignatureKind::rsa_pss, *hash);
    } else if (parsed->has_null() || parsed->has_no_parameters()) {
        if (is(parsed->oid, rsa_sha256))
            set_signature(SignatureKind::rsa_pkcs1, crypto::HashKind::sha256);
        else if (is(parsed->oid, rsa_sha384))
            set_signature(SignatureKind::rsa_pkcs1, crypto::HashKind::sha384);
        else if (is(parsed->oid, rsa_sha512))
            set_signature(SignatureKind::rsa_pkcs1, crypto::HashKind::sha512);
        else if (is(parsed->oid, ecdsa_sha256))
            set_signature(SignatureKind::ecdsa, crypto::HashKind::sha256);
        else if (is(parsed->oid, ecdsa_sha384))
            set_signature(SignatureKind::ecdsa, crypto::HashKind::sha384);
        else if (is(parsed->oid, ecdsa_sha512))
            set_signature(SignatureKind::ecdsa, crypto::HashKind::sha512);
    }

    auto issuer = reader.take(tag::sequence);
    auto validity = reader.take(tag::sequence);
    auto subject = reader.take(tag::sequence);
    if (!issuer || issuer->is_empty() || !validity || !subject)
        return Error(ErrorKind::malformed);
    f.issuer = *issuer;
    f.subject = *subject;
    DerReader times(*validity);
    auto from = parse_time(times), until = parse_time(times);
    if (!from || !until || !times.is_empty())
        return Error(ErrorKind::malformed);
    f.valid_from = *from;
    f.valid_until = *until;
    auto key = parse_key(reader.take(tag::sequence));
    if (!key)
        return key.error();
    f.key = *key;

    if (f.version >= 2) {
        for (u8 number : {u8(1), u8(2)})
            if (reader.has(tag::context(number)) && !reader.take())
                return Error(ErrorKind::malformed);
    }
    if (f.version == 3 && reader.has(tag::context_sequence(3))) {
        auto extensions = reader.take(tag::context_sequence(3));
        if (!extensions)
            return Error(ErrorKind::malformed);
        DerReader inner(*extensions);
        auto list = inner.take(tag::sequence);
        if (!list || list->is_empty() || !inner.is_empty())
            return Error(ErrorKind::malformed);
        if (auto r = read_extensions(*list); !r)
            return r;
    }
    if (!reader.is_empty())
        return Error(ErrorKind::malformed);
    return {};
}

// GeneralSubtrees ::= SEQUENCE OF SEQUENCE {
//     base GeneralName, minimum [0] INTEGER DEFAULT 0, maximum [1] INTEGER OPTIONAL }
//
// RFC 5280 does not allow other values for the last two. Checks also the names that are used later.
static bool is_valid_subtrees(Span<const u8> list) {
    DerReader reader(list);
    if (reader.is_empty())
        return false;
    while (!reader.is_empty()) {
        auto subtree = reader.take(tag::sequence);
        if (!subtree)
            return false;
        DerReader inner(*subtree);
        auto base = inner.take();
        if (!base || !inner.is_empty())
            return false;
        if (base->tag == tag::ip_address && base->content.size() != 8 && base->content.size() != 32)
            return false;  // an address and a mask
    }
    return true;
}

// Extension ::= SEQUENCE {
//     extnID OBJECT IDENTIFIER, critical BOOLEAN DEFAULT FALSE, extnValue OCTET STRING }
Result<void> Certificate::read_extensions(Span<const u8> list) {
    Fields& f = fields_;
    DerReader reader(list);
    bool seen[6] = {};
    auto is_first = [&](int index) { return !core::exchange(seen[index], true); };
    while (!reader.is_empty()) {
        auto extension = reader.take(tag::sequence);
        if (!extension)
            return Error(ErrorKind::malformed);
        DerReader parts(*extension);
        auto oid = parts.take(tag::oid);
        bool is_critical = false;
        if (parts.has(tag::boolean)) {
            auto value = parts.take_boolean();
            if (!value)
                return Error(ErrorKind::malformed);
            is_critical = *value;
        }
        auto value = parts.take(tag::octet_string);
        if (!oid || !value || !parts.is_empty())
            return Error(ErrorKind::malformed);
        DerReader outer(*value);

        if (is(*oid, basic_constraints)) {
            // SEQUENCE { cA BOOLEAN DEFAULT FALSE, pathLenConstraint INTEGER OPTIONAL }
            auto content = outer.take(tag::sequence);
            if (!is_first(0) || !content || !outer.is_empty())
                return Error(ErrorKind::malformed);
            DerReader inner(*content);
            if (inner.has(tag::boolean)) {
                auto is_authority = inner.take_boolean();
                if (!is_authority)
                    return Error(ErrorKind::malformed);
                f.is_authority = *is_authority;
            }
            if (!inner.is_empty()) {
                f.path_limit = inner.take_small_number();
                if (!f.path_limit || !inner.is_empty())
                    return Error(ErrorKind::malformed);
            }
        } else if (is(*oid, key_usage)) {
            auto bits = outer.take(tag::bit_string);
            if (!is_first(1) || !bits || !outer.is_empty() || bits->is_empty() || (*bits)[0] > 7)
                return Error(ErrorKind::malformed);
            f.key_usage = bits->size() > 1 ? (*bits)[1] : u8(0);
        } else if (is(*oid, extended_key_usage)) {
            auto content = outer.take(tag::sequence);
            if (!is_first(2) || !content || content->is_empty() || !outer.is_empty())
                return Error(ErrorKind::malformed);
            f.is_for_servers = false;
            DerReader inner(*content);
            while (!inner.is_empty()) {
                auto purpose = inner.take(tag::oid);
                if (!purpose)
                    return Error(ErrorKind::malformed);
                f.is_for_servers |= is(*purpose, for_servers) || is(*purpose, any_purpose);
            }
        } else if (is(*oid, subject_alt_name)) {
            auto content = outer.take(tag::sequence);
            if (!is_first(3) || !content || content->is_empty() || !outer.is_empty())
                return Error(ErrorKind::malformed);
            f.names = *content;
            DerReader inner(*content);
            while (!inner.is_empty()) {
                auto name = inner.take();
                if (!name || (name->tag & 0xc0) != 0x80)
                    return Error(ErrorKind::malformed);
            }
        } else if (is(*oid, name_constraints)) {
            // SEQUENCE { permittedSubtrees [0], excludedSubtrees [1] }
            auto content = outer.take(tag::sequence);
            if (!is_first(4) || !content || content->is_empty() || !outer.is_empty())
                return Error(ErrorKind::malformed);
            DerReader inner(*content);
            f.constraints.permitted = inner.take(tag::context_sequence(0));
            f.constraints.excluded = inner.take(tag::context_sequence(1));
            if (!inner.is_empty() ||
                (f.constraints.permitted && !is_valid_subtrees(*f.constraints.permitted)) ||
                (f.constraints.excluded && !is_valid_subtrees(*f.constraints.excluded)))
                return Error(ErrorKind::malformed);
        } else if (is(*oid, certificate_policies)) {
            // Only tells how the authority works. Nobody here asks for a policy, so none is wrong.
            if (!is_first(5))
                return Error(ErrorKind::malformed);
        } else if (is_critical) {
            return Error(ErrorKind::unsupported);
        }
    }
    return {};
}

bool Certificate::can_sign_certificates() const {
    return !fields_.key_usage || (*fields_.key_usage & 0x04) != 0;
}
bool Certificate::can_sign_messages() const {
    return !fields_.key_usage || (*fields_.key_usage & 0x80) != 0;
}

bool Certificate::is_signed_by(const PublicKey& key) const {
    const bool is_rsa = fields_.signature_kind == SignatureKind::rsa_pkcs1 ||
                        fields_.signature_kind == SignatureKind::rsa_pss;
    if (fields_.signature_kind == SignatureKind::unsupported || key.kind == KeyKind::unsupported ||
        is_rsa != (key.kind == KeyKind::rsa))
        return false;
    const auto digest = crypto::hash(fields_.signature_hash, fields_.signed_part);
    switch (fields_.signature_kind) {
    case SignatureKind::rsa_pkcs1:
        return crypto::verify_rsa_pkcs1(key.rsa, fields_.signature_hash, digest, fields_.signature);
    case SignatureKind::rsa_pss:
        return crypto::verify_rsa_pss(key.rsa, fields_.signature_hash, digest, fields_.signature);
    case SignatureKind::ecdsa:
        return crypto::verify_ecdsa(
            key.kind == KeyKind::p256 ? crypto::Group::p256 : crypto::Group::p384, key.point, digest,
            fields_.signature);
    case SignatureKind::unsupported: break;
    }
    return false;
}

bool is_same_ignoring_case(Span<const u8> a, Span<const u8> b) {
    auto lower = [](u8 c) { return c >= 'A' && c <= 'Z' ? static_cast<u8>(c + 32) : c; };
    if (a.size() != b.size())
        return false;
    for (usize i = 0; i < a.size(); i++)
        if (lower(a[i]) != lower(b[i]))
            return false;
    return true;
}

// Name ::= SEQUENCE OF SET OF SEQUENCE { type OBJECT IDENTIFIER, value ANY }
bool is_same_name(Span<const u8> a, Span<const u8> b) {
    if (a == b)
        return true;
    auto is_text = [](u8 t) { return t == tag::utf8_string || t == tag::printable_string; };
    DerReader sets_a(a), sets_b(b);
    while (!sets_a.is_empty() && !sets_b.is_empty()) {
        auto set_a = sets_a.take(tag::set), set_b = sets_b.take(tag::set);
        if (!set_a || !set_b)
            return false;
        DerReader parts_a(*set_a), parts_b(*set_b);
        while (!parts_a.is_empty() && !parts_b.is_empty()) {
            auto part_a = parts_a.take(tag::sequence), part_b = parts_b.take(tag::sequence);
            if (!part_a || !part_b)
                return false;
            DerReader inner_a(*part_a), inner_b(*part_b);
            auto type_a = inner_a.take(tag::oid), type_b = inner_b.take(tag::oid);
            auto value_a = inner_a.take(), value_b = inner_b.take();
            if (!type_a || !type_b || *type_a != *type_b || !value_a || !value_b ||
                !inner_a.is_empty() || !inner_b.is_empty())
                return false;
            if (value_a->whole != value_b->whole &&
                !(is_text(value_a->tag) && is_text(value_b->tag) &&
                  is_same_ignoring_case(value_a->content, value_b->content)))
                return false;
        }
        if (!parts_a.is_empty() || !parts_b.is_empty())
            return false;
    }
    return sets_a.is_empty() && sets_b.is_empty();
}

}  // namespace x509
