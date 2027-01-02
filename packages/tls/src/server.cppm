// The side that is asked.
export module tls:server;

import core;
import alloc;
import io;
import :error;
import :connection;
import :identity;

export namespace tls {

struct ServerOptions {
    // What can be spoken inside of the connection, such as "http/1.1". The first one that the
    // client knows too is used. If it has sent a list without any of them, there is no connection.
    // If it has sent none, `protocol` is "".
    Span<const Str> protocols{};
};

// A connection to a client, with TLS 1.3. Clients that have only older versions are refused. They
// do not prove who they are.
class [[nodiscard]] Server : public Connection {
public:
    // Agrees on a key with the client, and proves who we are. If there are several identities, the
    // client gets the first one for the name that it wants, or else the first one that it can use.
    // They are only needed during this call. Panics if there are none.
    static Result<Server> accept(io::Reader& source, io::Writer& target,
                                 Span<const Identity* const> identities,
                                 const ServerOptions& options = {},
                                 core::Location at = core::Location::here());
    static Result<Server> accept(io::Reader& source, io::Writer& target, const Identity& identity,
                                 const ServerOptions& options = {}) {
        const Identity* const all[] = {&identity};
        return accept(source, target, all, options);
    }

private:
    using Connection::Connection;
};

}  // namespace tls
