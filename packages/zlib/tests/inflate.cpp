import core;
import collections;
import test;
import text;
import zlib;

using collections::Vec;
using core::Span, core::Str, core::u32, core::u8, core::usize;
using zlib::Flush, zlib::Format, zlib::Inflater, zlib::Status;
using Kind = zlib::Error::Kind;

namespace {

Vec<u8> sample(usize size) {
    Vec<u8> result;
    for (u32 i = 0, x = 1; result.size() < size; i++) {
        x = x * 1103515245 + 12345;
        result.push(static_cast<u8>(i % 100 < 60 && i >= 1000 ? result[i - 997] : x >> 24));
    }
    return result;
}

// What is wrong with these data.
Str problem(Span<const u8> data, Format format) {
    auto result = zlib::decompress(data, format, 1 << 20);
    if (result)
        return "nothing";
    return result.error().message();
}

}  // namespace

static test::Case refused{"damaged data", [] {
    const u8 header[] = {0x78, 0x9d, 1}, method[] = {0x79, 0x18}, block[] = {7},
             stored[] = {1, 5, 0, 0, 0}, gzip[] = {0x1f, 0x8b, 7, 0},
             flags[] = {0x1f, 0x8b, 8, 0x20}, distance[] = {3, 2, 0};
    test::equal(problem(header, Format::zlib), "incorrect header check");
    test::equal(problem(method, Format::zlib), "unknown compression method");
    test::equal(problem(block, Format::raw), "invalid block type");
    test::equal(problem(stored, Format::raw), "invalid stored block lengths");
    test::equal(problem(gzip, Format::gzip), "unknown compression method");
    test::equal(problem(flags, Format::gzip), "unknown header flags set");
    test::equal(problem(distance, Format::raw), "invalid distance too far back");

    Vec<u8> data = sample(12000);
    Vec<u8> packed = zlib::compress(data, {.format = Format::zlib});
    test::equal(problem(packed, Format::gzip), "incorrect header check");
    packed[packed.size() - 1] ^= 1;
    test::equal(problem(packed, Format::zlib), "incorrect data check");
    packed = zlib::compress(data, {.format = Format::gzip});
    test::equal(problem(packed, Format::zlib), "incorrect header check");
    packed[packed.size() - 5] ^= 1;
    test::equal(problem(packed, Format::gzip), "incorrect data check");
    packed[packed.size() - 5] ^= 1;
    packed[packed.size() - 1] ^= 1;
    test::equal(problem(packed, Format::gzip), "incorrect length check");
}};

static test::Case incomplete{"incomplete data, and too many", [] {
    Vec<u8> data = sample(3000);
    for (Format format : {Format::raw, Format::zlib, Format::gzip}) {
        Vec<u8> packed = zlib::compress(data, {.format = format});
        for (usize size = 0; size < packed.size(); size++) {
            auto result = zlib::decompress(packed.slice(0, size), format, 1 << 20);
            test::check(!result && result.error().kind == Kind::incomplete);
        }
        packed.push(0);
        test::equal(problem(packed, format), "something follows after the end of the data");

        // In steps, the rest is left alone.
        Inflater inflater(format);
        Span<const u8> input = packed;
        auto space = Vec<u8>::filled(data.size(), 0);
        Span<u8> output = space;
        test::check(inflater.step(input, output) == Status::end);
        test::equal(input.size(), 1u);
        test::check(space == data);
    }
}};

static test::Case limit{"the limit", [] {
    auto data = Vec<u8>::filled(1000000, 'a');
    Vec<u8> packed = zlib::compress(data);
    test::check(packed.size() < 1100);
    for (usize limit : {usize(0), usize(1), usize(65535), usize(65536), usize(999999)}) {
        auto result = zlib::decompress(packed, Format::zlib, limit);
        test::check(!result && result.error().kind == Kind::too_large);
    }
    for (usize limit : {usize(1000000), core::max_of<usize>}) {
        auto result = zlib::decompress(packed, Format::zlib, limit);
        test::check(result && *result == data);
    }
    test::check(zlib::decompress(zlib::compress({}), Format::zlib, 0)->is_empty());
}};

// Nothing that is done to the data may lead to a crash or to more output than allowed.
static test::Case damaged{"random damage", [] {
    Vec<u8> data = sample(2000);
    u32 x = 7;
    auto random = [&](usize end) {
        x = x * 1103515245 + 12345;
        return static_cast<usize>(x >> 8) % end;
    };
    for (Format format : {Format::raw, Format::zlib, Format::gzip}) {
        const Vec<u8> packed = zlib::compress(data, {.format = format});
        for (int i = 0; i < 3000; i++) {
            Vec<u8> copy = packed.clone();
            for (int k = i % 3; k >= 0; k--)
                copy[random(copy.size())] ^= static_cast<u8>(1 << random(8));
            auto result = zlib::decompress(copy, format, 5000);
            test::check(!result || result->size() <= 5000);
            // The checksum notices it, unless the bits have no meaning, such as those after the
            // last code or the time in a gzip header.
            if (format != Format::raw)
                test::check(!result || *result == data);
        }
    }
}};

static test::Case automatic{"detecting the format", [] {
    Vec<u8> data = sample(500);
    for (Format format : {Format::zlib, Format::gzip}) {
        Vec<u8> packed = zlib::compress(data, {.format = format});
        auto result = zlib::decompress(packed, Format::automatic, 500);
        test::check(result && *result == data);
    }
    test::equal(problem(zlib::compress(data, {.format = Format::raw}), Format::automatic),
                "incorrect header check");
}};

// All optional fields: extra bytes, a name, a comment and a checksum of the header.
static test::Case header{"a gzip header with everything", [] {
    Vec<u8> plain = zlib::compress(core::bytes_of("hello"), {.format = Format::gzip});
    Vec<u8> full{0x1f, 0x8b, 8, 0x1f, 1, 2, 3, 4, 0, 3, 2, 0, 9, 9, 'n', 0, 'c', 0};
    u32 crc = zlib::crc32(full);
    full.push(static_cast<u8>(crc));
    full.push(static_cast<u8>(crc >> 8));
    full.append(plain.slice(10, plain.size()));
    for (usize step : {usize(1), full.size()}) {
        Inflater inflater(Format::gzip);
        u8 space[5];
        Span<u8> output = space;
        Status status = Status::ok;
        for (usize at = 0; at < full.size(); at += step) {
            auto input = Span<const u8>(full).slice(at, at + step);
            status = inflater.step(input, output);
        }
        test::check(status == Status::end);
        test::check(Span<const u8>(space) == core::bytes_of("hello"));
    }
    full[14] = 'm';
    test::equal(problem(full, Format::gzip), "header crc mismatch");
}};

static test::Case stuck{"stuck and going on", [] {
    Vec<u8> packed = zlib::compress(core::bytes_of("hello"));
    Inflater inflater;
    Span<const u8> nothing, input = packed;
    Span<u8> no_space;
    test::check(inflater.step(nothing, no_space) == Status::stuck);
    u8 space[5];
    Span<u8> output = space;
    test::check(inflater.step(input, output, Flush::finish) == Status::end);
    test::equal(inflater.total_in(), packed.size());
    test::equal(inflater.total_out(), 5u);
    test::check(inflater.step(nothing, output) == Status::end);

    inflater.reset();
    input = packed;
    output = space;
    test::check(inflater.step(input, output) == Status::end);
    test::equal(inflater.total_out(), 5u);

    Inflater moved = core::move(inflater);
    moved.reset();
    test::panics([&] { inflater.reset(); }, "empty");
    test::panics([&] { moved.set_dictionary(packed); }, "no dictionary is expected");
}};
