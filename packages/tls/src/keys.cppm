// Nothing here is exported. The keys of TLS 1.3 (RFC 8446, section 7).
export module tls:keys;

import core;
import crypto;
import :wire;

using crypto::Digest, crypto::HashKind;

// HKDF-Expand-Label. The context is empty or a hash.
inline void expand_label(HashKind hash, const Digest& secret, Str label, Span<const u8> context,
                         Span<u8> output) {
    Output info;
    info.u16_(static_cast<u16>(output.size()));
    info.block(1, [&] { info.bytes(core::bytes_of("tls13 ")).bytes(core::bytes_of(label)); });
    info.block(1, [&] { info.bytes(context); });
    crypto::hkdf_expand(hash, secret.bytes(), info.data(), output);
}

// The same, if the result is as long as a hash.
inline Digest derive(HashKind hash, const Digest& secret, Str label, Span<const u8> context) {
    crypto::Secret<crypto::max_digest_size> space;
    Span<u8> bytes = space.resize(crypto::digest_size(hash));
    expand_label(hash, secret, label, context, bytes);
    return Digest(bytes);
}

// The next secret of the chain: from the previous one, or an empty one at the start, and new input.
// No input is the same as zeros.
inline Digest next_secret(HashKind hash, const Digest& previous, Span<const u8> input) {
    const u8 zeros[crypto::max_digest_size] = {};
    Digest salt;
    if (previous.size() > 0)
        salt = derive(hash, previous, "derived", crypto::hash(hash, {}).bytes());
    return crypto::hkdf_extract(hash, salt.bytes(),
                                input.is_empty() ? Span<const u8>(zeros, crypto::digest_size(hash))
                                                 : input);
}

// The contents of a message `finished`.
inline Digest finished_13(HashKind hash, const Digest& traffic_secret, const Digest& transcript) {
    return crypto::Hmac(hash, derive(hash, traffic_secret, "finished", {}).bytes())
        .add(transcript.bytes())
        .finish();
}
