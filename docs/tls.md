# TLS: where it comes from, and what to watch

For people who work on `crypto`, `x509` and `tls`.

> **This code had one review, and no complete audit.** The algorithms come from libraries that were
> reviewed, but they were rewritten, and some parts are new. A mistake can mean that somebody else
> can read or change what a program downloads.

## Sources

| Package | From | New here |
|---|---|---|
| `crypto` | BearSSL 0.6, also for signing | SHA-2, HMAC, HKDF, how the parts are combined, and `engine.cpp` with the instructions of the processor |
| `crypto`: `keccak.cpp`, `mlkem.cpp` | Written after FIPS 202 and FIPS 203 | Everything |
| `x509` | Mbed TLS 4.3.0, commit `597f393055` | The search for another chain, name constraints, and reading private keys (`key.cpp`) |
| `tls` | Mbed TLS 4.3.0, commit `597f393055` | The structure: one function for each version, which expects one message after the other. The side of the server (`negotiation.cpp`) was written after RFC 8446 |

`x509` and `tls` have the Apache License 2.0. A program that contains them must come with its text.

## Decisions

- **The server must always prove who it is.** No option turns this off.
- **Only what is needed.** There are no old ciphers, no renegotiation, no earlier sessions and no
  compression. Most of the known attacks on TLS used one of these.
- **Secrets take the same time.** Code that handles them has no jumps and no indexes that depend on
  them. `hide` in `crypto/src/bits.cppm` stops the compiler from adding a jump.
- **The fastest cipher comes first.** That is AES if the processor has instructions for it, and
  otherwise ChaCha20. The server makes the choice.
- **Keys that quantum computers do not find.** Somebody could keep today's messages until there are
  such computers. So TLS 1.3 first offers X25519MLKEM768, which is secret as long as one of its two
  parts is. The first message also has a key for X25519, for servers that do not know it, and is then
  about 1700 bytes long. Certificates are still signed in the old ways: forging those helps only
  while the connection is made.
- **Two ways for AES and SHA-256.** `engine.cpp` uses the instructions of the processor, whose time
  does not depend on the data. The code without them stays for other processors. Tests compare both,
  since most computers use only one.
- **The end must be announced.** If a connection is just cut, reading fails.
- **The authorities** come from the system; see `x509::Roots::load_system`. On macOS, those that the
  user has added to the keychain are not seen. `SSL_CERT_FILE` can name a file with others.
- **Not checked:** whether a certificate was withdrawn (OCSP and CRL).

For the server:

- **Only TLS 1.3.** All browsers have it since 2020, and the older version needs much more code. The
  client still has TLS 1.2, because it cannot choose its servers.
- **Only keys for P-256 and P-384.** Every authority signs certificates for them. Signing with RSA is
  slower, and it is hard to do it in the same time for all keys.
- **Signatures do not depend on chance** (RFC 6979). With ECDSA, a bad random number gives the key away.
- **The client chooses the cipher,** because it knows which one is fast for it. We choose the group, and
  take X25519MLKEM768 if the client has sent a key for it. Only if it has sent none that we can use, it
  is asked for another one.
- **No tickets for later connections.** So early data never have a key that we know. They are left out,
  up to 64 KB, as RFC 8446 demands.
- **Everything that is not clear is refused,** also what other servers let pass, such as an extension
  that is there twice. Unknown extensions, ciphers and groups are no problem.

## Following the originals

Mbed TLS publishes its security problems in `ChangeLog`. Look at each new one that concerns clients or
certificates. These were known when the code was written:

| Problem in Mbed TLS | Here |
|---|---|
| CVE-2026-115490: version 1.3 in the old field skips the exchange of keys | `interop.py`: "legacy version 1.3" |
| CVE-2026-73096: plain data is used after the key has changed | "message across the key", "after finished" |
| CVE-2026-25832: a request to start again with a group that was not offered | "retry with an unknown group" |
| CVE-2026-25834: TLS 1.2 accepts a signature of a kind that was not offered | "unknown scheme" |
| CVE-2026-90471: a curve that is not allowed | `make-certificates.py`: "with-p521" |
| CVE-2026-49300: a limit for the path makes an authority | "only-limit", "wide-sequence" |
| CVE-2026-90470: an address with `https://` fits to a `*` | hosts in the case "many" |
| A very short record is read past its end | "short data" |
| CVE-2025-27809: no check if the program gives no name | The name is a parameter that must be there |
| CVE-2025-27810, CVE-2026-50581: errors while calculating a hash are ignored | Such functions cannot fail |

## Reviews

Somebody who knows cryptography has read the code and tried it with OpenSSL, in revision `6366caf`.
Whether secrets always take the same time was not part of it. **Newer, and not
reviewed:** `engine.cpp`, `keccak.cpp`, `mlkem.cpp` and `signing.cpp` of `crypto`, `key.cpp` of `x509`, and
the side of the server in `tls`: `negotiation.cpp`, `identity.cpp`, and the changes for it in
`record.cpp` and `connection.cpp`. All that was found is corrected:

| Found | Test |
|---|---|
| `Cipher` takes more data than one nonce is good for | `crypto`: "cipher: too much data" |
| One damaged certificate makes a whole file with roots useless | `x509`: "roots: damaged parts" |
| The server can confirm a name that was not sent, or add data to this | `interop.py`: "name for an address", "name with data" |

## Tests

| What | Where |
|---|---|
| Known results, and signatures of OpenSSL | `packages/crypto/tests` |
| ML-KEM against OpenSSL, also with wrong answers | `crypto`: "exchange" |
| The same results with and without instructions | `crypto`: "cipher: the same with and without instructions", and all tests of hashes |
| The same results as OpenSSL for 4 MiB | `bench/run.py crypto` |
| 300 chains of certificates, good and bad | `packages/x509/tests` |
| Connections to OpenSSL, and to a server that breaks the rules | `packages/tls/tests/interop.py` |
| Connections of OpenSSL, Python, and a client that breaks the rules | `packages/tls/tests/server_interop.py` |
| The same signatures as OpenSSL | `crypto`: "signing" |
| Changed input, which goes past the encryption | `fuzz/run.py`; see [fuzzing.md](fuzzing.md) |

When you add a check, also add a test that fails without it. For `negotiation.cpp` and `record.cpp`, each
check was removed once, to see that `server_interop.py` notices it.
