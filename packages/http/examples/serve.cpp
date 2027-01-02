// A server that answers a few addresses, until Ctrl-C:
//
//   serve <address> [<certificates> <key>]
//
// For example: serve 127.0.0.1:8080. With certificates it uses https://, and reads them again after
// `kill -HUP`. Without an address it answers one request of its own.
import core;
import env;
import fmt;
import http;
import io;
import net;
import process;
import text;
import thread;
import tls;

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

// Returns whether it was possible.
static bool load_certificates(http::Server& server, Str certificates, Str key) {
    auto identity = tls::Identity::load(certificates, key);
    if (!identity) {
        io::eprintln("error: {}", identity.error());
        return false;
    }
    server.use_tls(*core::move(identity));
    return true;
}

int main() {
    auto arguments = env::arguments();
    auto address = net::SocketAddress::parse(arguments.is_empty() ? Str("127.0.0.1:0") : arguments[0]);
    const bool is_secure = arguments.size() == 3;
    if (!address || (arguments.size() > 1 && !is_secure)) {
        io::eprintln("usage: serve <address> [<certificates> <key>]");
        return 2;
    }
    auto listener = net::TcpListener::bind(*address);
    if (!listener) {
        io::eprintln("error: {}", listener.error());
        return 1;
    }
    http::Server server(*core::move(listener), {.body_limit = 1'000'000'000});
    if (is_secure && !load_certificates(server, arguments[1], arguments[2]))
        return 1;
    io::println("{}://{}/", is_secure ? Str("https") : Str("http"), *server.address());
    (void)io::stdout().flush();
    using process::Signal;
    auto signals = process::Signals::create({Signal::interrupt, Signal::terminate, Signal::hang_up});
    if (!signals)
        return 1;
    auto other = thread::spawn([&] {
        if (!arguments.is_empty()) {
            // If the new files are damaged, the old certificates stay.
            while (signals->wait() == Signal::hang_up)
                if (is_secure)
                    (void)load_certificates(server, arguments[1], arguments[2]);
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
