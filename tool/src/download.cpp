module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import http;
import sync;
import text;
import thread;
import x509;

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

static DownloadStatus status_of(const http::Result<http::Response>& response) {
    if (!response) {
        switch (response.error().kind) {
        case http::ErrorKind::no_connection:
        case http::ErrorKind::connection_lost:
        case http::ErrorKind::timed_out:
        case http::ErrorKind::insecure: return DownloadStatus::unavailable;
        default: return DownloadStatus::failed;  // above all, a wrong certificate
        }
    }
    const i32 status = response->status;
    return status == 200                    ? DownloadStatus::ok
           : status == 404 || status == 410 ? DownloadStatus::missing
           : status == 429 || status >= 500 ? DownloadStatus::unavailable
                                            : DownloadStatus::failed;
}

// Whether it is worth trying again at once. Without a network it is not.
static bool is_temporary(const http::Result<http::Response>& response) {
    return response ? status_of(response) == DownloadStatus::unavailable
                    : response.error().kind == http::ErrorKind::connection_lost;
}

static String reason_of(const http::Result<http::Response>& response) {
    if (!response)
        return String(response.error().message());
    return response->status == 200
               ? String()
               : fmt::format("the server answered with status {}", response->status);
}

namespace {

// What becomes of one file. Only one thread at a time uses it.
struct Attempt {
    DownloadResult result{DownloadStatus::failed, {}};
    Option<String> problem;  // on this side, such as a full disk
    bool is_done = false;
};

}  // namespace

static void try_download(http::Client& client, Str url, Str path, bool is_last, Attempt& attempt) {
    auto file = fs::File::create(path);
    if (!file) {
        attempt.problem = fmt::format("cannot create '{}': {}", path, file.error());
        attempt.is_done = true;
        return;
    }
    auto response = client.get(url, *file);
    if (auto closed = file->close(); response && !closed)
        attempt.problem = fmt::format("cannot write '{}': {}", path, closed.error());
    attempt.is_done = is_last || !is_temporary(response);
    attempt.result = {status_of(response), reason_of(response)};
}

Result<Vec<DownloadResult>> download(Str address, const Vec<Download>& files, usize limit) {
    x509::Roots roots;
    if (text::starts_with(address, "https:")) {
        auto loaded = x509::Roots::load_system();
        if (!loaded)
            return Error(fmt::format("cannot make a secure connection to '{}'", address), "", 0,
                         loaded.error().message());
        roots = *core::move(loaded);
    }
    Vec<Attempt> all;
    for (usize i = 0; i < files.size(); i++)
        all.push({});
    for (int attempt = 1; attempt <= attempts; attempt++) {
        Vec<usize> waiting;
        for (auto [i, file] : algo::enumerate(all))
            if (!file.is_done)
                waiting.push(i);
        if (waiting.is_empty())
            break;
        if (attempt > 1)
            os::wait_seconds(attempt - 1);
        // Each thread takes the next file, and keeps its connection for it.
        sync::Atomic<usize> next{0};
        thread::parallel(core::min(waiting.size(), at_once), [&](usize) {
            http::Client client({.roots = &roots, .size_limit = limit, .user_agent = "cxx"});
            for (usize k; (k = next.add(1)) < waiting.size();) {
                const usize i = waiting[k];
                try_download(client, fmt::format("{}/{}", address, files[i].path), files[i].file,
                             attempt == attempts, all[i]);
            }
        });
    }
    Vec<DownloadResult> results;
    for (Attempt& file : all) {
        if (file.problem)
            return Error(file.problem->as_str());
        results.push(core::move(file.result));
    }
    return results;
}

}  // namespace cxx
