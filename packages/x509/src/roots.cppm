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
    String description;
    Str message() const { return description; }
};

// Certificates that are trusted without a signature. Several threads can use the same object.
class Roots {
public:
    Roots() = default;

    // Those of the system. Uses the first of these that exists; the files have the form PEM:
    //
    //   - what the variable SSL_CERT_FILE or CURL_CA_BUNDLE names; then nothing else is used
    //   - on macOS, the list of Apple in the keychain, which the program `security` prints
    //   - /etc/ssl/cert.pem                    Alpine, the BSDs; on macOS it can be years old
    //   - /etc/ssl/certs/ca-certificates.crt   Debian, Ubuntu, Arch
    //   - /etc/pki/tls/certs/ca-bundle.crt     Fedora, Red Hat
    //   - /etc/ssl/ca-bundle.pem               SUSE
    //
    // On macOS, this does not include what the user has added to the keychain, because only the
    // system knows whether it is trusted.
    static core::Result<Roots, RootsError> load_system();
    // From a file in the form PEM. Certificates that cannot be read are left out, because such files
    // have some for programs with other abilities. Fails if none is left, or if the file ends
    // in the middle of one: then a part of it is missing.
    static core::Result<Roots, RootsError> load(Str path);

    // The same for what such a file contains. The name is only for errors.
    static core::Result<Roots, RootsError> parse(Span<const u8> file, Str name);

    void add(Certificate certificate) { certificates_.push(core::move(certificate)); }
    Span<const Certificate> certificates() const { return certificates_; }

private:
    Vec<Certificate> certificates_;
};

}  // namespace x509
