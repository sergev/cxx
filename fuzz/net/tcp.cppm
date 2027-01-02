// A network in memory. What the servers send is set by `set_answers`.
export module net:tcp;

import core;
import io;
import time;
import :address;
import :lookup;

export namespace net {

using time::Duration;

// What all servers send. The byte 0xff ends a connection, and the next one continues after it.
void set_answers(Span<const u8> data);

class [[nodiscard]] TcpStream : public io::Reader, public io::Writer {
public:
    static Result<TcpStream> connect(const SocketAddress& address, Option<Duration> timeout);
    Result<usize> read(Span<u8> buffer) override;
    Result<usize> write(Span<const u8> data) override { return data.size(); }
    void set_timeout(Option<Duration> timeout) { waits_ = !timeout || *timeout > Duration(); }
    Result<void> set_no_delay(bool) { return {}; }
    Result<void> finish_writing() { return {}; }
    void shut_down() {}
    Result<SocketAddress> remote_address() const { return SocketAddress{IpAddress::local_v4(), 1}; }

private:
    explicit TcpStream(Span<const u8> rest) : rest_(rest) {}
    Span<const u8> rest_;
    bool waits_ = true;
};

// Nobody connects. Servers are tested without it.
class TcpListener {
public:
    Result<TcpStream> accept();
    void shut_down() {}
    Result<SocketAddress> local_address() const { return SocketAddress{IpAddress::local_v4(), 1}; }
};

}  // namespace net
