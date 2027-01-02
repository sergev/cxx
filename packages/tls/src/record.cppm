// Nothing here is exported. Records: the pieces in which everything is sent, mostly encrypted.
export module tls:record;

import core;
import collections;
import crypto;
import io;
import :error;
import :wire;
import :keys;

constexpr usize largest_plain = 16384;
constexpr usize header_size = 5;

// The cipher of one direction. Does nothing before it gets a key.
class Protection {
public:
    // TLS 1.3: everything comes from one secret.
    void start_13(const Suite& suite, const Digest& secret);
    // TLS 1.2: `iv` has 12 bytes for ChaCha20 and 4 for AES.
    void start_12(const Suite& suite, Span<const u8> key, Span<const u8> iv);
    // TLS 1.3: replaces the secret by the one that follows.
    void update_13(const Suite& suite);

    bool is_active() const { return bool(cipher_); }
    bool is_13() const { return is_13_; }
    u64 sequence() const { return sequence_; }

    // How many bytes a record has more than its contents.
    usize overhead() const {
        return !cipher_ ? 0 : crypto::tag_size + (is_13_ ? 1 : has_explicit_nonce_ ? 8 : 0);
    }
    // Encrypts a whole record. It has `size` bytes of contents, which start after the header, or 8
    // bytes later if there is an explicit nonce. Writes the header and the rest.
    void seal(u8* record, Content type, usize size);
    usize contents_offset() const { return header_size + (cipher_ && has_explicit_nonce_ ? 8 : 0); }
    // Decrypts a whole record in place. Returns the contents, and corrects the type. Nothing if
    // somebody has changed it.
    Option<Span<u8>> open(u8* header, Span<u8> body, Content& type);

private:
    void make_nonce(u8* nonce, const u8* explicit_part) const;

    Option<crypto::Cipher> cipher_;
    crypto::Secret<12> iv_;
    Digest secret_;
    u64 sequence_ = 0;
    bool is_13_ = false;
    bool has_explicit_nonce_ = false;  // AES in TLS 1.2
};

struct Record {
    Content type;
    Span<const u8> data;  // valid until the next record is read
};

// Reads and writes records, and looks after alerts. After an error nothing works any more.
class Records {
public:
    Records(Side side, io::Reader& source, io::Writer& target)
        : side_(side), source_(source), target_(target) {}
    Records(const Records&) = delete;

    // The next record that is not empty or an alert without meaning. Nothing after the other side
    // has said that no more will come.
    tls::Result<Option<Record>> read();
    tls::Result<void> write(Content type, Span<const u8> data);

    // Tells the other side what is wrong, and returns the error. Later calls of `read` and `write` return
    // it too.
    tls::Error fail(Alert alert, tls::Error error);
    tls::Error fail(Alert alert, Str text) {
        return fail(alert, tls::Error(tls::ErrorKind::protocol, text));
    }
    // Everything that can be repeated without an effect is counted until something useful comes, so
    // that nobody can keep us busy.
    tls::Result<void> count_useless();
    // Says that no more will come. Then `write` fails.
    tls::Result<void> close();
    tls::Result<void> flush();

    const Option<tls::Error>& problem() const { return problem_; }
    bool is_closed() const { return is_closed_; }

    Side side() const { return side_; }
    // The same with the name of the other side.
    Str say(Str about_server, Str about_client) const {
        return side_ == Side::client ? about_server : about_client;
    }
    // A client can send data before it has an answer, with a key from an earlier connection. We have
    // no such keys, so its records are left out, until one can be decrypted.
    void expect_early_data() { early_bytes_ = most_early_bytes; }

    Protection reading, writing;
    // Whether records `change_cipher_spec` mean nothing. They are left from TLS 1.2, and 1.3 sends
    // them only to look like it.
    bool ignores_change = true;

private:
    tls::Result<void> fill(usize size);
    tls::Error lost(io::Error error);
    tls::Result<bool> handle_alert(Span<const u8> data);

    static constexpr usize most_early_bytes = 65536;

    Side side_;
    io::Reader& source_;
    io::Writer& target_;
    Option<tls::Error> problem_;
    bool has_ended_ = false, is_closed_ = false;
    int useless_ = 0;
    usize early_bytes_ = 0;  // how many can still be left out
    usize start_ = 0, end_ = 0;  // what was received, but not used
    // The largest record, and a part of the next one
    u8 in_[header_size + largest_plain + 256 + 16384];
    u8 out_[header_size + 8 + largest_plain + 1 + crypto::tag_size];
};
