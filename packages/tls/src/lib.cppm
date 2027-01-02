// Package `tls`: connections that nobody else can read or change, with TLS 1.3 (RFC 8446), and for
// clients also with TLS 1.2 (RFC 5246).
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
// A server needs its certificate and the key for it:
//
//     auto identity = tls::Identity::load("fullchain.pem", "privkey.pem");
//     auto secure = tls::Server::accept(*stream, *stream, *identity);
//
// The server must always prove who it is. There is no way to turn this off; a server for tests can
// have its own certificate, which is added to the roots.
//
// Supported are the ciphers ChaCha20-Poly1305, AES-128-GCM and AES-256-GCM, with a new key for every
// connection, which is agreed upon with X25519MLKEM768, X25519, P-256 or P-384. Not supported:
// certificates for clients, keys for RSA in a server, and continuing an earlier connection.
//
// This is an altered version of parts of Mbed TLS and not the original; see LICENSE.
export module tls;

export import :error;
import :wire;
import :keys;
import :record;
import :handshake;
export import :connection;
export import :client;
export import :identity;
export import :server;
import :negotiation;
import :session;
