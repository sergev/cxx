// Why there is no secure connection.
export module tls:error;

import core;
import io;
import x509;

export namespace tls {

using core::Option, core::Span, core::Str, core::u16, core::u32, core::u64, core::u8, core::usize;

enum class ErrorKind : u8 {
    connection,   // the data could not be sent or received
    cut,          // the connection has ended, but the server has not said that this is the end
    certificate,  // the server has not proved who it is
    refused,      // the server does not want this connection
    protocol,     // the server does not follow the rules, or somebody has changed the data
};

class Error {
public:
    Error(io::Error error)
        : kind_(error.is_unexpected_end() ? ErrorKind::cut : ErrorKind::connection), io_(error) {}
    Error(x509::Error error) : kind_(ErrorKind::certificate), io_(io::Error::invalid_data()), certificate_(error) {}
    // The text must be a literal.
    Error(ErrorKind kind, Str text) : kind_(kind), io_(io::Error::invalid_data()), text_(text) {}

    ErrorKind kind() const { return kind_; }
    // For `certificate`: what is wrong with it, unless the server has used it in a wrong way.
    Option<x509::Error> certificate() const { return certificate_; }
    // The same for functions that read and write.
    io::Error to_io() const {
        return kind_ == ErrorKind::cut ? io::Error::unexpected_end() : io_;
    }

    Str message() const {
        if (certificate_)
            return x509::message(*certificate_);
        if (kind_ == ErrorKind::cut)
            return "the server has cut the connection";
        return kind_ == ErrorKind::connection ? io_.message() : text_;
    }

private:
    ErrorKind kind_;
    io::Error io_;
    Option<x509::Error> certificate_{};
    Str text_{};
};

template <class T> using Result = core::Result<T, Error>;

}  // namespace tls
