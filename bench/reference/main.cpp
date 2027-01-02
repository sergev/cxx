// The same tasks as in ../src/main.cpp, with libc++, zlib and OpenSSL.
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <openssl/evp.h>
#include <regex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <zlib.h>

using std::string, std::string_view, std::vector;
using u64 = uint64_t;
using u32 = uint32_t;

struct Random {
    u64 state = 1;
    u64 next() {
        u64 z = state += 0x9e3779b97f4a7c15;
        z = (z ^ z >> 30) * 0xbf58476d1ce4e5b9;
        z = (z ^ z >> 27) * 0x94d049bb133111eb;
        return z ^ z >> 31;
    }
};

static string filter;

template <class F>
static void measure(string_view name, F&& task) {
    if (name.find(filter) == string::npos)
        return;
    using clock = std::chrono::steady_clock;
    long long best = std::numeric_limits<long long>::max();
    u64 result = 0;
    const auto start = clock::now();
    for (int i = 0; i < 5 || clock::now() - start < std::chrono::milliseconds(100); i++) {
        const auto before = clock::now();
        result = task();
        best = std::min<long long>(best, std::chrono::nanoseconds(clock::now() - before).count());
    }
    printf("%.*s\t%lld\t%llu\n", int(name.size()), name.data(), best, (unsigned long long)result);
}

static string read_file(const string& name) {
    string result;
    if (FILE* file = fopen(name.c_str(), "rb")) {
        fseek(file, 0, SEEK_END);
        result.resize(size_t(ftell(file)));
        rewind(file);
        result.resize(fread(result.data(), 1, result.size(), file));
        fclose(file);
    }
    return result;
}

static void measure_maps() {
    constexpr size_t count = 500'000;
    Random random;
    vector<u64> keys, others;
    vector<string> names;
    for (size_t i = 0; i < count; i++) {
        keys.push_back(random.next());
        others.push_back(random.next());
    }
    for (size_t i = 0; i < count / 5; i++)
        names.push_back(std::format("package/{}/file.cpp", keys[i] % 100'000'000));

    measure("Map<u64>: insert", [&] {
        std::unordered_map<u64, u64> map;
        for (u64 key : keys)
            map.insert_or_assign(key, key);
        return map.size();
    });
    std::unordered_map<u64, u64> map;
    for (u64 key : keys)
        map.insert_or_assign(key, key + 1);
    measure("Map<u64>: find", [&] {
        u64 sum = 0;
        for (u64 key : keys)
            sum += map.find(key)->second;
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
        for (auto& [key, value] : map)
            sum += value;
        return sum;
    });
    measure("Map<u64>: insert and remove", [&] {
        std::unordered_map<u64, u64> changing;
        for (size_t i = 0; i < count; i++) {
            changing.insert_or_assign(keys[i], i);
            if (i >= 1000)
                changing.erase(keys[i - 1000]);
        }
        return changing.size();
    });
    measure("Map<String>: insert", [&] {
        std::unordered_map<string, size_t> by_name;
        for (const string& name : names)
            by_name.insert_or_assign(name, 1);
        return by_name.size();
    });
    std::unordered_map<string, size_t> by_name;
    for (const string& name : names)
        by_name.insert_or_assign(name, name.size());
    measure("Map<String>: find", [&] {
        u64 sum = 0;
        for (const string& name : names)
            sum += by_name.find(name)->second;
        return sum;
    });
}

static void measure_sorting() {
    constexpr size_t count = 500'000;
    Random random;
    vector<u64> numbers;
    vector<string> names;
    struct Pair {
        u32 key, number;
    };
    vector<Pair> pairs;
    for (size_t i = 0; i < count; i++) {
        numbers.push_back(random.next());
        pairs.push_back({u32(numbers[i] % 1000), u32(i)});
    }
    for (size_t i = 0; i < count / 5; i++)
        names.push_back(std::format("{:x}", numbers[i]));
    measure("sort: numbers", [&] {
        auto copy = numbers;
        std::sort(copy.begin(), copy.end());
        return copy[count / 2];
    });
    auto sorted = numbers;
    std::sort(sorted.begin(), sorted.end());
    measure("sort: numbers in order", [&] {
        auto copy = sorted;
        std::sort(copy.begin(), copy.end());
        return copy[count / 2];
    });
    measure("sort: texts", [&] {
        vector<string_view> copy(names.begin(), names.end());
        std::sort(copy.begin(), copy.end());
        return u64(copy[1000][5]);
    });
    measure("stable_sort: pairs", [&] {
        auto copy = pairs;
        std::stable_sort(copy.begin(), copy.end(), [](const Pair& a, const Pair& b) { return a.key < b.key; });
        return u64(copy[count / 2].number);
    });
}

