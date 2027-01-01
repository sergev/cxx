// Shows how well a text can be compressed at each level.
import core;
import collections;
import io;
import text;
import zlib;

int main() {
    text::String poem;
    for (int green = 99; green > 0; green--)
        poem.append("green bottles hanging on the wall, and if one should accidentally fall\n");
    for (core::i32 level : {0, 1, 6, 9}) {
        auto packed = zlib::compress(core::bytes_of(poem), {.level = level});
        auto back = zlib::decompress(packed, zlib::Format::zlib, poem.size());
        if (!back) {
            io::eprintln("cannot unpack: {}", back.error());
            return 1;
        }
        io::println("level {}: {} bytes instead of {}", level, packed.size(), back->size());
    }
}
