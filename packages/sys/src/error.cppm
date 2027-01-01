// Why an operation failed.
export module sys:error;

import core;

export namespace sys {

enum class ErrorKind : core::u8 {
    address_in_use,         // another program uses the port
    address_not_available,  // this computer does not have the address
    already_exists,
    broken_pipe,          // nobody reads the other end
    canceled,             // by another thread of this program
    connection_refused,   // the computer exists, but no program listens at the port
    connection_reset,     // the other side ended the connection in the middle
    directory_not_empty,
    host_not_found,       // no computer has the name
    interrupted,          // by a signal; try again
    invalid_input,        // an argument makes no sense, such as a path with a zero byte
    is_directory,
    no_space,             // on the disk
    not_connected,
    not_directory,
    not_found,
    out_of_memory,
    permission_denied,
    read_only,            // the file system cannot be changed
    timed_out,
    too_many_files,       // open at the same time
    too_many_links,       // symbolic links that lead to each other
    unreachable,          // there is no way to the computer
    unsupported,
    would_block,          // the operation would have to wait
    other,
};

class Error {
public:
    constexpr Error(ErrorKind kind) : kind_(kind) {}
    // `code` is the number that the system uses for this error.
    constexpr Error(ErrorKind kind, core::i32 code) : kind_(kind), code_(code) {}

    constexpr ErrorKind kind() const { return kind_; }
    constexpr bool is(ErrorKind kind) const { return kind_ == kind; }
    // The system's own number, for messages about unusual errors. It means something else on
    // another system. 0 if the error did not come from the system.
    constexpr core::i32 code() const { return code_; }
    // A few words, such as "file not found".
    core::Str message() const;

    friend constexpr bool operator==(const Error& a, const Error& b) { return a.kind_ == b.kind_; }

private:
    ErrorKind kind_;
    core::i32 code_ = 0;
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace sys
