import core;
import collections;
import fmt;
import fs;
import io;
import net;
import store;
import test;
import text;
import thread;
import time;

using core::Str;
using text::String;
using time::Timestamp;

static store::Server make_server(store::Limits limits = {}) {
    return store::Server(*net::TcpListener::bind({net::IpAddress::local_v4(), 0}), store::Table(),
                         core::none, limits);
}

static test::Case requests{"requests", [] {
    store::Server server = make_server();
    for (auto [request, answer] : std::initializer_list<Str[2]>{
             {"PING", "OK"},
             {"GET a", "NONE"},
             {"SET a one two ", "OK"},
             {"GET a", "= one two "},
             {"GET a b", "ERROR use GET <key>"},
             {"SET", "ERROR a key is missing"},
             {"SET empty", "OK"},
             {"GET empty", "= "},
             {"ADD a 1", "ERROR it is not a number"},
             {"ADD n 5", "= 5"},
             {"ADD n -7", "= -2"},
             {"ADD n -9223372036854775807", "ERROR the sum is too large"},
             {"KEYS", "= 3\na\nempty\nn"},
             {"KEYS e", "= 1\nempty"},
             {"DEL a", "OK"},
             {"DEL a", "NONE"},
             {"EXPIRE n x", "ERROR use EXPIRE <key> <seconds>"},
             {"EXPIRE n 0", "OK"},
             {"GET n", "NONE"},
             {"EXPIRE n 5", "NONE"},
             {"get a", "ERROR unknown command 'get'"}})
        test::equal(server.answer(request), answer);
}};

static test::Case encoding{"encoding", [] {
    test::equal(store::encode("a b%\nä"), "a%20b%25%0aä");
    test::equal(*store::decode("a%20b%25%0aä"), "a b%\nä");
    for (Str wrong : {Str("%"), Str("%2"), Str("%zz"), Str("%ff")})
        test::check(!store::decode(wrong));
}};

static test::Case journal{"the file", [] {
    auto directory = *fs::TemporaryDirectory::create();
    String path = directory.join("values");
    auto now = Timestamp::now();
    {
        store::Table table;
        auto journal = *store::Journal::open(path, table);
        *journal.set("a b", "one\r\ntwo", core::none);
        *journal.set("late", "x", now + time::hours(1));
        *journal.set("early", "x", now - time::hours(1));
        *journal.set("gone", "x", core::none);
        *journal.remove("gone");
    }
    // A crash in the middle of a line
    String good = *fs::read_text(path);
    *fs::write_text(path, text::concat(good, "S 0 half"));

    store::Table table;
    auto journal = *store::Journal::open(path, table);
    test::equal(*fs::read_text(path), good);
    test::equal(journal.size(), 5u);
    test::equal(*table.get("a b", now), "one\r\ntwo");
    test::equal(table.keys("", now).size(), 2u);
    test::equal(*table.values().find("late")->expires, now + time::hours(1));
    test::equal(table.clean(now), 1u);
    *journal.compact(table);
    *journal.set("new", "y", core::none);
    store::Table again;
    test::equal(store::Journal::open(path, again)->size(), 3u);
    test::equal(again.size(), 3u);

    *fs::write_text(path, "S 0 a\n");
    test::equal(store::Journal::open(path, table).error(), fmt::format("{}:1: the line is damaged", path));
}};

static String ask(net::TcpStream& stream, Str request) {
    *stream.print("{}\n", request);
    String line;
    (void)io::BufferedReader(stream).read_line(line);
    return line;
}

static test::Case network{"many clients", [] {
    store::Server server = make_server({.clients = 5});
    auto address = *server.address();
    auto thread = thread::spawn([&] { (void)server.run(); });
    thread::parallel(4, [&](core::usize) {
        auto stream = *net::TcpStream::connect(address);
        for (int i = 0; i < 500; i++)
            test::equal(ask(stream, "ADD n 1")[0], '=');
    });
    auto stream = *net::TcpStream::connect(address);
    test::equal(ask(stream, "GET n"), "= 2000");
    const core::u8 wrong[] = {0xff, '\n'};
    *stream.write_all(wrong);
    String line;
    test::check(*io::BufferedReader(stream).read_line(line));
    test::equal(line, "ERROR the request is not UTF-8");

    // `idle` does nothing, and must not keep the server from ending.
    auto idle = *net::TcpStream::connect(address);
    auto last = *net::TcpStream::connect(address);
    test::equal(ask(last, "SHUTDOWN"), "OK");
    thread.join();
}};

static test::Case stopping{"stop", [] {
    store::Server server = make_server();
    auto thread = thread::spawn([&] { (void)server.run(); });
    auto idle = *net::TcpStream::connect(*server.address());
    test::equal(ask(idle, "PING"), "OK");
    server.stop();
    thread.join();
}};
