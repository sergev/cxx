// After ssl_msg.c of Mbed TLS.
module tls;

import core;
import crypto;
import io;

static constexpr int most_useless = 32;

// Protection

void Protection::start_13(const Suite& suite, const Digest& secret) {
    crypto::Secret<32> key;
    Span<u8> bytes = key.resize(crypto::key_size(suite.cipher));
    expand_label(suite.hash, secret, "key", {}, bytes);
    expand_label(suite.hash, secret, "iv", {}, iv_.resize(crypto::nonce_size));
    cipher_.emplace(suite.cipher, bytes);
    secret_ = secret;
    sequence_ = 0;
    is_13_ = true;
}

void Protection::update_13(const Suite& suite) {
    start_13(suite, derive(suite.hash, secret_, "traffic upd", {}));
}

void Protection::start_12(const Suite& suite, Span<const u8> key, Span<const u8> iv) {
    cipher_.emplace(suite.cipher, key);
    iv_.assign(iv);
    sequence_ = 0;
    has_explicit_nonce_ = suite.cipher != crypto::CipherKind::chacha20_poly1305;
}

void Protection::make_nonce(u8* nonce, const u8* explicit_part) const {
    const auto iv = iv_.bytes();
    __builtin_memcpy(nonce, iv.data(), iv.size());
    if (explicit_part)
        __builtin_memcpy(nonce + 4, explicit_part, 8);
    else
        for (usize i = 0; i < 8; i++)
            nonce[4 + i] ^= static_cast<u8>(sequence_ >> (56 - 8 * i));
}

static void write_header(u8* header, Content type, usize size) {
    header[0] = static_cast<u8>(type);
    header[1] = 3;
    header[2] = 3;
    header[3] = static_cast<u8>(size >> 8);
    header[4] = static_cast<u8>(size);
}

// What TLS 1.2 protects in addition to the contents.
static void write_extra(u8* extra, u64 sequence, Content type, usize size) {
    for (usize i = 0; i < 8; i++)
        extra[i] = static_cast<u8>(sequence >> (56 - 8 * i));
    write_header(extra + 8, type, size);
}

void Protection::seal(u8* record, Content type, usize size) {
    if (!cipher_) {
        write_header(record, type, size);
        return;
    }
    u8 nonce[crypto::nonce_size], extra[13];
    u8* data = record + contents_offset();
    if (is_13_) {
        data[size++] = static_cast<u8>(type);
        write_header(record, Content::application, size + crypto::tag_size);
        make_nonce(nonce, nullptr);
        cipher_->seal(nonce, {record, header_size}, {data, size}, {data + size, crypto::tag_size});
    } else {
        write_header(record, type, size + overhead());
        write_extra(extra, sequence_, type, size);
        if (has_explicit_nonce_)
            __builtin_memcpy(record + header_size, extra, 8);  // the number of the record
        make_nonce(nonce, has_explicit_nonce_ ? extra : nullptr);
        cipher_->seal(nonce, extra, {data, size}, {data + size, crypto::tag_size});
    }
    sequence_++;
}

Option<Span<u8>> Protection::open(u8* header, Span<u8> body, Content& type) {
    if (!cipher_)
        return body;
    if (body.size() < overhead())
        return core::none;
    u8 nonce[crypto::nonce_size], extra[13];
    const usize offset = has_explicit_nonce_ ? 8 : 0;
    const usize size = body.size() - offset - crypto::tag_size;
    Span<u8> data = body.slice(offset, offset + size);
    const Span<u8> tag = body.slice_from(offset + size);
    make_nonce(nonce, has_explicit_nonce_ ? body.data() : nullptr);
    if (is_13_) {
        if (type != Content::application || !cipher_->open(nonce, {header, header_size}, data, tag))
            return core::none;
        // The real type is the last byte that is not 0.
        usize end = size;
        while (end > 0 && data[end - 1] == 0)
            end--;
        if (end == 0)
            return core::none;
        type = static_cast<Content>(data[end - 1]);
        data = data.slice(0, end - 1);
    } else {
        write_extra(extra, sequence_, type, size);
        if (!cipher_->open(nonce, extra, data, tag))
            return core::none;
    }
    sequence_++;
    return data;
}

// Records

tls::Error Records::lost(io::Error error) {
    problem_ = tls::Error(error);
    if (side_ == Side::server && error.is_unexpected_end())
        problem_ = tls::Error(tls::ErrorKind::connection_lost, "the client has cut the connection");
    return *problem_;
}

tls::Error Records::fail(Alert alert, tls::Error error) {
    if (!problem_) {
        const u8 data[] = {2, static_cast<u8>(alert)};
        (void)write(Content::alert, data);  // the first error is the one that matters
        problem_ = error;
    }
    return *problem_;
}

tls::Result<void> Records::count_useless() {
    if (++useless_ > most_useless)
        return fail(Alert::unexpected_message, say("the server sends only records without meaning",
                                                        "the client sends only records without meaning"));
    return {};
}

