// Package `crypto`: hashes, encryption, key exchange and signatures, as far as TLS needs them.
//
//     auto digest = crypto::hash(crypto::HashKind::sha256, core::bytes_of("abc"));
//
//     crypto::Cipher cipher(crypto::CipherKind::chacha20_poly1305, key);
//     cipher.seal(nonce, extra, data, tag);       // encrypts `data` in place
//     if (!cipher.open(nonce, extra, data, tag))  // somebody has changed it
//         ...
//
// These are building blocks that are easy to combine in a wrong way. To talk to a server, use the
// package `tls`.
//
// Everything that handles secrets takes the same time for all of them, so that nobody can find them
// out with a clock. Functions that only handle public data, such as checking a signature, do not
// promise this. Signing with RSA is not supported.
//
// Most algorithms are those of BearSSL by Thomas Pornin. This is an altered version and not the
// original; see LICENSE.
export module crypto;

import :bits;
import :integer;
import :curve;
import :keccak;
import :mlkem;
export import :secret;
export import :engine;
export import :hash;
export import :hmac;
export import :cipher;
export import :exchange;
export import :signature;
export import :signing;
