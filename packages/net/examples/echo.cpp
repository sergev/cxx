// A server that sends back what it gets, and a client that talks to it.
import core;
import io;
import net;
import text;
import thread;

static void serve(net::TcpListener& listener) {
    auto client = listener.accept();
    if (!client)
        return;
    io::BufferedReader reader(*client);
    text::String line;
    for (;;) {
        auto more = reader.read_line(line);
        if (!more || !*more || !client->print("you said: {}\n", line))
            return;
    }
}

static io::Result<void> talk(const net::SocketAddress& server) {
    auto stream = net::TcpStream::connect(server);
    if (!stream)
        return stream.error();
    if (auto r = stream->write_text("hello\ngoodbye\n"); !r)
        return r;
    if (auto r = stream->finish_writing(); !r)
        return r;
    auto answer = stream->read_text();
    if (!answer)
        return answer.error();
    io::print("{}", *answer);
    return {};
}

int main() {
    auto listener = net::TcpListener::bind({net::IpAddress::local_v4(), 0});
    if (!listener) {
        io::eprintln("cannot listen: {}", listener.error());
        return 1;
    }
    auto server = thread::spawn([&] { serve(*listener); });
    if (auto r = talk(*listener->local_address()); !r) {
        io::eprintln("the connection failed: {}", r.error());
        return 1;
    }
    return 0;
}
