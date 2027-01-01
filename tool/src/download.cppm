// Gets files from a web server, with the package `http`. See docs/repository.md.
export module cxx:download;

import core;
import :error;

export namespace cxx {

struct Download {
    String path;  // below the address of the server
    String file;  // where to write it
};

enum class DownloadStatus : u8 {
    ok,
    missing,      // the server says that there is no such file
    unavailable,  // there is no connection, or the server has a problem; may work later
    failed,       // anything else
};

struct DownloadResult {
    DownloadStatus status;
    String reason;  // if it was not successful
};

// Why packages cannot come from this address, or "" if they can.
Str check_address(Str address);

// Gets several files at once, of at most `limit` bytes each. Returns a result for each of them. If
// it is not `ok`, the file may contain anything or not exist. Fails if the files cannot be written, or
// if it is not known whom to trust.
Result<Vec<DownloadResult>> download(Str address, const Vec<Download>& files, usize limit);

}  // namespace cxx
