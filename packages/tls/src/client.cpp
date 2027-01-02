module tls;

import core;
import alloc;
import collections;
import crypto;
import io;
import x509;

namespace tls {

// After so many records, a key for AES should not be used any more (RFC 8446, section 5.5).
static constexpr u64 most_records = u64(1) << 24;

struct ClientState {
    ClientState(io::Reader& source, io::Writer& target) : records(source, target), messages(records) {}

    Result<usize> read(Span<u8> buffer);
    Result<void> handle(const Messages::Received& message);
    Result<void> update_writing(bool is_question);

    Records records;
    Messages messages;
    Outcome outcome;
    Span<const u8> rest;  // decrypted, but not read yet
};

// Messages of the server after the handshake.
Result<void> ClientState::handle(const Messages::Received& message) {
    if (auto r = records.count_useless(); !r)
        return r;
    if (!records.reading.is_13()) {
        // The server wants new keys. There is no need to do it.
        if (message.type == Message::hello_request && message.body.is_empty()) {
            if (records.is_closed())
                return {};
            const u8 data[] = {1, static_cast<u8>(Alert::no_renegotiation)};
            return records.write(Content::alert, data);
        }
        return records.fail(Alert::unexpected_message, "the server starts a new handshake");
    }
    if (message.type == Message::new_session_ticket)
        return {};  // for continuing the connection later
    if (message.type != Message::key_update)
        return records.fail(Alert::unexpected_message, "the server sends something unexpected");
    if (message.body.size() != 1 || message.body[0] > 1)
        return records.fail(Alert::illegal_parameter, "a message of the server has a wrong form");
    if (messages.has_rest())
        return records.fail(Alert::unexpected_message, "a message where the key changes");
    records.reading.update_13(*outcome.suite);
    // After the end, we send nothing that would need a key.
    return message.body[0] == 1 && !records.is_closed() ? update_writing(false) : Result<void>();
}

Result<void> ClientState::update_writing(bool is_question) {
    auto update = Output::message(Message::key_update, [&](Output& out) { out.u8_(is_question); });
    if (auto r = records.write(Content::handshake, update.data()); !r)
        return r;
    records.writing.update_13(*outcome.suite);
    return {};
}

Result<usize> ClientState::read(Span<u8> buffer) {
    while (rest.is_empty()) {
        auto record = records.read();
        if (!record)
            return record.error();
        if (!*record)
            return 0;
        if ((*record)->type == Content::application && !messages.has_rest()) {
            rest = (*record)->data;
            break;
        }
        if (auto r = messages.add(**record); !r)
            return r.error();
        for (;;) {
            auto message = messages.take();
            if (!message)
                return message.error();
            if (!*message)
                break;
            if (auto r = handle(**message); !r)
                return r.error();
        }
    }
    const usize size = core::min(rest.size(), buffer.size());
    __builtin_memcpy(buffer.data(), rest.data(), size);
    rest = rest.slice_from(size);
    return size;
}

Client::Client(alloc::Box<ClientState> state) : state_(core::move(state)) {}
Client::Client(Client&& other) = default;
Client& Client::operator=(Client&& other) = default;
Client::~Client() = default;

Result<Client> Client::connect(io::Reader& source, io::Writer& target, Str host,
                               const Options& options) {
    auto state = alloc::Box<ClientState>::make(source, target);
    const Target wanted{host, options.roots, options.protocols, options.now};
    auto outcome = Handshake(state->records, state->messages, wanted).run();
    if (!outcome)
        return outcome.error();
    if (auto r = state->records.flush(); !r)
        return r.error();
    state->outcome = *core::move(outcome);
    return Client(core::move(state));
}

io::Result<usize> Client::read(Span<u8> buffer) {
    if (buffer.is_empty())
        return 0;
    auto result = state_->read(buffer);
    if (!result)
        return result.error().to_io();
    return *result;
}

io::Result<usize> Client::write(Span<const u8> data) {
    if (data.is_empty())
        return 0;
    Records& records = state_->records;
    if (records.writing.sequence() >= most_records) {
        auto result = records.writing.is_13()
                          ? state_->update_writing(true)
                          : Result<void>(Error(ErrorKind::protocol, "too much was sent"));
        if (!result)
            return result.error().to_io();
    }
    const usize size = core::min(data.size(), largest_plain);
    if (auto r = records.write(Content::application, data.slice(0, size)); !r)
        return r.error().to_io();
    return size;
}

io::Result<void> Client::flush() {
    if (auto r = state_->records.flush(); !r)
        return r.error().to_io();
    return {};
}

io::Result<void> Client::finish_writing() {
    if (auto r = state_->records.close(); !r)
        return r.error().to_io();
    return {};
}

Option<Error> Client::problem() const { return state_->records.problem(); }
Version Client::version() const {
    return state_->outcome.suite->is_13 ? Version::tls_1_3 : Version::tls_1_2;
}
crypto::CipherKind Client::cipher() const { return state_->outcome.suite->cipher; }
crypto::Group Client::group() const { return state_->outcome.group; }
Str Client::protocol() const { return state_->outcome.protocol; }

}  // namespace tls
