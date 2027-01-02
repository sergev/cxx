# Speed

How long the library takes, compared with libc++, the original zlib, and OpenSSL. `bench/run.py`
measures it:

```
bench/run.py               # everything, in about half a minute
bench/run.py "sort"        # the tasks whose names contain this
bench/run.py --build       # a build of a package with 200 files
```

`bench/src/main.cpp` and `bench/reference/main.cpp` do the same tasks with the same data. Both must
get the same results, and both are compiled by the same Clang with `-O2`. The script runs them three
times by turns, and takes the shortest time of each task.

## Results

From January 2027, on a Mac with the processor M1, with Clang 23.1.8, and zlib and OpenSSL 4.1 from
Homebrew. Below 1 in the last column, this library is faster.

| Task | cxx | the other | |
|---|---:|---:|---:|
| `Map<u64>`: insert 500,000 | 17.8 ms | 56.9 ms | 0.3 |
| `Map<u64>`: find | 5.8 ms | 7.7 ms | 0.8 |
| `Map<u64>`: go through | 0.3 ms | 8.5 ms | 0.03 |
| `Map<u64>`: insert and remove | 22.9 ms | 24.2 ms | 0.9 |
| `Map<String>`: insert 100,000 | 7.6 ms | 9.0 ms | 0.8 |
| `Map<String>`: find | 1.7 ms | 2.7 ms | 0.6 |
| `sort`: 500,000 numbers | 8.6 ms | 10.4 ms | 0.8 |
| `sort`: numbers that are in order | 0.2 ms | 0.6 ms | 0.4 |
| `sort`: 100,000 texts | 6.1 ms | 12.5 ms | 0.5 |
| `stable_sort`: 500,000 pairs | 29.8 ms | 24.7 ms | 1.2 |
| `fmt`: 100,000 lines with a text and two numbers | 12.8 ms | 10.2 ms | 1.3 |
| `fmt`: 100,000 `f64` | 12.8 ms | 8.9 ms | 1.4 |
| `fmt`: 100,000 `f64` with 2 decimals | 6.8 ms | 8.3 ms | 0.8 |
| `parse`: 100,000 `u64` | 3.6 ms | 2.7 ms | 1.3 |
| `parse`: 100,000 `f64` | 6.0 ms | 4.4 ms | 1.4 |
| `String`: append words | 7.0 ms | 6.6 ms | 1.1 |
| `String`: copy a million short ones | 17.2 ms | 5.5 ms | 3.1 |
| `String`: find a word | 1.4 ms | 8.6 ms | 0.2 |
| `String`: find a byte | 0.2 ms | 0.2 ms | 1.0 |
| `Vec`: push, 1000 times up to 8 KB | 0.8 ms | 0.8 ms | 1.0 |
| `Vec`: push, up to 16 MB | 4.5 ms | 1.2 ms | 3.8 |
| Heap: 500,000 small objects | 8.5 ms | 9.4 ms | 0.9 |
| `regex`: find all in 1 MB | 1.9 ms | 402 ms | 0.005 |
| `regex`: replace with groups | 67 ms | 133 ms | 0.5 |
| `zlib`: compress 2 MB, level 6 | 55.2 ms | 57.9 ms | 1.0 |
| `zlib`: decompress | 6.0 ms | 5.6 ms | 1.1 |
| `zlib`: `crc32` | 0.4 ms | 0.4 ms | 1.1 |
| `crypto`: SHA-256 of 4 MiB | 1.7 ms | 1.7 ms | 1.0 |
| `crypto`: SHA-512 | 12.4 ms | 2.9 ms | 4.3 |
| `crypto`: AES-128-GCM | 0.8 ms | 0.6 ms | 1.5 |
| `crypto`: AES-256-GCM | 0.9 ms | 0.7 ms | 1.4 |
| `crypto`: ChaCha20-Poly1305 | 8.4 ms | 2.4 ms | 3.5 |
| Reading a file of 9 MB | 1.7 ms | 0.7 ms | 2.4 |
| Reading its 200,000 lines | 12.1 ms | 11.6 ms | 1.0 |
| Reading 1000 small files | 13.9 ms | 14.6 ms | 1.0 |
| Writing 200,000 lines | 3.3 ms | 5.4 ms | 0.6 |

## What is still slower, and why

- **Copies of short texts.** `std::string` keeps up to 22 bytes in the object itself. `String`
  always uses the heap. In return, a `Str` stays valid when its `String` is moved.
- **Very large arrays that grow.** The heap keeps blocks up to 16 MiB for the next time, and at most
  32 MiB together. Larger ones come from the system, which is slow at first use. `with_capacity`
  helps.
- **Reading large files.** `read_bytes` fills the memory with zeros before it reads.
- **`crc32` on Linux.** It uses the instructions of the processor only where every processor has
  them, which is on macOS with Apple silicon. Without them, it took 20 times as long on this Mac.
- **Groups in `regex`.** Finding a match needs one look into a table for each byte. Finding its
  groups needs about 0.5 µs for each match, and more for long ones. So ask for them only when they
  are needed.
- **SHA-512 and ChaCha20.** They use no special instructions. Few processors have those for SHA-512,
  and TLS needs it only for small data. ChaCha20 is used where AES has no instructions.

A key for TLS takes 0.11 ms with X25519, and 0.19 ms with X25519MLKEM768, which is the first choice.
Without the instructions, `crypto` needs 20 ms for SHA-256 and 26 ms for AES-128-GCM.

## A build of 200 files

200 modules in 10 layers, each of which imports three others and the library. With 8 processors:

| Build | |
|---|---:|
| Everything, with the library | 4.4 s |
| Nothing has changed | 0.2 s |
| One file has changed that only `lib.cppm` imports | 0.4 s |
| One file at the bottom has changed | 2.3 s |

Nearly all of the time is used by Clang. In the last row, everything that depends on the file is
compiled again, one layer after the other.