static void measure_fmt() {
    constexpr size_t count = 100'000;
    Random random;
    vector<u64> numbers;
    vector<double> fractions;
    for (size_t i = 0; i < count; i++) {
        const u64 number = random.next();
        numbers.push_back(number >> random.next() % 64);
        fractions.push_back(double(random.next() >> 11) * 0x1p-53 * 1000);
    }
    measure("fmt: a line with a text and two numbers", [&] {
        u64 size = 0;
        for (u64 number : numbers)
            size += std::format("{}:{}: {}\n", "main.cpp", number % 1000, number).size();
        return size;
    });
    measure("fmt: append a number", [&] {
        string text;
        for (u64 number : numbers)
            std::format_to(std::back_inserter(text), "{} ", number);
        return text.size();
    });
    measure("fmt: hexadecimal with width", [&] {
        string text;
        for (u64 number : numbers)
            std::format_to(std::back_inserter(text), "{:016x} ", number);
        return text.size();
    });
    measure("fmt: f64", [&] {
        string text;
        for (double number : fractions)
            std::format_to(std::back_inserter(text), "{} ", number);
        return text.size();
    });
    measure("fmt: f64 with 2 decimals", [&] {
        string text;
        for (double number : fractions)
            std::format_to(std::back_inserter(text), "{:.2f} ", number);
        return text.size();
    });
    string integers, decimals;
    for (size_t i = 0; i < count; i++) {
        std::format_to(std::back_inserter(integers), "{} ", numbers[i]);
        std::format_to(std::back_inserter(decimals), "{} ", fractions[i]);
    }
    auto split = [](const string& text, auto&& function) {
        for (size_t start = 0; start <= text.size();) {
            const size_t end = std::min(text.find(" ", start), text.size());
            function(string_view(text).substr(start, end - start));
            start = end + 1;
        }
    };
    measure("parse: u64", [&] {
        u64 sum = 0;
        split(integers, [&](string_view word) {
            u64 value = 0;
            std::from_chars(word.data(), word.data() + word.size(), value);
            sum += value;
        });
        return sum;
    });
    measure("parse: f64", [&] {
        double sum = 0;
        split(decimals, [&](string_view word) {
            double value = 0;
            std::from_chars(word.data(), word.data() + word.size(), value);
            sum += value;
        });
        return u64(sum);
    });
}

