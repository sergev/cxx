// Why there is no answer.
export module http:error;

import core;
import text;

export namespace http {

using core::i32, core::Option, core::Span, core::Str, core::u16, core::u64, core::u8, core::usize;
using text::String;

enum class ErrorKind : u8 {
    address,        // it is not valid, or not supported
    header,         // one of the request is not valid, or the client must write it itself
    no_connection,  // the server, or the proxy, cannot be reached
    lost,           // the connection has ended too early
    slow,           // hardly anything has arrived for some time
    insecure,       // no secure connection is possible, but not because of the certificate
    certificate,    // the server has not proved who it is
    protocol,       // the answer is not valid
    redirection,    // there are too many, or one that is not allowed
    proxy,          // the proxy refuses to help
    too_large,      // the file is larger than the limit
    output,         // the data could not be written to where they should go
};

struct Error {
    ErrorKind kind;
    String text;
    Str message() const { return text; }
    Error clone() const { return {kind, text.clone()}; }
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace http
