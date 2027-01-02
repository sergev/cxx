// Nothing here is exported. What a connection needs after the handshake.
export module tls:session;

import core;
import io;
import :error;
import :record;
import :handshake;

// The largest message of each side. Those of a server have certificates.
constexpr usize largest_of_server = usize(1) << 17, largest_of_client = usize(1) << 15;

namespace tls {

struct Session {
    Session(Side side, io::Reader& source, io::Writer& target)
        : records(side, source, target),
          messages(records, side == Side::client ? largest_of_server : largest_of_client) {}

    Result<usize> read(Span<u8> buffer);
    Result<void> handle(const Messages::Received& message);
    Result<void> update_writing(bool is_question);

    Records records;
    Messages messages;
    Outcome outcome;
    Span<const u8> rest;  // decrypted, but not read yet
};

}  // namespace tls
