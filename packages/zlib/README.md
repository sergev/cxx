# zlib

Compression without loss, in the formats deflate, zlib and gzip, and the checksums that belong to
them. The compressed data are the same as those of zlib 1.3.2.1, byte for byte.

```toml
[dependencies]
zlib = "0.1"
```

```cpp
import core;
import io;
import text;
import zlib;

int main() {
    text::String poem = text::repeat("green bottles hanging on the wall\n", 99);
    auto packed = zlib::compress(core::bytes_of(poem), {.format = zlib::Format::gzip});
    auto back = zlib::decompress(packed, zlib::Format::gzip, 1 << 20);
    if (!back) {
        io::eprintln("cannot unpack: {}", back.error());
        return 1;
    }
    io::println("{} {}", packed.size() < 100, back->size() == poem.size());
    return 0;
}
```

```text
true true
```

## Overview

| Name | Use it for |
|---|---|
| [`compress`, `decompress`](#all-at-once) | Data that are completely in memory |
| [`Deflater`](#deflater), [`Inflater`](#inflater) | Data that come in pieces |
| [`crc32`, `adler32`](#checksums) | Finding damage |

| `Format` | |
|---|---|
| `Format::zlib` | A short header and a checksum. The default for compressing |
| `Format::gzip` | For files `.gz` and for web servers |
| `Format::raw` | No header and no checksum, as inside of a zip file |
| `Format::automatic` | zlib or gzip, whatever the header says. Only for decompressing |

## All at once

| Call | Result |
|---|---|
| `compress(data)`, `compress(data, options)` | A `Vec<u8>` |
| `decompress(data, format, limit)` | A `Result` with a `Vec<u8>` of at most `limit` bytes |

The limit matters for data from strangers: a small input can ask for a very large output.

`Error` has a `kind`, a `description` and a `message()`:

| `ErrorKind` | |
|---|---|
| `ErrorKind::corrupt` | The data are not valid, or something follows after their end |
| `ErrorKind::incomplete` | The end is missing |
| `ErrorKind::too_large` | The result would be larger than the limit |
| `ErrorKind::needs_dictionary` | They were compressed with a dictionary. Use an `Inflater` |

## Options

Members of `DeflateOptions`. Normally only the first two matter.

| Member | Default | |
|---|---|---|
| `format` | `Format::zlib` | |
| `level` | 6 | From 0, which only stores, to 9, which is slow |
| `strategy` | `Strategy::standard` | See below |
| `window_bits` | 15 | 9 to 15. Repetitions are found within 2^`window_bits` bytes |
| `memory_level` | 8 | 1 to 9 |

| `Strategy` | |
|---|---|
| `standard` | |
| `filtered` | For numbers that are mostly small, such as differences |
| `huffman` | Does not look for repetitions |
| `run_lengths` | Looks only for repetitions of one byte |
| `fixed` | Does not adapt the codes to the data |

Values that are out of range are a panic.

## `Deflater`

Compresses data that come in pieces. It uses 262 KiB with the default options.

| Call | Result |
|---|---|
| `Deflater()`, `Deflater(options)` | |
| `d.step(input, output, flush)` | Reads from the start of `input`, and writes to the start of `output`. Removes from both what was used |
| `d.bound(size)` | The largest size that so many bytes can have after compressing them in one step |
| `d.reset()` | Starts again with new data |
| `d.set_dictionary(bytes)` | Data that are likely to appear in the input too. Before the first step. Not for gzip |
| `d.total_in()`, `d.total_out()` | How much was read and written so far |

`step` returns a `Status`:

| `Status` | |
|---|---|
| `Status::ok` | Something was done. Call again |
| `Status::end` | The compressed data are complete |
| `Status::stuck` | Needs more input, or more space for the output |
| `Status::needs_dictionary`, `Status::corrupt` | Only from an `Inflater` |

`Flush` says how much of the output a step must produce:

| `Flush` | |
|---|---|
| `Flush::none` | What is convenient |
| `Flush::sync` | Everything so far, up to the end of a byte. For a message that should arrive now |
| `Flush::finish` | Everything: the input is complete. Repeat it until the status is `end` |
| `Flush::partial` | As `sync`, but may end inside of a byte |
| `Flush::full` | As `sync`, and what follows does not refer to anything before it |

```cpp
zlib::Deflater deflater;
core::u8 packed[100];
core::Span<core::u8> output(packed);
for (core::Str piece : {core::Str("one "), core::Str("two")}) {
    auto input = core::bytes_of(piece);
    (void)deflater.step(input, output, zlib::Flush::none);
}
core::Span<const core::u8> nothing;
auto status = deflater.step(nothing, output, zlib::Flush::finish);
auto back = zlib::decompress(core::Span(packed).slice(0, deflater.total_out()), zlib::Format::zlib, 100);
io::println("{} {}", status == zlib::Status::end, *text::as_utf8(*back));
```

```text
true one two
```

## `Inflater`

Decompresses data that come in pieces. It uses about 7 KiB, and up to 32 KiB more for earlier
output.

| Call | Result |
|---|---|
| `Inflater()`, `Inflater(format)` | |
| `i.step(input, output)` | As for the `Deflater`. After the end, the rest of `input` is what follows the compressed data |
| `i.message()` | What is wrong, after the status `corrupt` |
| `i.set_dictionary(bytes)` | After the status `needs_dictionary`. Returns false if it is another one |
| `i.reset()`, `i.total_in()`, `i.total_out()` | As for the `Deflater` |

`i.step(input, output, Flush::finish)` saves memory and time, if `output` has space for all that is
left.

## Checksums

They find damage, but do not protect against anybody who wants to deceive. For that see
[`crypto`](../crypto/README.md).

| Call | Result |
|---|---|
| `crc32(data)` | The checksum that gzip and zip use |
| `adler32(data)` | The faster and weaker one of the zlib format |
| `crc32(data, before)`, `adler32(data, before)` | For data in pieces: pass the result for the pieces before |
| `combine_crc32(a, b, size_of_b)`, `combine_adler32(a, b, size_of_b)` | That of A followed by B, from both checksums |

```cpp
io::println("{:08x}", zlib::crc32(core::bytes_of("123456789")));
```

```text
cbf43926
```

## See also

- [`collections`](../collections/README.md): `Vec`
- [`crypto`](../crypto/README.md): checksums that nobody can forge
