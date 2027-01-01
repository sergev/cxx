// Connections: bytes arrive completely and in their order.
export module net:tcp;

import core;
import io;
import sys;
import time;
import :address;
import :lookup;
import :socket;

export namespace net {

using time::Duration;

// A connection to another program. The destructor ends it.
//
// Each call goes to the system. Use `io::BufferedReader` and `io::BufferedWriter` for many small
// pieces.
class [[nodiscard]] TcpStream : public io::Reader, public io::Writer {
public:
    // Connects to a computer by its name or address. Tries its addresses one after the other,
    // each for at most the given time. If all fail, returns the error of the last one.
    static Result<TcpStream> connect(Str host, u16 port, Option<Duration> timeout = core::none);
    static Result<TcpStream> connect(const SocketAddress& address,
                                     Option<Duration> timeout = core::none);

    // Returns 0 when the other side has finished writing.
    Result<usize> read(Span<u8> buffer) override;
    // Success means only that the system has taken the data, not that they have arrived. Fails
    // with "broken pipe" or "connection reset" if the connection has ended.
    Result<usize> write(Span<const u8> data) override;

    // Tells the other side that no more data will come. Reading is still possible.
    Result<void> finish_writing();

    // Ends the connection in both directions. Another thread may call this while one reads or writes,
    // which then stops waiting: reading gives what has arrived, and then 0, and writing fails with
    // "broken pipe". The object must exist until that thread has finished.
    void shut_down();
    // From now on, reading and writing fail with "timed out" if nothing happens for so long.
    void set_timeout(Option<Duration> timeout) { socket_.set_timeout(timeout); }
    // Normally, the system collects small pieces for a moment before it sends them. This turns
    // it off, which is good for questions that wait for an answer.
    Result<void> set_no_delay(bool no_delay);

    Result<SocketAddress> local_address() const;
    Result<SocketAddress> remote_address() const;
    sys::Handle handle() const { return socket_.handle(); }

private:
    friend class TcpListener;
    explicit TcpStream(Socket socket) : socket_(core::move(socket)) {}
    Socket socket_;
};

// Waits for connections from other programs.
class [[nodiscard]] TcpListener {
public:
    // With port 0, the system chooses one; see `local_address`. `IpAddress::local_v4()` accepts
    // only connections from this computer, and `any_v6()` those from everywhere, on most systems
    // also through IPv4. Fails with "address in use" if another program has the port.
    static Result<TcpListener> bind(const SocketAddress& address);

    // Waits for the next connection. Several threads may do this.
    Result<TcpStream> accept();
    // From now on, `accept` fails with "canceled". Another thread may call this while one waits. The
    // port stays in use as long as this object exists.
    void shut_down() { stop_.set(); }
    // From now on, `accept` fails with "timed out" if nobody connects for so long.
    void set_timeout(Option<Duration> timeout) { timeout_ = timeout; }

    Result<SocketAddress> local_address() const;
    sys::Handle handle() const { return socket_.handle(); }

private:
    TcpListener(Socket socket, Signal stop)
        : socket_(core::move(socket)), stop_(core::move(stop)) {}

    Socket socket_;
    Signal stop_;
    Option<Duration> timeout_;
};

}  // namespace net
