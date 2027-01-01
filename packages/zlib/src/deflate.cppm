// Compressing.
export module zlib:deflate;

import core;
import alloc;
import collections;
import :checksum;
import :format;

namespace zlib {
struct DeflateState;
}

export namespace zlib {

using collections::Vec;

enum class Strategy : u8 {
    standard,
    filtered,     // for numbers that are mostly small, such as differences
    huffman,      // do not look for repetitions
    run_lengths,  // look only for repetitions of one byte
    fixed,        // do not adapt the codes to the data
};

struct DeflateOptions {
    Format format = Format::zlib;  // not `automatic`
    i32 level = 6;                 // from 0, which only stores, to 9, which is slow
    Strategy strategy = Strategy::standard;
    i32 window_bits = 15;   // 9 to 15: repetitions are found within 2^window_bits bytes
    i32 memory_level = 8;   // 1 to 9
};

// Compresses data that come in pieces. Uses 262 KiB with the default options.
class Deflater {
public:
    // Panics if an option is out of range.
    explicit Deflater(const DeflateOptions& options = {}, Location at = Location::here());
    Deflater(Deflater&& other);
    Deflater& operator=(Deflater&& other);
    ~Deflater();

    // Reads from the start of `input` and writes to the start of `output`. Removes from both what
    // was used.
    //
    // At the end of the data use Flush::finish, and repeat it with more space for the output until
    // the status is `end`. Repeat the other kinds of Flush while `output` gets full. Panics if it
    // is called with another Flush after Flush::finish.
    Status step(Span<const u8>& input, Span<u8>& output, Flush flush,
                Location at = Location::here());

    // Starts again with new data and the same options.
    void reset();

    // Data that are likely to appear in the input too, the most useful at the end. Decompressing
    // needs the same dictionary. Must be called before the first step. Panics for Format::gzip,
    // which has no dictionaries.
    void set_dictionary(Span<const u8> dictionary, Location at = Location::here());

    // The largest size that `size` bytes can have when they are compressed in one step.
    usize bound(usize size) const;

    // The size of everything that was read and written so far.
    u64 total_in() const;
    u64 total_out() const;

private:
    alloc::Box<DeflateState> state_;
};

// Compresses everything at once. Panics if an option is out of range.
Vec<u8> compress(Span<const u8> data, const DeflateOptions& options = {},
                 Location at = Location::here());

}  // namespace zlib
