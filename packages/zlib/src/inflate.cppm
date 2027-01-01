// Decompressing.
export module zlib:inflate;

import core;
import alloc;
import collections;
import :checksum;
import :format;

namespace zlib {
struct InflateState;
}

export namespace zlib {

using collections::Vec;

// Decompresses data that come in pieces. Uses about 7 KiB, and up to 32 KiB more when it has to
// remember earlier output.
class Inflater {
public:
    explicit Inflater(Format format = Format::zlib);
    Inflater(Inflater&& other);
    Inflater& operator=(Inflater&& other);
    ~Inflater();

    // Reads from the start of `input` and writes to the start of `output`. Removes from both what
    // was used. After the end, the rest of `input` is what follows the compressed data.
    //
    // With Flush::finish, `output` must have space for all that is left. This saves memory and
    // time. The result is then `end`, or `stuck` if something is missing. Other values make no
    // difference.
    Status step(Span<const u8>& input, Span<u8>& output, Flush flush = Flush::none);

    // Starts again with new data in the same format.
    void reset();

    // Provides the dictionary that was used for compressing, after the status `needs_dictionary`.
    // Returns false if it is another one. For Format::raw it must be called before the first step,
    // and nobody can check it. Panics if no dictionary is expected.
    bool set_dictionary(Span<const u8> dictionary, Location at = Location::here());

    // The size of everything that was read and written so far.
    u64 total_in() const;
    u64 total_out() const;

    // What is wrong with the data, after the status `corrupt`.
    Str message() const;

private:
    alloc::Box<InflateState> state_;
};

// Decompresses everything at once. Fails if the data are not valid, if something is missing or
// follows after the end, or if the result would be larger than `limit`: a small input can ask for
// a very large output.
core::Result<Vec<u8>, Error> decompress(Span<const u8> data, Format format, usize limit);

}  // namespace zlib
