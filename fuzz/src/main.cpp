// fuzz <target> [options of libFuzzer]
//
// run.py builds and starts this. Each function gets any data, and must not stop the program.
import core;
import collections;
import crypto;
import cxx;
import fmt;
import fs;
import http;
import io;
import json;
import net;
import regex;
import text;
import time;
import tls;
import toml;
import x509;
import zlib;

using collections::Vec;
using core::Option, core::Span, core::Str, core::u8, core::usize;
using text::String;

core::Str certificates();  // from the tests of x509
core::Str first_chain_pem();  // and of tls
core::Str first_key_pem();

extern "C" int LLVMFuzzerRunDriver(int* argc, char*** argv, int (*function)(const u8*, usize));

namespace {

class Collector : public io::Writer {
public:
    explicit Collector(Vec<u8>& target) : target_(target) {}
    io::Result<usize> write(Span<const u8> data) override {
        target_.append(data);
        return data.size();
    }

private:
    Vec<u8>& target_;
};

}  // namespace

// What the data are for, as the first byte says. Removes it.
static usize take_choice(Span<const u8>& data) {
    if (data.is_empty())
        return 0;
    const usize result = data[0];
    data = data.slice_from(1);
    return result;
}

static void check(bool is_right, Str text) {
    if (!is_right)
        core::panic(text);
}

// What a library function wrote must be read back as the same.
static void try_json(Str text) {
    check(json::parse(json::quote(text))->string == text, "json::quote changes a text");
    auto value = json::parse(text);
    if (!value)
        return;
    const String line = fmt::format("{}", *value);
    check(fmt::format("{}", *json::parse(line)) == line, "JSON is not the same again");
    check(fmt::format("{}", *json::parse(value->to_lines())) == line,
          "the lines are another value");
    check(fmt::format("{}", value->clone()) == line, "the copy is another value");
}

static void try_toml(Str text) {
    auto quoted = toml::parse(text::concat("x = ", toml::quote(text), "\n\"\" = 1"));
    check(quoted && quoted->find("x")->string == text, "toml::quote changes a text");
    (void)toml::parse(text);
}

static void try_url(Str text) {
    check(*http::percent_decode(http::percent_encode(text)) == text,
          "percent_encode changes a text");
    (void)http::percent_decode(text);
    const auto base = *http::Url::parse("https://example.com/a/b?c");
    for (bool is_relative : {false, true}) {
        auto url = is_relative ? base.resolve(text) : http::Url::parse(text);
        if (!url)
            continue;
        auto again = http::Url::parse(url->to_string());
        check(bool(again), "an address cannot be read again");
        check(again->to_string() == url->to_string() && again->host == url->host,
              "an address is not the same again");
    }
}

// A pattern and a text, with a zero byte between them. All ways of searching must find the same.
static void try_regex(Span<const u8> data) {
    usize size = 0;
    while (size < data.size() && data[size] != 0)
        size++;
    if (size == data.size())
        return;
    const Str pattern(reinterpret_cast<const char*>(data.data()), size);
    const Str text(reinterpret_cast<const char*>(data.data()) + size + 1, data.size() - size - 1);
    auto fast = regex::Regex::compile(pattern, {.size_limit = 2000});
    auto forgetful = regex::Regex::compile(pattern, {.size_limit = 2000, .memory_limit = 6000});
    auto slow = regex::Regex::compile(pattern, {.size_limit = 2000, .memory_limit = 0});
    check(bool(fast) == bool(slow), "the pattern is valid only once");
    if (!fast)
        return;
    usize from = 0;
    for (int i = 0; i < 20 && from <= text.size(); i++) {
        auto a = fast->captures(text, from), b = forgetful->captures(text, from), c = slow->captures(text, from);
        check(bool(a) == bool(b) && bool(a) == bool(c), "only one way finds a match");
        if (i == 0)
            check(fast->is_match(text) == bool(a) && forgetful->is_match(text) == bool(a), "is_match is wrong");
        if (!a)
            break;
        for (usize k = 0; k < a->size(); k++) {
            auto x = (*a)[k], y = (*b)[k], z = (*c)[k];
            check(bool(x) == bool(y) && bool(x) == bool(z), "only one way finds a group");
            check(!x || (x->position == y->position && x->end() == y->end() && x->position == z->position &&
                         x->end() == z->end()), "the groups are different");
        }
        check((*a)[0]->position >= from, "the match begins too early");
        from = core::max((*a)[0]->end(), (*a)[0]->position + 1);
    }
    (void)fast->replace_all(text, "<$0>");
}

