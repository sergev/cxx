// Package `net`: addresses, TCP and UDP.
//
//     auto stream = net::TcpStream::connect("example.com", 80);
//     if (!stream)
//         return stream.error();
//     *stream->write_text("GET / HTTP/1.0\r\nHost: example.com\r\n\r\n");
//     io::print("{}", *stream->read_text());
//
// Nothing here is encrypted.
export module net;

export import :address;
import :socket;
export import :lookup;
export import :tcp;
export import :udp;
