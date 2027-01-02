import core;
import collections;
import cxx;
import fs;
import test;
import text;
import zlib;

using namespace cxx;
namespace os = cxx::os;
using core::u32;

namespace {

struct File {
    Str name;
    Str text;
    // What is changed to make it wrong
    u32 method = 8;
    u32 attributes = 0100644u << 16;
    u32 flags = 0;
    Str extra = "";
    Str other_name = "";  // in the header before the data
    u32 added_size = 0;
    u32 crc_change = 0;
    Str gap = "";  // after the data
};

void number(Vec<u8>& out, usize value, int size) {
    for (int i = 0; i < size; i++)
        out.push(static_cast<u8>(value >> 8 * i));
}

Vec<u8> zip(std::initializer_list<File> files, Str comment = "") {
    Vec<u8> out, directory;
    for (const File& file : files) {
        auto text = core::bytes_of(file.text);
        Vec<u8> data;
        if (file.method == 8)
            data = zlib::compress(text, {.format = zlib::Format::raw});
        else
            data.append(text);
        usize start = out.size();
        auto common = [&](Vec<u8>& to, Str name) {
            number(to, 20, 2);
            number(to, file.flags, 2);
            number(to, file.method, 2);
            number(to, 0, 4);
            number(to, zlib::crc32(text) ^ file.crc_change, 4);
            number(to, data.size(), 4);
            number(to, text.size() + file.added_size, 4);
            number(to, name.size(), 2);
            number(to, file.extra.size(), 2);
        };
        Str local_name = file.other_name.is_empty() ? file.name : file.other_name;
        number(out, 0x04034b50, 4);
        common(out, local_name);
        out.append(core::bytes_of(local_name));
        out.append(core::bytes_of(file.extra));
        out.append(data);
        out.append(core::bytes_of(file.gap));

        number(directory, 0x02014b50, 4);
        number(directory, 3 << 8 | 20, 2);
        common(directory, file.name);
        number(directory, 0, 6);
        number(directory, file.attributes, 4);
        number(directory, start, 4);
        directory.append(core::bytes_of(file.name));
        directory.append(core::bytes_of(file.extra));
    }
    usize start = out.size();
    out.append(directory);
    number(out, 0x06054b50, 4);
    number(out, 0, 4);
    number(out, files.size(), 2);
    number(out, files.size(), 2);
    number(out, directory.size(), 4);
    number(out, start, 4);
    number(out, comment.size(), 2);
    out.append(core::bytes_of(comment));
    return out;
}

// "" or "message: note". Nothing may be written if the archive breaks a rule.
String unpack(const Vec<u8>& data, Str* listing = nullptr) {
    static String files;
    auto temporary = *fs::TemporaryDirectory::create();
    auto r = unpack_archive(data, "'io' 0.1.0", "io-0.1.0", temporary.join("out"));
    if (!r) {
        if (text::contains(r.error().message, "not allowed"))
            test::check(!fs::exists(temporary.join("out")));
        return text::concat(r.error().message, ": ", r.error().note);
    }
    if (listing) {
        files = text::join(*os::list_files(temporary.join("out")), " ");
        for (Str file : *os::list_files(temporary.join("out")))
            files.append(text::concat("; ", *os::read_text(fs::join(temporary.join("out"), file))));
        *listing = files;
    }
    return {};
}

constexpr u32 directory = 040755u << 16;

}  // namespace

static test::Case good{"unpacking an archive", [] {
    Str files;
    test::equal(unpack(zip({{.name = "io-0.1.0/", .text = "", .method = 0, .attributes = directory},
                            {.name = "io-0.1.0/src/", .text = "", .method = 0, .attributes = directory},
                            {.name = "io-0.1.0/src/lib.cppm", .text = "hello hello hello hello"},
                            {.name = "io-0.1.0/a/build/b", .text = "", .method = 0, .attributes = 0},
                            {.name = "io-0.1.0/\u00e9", .text = "x", .method = 0, .flags = 0x800}}),
                       &files),
                "");
    test::equal(files, "a/build/b src/lib.cppm \u00e9; ; hello hello hello hello; x");
    test::equal(unpack(zip({})), "");
}};

