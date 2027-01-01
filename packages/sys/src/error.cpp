module sys;

import core;

core::Str sys::Error::message() const {
    switch (kind_) {
    case ErrorKind::already_exists: return "already exists";
    case ErrorKind::broken_pipe: return "broken pipe";
    case ErrorKind::directory_not_empty: return "directory not empty";
    case ErrorKind::interrupted: return "interrupted";
    case ErrorKind::invalid_input: return "invalid input";
    case ErrorKind::is_directory: return "is a directory";
    case ErrorKind::no_space: return "no space left";
    case ErrorKind::not_directory: return "not a directory";
    case ErrorKind::not_found: return "file not found";
    case ErrorKind::out_of_memory: return "out of memory";
    case ErrorKind::permission_denied: return "permission denied";
    case ErrorKind::read_only: return "read-only file system";
    case ErrorKind::timed_out: return "timed out";
    case ErrorKind::too_many_files: return "too many open files";
    case ErrorKind::too_many_links: return "too many symbolic links";
    case ErrorKind::unsupported: return "not supported";
    case ErrorKind::would_block: return "would block";
    case ErrorKind::other: return "system error";
    }
    return "unknown error";
}
