// Names of computers on Linux. Other systems have this in their C library: first the file
// /etc/hosts, then questions to the servers in /etc/resolv.conf (RFC 1035).
module sys;

import core;
import :system;

namespace sys {

// Small functions for text, since the package `text` needs this one.

static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

// Takes the next word from a line, or an empty text at its end.
static Str take_word(Str& line) {
    usize start = 0;
    while (start < line.size() && is_space(line[start]))
        start++;
    usize end = start;
    while (end < line.size() && !is_space(line[end]))
        end++;
    Str word = line.slice(start, end);
    line = line.slice_from(end);
    return word;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

static bool is_same_name(Str a, Str b) {
    if (a.size() != b.size())
        return false;
    for (usize i = 0; i < a.size(); i++)
        if (lower(a[i]) != lower(b[i]))
            return false;
    return true;
}

static bool ends_with(Str text, Str end) {
    return text.size() >= end.size() && is_same_name(text.slice_from(text.size() - end.size()), end);
}

// Calls a function for each line of a file, without its comment. Skips lines that are too long.
// A file that does not exist is like an empty one.
template <class F>
static void for_each_line(Str path, F function) {
    auto file = open(path, OpenMode::read);
    if (!file)
        return;
    char buffer[2048];
    usize size = 0;
    bool too_long = false;
    auto use = [&](Str line) {
        for (usize i = 0; i < line.size(); i++) {
            if (line[i] == '#' || line[i] == ';') {
                line = line.slice(0, i);
                break;
            }
        }
        if (!too_long)
            function(line);
        too_long = false;
    };
    for (;;) {
        auto count = read(*file, {reinterpret_cast<u8*>(buffer) + size, sizeof buffer - size});
        if (!count || *count == 0)
            break;
        size += *count;
        usize start = 0;
        for (usize i = 0; i < size; i++) {
            if (buffer[i] == '\n') {
                use(Str(buffer + start, i - start));
                start = i + 1;
            }
        }
        size -= start;
        __builtin_memmove(buffer, buffer + start, size);
        if (size == sizeof buffer) {
            too_long = true;
            size = 0;
        }
    }
    if (size > 0)
        use(Str(buffer, size));
    (void)close(*file);
}

// Collects the results.
struct Found {
    Span<SocketAddress> results;
    usize count = 0;

    void add(const SocketAddress& address) {
        for (usize i = 0; i < count; i++)
            if (results[i] == address)
                return;
        if (count < results.size())
            results[count++] = address;
    }
};

static void look_into_hosts(Str name, Found& found) {
    for_each_line("/etc/hosts", [&](Str line) {
        auto address = parse_address(take_word(line));
        if (!address)
            return;
        for (Str word = take_word(line); !word.is_empty(); word = take_word(line))
            if (is_same_name(word, name))
                found.add(*address);
    });
}

struct Settings {
    SocketAddress servers[3];
    usize server_count = 0;
    char domains[512];  // each one followed by a zero byte
    usize domains_size = 0;
    usize dots = 1;  // a name with fewer points is first tried with the domains
};

static void read_settings(Settings& settings) {
    for_each_line("/etc/resolv.conf", [&](Str line) {
        Str key = take_word(line);
        if (key == "nameserver") {
            auto address = parse_address(take_word(line));
            if (address && settings.server_count < 3) {
                address->port = 53;
                settings.servers[settings.server_count++] = *address;
            }
        } else if (key == "search" || key == "domain") {
            settings.domains_size = 0;  // the last line counts
            for (Str word = take_word(line); !word.is_empty(); word = take_word(line)) {
                if (settings.domains_size + word.size() + 1 > sizeof settings.domains)
                    break;
                __builtin_memcpy(settings.domains + settings.domains_size, word.data(), word.size());
                settings.domains_size += word.size();
                settings.domains[settings.domains_size++] = '\0';
            }
        } else if (key == "options") {
            constexpr Str start = "ndots:";
            for (Str word = take_word(line); !word.is_empty(); word = take_word(line))
                if (word.size() == start.size() + 1 && word.slice(0, start.size()) == start)
                    settings.dots = static_cast<usize>(word[start.size()] - '0');
        }
    });
    if (settings.server_count == 0)
        settings.servers[settings.server_count++] = {{127, 0, 0, 1}, false, 53, 0};
}

enum : u16 { type_ipv4 = 1, type_ipv6 = 28 };

// A question, as it is sent. The first 2 bytes are for TCP, which starts with the size.
struct Question {
    u8 bytes[2 + 12 + 256 + 4];
    usize size = 0;  // without those 2

    // Returns false if the name is not possible.
    bool make(Str name, u16 type) {
        u8* out = bytes + 2;
        random_bytes({out, 2});       // the number of the question
        const u8 header[10] = {1, 0,  // "recursion desired"
                               0, 1, 0, 0, 0, 0, 0, 0};
        __builtin_memcpy(out + 2, header, 10);
        size = 12;
        if (!name.is_empty() && name[name.size() - 1] == '.')
            name = name.slice(0, name.size() - 1);
        if (name.is_empty() || name.size() > 253)
            return false;
        // Each part of the name follows its size.
        usize start = 0;
        for (usize i = 0; i <= name.size(); i++) {
            if (i < name.size() && name[i] != '.')
                continue;
            usize part = i - start;
            if (part == 0 || part > 63)
                return false;
            out[size++] = static_cast<u8>(part);
            __builtin_memcpy(out + size, name.data() + start, part);
            size += part;
            start = i + 1;
        }
        const u8 end[5] = {0, static_cast<u8>(type >> 8), static_cast<u8>(type), 0, 1};
        __builtin_memcpy(out + size, end, 5);
        size += 5;
        bytes[0] = static_cast<u8>(size >> 8);
        bytes[1] = static_cast<u8>(size);
        return true;
    }
    Span<const u8> message() const { return {bytes + 2, size}; }
};

enum class Answer : u8 {
    none,       // not an answer to this question; keep waiting
    good,       // perhaps without addresses
    no_name,    // there is no such name
    too_long,   // ask again with TCP
    failed,     // ask another server
};

// Checks an answer and takes the addresses. Everything in it may be wrong or malicious.
static Answer read_answer(Span<const u8> answer, const Question& question, u16 type, Found& found) {
    Span asked = question.message();
    if (answer.size() < asked.size() || answer[0] != asked[0] || answer[1] != asked[1] ||
        !(answer[2] & 0x80))
        return Answer::none;
    // It must repeat the question. Some servers change the case of letters.
    for (usize i = 12; i < asked.size(); i++)
        if (lower(static_cast<char>(answer[i])) != lower(static_cast<char>(asked[i])))
            return Answer::none;
    u8 code = answer[3] & 15;
    if (code == 3)
        return Answer::no_name;
    if (code != 0)
        return Answer::failed;
    if (answer[2] & 2)
        return Answer::too_long;
    auto number = [&](usize at) { return static_cast<u16>(answer[at] << 8 | answer[at + 1]); };
    usize at = asked.size();
    for (u32 rest = number(6); rest > 0; rest--) {
        // Skip the name, which ends with a zero byte or with a reference of two bytes.
        while (at < answer.size() && answer[at] != 0 && answer[at] < 0xc0)
            at += usize(answer[at]) + 1;
        if (at >= answer.size())
            return Answer::failed;
        at += answer[at] == 0 ? 1 : 2;
        if (at + 10 > answer.size())
            return Answer::failed;
        u16 found_type = number(at), size = number(at + 8);
        at += 10;
        if (at + size > answer.size())
            return Answer::failed;
        if (found_type == type && size == (type == type_ipv6 ? 16 : 4)) {
            SocketAddress address;
            address.is_ipv6 = type == type_ipv6;
            __builtin_memcpy(address.ip, answer.data() + at, size);
            found.add(address);
        }
        at += size;
    }
    return Answer::good;
}

static constexpr i64 patience = 5'000'000'000;  // for one server

static Answer ask_with_tcp(const SocketAddress& server, const Question& question, u16 type,
                           Found& found) {
    auto socket = open_socket(SocketKind::stream, server.is_ipv6);
    if (!socket)
        return Answer::failed;
    Answer result = Answer::failed;
    i64 end = steady_clock() + patience;
    static constexpr usize capacity = 65536 + 2;
    auto memory = map_memory(capacity);
    if (memory && connect(*socket, server, patience) &&
        send(*socket, {question.bytes, question.size + 2})) {
        u8* buffer = static_cast<u8*>(*memory);
        usize size = 0, wanted = 2;
        while (size < wanted) {
            PollItem items[] = {{*socket, true, false}};
            auto ready = poll(items, core::max(end - steady_clock(), 0));
            if (!ready || !*ready)
                break;
            auto count = receive(*socket, {buffer + size, wanted - size});
            if (!count || *count == 0)
                break;
            size += *count;
            if (size == 2)
                wanted = 2 + (usize(buffer[0]) << 8 | buffer[1]);
        }
        if (size == wanted && size > 2)
            result = read_answer({buffer + 2, size - 2}, question, type, found);
        if (result == Answer::none || result == Answer::too_long)
            result = Answer::failed;
    }
    if (memory)
        unmap_memory(*memory, capacity);
    (void)close(*socket);
    return result;
}

// Asks one server for both kinds of addresses at the same time.
static Answer ask(const SocketAddress& server, Str name, Found& found) {
    constexpr u16 types[2] = {type_ipv4, type_ipv6};
    Question questions[2];
    for (int i = 0; i < 2; i++)
        if (!questions[i].make(name, types[i]))
            return Answer::no_name;
    auto socket = open_socket(SocketKind::datagram, server.is_ipv6);
    if (!socket)
        return Answer::failed;
    // IPv4 first, in whatever order the answers come.
    SocketAddress other_results[32];
    Found kinds[2] = {found, {other_results}};
    Answer answers[2] = {Answer::none, Answer::none};
    // Since the socket is connected, only answers from this server arrive.
    // If there is no server, the system may already know it when the second question is sent.
    if (connect(*socket, server) && send(*socket, questions[0].message()) &&
        send(*socket, questions[1].message())) {
        i64 end = steady_clock() + patience;
        while (answers[0] == Answer::none || answers[1] == Answer::none) {
            PollItem items[] = {{*socket, true, false}};
            auto ready = poll(items, core::max(end - steady_clock(), 0));
            if (!ready || !*ready)
                break;
            u8 buffer[1500];
            auto count = receive(*socket, buffer);
            if (!count)
                break;  // for example, there is no server at this address
            for (int i = 0; i < 2; i++) {
                if (answers[i] != Answer::none)
                    continue;
                answers[i] = read_answer({buffer, *count}, questions[i], types[i], kinds[i]);
                if (answers[i] == Answer::too_long)
                    answers[i] = ask_with_tcp(server, questions[i], types[i], kinds[i]);
            }
        }
    }
    (void)close(*socket);
    found.count = kinds[0].count;
    for (usize i = 0; i < kinds[1].count; i++)
        found.add(kinds[1].results[i]);
    for (Answer answer : {Answer::good, Answer::no_name})
        if (answers[0] == answer || answers[1] == answer)
            return answer;
    return Answer::failed;
}

Result<usize> lookup_host(Str name, Span<SocketAddress> results) {
    Found found{results};
    Str plain = !name.is_empty() && name[name.size() - 1] == '.' ? name.slice(0, name.size() - 1) : name;
    look_into_hosts(plain, found);
    if (found.count == 0 && (is_same_name(plain, "localhost") || ends_with(plain, ".localhost"))) {
        // These names always mean this computer (RFC 6761).
        found.add({{127, 0, 0, 1}});
        found.add({{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1}, true});
    }
    if (found.count > 0)
        return found.count;
    if (plain.is_empty() || plain.size() > 253)
        return Error(ErrorKind::host_not_found);

    Settings settings;
    read_settings(settings);
    bool failed = false;
    // Returns whether to stop.
    auto try_name = [&](Str full_name) {
        for (int attempt = 0; attempt < 2; attempt++) {
            for (usize i = 0; i < settings.server_count; i++) {
                switch (ask(settings.servers[i], full_name, found)) {
                case Answer::good: return found.count > 0;
                case Answer::no_name: return false;
                default: break;
                }
            }
        }
        failed = true;
        return true;
    };
    auto try_domains = [&] {
        for (usize start = 0; start < settings.domains_size;) {
            Str domain = Str::from_c(settings.domains + start);
            start += domain.size() + 1;
            char full_name[512 + 256];
            __builtin_memcpy(full_name, plain.data(), plain.size());
            full_name[plain.size()] = '.';
            __builtin_memcpy(full_name + plain.size() + 1, domain.data(), domain.size());
            if (try_name(Str(full_name, plain.size() + 1 + domain.size())))
                return true;
        }
        return false;
    };
    usize dots = 0;
    for (char c : plain)
        dots += c == '.';
    if (plain.size() != name.size())
        (void)try_name(plain);  // a point at the end means that the name is complete
    else if (dots >= settings.dots)
        (void)(try_name(plain) || try_domains());
    else
        (void)(try_domains() || try_name(plain));
    if (found.count > 0)
        return found.count;
    return Error(failed ? ErrorKind::timed_out : ErrorKind::host_not_found);
}

}  // namespace sys
