// A server that answers a few addresses, until Ctrl-C:
//
//   serve <address>
//
// For example: serve 127.0.0.1:8080. Without an address it answers one request of its own.
import core;
import env;
import fmt;
import http;
import io;
import net;
import process;
import text;
import thread;

using core::Str;

static void answer(http::ServerRequest& request, http::ServerResponse& response) {
    if (request.path == "/") {
        (void)response.send("text/html; charset=utf-8",
                            "<!DOCTYPE html><title>serve</title><form action=\"/hello\">"
                            "Your name: <input name=\"name\"></form>\n");
    } else if (request.path == "/hello") {
        (void)response.send_text(
            text::concat("Hello, ", request.parameter("name").value_or(text::String("world")), "!\n"));
    } else if (request.path == "/echo" && request.method == "POST") {
        // Sends everything back, also if it is larger than the memory.
        io::Writer& out = response.start("application/octet-stream", request.body_size);
        core::u8 buffer[16384];
        for (;;) {
            auto count = request.body.read(buffer);
            if (!count)
                return response.cancel();
            if (*count == 0 || !out.write_all(core::Span<const core::u8>(buffer, *count)))
                return;
        }
    } else {
        (void)response.send_error(404);
    }
}

int main() {
    auto arguments = env::arguments();
    auto address = net::SocketAddress::parse(arguments.is_empty() ? Str("127.0.0.1:0") : arguments[0]);
    if (!address) {
        io::eprintln("usage: serve <address>");
        return 2;
    }
    auto listener = net::TcpListener::bind(*address);
    if (!listener) {
        io::eprintln("error: {}", listener.error());
        return 1;
    }
    http::Server server(*core::move(listener), {.body_limit = 1'000'000'000});
    io::println("http://{}/", *server.address());
    (void)io::stdout().flush();
    using process::Signal;
    auto signals = process::Signals::create({Signal::interrupt, Signal::terminate});
    if (!signals)
        return 1;
    auto other = thread::spawn([&] {
        if (!arguments.is_empty()) {
            (void)signals->wait();
        } else {
            http::Client client;
            (void)client.get(fmt::format("http://{}/hello?name=you", *server.address()), io::stdout());
        }
        server.shut_down();
    });
    server.run(answer);
    signals->shut_down();
    return 0;
}