// The first 8 bytes are a moment, whose lowest bit chooses between a file and a rule.
static void try_zone(Span<const u8> data) {
    if (data.size() < 8)
        return;
    core::u64 bits = 0;
    for (u8 byte : data.slice(0, 8))
        bits = bits << 8 | byte;
    data = data.slice_from(8);
    time::Zone zone;
    if (bits % 2 == 0) {
        auto file = time::Zone::from_tzif(data);
        if (!file)
            return;
        zone = *core::move(file);
    } else {
        auto text = text::as_utf8(data);
        if (!text)
            return;
        auto rule = time::Zone::parse(*text);
        if (!rule)
            return;
        zone = *core::move(rule);
    }
    auto moment = time::Timestamp::from_unix_nanoseconds(static_cast<core::i64>(bits));
    for (int i = 0; i < 5; i++) {
        const auto local = zone.at(moment);
        check(local.to_timestamp() == moment, "the local time is another moment");
        if (auto moments = zone.moments_of(local.date(), local.time())) {
            check(moments->kind != time::LocalMoments::Kind::skipped, "a time that exists is skipped");
            check(moments->earlier <= moment && moment <= moments->later, "the moment is not found again");
        }
        auto next = zone.next_change(moment);
        if (!next)
            break;
        check(*next > moment, "the next change is not later");
        moment = *next;
    }
}

static void try_http(Span<const u8> data) {
    const x509::Roots roots;
    http::Options options;
    options.roots = &roots;
    options.size_limit = 5000;
    options.compression = data.size() % 2 == 0;
    const Str method = data.size() % 5 == 0 ? Str("HEAD") : data.size() % 5 == 1 ? Str("POST") : Str("GET");
    http::Client client(options);
    net::set_answers(data);
    for (int i = 0; i < 2; i++) {
        Vec<u8> file;
        Collector writer(file);
        auto response = client.send({.url = "http://example.com/a/b", .method = method}, writer);
        check(file.size() <= options.size_limit, "the file is too large");
        if (response)
            check(response->size == file.size(), "the size is wrong");
    }
}

// Gives at most some bytes at a time.
class PieceReader : public io::Reader {
public:
    PieceReader(Span<const u8> data, usize most) : data_(data), most_(most) {}
    io::Result<usize> read(Span<u8> buffer) override {
        const usize size = core::min(core::min(buffer.size(), most_), data_.size());
        __builtin_memcpy(buffer.data(), data_.data(), size);
        data_ = data_.slice_from(size);
        return size;
    }

private:
    Span<const u8> data_;
    usize most_;
};

static void try_server(Span<const u8> data) {
    const usize choice = take_choice(data);
    // All requests as they were understood. This must not depend on how the bytes arrive.
    auto understand = [&](usize most) {
        String all;
        PieceReader reader(data, most);
        Vec<u8> output;
        Collector writer(output);
        http::serve(reader, writer, [&](http::ServerRequest& request, http::ServerResponse& response) {
            for (Str part : text::split(request.path, "/"))
                check(part != "." && part != "..", "the path leads out of the directory");
            fmt::append(all, "{} {} {} {}\n", request.method, request.target, request.host, request.headers.size());
            (void)request.parameter("a");
            if (choice % 2 == 0) {
                Vec<u8> body;
                const bool is_complete = bool(request.body.read_all(body));
                fmt::append(all, "{}\n", is_complete);
                check(body.size() <= 500, "the body is too large");
                if (bool(request.body_size))
                    check(body.size() <= *request.body_size, "the body has more than it should");
                if (is_complete)  // otherwise it depends on the pieces how much was read before the error
                    all.append(String::from_utf8_lossy(body));
            }
            if (choice % 3 == 0)
                (void)response.start("a/b").write_all(core::bytes_of(request.path));
            else if (choice % 3 == 1)
                (void)response.redirect(request.path);
        }, {.body_limit = 500, .head_limit = 1000});
        return all;
    };
    const String whole = understand(core::max_of<usize>);
    check(whole == understand(1) && whole == understand(7), "the requests depend on the pieces");
}

