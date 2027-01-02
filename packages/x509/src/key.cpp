module x509;

import core;
import collections;
import crypto;
import text;

namespace x509 {

using KeyResult = core::Result<crypto::SigningKey, KeyError>;

// The values of OIDs, without the tag and the size
static constexpr u8 oid_ec_key[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 2, 1};
static constexpr u8 oid_p256[] = {0x2a, 0x86, 0x48, 0xce, 0x3d, 3, 1, 7};
static constexpr u8 oid_p384[] = {0x2b, 0x81, 0x04, 0, 0x22};

static Option<crypto::Group> group_of(Span<const u8> oid) {
    if (oid == Span<const u8>(oid_p256))
        return crypto::Group::p256;
    if (oid == Span<const u8>(oid_p384))
        return crypto::Group::p384;
    return core::none;
}

// ECPrivateKey (RFC 5915). The curve stands here, or was before it.
static KeyResult parse_ec_key(Span<const u8> der, Option<crypto::Group> group) {
    DerReader outer(der);
    auto sequence = outer.take(tag::sequence);
    if (!sequence || !outer.is_empty())
        return KeyError(KeyErrorKind::malformed);
    DerReader parts(*sequence);
    if (parts.take_small_number() != 1u)
        return KeyError(KeyErrorKind::malformed);
    auto secret = parts.take(tag::octet_string);
    if (!secret)
        return KeyError(KeyErrorKind::malformed);
    Option<Span<const u8>> public_key;
    if (auto parameters = parts.take(tag::context_sequence(0))) {
        DerReader reader(*parameters);
        auto oid = reader.take(tag::oid);
        auto own = oid ? group_of(*oid) : core::none;
        if (!own)
            return KeyError(KeyErrorKind::unsupported);
        if (group && *group != *own)
            return KeyError(KeyErrorKind::malformed);
        group = own;
    }
    if (auto value = parts.take(tag::context_sequence(1))) {
        DerReader reader(*value);
        public_key = reader.take(tag::bit_string);
        if (!public_key || public_key->is_empty() || (*public_key)[0] != 0)
            return KeyError(KeyErrorKind::malformed);
    }
    if (!group || !parts.is_empty())
        return KeyError(KeyErrorKind::malformed);

    // Some programs leave out zeros at the start.
    const usize size = *group == crypto::Group::p256 ? 32 : 48;
    if (secret->size() > size)
        return KeyError(KeyErrorKind::malformed);
    crypto::Secret<48> number;
    Span<u8> bytes = number.resize(size);
    __builtin_memset(bytes.data(), 0, size);
    __builtin_memcpy(bytes.data() + size - secret->size(), secret->data(), secret->size());
    auto key = crypto::SigningKey::from_secret(*group, bytes);
    if (!key || (public_key && !(public_key->slice_from(1) == key->public_key())))
        return KeyError(KeyErrorKind::malformed);
    return *key;
}

// PrivateKeyInfo (RFC 5208), or OneAsymmetricKey (RFC 5958), which can have more at its end.
static KeyResult parse_pkcs8(Span<const u8> der) {
    DerReader outer(der);
    auto sequence = outer.take(tag::sequence);
    if (!sequence || !outer.is_empty())
        return KeyError(KeyErrorKind::malformed);
    DerReader parts(*sequence);
    auto version = parts.take_small_number();
    auto algorithm = parts.take(tag::sequence);
    auto key = parts.take(tag::octet_string);
    if (!version || *version > 1 || !algorithm || !key)
        return KeyError(KeyErrorKind::malformed);
    DerReader kind(*algorithm);
    auto oid = kind.take(tag::oid);
    if (!oid)
        return KeyError(KeyErrorKind::malformed);
    if (!(*oid == Span<const u8>(oid_ec_key)))
        return KeyError(KeyErrorKind::unsupported);
    auto curve = kind.take(tag::oid);
    auto group = curve ? group_of(*curve) : core::none;
    if (!group)
        return KeyError(KeyErrorKind::unsupported);
    return parse_ec_key(*key, group);
}

static void erase_all(Vec<Vec<u8>>& parts) {
    for (Vec<u8>& part : parts)
        crypto::erase(part);
}

core::Result<crypto::SigningKey, KeyError> parse_private_key(Span<const u8> file) {
    const Str all(reinterpret_cast<const char*>(file.data()), file.size());
    // Old files have this inside of the part.
    if (text::contains(all, "-----BEGIN ENCRYPTED PRIVATE KEY-----") ||
        text::contains(all, "Proc-Type: 4,ENCRYPTED"))
        return KeyError(KeyErrorKind::encrypted);
    for (Str label : {Str("PRIVATE KEY"), Str("EC PRIVATE KEY")}) {
        auto parts = decode_pem(file, label);
        if (!parts)
            return KeyError(KeyErrorKind::malformed);
        if (parts->is_empty())
            continue;
        auto result = label == "PRIVATE KEY" ? parse_pkcs8((*parts)[0])
                                             : parse_ec_key((*parts)[0], core::none);
        erase_all(*parts);
        return result;
    }
    if (text::contains(all, "-----BEGIN RSA PRIVATE KEY-----"))
        return KeyError(KeyErrorKind::unsupported);
    return KeyError(KeyErrorKind::missing);
}

}  // namespace x509