static void measure_strings(const string& directory) {
    const string source = read_file(directory + "/text");
    measure("String: append a byte", [&] {
        string text;
        for (char c : source)
            text.push_back(c == '\n' ? ' ' : c);
        return text.size();
    });
    measure("String: append words", [&] {
        string text;
        for (int i = 0; i < 1'000'000; i++)
            text.append("words ");
        return text.size();
    });
    measure("String: copy short ones", [&] {
        u64 size = 0;
        for (int i = 0; i < 1'000'000; i++) {
            string copy(string_view(source).substr(size_t(i), 20));
            asm volatile("" : : "r"(copy.data()) : "memory");
            size += copy.size();
        }
        return size;
    });
    measure("String: find a word", [&] { return source.find("not there"); });
    measure("String: find a byte", [&] { return source.find("~"); });
    const string part = source.substr(0, 1'000'000);
    const std::regex word("[a-z]+e[a-z]* [0-9]", std::regex::optimize);
    measure("regex: find all", [&] {
        u64 size = 0;
        for (std::sregex_iterator match(part.begin(), part.end(), word), end; match != end; ++match)
            size += match->length();
        return size;
    });
    const std::regex pair("([a-z]+) ([a-z]+)", std::regex::optimize);
    measure("regex: replace with groups", [&] { return std::regex_replace(part, pair, "$2 $1").size(); });
    measure("String: lines", [&] {
        u64 count = 0;
        for (size_t start = 0; start < source.size();) {
            const size_t end = std::min(source.find("\n", start), source.size());
            count += end - start > 20;
            start = end + 1;
        }
        return count;
    });
    measure("Vec: push, 1000 times up to 8 KB", [&] {
        u64 sum = 0;
        for (int round = 0; round < 1000; round++) {
            vector<u64> numbers;
            for (u64 i = 0; i < 1000; i++)
                numbers.push_back(i);
            sum += numbers[999];
        }
        return sum;
    });
    measure("Vec: push, up to 16 MB", [&] {
        vector<u64> numbers;
        for (u64 i = 0; i < 2'000'000; i++)
            numbers.push_back(i);
        return numbers[1000];
    });
    measure("heap: small objects", [&] {
        vector<std::unique_ptr<u64>> boxes;
        u64 sum = 0;
        for (int round = 0; round < 10; round++) {
            for (u64 i = 0; i < 50'000; i++)
                boxes.push_back(std::make_unique<u64>(i));
            sum += *boxes[1000];
            boxes.clear();
        }
        return sum;
    });
    measure("heap: 100 KB", [&] {
        u64 sum = 0;
        for (size_t i = 0; i < 1000; i++) {
            vector<unsigned char> data;
            data.reserve(100'000 + i);
            volatile unsigned char* bytes = data.data();
            for (size_t k = 0; k < 100'000; k += 4096)
                bytes[k] = 1;
            sum += bytes[4096];
        }
        return sum;
    });
}

static void measure_zlib(const string& directory) {
    const string data = read_file(directory + "/text");
    const auto* input = reinterpret_cast<const Bytef*>(data.data());
    constexpr uLong size = 2'000'000;
    auto compress = [&](int level) {
        vector<Bytef> packed(compressBound(size));
        uLongf packed_size = packed.size();
        compress2(packed.data(), &packed_size, input, size, level);
        packed.resize(packed_size);
        return packed;
    };
    for (int level : {1, 6, 9})
        measure(std::format("zlib: compress, level {}", level), [&] { return compress(level).size(); });
    const auto packed = compress(6);
    measure("zlib: decompress", [&] {
        vector<Bytef> result(size);
        uLongf result_size = size;
        uncompress(result.data(), &result_size, packed.data(), packed.size());
        return result_size;
    });
    measure("zlib: crc32", [&] { return crc32(0, input, uInt(data.size())); });
    measure("zlib: adler32", [&] { return adler32(1, input, uInt(data.size())); });
}

static void measure_crypto(const string& directory) {
    string text = read_file(directory + "/text");
    text.resize(4 << 20);
    const auto* data = reinterpret_cast<const unsigned char*>(text.data());
    auto first_bytes = [](const unsigned char* bytes) {
        u64 result;
        std::memcpy(&result, bytes, sizeof result);
        return result;
    };
    auto measure_hash = [&](string_view name, const EVP_MD* kind) {
        measure(name, [&] {
            unsigned char digest[EVP_MAX_MD_SIZE];
            EVP_Digest(data, text.size(), digest, nullptr, kind, nullptr);
            return first_bytes(digest);
        });
    };
    auto measure_cipher = [&](string_view name, const EVP_CIPHER* kind) {
        measure(name, [&] {
            const unsigned char key[32] = {1};
            unsigned char nonce[12] = {}, tag[16];
            vector<unsigned char> buffer(data, data + text.size());
            EVP_CIPHER_CTX* context = EVP_CIPHER_CTX_new();
            EVP_EncryptInit_ex(context, kind, nullptr, key, nullptr);
            u64 sum = 0;
            for (size_t at = 0; at < buffer.size(); at += 16384) {
                int size;
                nonce[0]++;
                EVP_EncryptInit_ex(context, nullptr, nullptr, nullptr, nonce);
                EVP_EncryptUpdate(context, &buffer[at], &size, &buffer[at], 16384);
                EVP_EncryptFinal_ex(context, tag, &size);
                EVP_CIPHER_CTX_ctrl(context, EVP_CTRL_AEAD_GET_TAG, 16, tag);
                sum += first_bytes(tag);
            }
            EVP_CIPHER_CTX_free(context);
            return sum;
        });
    };
    measure_hash("crypto: SHA-256", EVP_sha256());
    measure_hash("crypto: SHA-512", EVP_sha512());
    measure_cipher("crypto: AES-128-GCM", EVP_aes_128_gcm());
    measure_cipher("crypto: AES-256-GCM", EVP_aes_256_gcm());
    measure_cipher("crypto: ChaCha20-Poly1305", EVP_chacha20_poly1305());
}

static void measure_files(const string& directory) {
    const string file = directory + "/text";
    measure("files: read a large one", [&] { return read_file(file).size(); });
    measure("files: read its lines", [&] {
        std::ifstream source(file);
        string line;
        u64 size = 0;
        while (std::getline(source, line))
            size += line.size();
        return size;
    });
    measure("files: read 1000 small ones", [&] {
        u64 size = 0;
        for (int i = 0; i < 1000; i++)
            size += read_file(std::format("{}/small/{}", directory, i)).size();
        return size;
    });
    measure("files: write lines", [&] {
        std::ofstream target(directory + "/output");
        for (int i = 0; i < 200'000; i++)
            target.write("a line with a few words\n", 24);
        return 0;
    });
}

int main(int argc, char** argv) {
    if (argc < 2)
        return 2;
    if (argc > 2)
        filter = argv[2];
    measure_maps();
    measure_sorting();
    measure_fmt();
    measure_strings(argv[1]);
    measure_zlib(argv[1]);
    measure_crypto(argv[1]);
    measure_files(argv[1]);
}