static void try_zlib(Span<const u8> data) {
    const usize choice = take_choice(data);
    const zlib::Format format = choice % 3 == 0   ? zlib::Format::raw
                                : choice % 3 == 1 ? zlib::Format::zlib
                                                  : zlib::Format::gzip;
    constexpr usize limit = 50'000;
    auto whole = zlib::decompress(data, format, limit);

    // The same in pieces
    zlib::Inflater inflater(format);
    Vec<u8> pieces = Vec<u8>::filled(limit, 0);
    Span<const u8> rest = data;
    usize size = 0;
    zlib::Status status = zlib::Status::ok;
    const usize step_in = 1 + choice / 3 % 9, step_out = 1 + choice / 27 * 60;
    while (size < limit) {
        Span<const u8> input = rest.slice(0, core::min(step_in, rest.size()));
        const usize given = input.size();
        Span<u8> output = pieces.slice(size, core::min(size + step_out, limit));
        const usize space = output.size();
        status = inflater.step(input, output);
        rest = rest.slice_from(given - input.size());
        size += space - output.size();
        if (status != zlib::Status::ok &&
            !(status == zlib::Status::stuck && !rest.is_empty() && input.size() < given))
            break;
        if (given == input.size() && space == output.size())
            break;
    }
    const bool is_complete = status == zlib::Status::end && rest.is_empty();
    if (whole) {
        check(is_complete || size == limit, "only all at once can be decompressed");
        if (is_complete)
            check(Span(*whole) == Span(pieces).slice(0, size), "the pieces give other data");
    } else {
        check(!is_complete || size == limit, "only pieces can be decompressed");
    }

    if (choice % 8 != 0)  // compressing takes more time than all the rest
        return;
    const auto packed = zlib::compress(data, {.format = format});
    check(Span<const u8>(*zlib::decompress(packed, format, data.size())) == data,
          "the data are not the same again");
}

static const x509::Certificate& known_certificate(Str name) {
    static Vec<x509::Certificate> known;
    static Vec<Str> names;
    if (known.is_empty())
        for (Str line : text::lines(certificates())) {
            auto words = text::split_once(line, " ");
            if (!words || words->before != "certificate")
                continue;
            auto parts = text::split_once(words->after, " ");
            Vec<u8> der = Vec<u8>::filled(parts->after.size() / 2, 0);
            (void)text::parse_hex(parts->after, der);
            if (auto certificate = x509::Certificate::parse(der)) {
                known.push(*core::move(certificate));
                names.push(parts->before);
            }
        }
    for (usize i = 0; i < names.size(); i++)
        if (names[i] == name)
            return known[i];
    core::panic("there is no such certificate");
}

static const x509::Roots& known_roots() {
    static x509::Roots roots;
    if (roots.certificates().is_empty())
        roots.add(known_certificate("root").clone());
    return roots;
}

static constexpr auto now = time::Timestamp::from_unix_seconds(1798761600);

