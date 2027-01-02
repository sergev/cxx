module x509;

import core;
import collections;
import env;
import fmt;
import fs;
import process;
import text;

namespace x509 {

core::Result<Roots, RootsError> Roots::load(Str path) {
    auto data = fs::read_bytes(path);
    if (!data)
        return RootsError{fmt::format("cannot read '{}': {}", path, data.error())};
    return parse(*data, path);
}

core::Result<Roots, RootsError> Roots::parse(Span<const u8> file, Str name) {
    auto parts = decode_good_pem(file, "CERTIFICATE");
    if (!parts)
        return RootsError{fmt::format("'{}' is not a valid file with certificates", name)};
    Roots result;
    for (const Vec<u8>& part : *parts)
        if (auto certificate = Certificate::parse(part))
            result.add(*core::move(certificate));
    if (result.certificates().is_empty())
        return RootsError{fmt::format("there are no certificates in '{}'", name)};
    return result;
}

// The roots that come with macOS. Nothing if this does not work.
static Option<Roots> load_keychain() {
    constexpr Str keychain = "/System/Library/Keychains/SystemRootCertificates.keychain";
    auto result = process::Command("/usr/bin/security")
                      .argument("find-certificate")
                      .argument("-a")
                      .argument("-p")
                      .argument(keychain)
                      .capture();
    if (!result || !result->status.is_success())
        return core::none;
    auto roots = Roots::parse(result->output, keychain);
    if (!roots)
        return core::none;
    return *core::move(roots);
}

core::Result<Roots, RootsError> Roots::load_system() {
    for (Str name : {Str("SSL_CERT_FILE"), Str("CURL_CA_BUNDLE")})
        if (auto path = env::variable(name); path && !path->is_empty())
            return load(*path);
    if (env::system == env::System::macos)
        if (auto roots = load_keychain())
            return *core::move(roots);
    for (Str path : {Str("/etc/ssl/cert.pem"), Str("/etc/ssl/certs/ca-certificates.crt"),
                     Str("/etc/pki/tls/certs/ca-bundle.crt"), Str("/etc/ssl/ca-bundle.pem")})
        if (fs::exists(path))
            return load(path);
    return RootsError{String("the system has no file with the certificates of known authorities; "
                             "SSL_CERT_FILE can name one")};
}

}  // namespace x509
