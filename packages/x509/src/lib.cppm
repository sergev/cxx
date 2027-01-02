// Package `x509`: certificates (RFC 5280). They tell which public key belongs to a server, and are
// signed by an authority that the user trusts.
//
//     auto roots = x509::Roots::load_system();
//     ...
//     auto result = x509::verify_server(chain, *roots, "example.com", time::Timestamp::now());
//     if (!result)
//         io::eprintln("this is not example.com: {}", result.error());
//
// The package `tls` does this for every connection.
//
// Not supported: lists of certificates that were withdrawn (CRL and OCSP), and names of servers in
// the field "common name", which is obsolete.
//
// This is an altered version of parts of Mbed TLS and not the original; see LICENSE.
export module x509;

export import :error;
export import :der;
export import :certificate;
export import :key;
export import :pem;
export import :roots;
export import :verify;