// A list of certificates, each after its size in two bytes.
static void try_x509(Span<const u8> data) {
    const usize choice = take_choice(data);
    if (choice % 4 == 3) {
        (void)x509::decode_pem(data, "CERTIFICATE");
        (void)x509::parse_private_key(data);
        (void)x509::Roots::parse(data, "test");
        return;
    }
    Vec<x509::Certificate> chain;
    x509::Roots others;
    while (data.size() >= 2) {
        const usize size = core::min(usize(data[0]) << 8 | data[1], data.size() - 2);
        const auto der = data.slice(2, 2 + size);
        data = data.slice_from(2 + size);
        x509::DerReader reader(der);
        while (reader.take()) {}
        auto certificate = x509::Certificate::parse(der);
        if (!certificate)
            continue;
        check(certificate->bytes() == der, "a certificate has other bytes");
        check(certificate->clone().subject() == certificate->subject(), "a copy has another name");
        if (data.size() < 2 && choice % 4 == 2)
            others.add(*core::move(certificate));
        else
            chain.push(*core::move(certificate));
    }
    if (chain.is_empty())
        return;
    const x509::Roots& roots = choice % 4 == 2 ? others : known_roots();
    for (Str host :
         {Str("good.example"), Str("192.0.2.1"), Str("a.two.example."), Str("2001:db8::1")})
        (void)x509::verify_server(chain, roots, host, now);
}

// In the changed copy of `crypto`: all signatures are good, except those that end with 0xff.
extern "C" bool fuzz_accepts_signatures;

// Checking signatures as it really is, and agreeing on a key.
static void try_crypto(Span<const u8> data) {
    using crypto::Group, crypto::HashKind;
    const usize choice = take_choice(data), hash = choice / 8 % 3;
    const HashKind kind = hash == 0   ? HashKind::sha256
                          : hash == 1 ? HashKind::sha384
                                      : HashKind::sha512;
    auto take = [&](usize size) {
        const auto result = data.slice(0, core::min(size, data.size()));
        data = data.slice_from(result.size());
        return result;
    };
    if (choice % 8 >= 4) {
        const Group group = choice % 8 == 4   ? Group::x25519
                            : choice % 8 == 5 ? Group::p256
                            : choice % 8 == 6 ? Group::p384
                                              : Group::x25519_mlkem768;
        const usize size = choice % 8 <= 5 ? 32 : choice % 8 == 6 ? 48 : 96;
        if (auto pair = crypto::KeyPair::from_secret(group, take(size)))
            (void)pair->agree(data);
        return;
    }
    const usize high = take_choice(data), low = take_choice(data);
    const auto key = take(high << 8 | low), exponent = take(3);
    const crypto::Digest digest(take(hash == 0 ? 32 : hash == 1 ? 48 : 64));
    fuzz_accepts_signatures = false;
    switch (choice % 8) {
    case 0: (void)crypto::verify_ecdsa(Group::p256, key, digest, data); break;
    case 1: (void)crypto::verify_ecdsa(Group::p384, key, digest, data); break;
    case 2: (void)crypto::verify_rsa_pkcs1({key, exponent}, kind, digest, data); break;
    case 3: (void)crypto::verify_rsa_pss({key, exponent}, kind, digest, data); break;
    }
}

static void try_tls(Span<const u8> data) {
    const usize choice = take_choice(data);
    io::MemoryReader source(data);
    Vec<u8> sent;
    Collector target(sent);
    const Str protocols[] = {"http/1.1"};
    tls::Options options{.roots = known_roots(), .now = now};
    if (choice & 1)
        options.protocols = protocols;
    const Str host = choice & 2 ? Str("192.0.2.1") : Str("good.example");
    auto client = tls::Client::connect(source, target, host, options);
    if (!client)
        return;
    (void)client->write(core::bytes_of("hello"));
    u8 buffer[1000];
    usize total = 0;
    while (auto size = client->read(buffer)) {
        if (*size == 0)
            break;
        total += *size;
    }
    check(total <= data.size(), "there are more data than were sent");
    (void)client->finish_writing();
}

