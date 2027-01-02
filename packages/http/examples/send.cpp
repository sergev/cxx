// Sends a request with any method, and prints the answer:
//
//   send <method> <address> [<text>]
//
// Without arguments it does nothing. The server may compress its answer.
import core;
import env;
import http;
import io;

int main() {
    auto arguments = env::arguments();
    if (arguments.size() < 2) {
        io::println("usage: send <method> <address> [<text>]");
        return 0;
    }
    http::Client client({.size_limit = 100'000'000, .compression = true});
    const http::Request::Header headers[] = {{"Content-Type", "text/plain; charset=utf-8"}};
    http::Request request{.url = arguments[1], .method = arguments[0]};
    if (arguments.size() > 2) {
        request.headers = headers;
        request.body = core::bytes_of(arguments[2]);
    }
    auto response = client.send(request, io::stdout());
    if (!response) {
        io::eprintln("error: {}", response.error());
        return 1;
    }
    io::eprintln("status {}, {} bytes from {}", response->status, response->size, response->url);
    for (const auto& header : response->headers)
        io::eprintln("{}: {}", header.name, header.value);
    return response->status < 400 ? 0 : 1;
}
