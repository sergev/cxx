module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import process;
import text;

namespace cxx {

static constexpr usize at_once = 8;
static constexpr int attempts = 3;

static bool is_loopback(Str host) {
    if (text::starts_with(host, "[::1]"))
        host = host.slice_from(5);
    else if (auto rest = text::strip_prefix(host, "localhost"))
        host = *rest;
    else if (auto rest = text::strip_prefix(host, "127.0.0.1"))
        host = *rest;
    else
        return false;
    return host.is_empty() || text::starts_with(host, ":");
}

Str check_address(Str address) {
    auto parts = text::split_once(address, "://");
    if (!parts || (parts->before != "https" && parts->before != "http"))
        return "the address must start with 'https://'";
    for (char c : address) {
        if (c <= ' ' || c > '~' || text::contains("\"'\\<>`{|}^", Str(&c, 1)))
            return "the address contains a character that is not allowed";
        if (c == '@')
            return "the address must not contain a user name";
        if (c == '?' || c == '#')
            return "the address must not contain '?' or '#'";
    }
    auto end = text::position_of(parts->after, "/");
    Str host = parts->after.slice(0, end.value_or(parts->after.size()));
    if (host.is_empty() || text::starts_with(host, ":"))
        return "the address has no host";
    if (parts->before == "http" && !is_loopback(host))
        return "only the local machine can be used without 'https://'";
    return "";
}

// What curl means with its exit status.
static DownloadStatus status_of(i32 exit, Str http_status) {
    switch (exit) {
    case 0: break;
    case 5:   // the proxy or
    case 6:   // the host is not known
    case 7:   // no connection
    case 16:  // a problem of HTTP/2
    case 18:  // only a part arrived
    case 28:  // too slow
    case 35:  // no secure connection
    case 52:  // no answer
    case 55:  // sending or
    case 56:  // receiving failed
    case 92:  // another problem of HTTP/2
        return DownloadStatus::unavailable;
    default: return DownloadStatus::failed;
    }
    if (http_status == "200")
        return DownloadStatus::ok;
    if (http_status == "404" || http_status == "410")
        return DownloadStatus::missing;
    if (http_status == "429" || text::starts_with(http_status, "5"))
        return DownloadStatus::unavailable;
    return DownloadStatus::failed;
}

// Whether it is worth trying again at once. Without a network it is not.
static bool is_temporary(const os::Output& output) {
    if (output.status == 0)
        return status_of(0, output.out) == DownloadStatus::unavailable;
    return output.status == 18 || output.status == 52 || output.status == 55 ||
           output.status == 56 || output.status == 92;
}

static Result<DownloadResult> check_output(const os::Output& output, Str file, usize limit) {
    DownloadResult result{status_of(output.status, output.out), {}};
    if (output.status != 0) {
        // The message can have an explanation after it.
        Str last = output.err;
        if (auto start = text::last_position_of(last, "curl: ("))
            last = last.slice_from(*start);
        if (auto lines = text::split_once(last, "\n"))
            last = lines->before;
        result.reason = text::concat("curl says: ", last);
    } else if (result.status != DownloadStatus::ok) {
        result.reason = fmt::format("the server answered with status {}", output.out);
    } else if (auto data = fs::metadata(file); !data) {
        // curl creates no file if the server sends nothing.
        if (auto r = os::write_file(file, ""); !r)
            return r.error();
    } else if (data->size > limit) {  // old versions of curl check this only in advance
        result = {DownloadStatus::failed, String("the file is too large")};
    }
    return result;
}

Result<Vec<DownloadResult>> download(Str address, const Vec<Download>& files, usize limit) {
    auto curl = process::find_program("curl");
    if (!curl)
        return Error(fmt::format("packages come from '{}', but the program 'curl' is not found",
                                 address));
    // A redirection may not leave the protection of HTTPS.
    Str protocols = text::starts_with(address, "https:") ? Str("=https") : Str("=http,https");
    auto command = [&](const Download& file) {
        // Not --retry: with it, curl can report success for a file of which the end is missing.
        return strings({"-q", "--silent", "--show-error", "--globoff", "--location", "--max-redirs",
                        "5", "--proto", protocols, "--proto-redir", protocols, "--connect-timeout",
                        "10", "--speed-limit", "1024", "--speed-time", "30", "--max-filesize",
                        fmt::format("{}", limit), "--write-out", "%{http_code}", "--output",
                        file.file, "--url", fmt::format("{}/{}", address, file.path)});
    };
    Vec<DownloadResult> results;
    Vec<usize> waiting;
    for (usize i = 0; i < files.size(); i++) {
        results.push({DownloadStatus::failed, {}});
        waiting.push(i);
    }
    for (int attempt = 1; !waiting.is_empty(); attempt++) {
        Vec<Vec<String>> commands;
        for (usize i : waiting)
            commands.push(command(files[i]));
        // One curl for everything would not tell which of the files is damaged.
        auto outputs = os::capture_all(*curl, commands, at_once);
        if (!outputs)
            return outputs.error();
        Vec<usize> again;
        for (auto [i, output] : algo::zip(waiting, *outputs)) {
            if (attempt < attempts && is_temporary(output)) {
                again.push(i);
                continue;
            }
            auto result = check_output(output, files[i].file, limit);
            if (!result)
                return result.error();
            results[i] = *core::move(result);
        }
        waiting = core::move(again);
        if (!waiting.is_empty())
            os::wait_seconds(attempt);
    }
    return results;
}

}  // namespace cxx
