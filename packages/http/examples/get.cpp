// Prints a file from a web server:
//
//   get <address>
//
// Without an address it does nothing.
import core;
import env;
import http;
import io;

int main() {
    auto arguments = env::arguments();
    if (arguments.is_empty()) {
        io::println("usage: get <address>");
        return 0;
    }
    http::Client client;
    auto response = client.get(arguments[0], io::stdout());
    if (!response) {
        io::eprintln("error: {}", response.error());
        return 1;
    }
    io::eprintln("status {}, {} bytes from {}", response->status, response->size, response->address);
    return response->status == 200 ? 0 : 1;
}
