import core;
import collections;
import test;
import zlib;

using collections::Vec;
using core::i32, core::Span, core::u32, core::u8, core::usize;
using zlib::Deflater, zlib::Flush, zlib::Format, zlib::Inflater, zlib::Status, zlib::Strategy;

namespace {

Vec<u8> numbers(u32 size) {
    Vec<u8> result;
    for (u32 i = 0; result.size() < size; i++)
        for (u32 n = i * i; n > 0; n /= 10)
            result.push(static_cast<u8>('0' + n % 10));
    result.truncate(size);
    return result;
}

// Compresses with buffers of these sizes.
Vec<u8> deflate(Deflater& deflater, Span<const u8> data, usize in_size, usize out_size,
                Flush flush = Flush::finish) {
    Vec<u8> result;
    auto space = Vec<u8>::filled(out_size, 0);
    for (;;) {
        Span<const u8> input = data.slice(0, core::min(in_size, data.size()));
        bool is_last = input.size() == data.size();
        usize before = input.size();
        Span<u8> output = space;
        Status status = deflater.step(input, output, is_last ? flush : Flush::none);
        data = data.slice_from(before - input.size());
        result.append(space.slice(0, out_size - output.size()));
        if (status == Status::end || (is_last && flush != Flush::finish && !output.is_empty()))
            return result;
        test::check(status == Status::ok || status == Status::stuck);
    }
}

Vec<u8> inflate(Inflater& inflater, Span<const u8> data, usize in_size, usize out_size) {
    Vec<u8> result;
    auto space = Vec<u8>::filled(out_size, 0);
    for (;;) {
        Span<const u8> input = data.slice(0, core::min(in_size, data.size()));
        usize before = input.size();
        Span<u8> output = space;
        Status status = inflater.step(input, output);
        data = data.slice_from(before - input.size());
        result.append(space.slice(0, out_size - output.size()));
        if (status != Status::ok)
            return result;
    }
}

}  // namespace

static test::Case round_trip{"all options", [] {
    Vec<u8> data = numbers(20000);
    for (Format format : {Format::raw, Format::zlib, Format::gzip})
        for (i32 level = 0; level <= 9; level++)
            for (i32 strategy = 0; strategy <= 4; strategy++) {
                auto packed = zlib::compress(data, {.format = format,
                                                    .level = level,
                                                    .strategy = static_cast<Strategy>(strategy)});
                auto back = zlib::decompress(packed, format, data.size());
                test::check(back && *back == data);
            }
}};

static test::Case small_steps{"buffers of any size", [] {
    Vec<u8> data = numbers(5000);
    for (Format format : {Format::raw, Format::zlib, Format::gzip})
        for (i32 level : {0, 1, 6, 9})
            for (usize in_size : {1, 7, 5000})
                for (usize out_size : {1, 6, 300}) {
                    Deflater deflater({.format = format, .level = level});
                    Vec<u8> packed = deflate(deflater, data, in_size, out_size);
                    test::equal(deflater.total_in(), data.size());
                    test::equal(deflater.total_out(), packed.size());
                    if (level > 0)  // what level 0 makes depends on the buffers
                        test::check(packed ==
                                    zlib::compress(data, {.format = format, .level = level}));
                    Inflater inflater(format);
                    test::check(inflate(inflater, packed, out_size, in_size) == data);
                }
}};

static test::Case flush{"flushing", [] {
    Vec<u8> data = numbers(3000);
    for (Flush kind : {Flush::partial, Flush::sync, Flush::full}) {
        Deflater deflater({.format = Format::raw});
        Inflater inflater(Format::raw);
        // After a flush, everything so far can be read.
        Vec<u8> first = deflate(deflater, data.slice(0, 1000), 1000, 5000, kind);
        test::check(Span<const u8>(inflate(inflater, first, 5000, 5000)) == data.slice(0, 1000));
        auto end = data.slice(1000, 3000);
        Vec<u8> second = deflate(deflater, end, 2000, 5000);
        test::check(Span<const u8>(inflate(inflater, second, 5000, 5000)) == end);
        // After a full one, the rest does not need what was before.
        if (kind == Flush::full) {
            auto rest = zlib::decompress(second, Format::raw, 2000);
            test::check(rest && Span<const u8>(*rest) == end);
        }
    }
}};

static test::Case dictionary{"dictionaries", [] {
    Vec<u8> data = numbers(2000), other = numbers(100);
    Vec<u8> large = Vec<u8>::filled(100000, 'x');  // only the end of it is used
    large.append(data);
    for (const Vec<u8>* words : {&data, &large})
        for (Format format : {Format::raw, Format::zlib}) {
            Deflater deflater({.format = format});
            deflater.set_dictionary(*words);
            Vec<u8> packed = deflate(deflater, data, 2000, 5000);
            test::check(packed.size() < 50);
            test::equal(deflater.total_in(), 2000u);

            auto without = zlib::decompress(packed, format, 5000);
            using Kind = zlib::Error::Kind;
            test::check(!without && without.error().kind == (format == Format::raw
                                                                 ? Kind::corrupt
                                                                 : Kind::needs_dictionary));
            Inflater inflater(format);
            auto space = Vec<u8>::filled(2000, 0);
            Span<const u8> input = packed;
            Span<u8> output = space;
            if (format == Format::zlib) {
                test::check(inflater.step(input, output) == Status::needs_dictionary);
                test::check(!inflater.set_dictionary(other));
            }
            test::check(inflater.set_dictionary(*words));
            test::check(inflater.step(input, output) == Status::end);
            test::check(space == data);
        }
}};

static test::Case reset{"starting again", [] {
    Vec<u8> data = numbers(40000);
    Deflater deflater({.level = 9});
    Vec<u8> first = deflate(deflater, data, 40000, 1000);
    deflater.reset();
    test::equal(deflater.total_in(), 0u);
    test::check(deflate(deflater, data, 40000, 1000) == first);
    // In the middle, too.
    deflater.reset();
    (void)deflate(deflater, data.slice(0, 777), 777, 1000, Flush::sync);
    Deflater moved = core::move(deflater);
    moved.reset();
    test::check(deflate(moved, data, 40000, 1000) == first);
}};

static test::Case mistakes{"mistakes of the caller", [] {
    test::panics([] { Deflater({.format = Format::automatic}); }, "choose a format");
    test::panics([] { Deflater({.level = 10}); }, "level");
    test::panics([] { Deflater({.window_bits = 8}); }, "window_bits");
    test::panics([] { Deflater({.memory_level = 0}); }, "memory_level");
    test::panics([] { (void)zlib::compress({}, {.level = -1}); }, "level");
    Deflater deflater;
    Vec<u8> packed = deflate(deflater, {}, 1, 100);
    test::panics([&] { (void)deflate(deflater, {}, 1, 100, Flush::none); }, "already finished");
    test::panics([&] { deflater.set_dictionary(packed); }, "before the first step");
    test::panics([&] { Deflater({.format = Format::gzip}).set_dictionary(packed); }, "gzip");
}};
