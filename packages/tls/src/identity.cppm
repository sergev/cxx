// Who a server is.
export module tls:identity;

import core;
import collections;
import crypto;
import text;
import x509;
import :error;

export namespace tls {

using collections::Vec;
using text::String;

// Why a certificate or its key cannot be used.
struct IdentityError {
    String description;
    Str message() const { return description; }
};

// The certificate of a server, with those of the authorities in between, and the secret key.
// Several threads can use the same object.
class Identity {
public:
    // From files in the form PEM. The first certificate is that of the server, and each of the
    // others has signed the one before, as in the file "fullchain.pem" of many programs. The key
    // must be for P-256 or P-384.
    //
    // Fails if the key does not belong to the certificate. Does not check whether clients will
    // trust it.
    static core::Result<Identity, IdentityError> load(Str certificates, Str key);
    // The same for what such files contain.
    static core::Result<Identity, IdentityError> parse(Span<const u8> certificates,
                                                       Span<const u8> key);

    // The certificate of the server, for example to see when it expires.
    const x509::Certificate& certificate() const { return first_; }

private:
    friend class Negotiation;  // not exported
    Identity(x509::Certificate first, Vec<Vec<u8>> chain, const crypto::SigningKey& key)
        : first_(core::move(first)), chain_(core::move(chain)), key_(key) {}

    x509::Certificate first_;
    Vec<Vec<u8>> chain_;  // in DER, with the first one
    crypto::SigningKey key_;
};

}  // namespace tls
