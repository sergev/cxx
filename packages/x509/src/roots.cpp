module x509;

import core;
import collections;
import env;
import fmt;
import fs;
import text;

namespace x509 {

core::Result<Roots, RootsError> Roots::load(Str path) {
    auto data = fs::read_bytes(path);
    if (!data)
        return RootsError{fmt::format("cannot read '{}': {}", path, data.error())};
    auto parts = decode_pem(*data, "CERTIFICATE");
    if (!parts)
        return RootsError{fmt::format("'{}' is not a valid file with certificates", path)};
    Roots result;
    for (const Vec<u8>& part : *parts)
        if (auto certificate = Certificate::parse(part))
            result.add(*core::move(certificate));
    if (result.certificates().is_empty())
        return RootsError{fmt::format("there are no certificates in '{}'", path)};
    return result;
}

core::Result<Roots, RootsError> Roots::load_system() {
    for (Str name : {Str("SSL_CERT_FILE"), Str("CURL_CA_BUNDLE")})
        if (auto path = env::variable(name); path && !path->is_empty())
            return load(*path);
    for (Str path : {Str("/etc/ssl/cert.pem"), Str("/etc/ssl/certs/ca-certificates.crt"),
                     Str("/etc/pki/tls/certs/ca-bundle.crt"), Str("/etc/ssl/ca-bundle.pem")})
        if (fs::exists(path))
            return load(path);
    return RootsError{String("the system has no file with the certificates of known authorities; "
                             "SSL_CERT_FILE can name one")};
}

}  // namespace x509
