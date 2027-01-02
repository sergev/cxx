module store;

import core;
import collections;
import fmt;
import fs;
import io;
import text;
import time;

namespace store {

String encode(Str text) {
    String result;
    // Copies the pieces between the special characters, which are all ASCII.
    usize start = 0;
    for (usize i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c != '%' && c != ' ' && c != '\n' && c != '\r')
            continue;
        result.append(text.slice(start, i));
        result.append(fmt::format("%{:02x}", static_cast<core::u8>(c)));
        start = i + 1;
    }
    result.append(text.slice_from(start));
    return result;
}

Option<String> decode(Str text) {
    String result;
    while (auto halves = text::split_once(text, "%")) {
        result.append(halves->before);
        if (halves->after.size() < 2)
            return core::none;
        auto code = text::parse<core::u8>(halves->after.slice(0, 2), 16);
        if (!code || *code >= 0x80)
            return core::none;
        result.push(static_cast<char>(*code));
        text = halves->after.slice_from(2);
    }
    result.append(text);
    return result;
}

static String set_line(Str key, Str value, Option<Timestamp> expires) {
    i64 time = expires ? expires->to_unix_nanoseconds() : 0;
    return fmt::format("S {} {} {}\n", time, encode(key), encode(value));
}

// Applies one line. Returns false if it makes no sense.
static bool apply(Str line, Table& table) {
    Vec<Str> words;
    for (Str word : text::split(line, " "))
        words.push(word);
    if (words.size() == 2 && words[0] == "D") {
        auto key = decode(words[1]);
        if (!key)
            return false;
        // The key may have expired in the meantime, so it does not matter whether it is there.
        (void)table.remove(*key, Timestamp::now());
        return true;
    }
    if (words.size() != 4 || words[0] != "S")
        return false;
    auto time = text::parse<i64>(words[1]);
    auto key = decode(words[2]), value = decode(words[3]);
    if (!time || !key || !value)
        return false;
    Option<Timestamp> expires;
    if (*time != 0)
        expires = Timestamp::from_unix_nanoseconds(*time);
    table.set(*key, *value, expires);
    return true;
}

core::Result<Journal, String> Journal::open(Str path, Table& table) {
    usize count = 0;
    if (fs::exists(path)) {
        auto content = fs::read_text(path);
        if (!content)
            return fmt::format("cannot read '{}': {}", path, content.error());
        Str rest = *content;
        while (auto halves = text::split_once(rest, "\n")) {
            count++;
            if (!apply(halves->before, table))
                return fmt::format("{}:{}: the line is damaged", path, count);
            rest = halves->after;
        }
        if (!rest.is_empty()) {
            auto file = fs::File::open_update(path);
            auto cut = file ? file->set_size(content->size() - rest.size())
                            : io::Result<void>(file.error());
            if (!cut)
                return fmt::format("cannot repair '{}': {}", path, cut.error());
        }
    }
    auto file = fs::File::open_append(path);
    if (!file)
        return fmt::format("cannot open '{}': {}", path, file.error());
    return Journal(*core::move(file), String(path), count);
}

io::Result<void> Journal::write(Str line) {
    if (auto r = file_.write_text(line); !r)
        return r;
    size_++;
    return {};
}

io::Result<void> Journal::set(Str key, Str value, Option<Timestamp> expires) {
    return write(set_line(key, value, expires));
}

io::Result<void> Journal::remove(Str key) { return write(fmt::format("D {}\n", encode(key))); }

io::Result<void> Journal::compact(const Table& table) {
    String content;
    for (auto [key, value] : table.values())
        content.append(set_line(key, value.text, value.expires));
    if (auto r = fs::replace_text(path_, content); !r)
        return r;
    auto file = fs::File::open_append(path_);
    if (!file)
        return file.error();
    file_ = *core::move(file);
    size_ = table.size();
    return {};
}

}  // namespace store
