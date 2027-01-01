module io;

import core;
import text;

namespace io {

Result<Span<const u8>> BufferedReader::fill() {
    if (start_ == end_) {
        auto count = source_.read(buffer_);
        if (!count)
            return count.error();
        start_ = 0;
        end_ = *count;
    }
    return Span<const u8>(buffer_ + start_, end_ - start_);
}

Result<usize> BufferedReader::read(Span<u8> buffer) {
    if (!partial_.is_empty()) {
        Str rest = partial_.as_str().slice_from(taken_);
        usize count = core::min(rest.size(), buffer.size());
        if (count > 0)
            __builtin_memcpy(buffer.data(), rest.data(), count);
        taken_ += count;
        if (taken_ == partial_.size()) {
            partial_.clear();
            taken_ = 0;
        }
        return count;
    }
    // A large request does not need the detour.
    if (start_ == end_ && buffer.size() >= sizeof buffer_)
        return source_.read(buffer);
    auto data = fill();
    if (!data)
        return data.error();
    usize count = core::min(data->size(), buffer.size());
    if (count > 0)
        __builtin_memcpy(buffer.data(), data->data(), count);
    start_ += count;
    return count;
}

Result<bool> BufferedReader::read_line(String& line, usize limit) {
    line.clear();
    if (taken_ > 0) {
        partial_ = String(partial_.slice(taken_, partial_.size()));
        taken_ = 0;
    }
    for (;;) {
        auto data = fill();
        if (!data)
            return data.error();
        if (data->is_empty() && partial_.is_empty())
            return false;
        Str available(reinterpret_cast<const char*>(data->data()), data->size());
        auto end = text::position_of(available, "\n");
        Str part = available.slice(0, end.value_or(available.size()));
        start_ += part.size();
        if (!end && !available.is_empty()) {
            partial_.append(part);
            // The last byte may belong to the end of the line.
            if (partial_.size() - 1 > limit)
                return Error::too_long();
            continue;
        }
        // Most lines are completely in the buffer, and need not be copied twice.
        String start = core::move(partial_);
        Str whole = part;
        if (!start.is_empty()) {
            start.append(part);
            whole = start;
        }
        if (end)
            whole = text::strip_suffix(whole, "\r").value_or(whole);
        if (whole.size() > limit) {
            if (start.is_empty())
                start = String(part);
            partial_ = core::move(start);
            return Error::too_long();
        }
        start_ += end ? 1 : 0;
        // Check the whole line: a character may have been divided between two pieces.
        if (text::position_of_invalid(core::bytes_of(whole)))
            return Error::invalid_text();
        line.append(whole);
        return true;
    }
}

Result<usize> BufferedWriter::write(Span<const u8> data) {
    if (data.size() > sizeof buffer_ - size_) {
        if (auto r = flush(); !r)
            return r.error();
    }
    if (mode_ == Mode::direct || data.size() >= sizeof buffer_) {
        if (auto r = flush(); !r)
            return r.error();
        return target_.write(data);
    }
    if (!data.is_empty())
        __builtin_memcpy(buffer_ + size_, data.data(), data.size());
    size_ += data.size();
    if (mode_ == Mode::lines) {
        for (u8 byte : data) {
            if (byte != '\n')
                continue;
            if (auto r = flush(); !r)
                return r.error();
            break;
        }
    }
    return data.size();
}

Result<void> BufferedWriter::flush() {
    // Forget the data even if this fails. Otherwise every later write would fail too, and the
    // part that was written would appear twice.
    usize size = core::exchange(size_, 0);
    if (auto r = target_.write_all({buffer_, size}); !r)
        return r;
    return target_.flush();
}

}  // namespace io
