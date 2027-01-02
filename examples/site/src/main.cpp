import core;
import cli;
import http;
import io;
import net;
import process;
import site;
import text;
import thread;
import tls;

using core::Str;

int main() {
    net::SocketAddress address{net::IpAddress::local_v4(), 8000};
    text::String directory(".");
    text::String certificate, key;
    bool quiet = false;
    cli::Parser parser("site", "Shows the files of a directory to web browsers.");
    parser.argument("[<directory>]", directory, "What to show");
    parser.option("--listen <address>", address, "Where browsers can connect");
    parser.option("--certificate <file>", certificate, "Use https:// with the certificates in this file");
    parser.option("--key <file>", key, "The private key for --certificate");
    parser.flag("-q, --quiet", quiet, "Do not print the requests");
    if (auto status = parser.run())
        return *status;
    const bool is_secure = !certificate.is_empty();
    if (is_secure == key.is_empty()) {
        io::eprintln("site: --certificate and --key need each other");
        return 2;
    }

    auto files = site::Files::open(directory);
    if (!files) {
        io::eprintln("site: cannot read the directory '{}': {}", directory, files.error());
        return 2;
    }
    auto listener = net::TcpListener::bind(address);
    if (!listener) {
        io::eprintln("site: cannot listen at {}: {}", address, listener.error());
        return 1;
    }
    http::Server server(*core::move(listener));
    // Returns false after an error. Then the old certificates stay.
    auto load_certificates = [&] {
        auto identity = tls::Identity::load(certificate, key);
        if (!identity) {
            io::eprintln("site: {}", identity.error());
            return false;
        }
        server.use_tls(*core::move(identity));
        return true;
    };
    if (is_secure && !load_certificates())
        return 2;
    io::println("{}://{}/", is_secure ? Str("https") : Str("http"), *server.address());
    (void)io::stdout().flush();

    using process::Signal;
    auto signals =
        process::Signals::create({Signal::interrupt, Signal::terminate, Signal::hang_up});
    if (!signals) {
        io::eprintln("site: cannot wait for signals: {}", signals.error());
        return 1;
    }
    auto watcher = thread::spawn([&] {
        // As many servers, it reads the certificates again after `kill -HUP`.
        auto signal = signals->wait();
        for (; signal == Signal::hang_up && is_secure; signal = signals->wait())
            (void)load_certificates();
        if (signal)
            server.shut_down();
    });
    server.run([&](http::ServerRequest& request, http::ServerResponse& response) {
        files->answer(request, response);
        if (!quiet)
            io::println("{} {} {} {}", request.remote.ip, request.method, request.target,
                        response.status);
    });
    signals->shut_down();
    return 0;
}
