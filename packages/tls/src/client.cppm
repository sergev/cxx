// A secure connection to a server.
export module tls:client;

import core;
import alloc;
import crypto;
import io;
import time;
import x509;
import :error;

namespace tls {
struct ClientState;
}

export namespace tls {

enum class Version : u8 { tls_1_2, tls_1_3 };
constexpr Str name(Version version) {
    return version == Version::tls_1_2 ? Str("TLS 1.2") : Str("TLS 1.3");
}

struct Options {
    // Who may say that a server is the right one.
    const x509::Roots& roots;
    // What will be spoken inside of the connection, such as "http/1.1". The server chooses one, or
    // ignores it.
    Span<const Str> protocols{};
    // For checking certificates.
    time::Timestamp now = time::Timestamp::now();
};

// Encrypts what it writes to one stream, and decrypts what it reads from another one. Both are
// usually the same TcpStream. They must outlive it, and must not be used for anything else.
//
// Each call of `write` sends at least one record. Use `io::BufferedWriter` for many small pieces.
class [[nodiscard]] Client : public io::Reader, public io::Writer {
public:
    // Agrees on a key with the server, and checks that it is this host: a name such as "example.com",
    // or an IP address without brackets.
    static Result<Client> connect(io::Reader& source, io::Writer& target, Str host,
                                  const Options& options);
    Client(Client&& other);
    Client& operator=(Client&& other);
    ~Client();

    // Returns 0 when the server says that this is the end. If the connection is just cut, this fails
    // with "unexpected end": somebody else could have done it.
    io::Result<usize> read(Span<u8> buffer) override;
    io::Result<usize> write(Span<const u8> data) override;
    io::Result<void> flush() override;
    // Tells the server that no more data will come. Reading is still possible. Without this, the
    // server cannot know whether something is missing.
    io::Result<void> finish_writing();

    // What was wrong if reading or writing has failed. More precise than the io::Error.
    Option<Error> problem() const;

    Version version() const;
    crypto::CipherKind cipher() const;
    // How both have agreed on the key. X25519MLKEM768 is safe from quantum computers too.
    crypto::Group group() const;
    // What the server has chosen from Options::protocols, or "".
    Str protocol() const;

private:
    explicit Client(alloc::Box<ClientState> state);
    alloc::Box<ClientState> state_;
};

}  // namespace tls
