// The same tasks as in reference/main.cpp, in the same order, with this library.
//
//   bench <directory with files> [filter]
//
// Prints the name of each task, the shortest time in nanoseconds, and a number that depends on the
// result. run.py compares both programs.
import core;
import algo;
import alloc;
import collections;
import crypto;
import env;
import fmt;
import fs;
import io;
import regex;
import text;
import time;
import zlib;

using collections::Map, collections::Vec;
using core::f64, core::i64, core::Span, core::Str, core::u32, core::u64, core::u8, core::usize;
using text::String;

// The same numbers in both programs (splitmix64)
struct Random {
    u64 state = 1;
    u64 next() {
        u64 z = state += 0x9e3779b97f4a7c15;
        z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9;
        z = (z ^ z >> 27) * 0x94d049bb133111eb;
        return z ^ z >> 31;
    }
};

static String filter;

template <class F>
static void measure(Str name, F&& task) {
    if (!text::contains(name, filter))
        return;
    i64 best = core::max_of<i64>;
    u64 result = 0;
    const auto start = time::Instant::now();
    for (int i = 0; i < 5 || start.elapsed() < time::milliseconds(100); i++) {
        const auto before = time::Instant::now();
        result = task();
        best = core::min(best, before.elapsed().to_nanoseconds());
    }
    io::println("{}\t{}\t{}", name, best, result);
}

static void measure_maps() {
    constexpr usize count = 500'000;
    Random random;
    Vec<u64> keys, others;
    Vec<String> names;
    for (usize i = 0; i < count; i++) {
        keys.push(random.next());
        others.push(random.next());
    }
    for (usize i = 0; i < count / 5; i++)
        names.push(fmt::format("package/{}/file.cpp", keys[i] % 100'000'000));

    measure("Map<u64>: insert", [&] {
        Map<u64, u64> map;
        for (u64 key : keys)
            map.insert(key, key);
        return map.size();
    });
    Map<u64, u64> map;
    for (u64 key : keys)
        map.insert(key, key + 1);
    measure("Map<u64>: find", [&] {
        u64 sum = 0;
        for (u64 key : keys)
            sum += *map.find(key);
        return sum;
    });
    measure("Map<u64>: find what is not there", [&] {
        u64 sum = 0;
        for (u64 key : others)
            sum += map.contains(key);
        return sum;
    });
    measure("Map<u64>: go through", [&] {
        u64 sum = 0;
        for (auto [key, value] : map)
            sum += value;
        return sum;
    });
    measure("Map<u64>: insert and remove", [&] {
        Map<u64, u64> changing;
        for (usize i = 0; i < count; i++) {
            changing.insert(keys[i], i);
            if (i >= 1000)
                changing.remove(keys[i - 1000]);
        }
        return changing.size();
    });
    measure("Map<String>: insert", [&] {
        Map<String, usize> by_name;
        for (const String& name : names)
            by_name.insert(name.clone(), 1);
        return by_name.size();
    });
    Map<String, usize> by_name;
    for (const String& name : names)
        by_name.insert(name.clone(), name.size());
    measure("Map<String>: find", [&] {
        u64 sum = 0;
        for (const String& name : names)
            sum += *by_name.find(name);
        return sum;
    });
}

static void measure_sorting() {
    constexpr usize count = 500'000;
    Random random;
    Vec<u64> numbers;
    Vec<String> names;
    struct Pair {
        u32 key, number;
    };
    Vec<Pair> pairs;
    for (usize i = 0; i < count; i++) {
        numbers.push(random.next());
        pairs.push({static_cast<u32>(numbers[i] % 1000), static_cast<u32>(i)});
    }
    for (usize i = 0; i < count / 5; i++)
        names.push(fmt::format("{:x}", numbers[i]));
    measure("sort: numbers", [&] {
        auto copy = numbers.clone();
        algo::sort(copy);
        return copy[count / 2];
    });
    auto sorted = numbers.clone();
    algo::sort(sorted);
    measure("sort: numbers in order", [&] {
        auto copy = sorted.clone();
        algo::sort(copy);
        return copy[count / 2];
    });
    measure("sort: texts", [&] {
        Vec<Str> copy;
        for (const String& name : names)
            copy.push(name);
        algo::sort(copy);
        return u64(copy[1000][5]);
    });
    measure("stable_sort: pairs", [&] {
        auto copy = pairs.clone();
        algo::stable_sort(copy, [](const Pair& a, const Pair& b) { return a.key < b.key; });
        return u64(copy[count / 2].number);
    });
}

