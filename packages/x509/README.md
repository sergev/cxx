# x509

Certificates: which public key belongs to a server, and who says so.

> **This package had one review, and no complete audit.** It is an altered version
> of parts of Mbed TLS.
> [docs/tls.md](https://github.com/sergev/cxx/blob/main/docs/tls.md) tells what is tested.

[`tls`](../tls/README.md) checks the certificate of every connection by itself. Use this package to
choose whom to trust, or to look at certificates.

```toml
[dependencies]
x509 = "0.1"
```

```cpp
import io;
import time;
import x509;

int main() {
    auto roots = x509::Roots::load_system();
    if (!roots) {
        io::println("{}", roots.error());
        return 0;
    }
    for (const x509::Certificate& root : roots->certificates())
        io::eprintln("until {}", time::Timestamp::from_unix_seconds(root.valid_until()));
    return 0;
}
```

## Overview

| Name | Use it for |
|---|---|
| [`Roots`](#roots) | The authorities that the user trusts |
| [`verify_server`](#checking-a-server) | Deciding whether a certificate belongs to a server |
| [`Certificate`](#certificate) | What is in a certificate |
| [`decode_pem`, `parse_private_key`](#files) | Reading text files with certificates and keys |
| [`DerReader`](#derreader) | Reading the form of everything in a certificate |

![A root signs an intermediate authority, which signs the server](manual/chain.svg)

An authority signs certificates. A few hundred of them, the roots, are trusted by every system. A
server sends its own certificate and those in between, and the program looks for a way to a root.

**Not supported:** lists of certificates that were withdrawn (CRL and OCSP), and the obsolete field
"common name" as the name of a server.

## `Roots`

| Call | Result |
|---|---|
| `Roots()` | Nobody is trusted |
| `Roots::load_system()` | Those of the system |
| `Roots::load(path)` | From a file in the form PEM. Leaves out what it cannot read. Fails if none is left, or if the file ends inside a certificate |
| `Roots::parse(file, name)` | The same from the contents. The name is only for errors |
| `r.add(certificate)` | Trusts one more, such as that of a server for tests |
| `r.certificates()` | All of them |

The functions that fail do so with a `RootsError`, which has a `description` and a `message()`.

`load_system` reads the file that `SSL_CERT_FILE` or `CURL_CA_BUNDLE` names. Without these
variables, it uses the list of Apple on macOS, and the usual files in `/etc` on Linux. What a user
has added to the keychain of macOS is not seen.

Loading takes time, so do it once. Several threads can use the same object.

## Checking a server

| Call | Result |
|---|---|
| `verify_server(chain, roots, host, now)` | Success, or an `Error` that says why not |
| `is_for_host(certificate, host)` | Whether the name fits. Only a part of the answer |

The first certificate of the `chain` is that of the server. The others can have any order. The
`host` is a name such as `example.com`, or an IP address without brackets.

```cpp
import core;
import io;
import time;
import x509;

bool is_right_server(core::Span<const x509::Certificate> chain, const x509::Roots& roots) {
    auto result = x509::verify_server(chain, roots, "example.com", time::Timestamp::now());
    if (!result)
        io::eprintln("this is not example.com: {}", result.error());
    return bool(result);
}
```

`Error` has a `kind` and a `message()`. `Result<T>` is `core::Result<T, x509::Error>`.

| `ErrorKind` | |
|---|---|
| `unknown_issuer` | Nobody who is trusted has signed it |
| `bad_signature` | A signature is wrong |
| `expired`, `not_yet_valid` | The time is over, or has not begun. Often the clock is wrong |
| `wrong_name`, `wrong_purpose` | It is for another server, or not for servers |
| `forbidden_name` | The authority may not sign certificates for this name |
| `weak` | The kind of key or signature is not accepted |
| `malformed`, `unsupported` | It breaks the rules, or demands something unknown |
| `too_complex` | The chain is too long, or there are too many possible ones |

## `Certificate`

That it can be read does not mean that anybody should trust it.

| Call | Result |
|---|---|
| `Certificate::parse(der)` | A `Result`. The bytes are in DER |
| `c.clone()`, `c.bytes()` | A copy; the bytes |
| `c.subject()`, `c.issuer()` | The names of the owner and of who signed it, in DER |
| `is_same_name(a, b)` | Compares such names |
| `c.for_each_name(f)` | Calls `f(tag, name)` for the names of the servers |
| `c.valid_from()`, `c.valid_until()` | In seconds since 1970 |
| `c.key()` | The `PublicKey` |
| `c.version()` | From 1 to 3 |
| `c.is_authority()`, `c.path_limit()` | Whether it can sign others, and how many may be in between |
| `c.can_sign_certificates()`, `c.can_sign_messages()`, `c.is_for_servers()` | What its key may be used for |
| `c.constraints()` | The `NameConstraints`: lists in DER of the names that are `permitted` and `excluded` |
| `c.is_signed_by(key)` | Whether the owner of this key has signed it |
| `c.has_known_signature()` | Whether the signature is of a kind that can be checked |

A `PublicKey` has a `kind`, and the key in `rsa` or `point`. `KeyKind` is `rsa`, `p256`, `p384` or
`unsupported`. `SignatureKind` is `rsa_pkcs1`, `rsa_pss`, `ecdsa` or `unsupported`.

## Files

`decode_pem(file, label)` returns the contents of all parts of a PEM file with this label, such as
"CERTIFICATE". It fails if a part has no end or is not in base64.

```cpp
import collections;
import core;
import fs;
import x509;

core::Option<x509::Certificate> load_first(core::Str path) {
    auto file = fs::read_bytes(path);
    if (!file)
        return core::none;
    auto parts = x509::decode_pem(*file, "CERTIFICATE");
    if (!parts || parts->is_empty())
        return core::none;
    return x509::Certificate::parse((*parts)[0]).ok();
}
```

`parse_private_key(file)` reads the first private key for P-256 or P-384 from a PEM file, and
returns a [`crypto::SigningKey`](../crypto/README.md#signatures). It knows the forms `PRIVATE KEY`
and `EC PRIVATE KEY`. A `KeyError` has a `kind` and a `message()`.

| `KeyErrorKind` | |
|---|---|
| `KeyErrorKind::missing` | There is no key in the file |
| `KeyErrorKind::encrypted` | It needs a password, which is not supported |
| `KeyErrorKind::unsupported` | It is for RSA or another curve |
| `KeyErrorKind::malformed` | It breaks the rules, or its two parts do not fit |

## `DerReader`

Takes one value after the other from bytes in DER. After a failure nothing was taken.

| Call | Result |
|---|---|
| `DerReader(data)` | |
| `r.is_empty()`, `r.has(tag)` | Whether there is nothing left; whether the next value has this tag |
| `r.take()` | An `Option` with any value, as a `DerValue` |
| `r.take(tag)` | The contents of a value with this tag |
| `r.take_boolean()`, `r.take_small_number()` | A `bool`; a number from 0 to 2^31 - 1 |

A `DerValue` has a `tag`, its `content`, and the `whole` with the tag and the size.

The namespace `x509::tag` has the tags: `boolean`, `integer`, `bit_string`, `octet_string`, `null`,
`oid`, `utf8_string`, `printable_string`, `utc_time`, `generalized_time`, `sequence` and `set`.
`context(n)` and `context_sequence(n)` are those whose meaning depends on the place. `dns_name` and
`ip_address` are the tags of the names that `for_each_name` gives.

## See also

- [`tls`](../tls/README.md): secure connections
- [`crypto`](../crypto/README.md): checking signatures