// Waits until there are at least so many bytes.
tls::Result<void> Records::fill(usize size) {
    if (start_ > 0 && start_ + size > sizeof in_) {
        __builtin_memmove(in_, in_ + start_, end_ - start_);
        end_ -= start_;
        start_ = 0;
    }
    while (end_ - start_ < size) {
        // The other side may be waiting for what we have to say.
        if (auto r = flush(); !r)
            return r;
        auto count = source_.read({in_ + end_, sizeof in_ - end_});
        if (!count) {
            // Nothing is lost if the other side is only slow, so this can be tried again.
            if (count.error().is(io::ErrorKind::timed_out))
                return tls::Error(count.error());
            return lost(count.error());
        }
        if (*count == 0)
            return lost(io::Error::unexpected_end());
        end_ += *count;
    }
    return {};
}

// Returns false if this was the end.
tls::Result<bool> Records::handle_alert(Span<const u8> data) {
    if (data.size() != 2)
        return fail(Alert::decode_error, "an alert has the wrong size");
    const u8 alert = data[1];
    if (alert == static_cast<u8>(Alert::close_notify)) {
        has_ended_ = true;
        return false;
    }
    // TLS 1.2 has warnings, such as that the name of the server is not known. In TLS 1.3 only one
    // alert does not end the connection.
    const bool is_warning = reading.is_13() ? alert == static_cast<u8>(Alert::user_canceled)
                                            : data[0] == 1;
    if (!is_warning) {
        problem_ = error_of_alert(side_, alert);
        return *problem_;
    }
    if (auto r = count_useless(); !r)
        return r.error();
    return true;
}

tls::Result<Option<Record>> Records::read() {
    for (;;) {
        if (problem_)
            return *problem_;
        if (has_ended_)
            return Option<Record>();
        if (auto r = fill(header_size); !r)
            return r.error();
        u8* header = in_ + start_;
        Content type = static_cast<Content>(header[0]);
        const usize size = usize(header[3]) << 8 | header[4];
        if (header[0] < 20 || header[0] > 23 || header[1] != 3)
            return fail(Alert::unexpected_message, say("the server does not speak TLS",
                                                        "the client does not speak TLS"));
        if (size > largest_plain + (reading.is_active() ? 256 : 0))
            return fail(Alert::record_overflow, "a record is too long");
        if (auto r = fill(header_size + size); !r)
            return r.error();
        header = in_ + start_;  // it can have moved
        Span<u8> body(header + header_size, size);
        start_ += header_size + size;

        if (type == Content::change_cipher_spec && ignores_change) {
            if (size != 1 || body[0] != 1)
                return fail(Alert::unexpected_message, "a wrong record 'change cipher spec'");
            if (auto r = count_useless(); !r)
                return r.error();
            continue;
        }
        // Data that came too early. Before the keys they look like data that are not encrypted.
        const bool can_be_early =
            type == Content::application && size > 0 && size <= early_bytes_;
        if (can_be_early && !reading.is_active()) {
            early_bytes_ -= size;
            continue;
        }
        // If our first message has made no sense to the client, its alert is not encrypted.
        if (side_ == Side::server && type == Content::alert && reading.is_13() && ignores_change &&
            size == 2) {
            auto goes_on = handle_alert(body);
            if (!goes_on)
                return goes_on.error();
            continue;
        }
        auto data = reading.open(header, body, type);
        if (!data && can_be_early) {
            early_bytes_ -= size;
            continue;
        }
        early_bytes_ = 0;
        if (!data)
            return fail(Alert::bad_record_mac, "somebody has changed the data");
        if (data->size() > largest_plain)
            return fail(Alert::record_overflow, "a record is too long");
        if (type == Content::alert) {
            auto goes_on = handle_alert(*data);
            if (!goes_on)
                return goes_on.error();
            continue;
        }
        if (data->is_empty()) {
            if (type != Content::application || !reading.is_active())
                return fail(Alert::unexpected_message, "an empty record");
            if (auto r = count_useless(); !r)
                return r.error();
            continue;
        }
        if (type == Content::application)
            useless_ = 0;
        return Option<Record>(Record{type, *data});
    }
}

tls::Result<void> Records::write(Content type, Span<const u8> data) {
    if (problem_)
        return *problem_;
    if (is_closed_)
        return tls::Error(tls::ErrorKind::protocol, "the end was already announced");
    do {
        const usize size = core::min(data.size(), largest_plain);
        __builtin_memcpy(out_ + writing.contents_offset(), data.data(), size);
        const usize total = header_size + size + writing.overhead();
        writing.seal(out_, type, size);
        if (auto r = target_.write_all({out_, total}); !r)
            return lost(r.error());
        data = data.slice_from(size);
    } while (!data.is_empty());
    return {};
}

tls::Result<void> Records::flush() {
    if (auto r = target_.flush(); !r)
        return lost(r.error());
    return {};
}

tls::Result<void> Records::close() {
    if (is_closed_)
        return {};
    const u8 data[] = {1, static_cast<u8>(Alert::close_notify)};
    if (auto r = write(Content::alert, data); !r)
        return r;
    is_closed_ = true;
    return flush();
}
