// Sends standard input to a server, and prints what it answers.
//
//   client <host> <port> [<address> [lines]]
//
// Connects to the address, or else to the host. With "lines", it waits for an answer after each line. Shows the version, the cipher and the group, or what is wrong,
// on standard error. Without arguments it does nothing.
import core;
import crypto;
import env;
import io;
import net;
import sys;
import text;
import time;
import tls;
import x509;

using core::Str;

static int fail(Str text) {
    io::eprintln("error: {}", text);
    return 1;
}

int main() {
    auto arguments = env::arguments();
    if (arguments.size() < 2) {
        io::println("usage: client <host> <port> [<address>]");
        return 0;
    }
    auto roots = x509::Roots::load_system();
    if (!roots)
        return fail(roots.error().message());
    auto port = text::parse<core::u16>(arguments[1]);
    if (!port)
        return fail("the port is not a number");
    auto stream = net::TcpStream::connect(arguments[arguments.size() > 2 ? 2 : 0], *port,
                                          time::seconds(10));
    if (!stream)
        return fail(stream.error().message());
    stream->set_timeout(time::seconds(10));

    const Str protocols[] = {"http/1.1"};
    auto client = tls::Client::connect(*stream, *stream, arguments[0],
                                       {.roots = *roots, .protocols = protocols});
    if (!client)
        return fail(client.error().message());
    io::eprintln("{}, {}, {}, '{}'", tls::name(client->version()), crypto::name(client->cipher()),
                 crypto::name(client->group()), client->protocol());

    io::HandleReader input(sys::standard_input);
    io::HandleWriter output(sys::standard_output);
    core::u8 buffer[10000];
    auto copy = [&](io::Reader& from, io::Writer& to) -> io::Result<void> {
        for (;;) {
            auto size = from.read(buffer);
            if (!size)
                return size.error();
            if (*size == 0)
                return {};
            if (auto r = to.write_all({buffer, *size}); !r)
                return r;
        }
    };
    io::Result<void> result;
    if (arguments.size() > 3) {
        text::String line;
        for (;;) {
            auto has_line = io::stdin().read_line(line);
            if (!has_line || !*has_line)
                break;
            line.push('\n');
            result = client->write_text(line);
            auto size = result ? client->read(buffer) : io::Result<core::usize>(result.error());
            if (!size)
                result = size.error();
            if (!result)
                break;
            (void)output.write_all({buffer, *size});
        }
    } else {
        result = copy(input, *client);
    }
    if (result)
        result = client->finish_writing();
    if (result)
        result = copy(*client, output);
    if (!result) {
        auto problem = client->problem();
        return fail(problem ? problem->message() : result.error().message());
    }
    return 0;
}
