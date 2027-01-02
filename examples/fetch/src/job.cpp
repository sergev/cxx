module fetch;

import core;
import collections;
import fmt;
import http;
import text;

namespace fetch {

static Option<u8> hex_digit(char c) {
    if (c >= '0' && c <= '9')
        return static_cast<u8>(c - '0');
    if (c >= 'a' && c <= 'f')
        return static_cast<u8>(c - 'a' + 10);
    if (c >= 'A' && c <= 'F')
        return static_cast<u8>(c - 'A' + 10);
    return core::none;
}

String file_name_of(Str address) {
    String usual("index.html");
    auto url = http::Url::parse(address);
    if (!url)
        return usual;
    Str path = url->path;
    if (auto halves = text::split_once(path, "?"))
        path = halves->before;
    Str last = path.slice_from(*text::last_position_of(path, "/") + 1);

    Vec<u8> bytes;
    for (usize i = 0; i < last.size(); i++) {
        if (last[i] == '%' && i + 2 < last.size()) {
            auto high = hex_digit(last[i + 1]), low = hex_digit(last[i + 2]);
            if (high && low) {
                bytes.push(static_cast<u8>(*high * 16 + *low));
                i += 2;
                continue;
            }
        }
        bytes.push(static_cast<u8>(last[i]));
    }
    auto name = String::from_utf8(bytes);
    // The server must not choose a place outside the directory, or a hidden file.
    if (!name || name->is_empty() || text::starts_with(*name, ".") || text::contains(*name, "/"))
        return usual;
    for (char c : name->as_str())
        if (static_cast<u8>(c) < 0x20 || c == 0x7f)
            return usual;
    return *core::move(name);
}

bool is_checksum(Str text) {
    if (text.size() != 64)
        return false;
    for (char c : text)
        if (!hex_digit(c))
            return false;
    return true;
}

static String to_lower(Str text) {
    String result;
    for (char c : text)
        result.push(c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c);
    return result;
}

core::Result<Vec<Job>, String> parse_list(Str content) {
    Vec<Job> jobs;
    usize number = 0;
    for (Str line : text::lines(content)) {
        number++;
        Job job;
        for (Str word : text::split(line, " ")) {
            word = text::trim(word);
            if (word.is_empty())
                continue;
            if (word[0] == '#')
                break;
            String& target = text::contains(word, "://") ? job.address
                             : is_checksum(word)         ? job.checksum
                                                         : job.file;
            if (!target.is_empty())
                return fmt::format("line {}: '{}' is one too many", number, word);
            target = is_checksum(word) ? to_lower(word) : String(word);
        }
        if (job.address.is_empty()) {
            if (!job.file.is_empty() || !job.checksum.is_empty())
                return fmt::format("line {}: the address is missing", number);
            continue;
        }
        if (job.file.is_empty())
            job.file = file_name_of(job.address);
        jobs.push(core::move(job));
    }
    return jobs;
}

Option<String> find_conflict(const Vec<Job>& jobs) {
    collections::Set<String> names;
    for (const Job& job : jobs)
        if (!names.insert(job.file.clone()))
            return job.file.clone();
    return core::none;
}

String to_hex(Span<const u8> bytes) {
    String result;
    for (u8 byte : bytes)
        result.append(fmt::format("{:02x}", byte));
    return result;
}

String format_size(u64 size) {
    if (size < 1000)
        return fmt::format("{} bytes", size);
    auto value = static_cast<core::f64>(size);
    for (Str unit : {Str("KB"), Str("MB"), Str("GB")}) {
        value /= 1000;
        if (value < 999.95)
            return fmt::format("{:.1} {}", value, unit);
    }
    return fmt::format("{:.1} TB", value / 1000);
}

String shorten(Str name, usize width) {
    usize count = text::count_characters(name);
    if (count <= width)
        return String(name);
    for (; count >= core::max(width, 1); count--)
        name = name.slice_from(text::decode(name).size);
    return text::concat("…", name);
}

}  // namespace fetch
