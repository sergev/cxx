// Packets: each one arrives as a whole or not at all, and in any order.
export module net:udp;

import core;
import io;
import sys;
import time;
import :address;
import :lookup;
import :socket;
import :tcp;

export namespace net {

class [[nodiscard]] UdpSocket {
public:
    // With port 0, the system chooses one. To send only, use `IpAddress::any_v4()` or `any_v6()`,
    // as the other side does.
    static Result<UdpSocket> bind(const SocketAddress& address);

    // Sends one packet. Success does not mean that it arrives. Packets above 1200 bytes are less
    // likely to, and fail above about 65500.
    Result<void> send_to(Span<const u8> data, const SocketAddress& address);

    struct Received {
        usize size;
        SocketAddress from;
    };
    // Waits for a packet. What does not fit into the buffer is lost.
    Result<Received> receive_from(Span<u8> buffer);
    // From now on, `receive_from` fails with "canceled". Another thread may call this while one waits.
    void shut_down() { stop_.set(); }
    // From now on, receiving fails with "timed out" if nothing arrives for so long.
    void set_timeout(Option<Duration> timeout) { timeout_ = timeout; }
    // Allows to send to the address of all computers in a network.
    Result<void> set_broadcast(bool broadcast);

    Result<SocketAddress> local_address() const;
    sys::Handle handle() const { return socket_.handle(); }

private:
    UdpSocket(Socket socket, Signal stop)
        : socket_(core::move(socket)), stop_(core::move(stop)) {}

    Socket socket_;
    Signal stop_;
    Option<Duration> timeout_;
};

}  // namespace net
