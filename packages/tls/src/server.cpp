module tls;

import core;
import alloc;
import io;

namespace tls {

Result<Server> Server::accept(io::Reader& source, io::Writer& target,
                              Span<const Identity* const> identities, const ServerOptions& options,
                              core::Location at) {
    core::check(!identities.is_empty(), "a server needs an identity", at);
    auto session = alloc::Box<Session>::make(Side::server, source, target);
    auto outcome = Negotiation(session->records, session->messages, identities, options).run();
    if (!outcome) {
        (void)session->records.flush();  // so that the client learns why
        return outcome.error();
    }
    session->outcome = *core::move(outcome);
    return Server(core::move(session));
}

}  // namespace tls
