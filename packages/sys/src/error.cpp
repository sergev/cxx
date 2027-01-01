module sys;

import core;

core::Str sys::Error::message() const {
    switch (kind_) {
    case ErrorKind::address_in_use: return "address in use";
    case ErrorKind::address_not_available: return "address not available";
    case ErrorKind::already_exists: return "already exists";
    case ErrorKind::broken_pipe: return "broken pipe";
    case ErrorKind::canceled: return "canceled";
    case ErrorKind::connection_refused: return "connection refused";
    case ErrorKind::connection_reset: return "connection reset";
    case ErrorKind::directory_not_empty: return "directory not empty";
    case ErrorKind::host_not_found: return "host not found";
    case ErrorKind::interrupted: return "interrupted";
    case ErrorKind::invalid_input: return "invalid input";
    case ErrorKind::is_directory: return "is a directory";
    case ErrorKind::no_space: return "no space left";
    case ErrorKind::not_connected: return "not connected";
    case ErrorKind::not_directory: return "not a directory";
    case ErrorKind::not_found: return "file not found";
    case ErrorKind::out_of_memory: return "out of memory";
    case ErrorKind::permission_denied: return "permission denied";
    case ErrorKind::read_only: return "read-only file system";
    case ErrorKind::timed_out: return "timed out";
    case ErrorKind::too_many_files: return "too many open files";
    case ErrorKind::too_many_links: return "too many symbolic links";
    case ErrorKind::unreachable: return "unreachable";
    case ErrorKind::unsupported: return "not supported";
    case ErrorKind::would_block: return "would block";
    case ErrorKind::other: return "system error";
    }
    return "unknown error";
}
