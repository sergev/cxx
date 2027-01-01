// The authorities that the user trusts.
export module x509:roots;

import core;
import collections;
import text;
import :certificate;
import :error;

export namespace x509 {

using text::String;

// Why there are none.
struct RootsError {
    String text;
    Str message() const { return text; }
};

// Certificates that are trusted without a signature. Several threads can use the same object.
class Roots {
public:
    Roots() = default;

    // Those of the system. Reads the first of these files that exists; all have the form PEM:
    //
    //   - what the variable SSL_CERT_FILE or CURL_CA_BUNDLE names; then no other file is used
    //   - /etc/ssl/cert.pem                    macOS, Alpine, the BSDs
    //   - /etc/ssl/certs/ca-certificates.crt   Debian, Ubuntu, Arch
    //   - /etc/pki/tls/certs/ca-bundle.crt     Fedora, Red Hat
    //   - /etc/ssl/ca-bundle.pem               SUSE
    //
    // On macOS, this does not include what the user has added to the keychain.
    static core::Result<Roots, RootsError> load_system();
    // From a file in the form PEM. Certificates that cannot be read are left out, because such files
    // have some for programs with other abilities. Fails if none is left.
    static core::Result<Roots, RootsError> load(Str path);

    void add(Certificate certificate) { certificates_.push(core::move(certificate)); }
    Span<const Certificate> certificates() const { return certificates_; }

private:
    Vec<Certificate> certificates_;
};

}  // namespace x509
