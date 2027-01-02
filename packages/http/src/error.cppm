// Why there is no answer.
export module http:error;

import core;
import text;

export namespace http {

using core::i32, core::Option, core::Span, core::Str, core::u16, core::u64, core::u8, core::usize;
using text::String;

enum class ErrorKind : u8 {
    invalid_url,      // or one that is not supported
    invalid_header,   // in the request, or the client must write it itself
    invalid_method,   // it has a wrong form, or is CONNECT
    no_connection,    // the server, or the proxy, cannot be reached
    connection_lost,  // it has ended too early
    timed_out,        // hardly anything has arrived for some time
    insecure,         // no secure connection is possible, but not because of the certificate
    certificate,      // the server has not proved who it is
    protocol,         // the answer is not valid
    redirection,      // there are too many, or one that is not allowed
    proxy,            // the proxy refuses to help
    too_large,        // the file is larger than the limit
    canceled,         // by `Options::stop`
    output,           // the data could not be written to where they should go
};

struct Error {
    ErrorKind kind;
    String description;
    Str message() const { return description; }
    Error clone() const { return {kind, description.clone()}; }
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace http