static void measure_fmt() {
    constexpr usize count = 100'000;
    Random random;
    Vec<u64> numbers;
    Vec<f64> fractions;
    for (usize i = 0; i < count; i++) {
        numbers.push(random.next() >> random.next() % 64);
        fractions.push(static_cast<f64>(random.next() >> 11) * 0x1p-53 * 1000);
    }
    measure("fmt: a line with a text and two numbers", [&] {
        u64 size = 0;
        for (u64 number : numbers)
            size += fmt::format("{}:{}: {}\n", "main.cpp", number % 1000, number).size();
        return size;
    });
    measure("fmt: append a number", [&] {
        String text;
        for (u64 number : numbers)
            fmt::append(text, "{} ", number);
        return text.size();
    });
    measure("fmt: hexadecimal with width", [&] {
        String text;
        for (u64 number : numbers)
            fmt::append(text, "{:016x} ", number);
        return text.size();
    });
    measure("fmt: f64", [&] {
        String text;
        for (f64 number : fractions)
            fmt::append(text, "{} ", number);
        return text.size();
    });
    measure("fmt: f64 with 2 decimals", [&] {
        String text;
        for (f64 number : fractions)
            fmt::append(text, "{:.2} ", number);
        return text.size();
    });
    String integers, decimals;
    for (usize i = 0; i < count; i++) {
        fmt::append(integers, "{} ", numbers[i]);
        fmt::append(decimals, "{} ", fractions[i]);
    }
    measure("parse: u64", [&] {
        u64 sum = 0;
        for (Str word : text::split(integers, " "))
            sum += text::parse<u64>(word).value_or(0);
        return sum;
    });
    measure("parse: f64", [&] {
        f64 sum = 0;
        for (Str word : text::split(decimals, " "))
            sum += text::parse<f64>(word).value_or(0);
        return static_cast<u64>(sum);
    });
}

