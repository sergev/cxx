module store;

import core;
import collections;
import fmt;
import io;
import net;
import sync;
import text;
import thread;
import time;

namespace store {

// The first word, and what follows it.
static text::Halves split_word(Str line) {
    return text::split_once(line, " ").value_or({line, ""});
}

static bool is_change(Str command) {
    return command == "SET" || command == "DEL" || command == "ADD" || command == "EXPIRE";
}

String Server::answer(Str request) {
    requests_.add(1);
    auto [command, rest] = split_word(request);
    if (is_change(command)) {
        auto [key, value] = split_word(rest);
        if (key.is_empty())
            return String("ERROR a key is missing");
        return change(command, key, value);
    }
    if (command == "GET") {
        if (rest.is_empty() || text::contains(rest, " "))
            return String("ERROR use GET <key>");
        auto data = data_.lock();
        auto value = data->table.get(rest, Timestamp::now());
        return value ? text::concat("= ", *value) : String("NONE");
    }
    if (command == "KEYS") {
        auto keys = data_.lock()->table.keys(rest, Timestamp::now());
        String result = fmt::format("= {}", keys.size());
        for (const String& key : keys) {
            result.push('\n');
            result.append(key);
        }
        return result;
    }
    if (command == "STATS") {
        usize size = data_.lock()->table.size();
        return fmt::format("= {} values, {} clients, {} requests, up {}", size, connected_.load(),
                           requests_.load(), time::seconds(start_.elapsed().to_seconds()));
    }
    if (command == "PING")
        return String("OK");
    return fmt::format("ERROR unknown command '{}'", command);
}

String Server::change(Str command, Str key, Str rest) {
    auto now = Timestamp::now();
    auto data = data_.lock();
    Table& table = data->table;
    auto failed = [](const io::Error& error) {
        return fmt::format("ERROR cannot write the change: {}", error);
    };
    // First the file, then the table: nobody sees a value that could be lost.
    auto store = [&](Str value, Option<Timestamp> expires) -> Option<String> {
        if (data->journal)
            if (auto r = data->journal->set(key, value, expires); !r)
                return failed(r.error());
        table.set(key, value, expires);
        return core::none;
    };
    String result("OK");
    if (command == "SET") {
        if (auto problem = store(rest, core::none))
            return *core::move(problem);
    } else if (command == "DEL") {
        if (!table.get(key, now))
            return String("NONE");
        if (data->journal)
            if (auto r = data->journal->remove(key); !r)
                return failed(r.error());
        (void)table.remove(key, now);
    } else if (command == "ADD") {
        auto old = text::parse<i64>(table.get(key, now).value_or("0")), more = text::parse<i64>(rest);
        i64 sum;
        if (!old || !more)
            return String("ERROR it is not a number");
        if (__builtin_add_overflow(*old, *more, &sum))
            return String("ERROR the sum is too large");
        auto value = table.values().find(key);
        auto expires = value && old ? value->expires : Option<Timestamp>();
        if (auto problem = store(fmt::format("{}", sum), expires))
            return *core::move(problem);
        result = fmt::format("= {}", sum);
    } else {
        auto seconds = text::parse<u32>(rest);
        if (!seconds)
            return String("ERROR use EXPIRE <key> <seconds>");
        auto old = table.get(key, now);
        if (!old)
            return String("NONE");
        String value(*old);  // `store` replaces what `old` refers to
        if (auto problem = store(value, now + time::seconds(*seconds)))
            return *core::move(problem);
    }
    // Most of the file is out of date.
    if (data->journal && data->journal->size() > 2 * table.size() + 1000) {
        table.clean(now);
        if (auto r = data->journal->compact(table); !r)
            io::eprintln("store: cannot shorten the file: {}", r.error());
    }
    return result;
}

// Another thread cannot end a `read` that waits. So this one looks from time to time whether the
// server is stopping. It stands below the buffer, because `read_line` loses a part of a line when it
// fails.
class PatientReader : public io::Reader {
public:
    PatientReader(net::TcpStream& stream, time::Duration idle, const sync::Atomic<bool>& is_stopping)
        : stream_(stream), idle_(idle), is_stopping_(is_stopping) {
        stream_.set_timeout(time::milliseconds(200));
    }
    io::Result<usize> read(core::Span<core::u8> buffer) override {
        auto start = time::Instant::now();
        for (;;) {
            auto count = stream_.read(buffer);
            if (count || !count.error().is(io::ErrorKind::timed_out) || start.elapsed() > idle_)
                return count;
            if (is_stopping_.load())
                return usize(0);
        }
    }

private:
    net::TcpStream& stream_;
    time::Duration idle_;
    const sync::Atomic<bool>& is_stopping_;
};

void Server::serve(net::TcpStream& client) {
    (void)client.set_no_delay(true);
    PatientReader patient(client, limits_.idle, is_stopping_);
    io::BufferedReader reader(patient);
    String line;
    while (!is_stopping_.load()) {
        auto more = reader.read_line(line);
        if (!more) {
            if (more.error().is_invalid_text())
                (void)client.write_text("ERROR the request is not UTF-8\n");
            return;
        }
        if (!*more || line == "QUIT")
            return;
        if (line == "SHUTDOWN") {
            (void)client.write_text("OK\n");
            return stop();
        }
        String text = answer(line);
        text.push('\n');
        if (!client.write_text(text))
            return;
    }
}

void Server::stop() {
    is_stopping_.store(true);
    // `accept` cannot be interrupted, so connect to ourselves.
    if (auto address = listener_.local_address()) {
        if (address->ip.is_any())
            address->ip = address->ip.is_ipv4() ? net::IpAddress::local_v4() : net::IpAddress::local_v6();
        (void)net::TcpStream::connect(*address, time::seconds(1));
    }
}

io::Result<void> Server::run() {
    // The destructors wait for all threads.
    Vec<thread::Thread<void>> threads;
    while (!is_stopping_.load()) {
        auto client = listener_.accept();
        if (is_stopping_.load())
            break;
        if (!client) {
            // Most likely there are too many open files. Some will be closed soon.
            io::eprintln("store: cannot accept a client: {}", client.error());
            time::sleep(time::milliseconds(100));
            continue;
        }
        threads.retain([](const thread::Thread<void>& t) { return !t.is_finished(); });
        if (connected_.load() >= limits_.clients) {
            (void)client->write_text("ERROR there are too many clients\n");
            continue;
        }
        connected_.add(1);
        auto thread = thread::try_spawn([this, stream = *core::move(client)]() mutable {
            serve(stream);
            connected_.subtract(1);
        });
        if (thread)
            threads.push(*core::move(thread));
        else
            connected_.subtract(1);
    }
    return {};
}

}  // namespace store