static test::Case forbidden{"archives that break a rule", [] {
    auto error = [](Str name, Str rule) {
        return text::concat("the archive of 'io' 0.1.0 is not allowed to contain '", name, "': ", rule);
    };
    for (auto& [name, rule] : std::initializer_list<Str[2]>{
             {"io-0.1.0/../x", "the path is not simple"},
             {"io-0.1.0/a//x", "the path is not simple"},
             {"io-0.1.0/a/./x", "the path is not simple"},
             {"io-0.1.0//etc/x", "the path is not simple"},
             {"/io-0.1.0/x", "everything must be in the directory 'io-0.1.0'"},
             {"io-0.1.0", "everything must be in the directory 'io-0.1.0'"},
             {"io-0.1.00/x", "everything must be in the directory 'io-0.1.0'"},
             {"../io-0.1.0/x", "everything must be in the directory 'io-0.1.0'"},
             {"io-0.1.0/.git/x", "packages are published without such files"},
             {"io-0.1.0/build/x", "packages are published without such files"},
             {"io-0.1.0/cxx.lock", "packages are published without such files"},
             {"io-0.1.0/a\\b", "this file name cannot be used in a package"}})
        test::equal(unpack(zip({{.name = name, .text = "x"}})), error(name, rule));
    test::equal(unpack(zip({{.name = "io-0.1.0/a\nb", .text = "x"}})),
                error("io-0.1.0/a?b", "this file name cannot be used in a package"));
    test::equal(unpack(zip({{.name = "io-0.1.0/\u00e9\\", .text = "x"}})),
                error("io-0.1.0/\u00e9\\", "this file name cannot be used in a package"));
    Str name = "io-0.1.0/x";
    test::equal(unpack(zip({{.name = name, .text = "/etc/passwd", .attributes = 0120777u << 16}})),
                error(name, "it is a link, or not an ordinary file"));
    test::equal(unpack(zip({{.name = name, .text = "x", .attributes = directory}})),
                error(name, "it is a link, or not an ordinary file"));
    test::equal(unpack(zip({{.name = "io-0.1.0/d/", .text = "x", .attributes = directory}})),
                error("io-0.1.0/d/", "a directory cannot have contents"));
    test::equal(unpack(zip({{.name = name, .text = "x"}, {.name = name, .text = "y"}})),
                error(name, "there are two files with this name"));
    test::equal(unpack(zip({{.name = "io-0.1.0/x/y", .text = "x"}, {.name = name, .text = "y"}})),
                error(name, "there are two files with this name"));
    test::equal(unpack(zip({{.name = name, .text = "x"}, {.name = "io-0.1.0/x/y", .text = "y"}})),
                error("io-0.1.0/x/y", "a part of its path is a file"));
    for (u32 flags : {1u, 8u})
        test::equal(unpack(zip({{.name = name, .text = "x", .flags = flags}})),
                    error(name, "it is encrypted, or its size follows after the data"));
    test::equal(unpack(zip({{.name = name, .text = "x", .method = 12}})),
                error(name, "only the methods 'stored' and 'deflate' can be used"));
    test::equal(unpack(zip({{.name = name, .text = "x", .extra = "abcd"}})),
                error(name, "extra fields and comments cannot be used"));
}};

static test::Case broken{"damaged archives", [] {
    auto error = [](Str reason) {
        return text::concat("the archive of 'io' 0.1.0 cannot be unpacked: ", reason);
    };
    Str name = "io-0.1.0/x", text = "some text, some text";
    test::equal(unpack({}), error("it is not a zip file"));
    test::equal(unpack(zip({}, "comment")), error("it is not a zip file, or something follows after its end"));
    test::equal(unpack(zip({{.name = name, .text = text, .other_name = "io-0.1.0/y"}})),
                error("the information about a file is not the same in both places"));
    test::equal(unpack(zip({{.name = name, .text = text, .gap = "hidden"}})),
                error("there is something that does not belong to any file"));
    test::equal(unpack(zip({{.name = name, .text = text, .gap = "hidden"}, {.name = "io-0.1.0/y", .text = ""}})),
                error("there is a gap between its files, or they overlap"));
    test::equal(unpack(zip({{.name = name, .text = text, .crc_change = 1}})), error("'x' is damaged"));
    test::equal(unpack(zip({{.name = name, .text = text, .added_size = 1}})), error("'x' is damaged"));
    test::equal(unpack(zip({{.name = name, .text = text, .added_size = 0u - 1}})),
                error("'x': the data are larger than the limit"));
    test::equal(unpack(zip({{.name = name, .text = text, .method = 0, .added_size = 1}})),
                error("the size of a file is wrong"));
    test::equal(unpack(zip({{.name = name, .text = text, .added_size = 300 << 20}})),
                error("its files are too large"));

    // No byte can be changed or removed without an error, except in the time and similar fields.
    Vec<u8> whole = zip({{.name = name, .text = text}, {.name = "io-0.1.0/y", .text = "y", .method = 0}});
    for (usize size = 0; size < whole.size(); size++) {
        Vec<u8> part;
        part.append(whole.slice(0, size));
        test::check(!unpack(part).is_empty());
    }
    Str files;
    test::equal(unpack(whole, &files), "");
    String expected(files);
    for (usize i = 0; i < whole.size(); i++) {
        Vec<u8> copy = whole.clone();
        copy[i] ^= 0x41;
        if (unpack(copy, &files).is_empty())
            test::equal(files, expected);
    }
}};
