// Package `tls`: connections to servers that nobody else can read or change, with TLS 1.3 (RFC 8446)
// and TLS 1.2 (RFC 5246).
//
//     auto roots = x509::Roots::load_system();
//     auto stream = net::TcpStream::connect("example.com", 443);
//     ...
//     auto secure = tls::Client::connect(*stream, *stream, "example.com", {.roots = *roots});
//     if (!secure)
//         io::eprintln("no secure connection: {}", secure.error());
//     secure->write_text("GET / HTTP/1.0\r\nHost: example.com\r\n\r\n");
//     io::print("{}", *secure->read_text());
//
// The server must always prove who it is. There is no way to turn this off; a server for tests can
// have its own certificate, which is added to the roots.
//
// Supported are the ciphers ChaCha20-Poly1305, AES-128-GCM and AES-256-GCM, with a new key for every
// connection, which is agreed upon with X25519MLKEM768, X25519, P-256 or P-384. Not supported:
// servers, certificates for clients, and continuing an earlier connection.
//
// This is an altered version of parts of Mbed TLS and not the original; see LICENSE.
export module tls;

export import :error;
import :wire;
import :keys;
import :record;
import :handshake;
export import :client;
