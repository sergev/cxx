module tls;

import core;
import alloc;
import io;
import x509;

namespace tls {

Result<Client> Client::connect(io::Reader& source, io::Writer& target, Str host,
                               const Options& options) {
    auto session = alloc::Box<Session>::make(Side::client, source, target);
    const Target wanted{host, options.roots, options.protocols, options.now};
    auto outcome = Handshake(session->records, session->messages, wanted).run();
    if (!outcome)
        return outcome.error();
    if (auto r = session->records.flush(); !r)
        return r.error();
    session->outcome = *core::move(outcome);
    return Client(core::move(session));
}

}  // namespace tls