static void measure_strings(Str directory) {
    const String source = *fs::read_text(fs::join(directory, "text"));
    measure("String: append a byte", [&] {
        String text;
        for (char c : source.as_str())
            text.push(c == '\n' ? ' ' : c);
        return text.size();
    });
    measure("String: append words", [&] {
        String text;
        for (int i = 0; i < 1'000'000; i++)
            text.append("words ");
        return text.size();
    });
    measure("String: copy short ones", [&] {
        u64 size = 0;
        for (int i = 0; i < 1'000'000; i++)
            size += String(Str(source).slice(usize(i), usize(i) + 20)).size();
        return size;
    });
    measure("String: find a word", [&] { return *text::position_of(source, "not there"); });
    measure("String: find a byte", [&] { return *text::position_of(source, "~"); });
    const Str part = source.slice(0, 1'000'000);
    const auto word = *regex::Regex::compile("[a-z]+e[a-z]* [0-9]");
    measure("regex: find all", [&] {
        u64 size = 0;
        for (const auto& match : word.find_all(part))
            size += match.text.size();
        return size;
    });
    const auto pair = *regex::Regex::compile("([a-z]+) ([a-z]+)");
    measure("regex: replace with groups", [&] { return pair.replace_all(part, "$2 $1").size(); });
    measure("String: lines", [&] {
        u64 count = 0;
        for (Str line : text::lines(source))
            count += line.size() > 20;
        return count;
    });
    measure("String: check UTF-8", [&] {
        return u64(!text::position_of_invalid(core::bytes_of(source)));
    });
    const String other = *fs::read_text(fs::join(directory, "greek"));
    measure("String: check UTF-8 that is not ASCII", [&] {
        return u64(!text::position_of_invalid(core::bytes_of(other)));
    });
    measure("Vec: push, 1000 times up to 8 KB", [&] {
        u64 sum = 0;
        for (int round = 0; round < 1000; round++) {
            Vec<u64> numbers;
            for (u64 i = 0; i < 1000; i++)
                numbers.push(i);
            sum += numbers[999];
        }
        return sum;
    });
    measure("Vec: push, up to 16 MB", [&] {
        Vec<u64> numbers;
        for (u64 i = 0; i < 2'000'000; i++)
            numbers.push(i);
        return numbers[1000];
    });
    measure("heap: small objects", [&] {
        Vec<alloc::Box<u64>> boxes;
        u64 sum = 0;
        for (int round = 0; round < 10; round++) {
            for (u64 i = 0; i < 50'000; i++)
                boxes.push(alloc::Box<u64>::make(i));
            sum += *boxes[1000];
            boxes.clear();
        }
        return sum;
    });
    measure("heap: 100 KB", [&] {
        u64 sum = 0;
        for (usize i = 0; i < 1000; i++) {
            auto data = Vec<u8>::with_capacity(100'000 + i);
            for (usize k = 0; k < 100'000; k += 4096)
                data.data()[k] = 1;
            sum += data.data()[4096];
        }
        return sum;
    });
}

static void measure_zlib(Str directory) {
    const auto data = *fs::read_bytes(fs::join(directory, "text"));
    const auto input = Span<const u8>(data).slice(0, 2'000'000);
    for (zlib::i32 level : {1, 6, 9})
        measure(fmt::format("zlib: compress, level {}", level), [&] {
            return zlib::compress(input, {.level = level}).size();
        });
    const auto packed = zlib::compress(input);
    measure("zlib: decompress", [&] {
        return zlib::decompress(packed, zlib::Format::zlib, input.size())->size();
    });
    measure("zlib: crc32", [&] { return u64(zlib::crc32(data)); });
    measure("zlib: adler32", [&] { return u64(zlib::adler32(data)); });
}

static u64 first_bytes(Span<const u8> bytes) {
    u64 result;
    __builtin_memcpy(&result, bytes.data(), sizeof result);
    return result;
}

static void measure_crypto(Str directory) {
    using enum crypto::CipherKind;
    using crypto::Engine;
    auto data = *fs::read_bytes(fs::join(directory, "text"));
    data.truncate(4 << 20);
    auto measure_hash = [&](Str name, crypto::HashKind kind, Engine engine = Engine::best) {
        measure(name, [&] {
            return first_bytes(crypto::Hasher(kind, engine).add(data).finish().bytes());
        });
    };
    auto measure_cipher = [&](Str name, crypto::CipherKind kind, Engine engine = Engine::best) {
        measure(name, [&] {
            const u8 key[32] = {1};
            u8 nonce[12] = {}, tag[16];
            auto buffer = data.clone();
            const crypto::Cipher cipher(kind, {key, crypto::key_size(kind)}, engine);
            u64 sum = 0;
            for (usize at = 0; at < buffer.size(); at += 16384) {  // as in TLS
                nonce[0]++;
                cipher.seal(nonce, {}, buffer.slice(at, at + 16384), tag);
                sum += first_bytes(tag);
            }
            return sum;
        });
    };
    auto measure_exchange = [&](Str name, crypto::Group group, usize secret_size,
                                usize answer_size) {
        measure(name, [&] {
            const auto secret = Vec<u8>::filled(secret_size, 1);
            const auto answer = Vec<u8>::filled(answer_size, 9);
            u64 sum = 0;
            for (int i = 0; i < 100; i++) {
                const auto pair = *crypto::KeyPair::from_secret(group, secret);
                sum += first_bytes(pair.agree(answer)->bytes());
            }
            return sum;
        });
    };
    measure_exchange("crypto: 100 keys with X25519", crypto::Group::x25519, 32, 32);
    measure_exchange("crypto: 100 keys with X25519MLKEM768", crypto::Group::x25519_mlkem768, 96,
                     1120);
    measure_hash("crypto: SHA-256", crypto::HashKind::sha256);
    measure_hash("crypto: SHA-256, portable", crypto::HashKind::sha256, Engine::portable);
    measure_hash("crypto: SHA-512", crypto::HashKind::sha512);
    measure_cipher("crypto: AES-128-GCM", aes_128_gcm);
    measure_cipher("crypto: AES-128-GCM, portable", aes_128_gcm, Engine::portable);
    measure_cipher("crypto: AES-256-GCM", aes_256_gcm);
    measure_cipher("crypto: ChaCha20-Poly1305", chacha20_poly1305);
}

static void measure_files(Str directory) {
    const String file = fs::join(directory, "text");
    measure("files: read a large one", [&] { return fs::read_bytes(file)->size(); });
    measure("files: read a large text", [&] { return fs::read_text(file)->size(); });
    measure("files: read its lines", [&] {
        auto source = *fs::File::open(file);
        io::BufferedReader reader(source);
        String line;
        u64 size = 0;
        while (*reader.read_line(line))
            size += line.size();
        return size;
    });
    measure("files: read 1000 small ones", [&] {
        u64 size = 0;
        for (int i = 0; i < 1000; i++)
            size += fs::read_text(fmt::format("{}/small/{}", directory, i))->size();
        return size;
    });
    measure("files: write lines", [&] {
        auto target = *fs::File::create(fs::join(directory, "output"));
        io::BufferedWriter writer(target);
        for (int i = 0; i < 200'000; i++)
            (void)writer.write_text("a line with a few words\n");
        (void)writer.flush();
        return 0;
    });
}

int main() {
    auto arguments = env::arguments();
    if (arguments.is_empty()) {
        io::eprintln("usage: bench <directory with files> [filter]");
        return 2;
    }
    if (arguments.size() > 1)
        filter = String(arguments[1]);
    measure_maps();
    measure_sorting();
    measure_fmt();
    measure_strings(arguments[0]);
    measure_zlib(arguments[0]);
    measure_crypto(arguments[0]);
    measure_files(arguments[0]);
    return 0;
}