static void try_tls_server(Span<const u8> data) {
    static const tls::Identity identity =
        *tls::Identity::parse(core::bytes_of(first_chain_pem()), core::bytes_of(first_key_pem()));
    io::MemoryReader source(data);
    Vec<u8> sent;
    Collector target(sent);
    const Str protocols[] = {"a", "b"};
    auto server = tls::Server::accept(source, target, identity, {.protocols = protocols});
    if (!server)
        return;
    u8 buffer[1000];
    usize total = 0;
    while (auto size = server->read(buffer)) {
        if (*size == 0)
            break;
        total += *size;
        if (!server->write_all(Span<const u8>(buffer, *size)))
            break;
    }
    check(total <= data.size(), "there are more data than were sent");
    (void)server->finish_writing();
}

// Everything that the tool reads, except archives.
static void try_tool(Span<const u8> data) {
    const usize choice = take_choice(data);
    const Str text = *text::as_utf8(data);
    switch (choice % 5) {
    case 0: (void)cxx::parse_manifest(text, "file"); break;
    case 1:
        if (auto index = cxx::parse_index(text, "file")) {
            const String written = cxx::format_index(*index);
            auto again = cxx::parse_index(written, "file");
            check(again && cxx::format_index(*again) == written, "an index is not the same again");
        }
        break;
    case 2:
        if (auto lock = cxx::parse_lock(text, "file")) {
            const String written = cxx::format_lock(*lock);
            auto again = cxx::parse_lock(written, "file");
            check(again && cxx::format_lock(*again) == written, "a lock is not the same again");
        }
        break;
    case 3: (void)cxx::parse_scan(text); break;
    case 4: {
        auto added = cxx::add_dependency(text, "file", "zzz", "0.1", false);
        if (!added)
            break;
        auto manifest = cxx::parse_manifest(*added, "file");
        check(manifest && manifest->find_dependency("zzz"), "the dependency was not added");
        (void)cxx::change_requirement(*added, "file", "zzz", "0.2");
        auto removed = cxx::remove_dependency(*added, "file", "zzz");
        check(!removed || bool(cxx::parse_manifest(*removed, "file")), "the manifest is broken");
    }
    }
}

// The script lets this write only to its own directory, and stops it otherwise.
static void try_archive(Span<const u8> data) {
    (void)cxx::unpack_archive(data, "'p' 1.0.0", "p-1.0.0", "unpacked");
    if (fs::exists("unpacked"))
        check(bool(fs::remove_tree("unpacked")), "the files cannot be removed");
}

template <void (*function)(Str)> static int with_text(const u8* data, usize size) {
    auto text = text::as_utf8({data, size});
    if (!text)
        return -1;  // not interesting
    function(*text);
    return 0;
}
template <void (*function)(Span<const u8>)> static int with_bytes(const u8* data, usize size) {
    function({data, size});
    return 0;
}

int main(int argc, char** argv) {
    struct Target {
        Str name;
        int (*function)(const u8*, usize);
    };
    const Target targets[] = {
        {"json", with_text<try_json>},      {"toml", with_text<try_toml>},
        {"zone", with_bytes<try_zone>},     {"regex", with_bytes<try_regex>},
        {"url", with_text<try_url>},
        {"http", with_bytes<try_http>},     {"server", with_bytes<try_server>},
        {"zlib", with_bytes<try_zlib>},     {"x509", with_bytes<try_x509>},
        {"crypto", with_bytes<try_crypto>}, {"tls", with_bytes<try_tls>},
        {"tls-server", with_bytes<try_tls_server>},
        {"archive", with_bytes<try_archive>},
        {"tool", [](const u8* data, usize size) {
            if (size == 0 || !text::as_utf8({data + 1, size - 1}))
                return -1;
            try_tool({data, size});
            return 0;
        }},
    };
    if (argc > 1)
        for (const Target& target : targets)
            if (target.name == Str::from_c(argv[1])) {
                argv[1] = argv[0];
                argc--;
                argv++;
                return LLVMFuzzerRunDriver(&argc, &argv, target.function);
            }
    io::eprintln("usage: fuzz <target> [options]");
    return 2;
}
