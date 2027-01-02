// The side that connects to a server.
export module tls:client;

import core;
import alloc;
import io;
import time;
import x509;
import :error;
import :connection;

export namespace tls {

struct Options {
    // Who may say that a server is the right one.
    const x509::Roots& roots;
    // What will be spoken inside of the connection, such as "http/1.1". The server chooses one, or
    // ignores it.
    Span<const Str> protocols{};
    // For checking certificates.
    time::Timestamp now = time::Timestamp::now();
};

// A connection to a server.
class [[nodiscard]] Client : public Connection {
public:
    // Agrees on a key with the server, and checks that it is this host: a name such as "example.com",
    // or an IP address without brackets.
    static Result<Client> connect(io::Reader& source, io::Writer& target, Str host,
                                  const Options& options);

private:
    using Connection::Connection;
};

}  // namespace tls
