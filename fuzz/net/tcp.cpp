module net;

import core;
import io;
import sys;

static core::Span<const core::u8> answers;

namespace net {

void set_answers(Span<const u8> data) { answers = data; }

Result<TcpStream> TcpStream::connect(const SocketAddress&, Option<Duration>) {
    if (answers.is_empty())
        return io::Error(sys::Error(io::ErrorKind::connection_refused));
    usize size = 0;
    while (size < answers.size() && answers[size] != 0xff)
        size++;
    const Span<const u8> mine = answers.slice(0, size);
    answers = answers.slice_from(core::min(size + 1, answers.size()));
    return TcpStream(mine);
}

// The sizes of the pieces change, but are always the same for the same data.
Result<usize> TcpStream::read(Span<u8> buffer) {
    if (!waits_ && !rest_.is_empty())  // it arrives only when it is needed
        return io::Error(sys::Error(io::ErrorKind::timed_out));
    const usize wanted = rest_.size() % 3 == 0 ? rest_.size() : 1 + rest_.size() % 50;
    const usize size = core::min(core::min(wanted, buffer.size()), rest_.size());
    __builtin_memcpy(buffer.data(), rest_.data(), size);
    rest_ = rest_.slice_from(size);
    return size;
}

Result<TcpStream> TcpListener::accept() { return io::Error::unexpected_end(); }

}  // namespace net
