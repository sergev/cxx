# crypto

Hashes, encryption, key exchange and signatures, as far as TLS needs them.

> **This package had one review, and no complete audit.** Its algorithms come from
> BearSSL, but were rewritten.
> [docs/tls.md](https://github.com/sergev/cxx/blob/main/docs/tls.md) tells what is tested.

These are building blocks that are easy to combine in a wrong way. To talk to a server, use
[`tls`](../tls/README.md) or [`http`](../http/README.md).

```toml
[dependencies]
crypto = "0.1"
```

```cpp
import core;
import crypto;
import io;
import text;

int main() {
    auto digest = crypto::hash(crypto::HashKind::sha256, core::bytes_of("abc"));
    io::println("{}", text::to_hex(digest.bytes()));
}
```

```text
ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
```

## Overview

| Group | Names |
|---|---|
| [Hashes](#hashes) | `hash`, `Hasher`, `Digest` |
| [Hashes with a key](#hashes-with-a-key) | `Hmac`, `hkdf_extract`, `hkdf_expand` |
| [Encryption](#encryption) | `Cipher` |
| [Key exchange](#key-exchange) | `KeyPair`, `KeyAnswer` |
| [Signatures](#signatures) | `verify_rsa_pss`, `verify_ecdsa`, `SigningKey` |
| [Secrets](#secrets) | `Secret`, `erase`, `is_same_secret` |
| [Instructions of the processor](#instructions-of-the-processor) | `Engine`, `has_aes_instructions`, `has_sha256_instructions` |

- Code that handles secrets takes the same time for all of them, so that nobody can find them out
  with a clock. Checking a signature handles only public data, and does not promise this.
- Sizes that are wrong because of a mistake in the program are a panic.
- Signing is possible only with ECDSA, and not with RSA.

## Hashes

A checksum for which nobody can find other data. `HashKind` is `sha256`, `sha384` or `sha512`.

| Call | Result |
|---|---|
| `hash(kind, data)` | The `Digest` of some bytes |
| `digest_size(kind)` | 32, 48 or 64 bytes. `max_digest_size` is the largest |

For data in pieces there is `Hasher`:

| Call | Result |
|---|---|
| `Hasher()`, `Hasher(kind)` | SHA-256, or another kind. An [`Engine`](#instructions-of-the-processor) can follow |
| `h.add(data)` | Adds bytes or text. Returns the hasher |
| `h.finish()` | The `Digest` of everything so far. More can be added afterwards |
| `h.kind()` | |

A `Digest` has `bytes()` and a `size()`. `==` always takes the same time, and `Digest(bytes)` makes
one from bytes, to compare with.

Hashes are too fast for passwords: whoever steals them can try billions in a second.

## Hashes with a key

Only those who know the key can make or check them.

| Call | Result |
|---|---|
| `Hmac(kind, key)` | HMAC (RFC 2104) |
| `m.add(data)`, `m.finish()` | As for a `Hasher` |
| `hkdf_extract(kind, salt, secret)` | HKDF (RFC 5869): makes one good key from a secret |
| `hkdf_expand(kind, key, info, output)` | Makes more keys from that one, and fills `output` |
| `tls12_expand(kind, secret, label, seed1, seed2, output)` | The same in the way of TLS 1.2 |

```cpp
crypto::Hmac mac(crypto::HashKind::sha256, core::bytes_of("a secret key"));
auto digest = mac.add("the message").finish();
io::println("{} bytes", digest.size());
```

```text
32 bytes
```

## Encryption

A `Cipher` encrypts, and also notices every change of the data.

| `CipherKind` | Key | |
|---|---|---|
| `chacha20_poly1305` | 32 bytes | The fastest if the processor has no instructions for AES |
| `aes_128_gcm` | 16 bytes | Otherwise this one |
| `aes_256_gcm` | 32 bytes | |

| Call | Result |
|---|---|
| `Cipher(kind, key)` | An [`Engine`](#instructions-of-the-processor) can follow |
| `c.seal(nonce, extra, data, tag)` | Encrypts `data` in place, and fills `tag` |
| `c.open(nonce, extra, data, tag)` | Decrypts `data` in place. Returns false, and changes nothing, if anything is different |
| `key_size(kind)`, `nonce_size`, `tag_size` | In bytes. The last two are 12 and 16 |
| `max_data_size(kind)` | The most bytes for one `seal`: about 64 GiB for AES, 256 GiB for ChaCha20 |
| `name(kind)` | Such as "AES-128-GCM" |

The `tag` must be sent or stored with the data. It also protects `extra`, which is not encrypted.

**The nonce must be another one for each `seal` with the same key.** It is not secret, so a counter
is good. If one is used twice, everything can be read and forged.

`seal` panics if there are more data than `max_data_size`, because then it would use the same secret
bytes twice. Divide them, and use another nonce for each part. `open` returns false for such data.

```cpp
core::u8 key[32], data[] = {'h', 'e', 'l', 'l', 'o'}, tag[crypto::tag_size];
random::Secure().fill(key);
const core::u8 nonce[crypto::nonce_size] = {};    // this key is used only once
crypto::Cipher cipher(crypto::CipherKind::chacha20_poly1305, key);
cipher.seal(nonce, {}, data, tag);
io::println("{}", cipher.open(nonce, {}, data, tag));
data[0] ^= 1;
io::println("{}", cipher.open(nonce, {}, data, tag));
```

```text
true
false
```

## Key exchange

Two sides agree on a secret, while everybody can listen.

| `Group` | |
|---|---|
| `x25519` | The fastest |
| `p256`, `p384` | Curves of NIST, which every server knows |
| `x25519_mlkem768` | X25519 together with ML-KEM-768. Quantum computers do not help against it, as far as known |

| Call | Result |
|---|---|
| `KeyPair::create(group)` | A new random number. Use each one only once |
| `k.public_key()` | The bytes to send to the other side |
| `k.agree(public_key)` | The secret of both, from what the other side has sent. Nothing if that is not valid |
| `k.group()`, `name(group)` | The group, and its name, such as "X25519" |
| `KeyPair::from_secret(group, secret)` | With a known number, for tests |

`agree` returns an `Option<KeyPair::Shared>`, which is a `Secret`. It is not evenly distributed, so
make keys from it with `hkdf_extract`.

```cpp
auto a = crypto::KeyPair::create(crypto::Group::x25519);
auto b = crypto::KeyPair::create(crypto::Group::x25519);
auto secret_a = a.agree(b.public_key());
auto secret_b = b.agree(a.public_key());
io::println("{}", crypto::is_same_secret(secret_a->bytes(), secret_b->bytes()));
```

```text
true
```

With `x25519_mlkem768`, the second side cannot use a `KeyPair`: what it sends is not a public key,
but an answer. `KeyAnswer` makes one, and works for all groups:

| Call | Result |
|---|---|
| `KeyAnswer::create(group, public_key)` | An `Option`. Nothing if the public key is not valid |
| `a.public_key()` | The bytes to send back |
| `a.shared()` | The secret, which `agree` returns on the other side |

This alone does not tell who the other side is. For that, somebody must sign the public key.

## Signatures

They return false for everything that is wrong: the signature, the key, or a size.

| Call | |
|---|---|
| `verify_rsa_pkcs1(key, kind, digest, signature)` | RSA in the form of PKCS #1 v1.5 |
| `verify_rsa_pss(key, kind, digest, signature)` | RSA in the form PSS |
| `verify_ecdsa(group, key, digest, signature)` | ECDSA with `p256` or `p384`. The key is an uncompressed point |

A `SigningKey` signs with ECDSA:

| Call | Result |
|---|---|
| `SigningKey::from_secret(group, secret)` | With `p256` or `p384`. Nothing if the number is not valid |
| `k.sign(kind, digest)` | A `Signature`, whose `bytes()` are in DER. The same message always gets the same one |
| `k.public_key()`, `k.group()` | What others need for checking |

```cpp
core::u8 secret[32];
random::Secure().fill(secret);
auto key = crypto::SigningKey::from_secret(crypto::Group::p256, secret);
auto digest = crypto::hash(crypto::HashKind::sha256, core::bytes_of("a message"));
auto signature = key->sign(crypto::HashKind::sha256, digest);
io::println("{}", crypto::verify_ecdsa(key->group(), key->public_key(), digest, signature.bytes()));
```

```text
true
```

An `RsaKey` has a `modulus` from 2048 to 8192 bits and an `exponent`, with the highest byte first.

## Secrets

| Call | Result |
|---|---|
| `erase(bytes)`, `erase(pointer, size)` | Overwrites a secret. The compiler does not leave it out |
| `is_same_secret(a, b)` | Compares. The time does not tell where they differ |

`Secret<limit>` has space for so many bytes, and erases them in the end.

| Call | Result |
|---|---|
| `Secret<limit>()`, `Secret<limit>(data)` | |
| `s.assign(data)` | Panics if it is too long |
| `s.resize(size)` | Makes room, and returns it as a `Span` |
| `s.bytes()`, `s.size()` | |

## Instructions of the processor

Nearly all processors have instructions for AES, and most for SHA-256. They are used without asking
for them, and make both more than 10 times as fast.

| Call | Result |
|---|---|
| `has_aes_instructions()` | Whether AES is faster than ChaCha20 here |
| `has_sha256_instructions()` | The same for SHA-256 |
| `Engine::best` | The instructions, if there are any. This is the default |
| `Engine::portable` | Never the instructions. For tests: the results are the same |

## See also

- [`random`](../random/README.md): `Secure` for keys
- [`x509`](../x509/README.md): who a key belongs to
- [`zlib`](../zlib/README.md): checksums against damage
