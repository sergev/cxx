module tls;

import core;
import collections;
import crypto;
import fmt;
import fs;
import text;
import x509;

namespace tls {

using IdentityResult = core::Result<Identity, IdentityError>;

IdentityResult Identity::parse(Span<const u8> certificates, Span<const u8> key) {
    auto chain = x509::decode_pem(certificates, "CERTIFICATE");
    if (!chain)
        return IdentityError{fmt::format("the file with the certificates is damaged")};
    if (chain->is_empty())
        return IdentityError{String("there is no certificate")};
    Option<x509::Certificate> first;
    for (usize i = 0; i < chain->size(); i++) {
        auto certificate = x509::Certificate::parse((*chain)[i]);
        if (!certificate)
            return IdentityError{fmt::format("certificate {}: {}", i + 1, certificate.error())};
        if (i == 0)
            first = *core::move(certificate);
    }
    auto secret = x509::parse_private_key(key);
    if (!secret)
        return IdentityError{String(secret.error().message())};
    const bool is_p256 = secret->group() == crypto::Group::p256;
    const x509::PublicKey& own = first->key();
    if (own.kind != (is_p256 ? x509::KeyKind::p256 : x509::KeyKind::p384) ||
        !(own.point == secret->public_key()))
        return IdentityError{String("the private key does not belong to the first certificate")};
    return Identity(*core::move(first), *core::move(chain), *secret);
}

IdentityResult Identity::load(Str certificates, Str key) {
    auto chain = fs::read_bytes(certificates);
    if (!chain)
        return IdentityError{fmt::format("cannot read '{}': {}", certificates, chain.error())};
    auto secret = fs::read_bytes(key);
    if (!secret)
        return IdentityError{fmt::format("cannot read '{}': {}", key, secret.error())};
    auto result = parse(*chain, *secret);
    crypto::erase(*secret);
    return result;
}

}  // namespace tls
