// A secure connection, from either side.
export module tls:connection;

import core;
import alloc;
import crypto;
import io;
import :error;

namespace tls {
struct Session;
}

export namespace tls {

enum class Version : u8 { tls_1_2, tls_1_3 };
constexpr Str name(Version version) {
    return version == Version::tls_1_2 ? Str("TLS 1.2") : Str("TLS 1.3");
}

// Encrypts what it writes to one stream, and decrypts what it reads from another one. Both are
// usually the same TcpStream. They must outlive it, and must not be used for anything else.
//
// Each call of `write` sends at least one record. Use `io::BufferedWriter` for many small pieces.
class [[nodiscard]] Connection : public io::Reader, public io::Writer {
public:
    Connection(Connection&& other);
    Connection& operator=(Connection&& other);
    ~Connection();

    // Returns 0 when the other side says that this is the end. If the connection is just cut, this
    // fails with "unexpected end": somebody else could have done it.
    io::Result<usize> read(Span<u8> buffer) override;
    io::Result<usize> write(Span<const u8> data) override;
    io::Result<void> flush() override;
    // Tells the other side that no more data will come. Reading is still possible. Without this, it
    // cannot know whether something is missing.
    io::Result<void> finish_writing();

    // What was wrong if reading or writing has failed. More precise than the io::Error.
    Option<Error> problem() const;

    Version version() const;
    crypto::CipherKind cipher() const;
    // How both have agreed on the key. X25519MLKEM768 is safe from quantum computers too.
    crypto::Group group() const;
    // What the server has chosen from the protocols of both, or "".
    Str protocol() const;

protected:
    explicit Connection(alloc::Box<Session> session);

private:
    alloc::Box<Session> session_;
};

}  // namespace tls
