import core;
import cli;
import http;
import io;
import net;
import process;
import site;
import text;
import thread;

int main() {
    net::SocketAddress address{net::IpAddress::local_v4(), 8000};
    text::String directory(".");
    bool quiet = false;
    cli::Parser parser("site", "Shows the files of a directory to web browsers.");
    parser.argument("[<directory>]", directory, "What to show");
    parser.option("--listen <address>", address, "Where browsers can connect");
    parser.flag("-q, --quiet", quiet, "Do not print the requests");
    if (auto status = parser.run())
        return *status;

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
    io::println("http://{}/", *server.address());
    (void)io::stdout().flush();

    using process::Signal;
    auto signals =
        process::Signals::create({Signal::interrupt, Signal::terminate, Signal::hang_up});
    if (!signals) {
        io::eprintln("site: cannot wait for signals: {}", signals.error());
        return 1;
    }
    auto watcher = thread::spawn([&] {
        if (signals->wait())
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
