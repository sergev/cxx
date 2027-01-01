module cxx;

import core;
import algo;
import collections;
import fmt;
import fs;
import text;
import zlib;

namespace cxx {

using core::u32;

namespace {

struct Entry {
    String path;  // below the top directory
    bool is_directory;
    u32 crc;
    bool is_compressed;
    usize size;
    Span<const u8> data;  // as it is in the archive
};

// Reads numbers, with the lowest byte first. Reading after the end gives 0 and is remembered.
class Reader {
public:
    explicit Reader(Span<const u8> data) : data_(data) {}

    Span<const u8> bytes(usize size) {
        if (size > data_.size() - at_) {
            is_short_ = true;
            at_ = data_.size();
            return {};
        }
        at_ += size;
        return data_.slice(at_ - size, at_);
    }
    usize u16() { return number(2); }
    usize u32() { return number(4); }

    usize position() const { return at_; }
    bool is_short() const { return is_short_; }

private:
    usize number(usize size) {
        usize result = 0;
        for (auto [i, byte] : algo::enumerate(bytes(size)))
            result |= usize(byte) << 8 * i;
        return result;
    }
    Span<const u8> data_;
    usize at_ = 0;
    bool is_short_ = false;
};

// What both headers of an entry contain.
struct Header {
    usize flags, method, crc, packed_size, size;
    Span<const u8> name;
    friend bool operator==(const Header& a, const Header& b) {
        return a.flags == b.flags && a.method == b.method && a.crc == b.crc &&
               a.packed_size == b.packed_size && a.size == b.size && a.name == b.name;
    }
};

}  // namespace

static constexpr usize local_signature = 0x04034b50, central_signature = 0x02014b50,
                       end_signature = 0x06054b50, end_size = 22;
// Two bits that say how well it was compressed, and one for names in UTF-8.
static constexpr usize harmless_flags = 0x0806;

// A name from an archive, so that it can be shown.
static String shown(Span<const u8> name) {
    String result;
    String text = String::from_utf8_lossy(name);
    for (char c : text.as_str())
        result.push(static_cast<u8>(c) < 0x20 || c == 0x7f ? '?' : c);
    return result;
}

// Lists the entries. `broken` makes the error for a damaged archive.
static Result<Vec<Entry>> list_entries(Span<const u8> data, Str title, Str top,
                                       core::FunctionRef<Error(Str)> broken) {
    if (data.size() < end_size)
        return broken("it is not a zip file");
    Reader end(data.slice_from(data.size() - end_size));
    if (end.u32() != end_signature)
        return broken("it is not a zip file, or something follows after its end");
    usize disk = end.u16(), directory_disk = end.u16();
    usize count_here = end.u16(), count = end.u16();
    usize directory_size = end.u32(), directory_start = end.u32(), comment_size = end.u16();
    if (disk != 0 || directory_disk != 0 || count_here != count || comment_size != 0)
        return broken("it has several parts or a comment");
    if (directory_start + directory_size != data.size() - end_size)
        return broken("its directory is not at the end");

    Vec<Entry> entries;
    Set<String> files, directories;
    usize next = 0, total = 0;  // where the next entry must start, and the size of all files
    Reader central(data.slice(directory_start, directory_start + directory_size));
    for (usize i = 0; i < count; i++) {
        Header header;
        bool is_central = central.u32() == central_signature;
        usize system = central.u16() >> 8;
        (void)central.u16();  // the version needed
        header.flags = central.u16();
        header.method = central.u16();
        (void)central.u32();  // the time
        header.crc = central.u32();
        header.packed_size = central.u32();
        header.size = central.u32();
        usize name_size = central.u16(), extra_size = central.u16(), note_size = central.u16();
        (void)central.u32();  // the disk, and whether it seems to be text
        usize attributes = central.u32(), start = central.u32();
        header.name = central.bytes(name_size);
        if (!is_central || central.is_short())
            return broken("its directory is damaged");

        auto forbidden = [&](Str rule) {
            return Error(fmt::format("the archive of {} is not allowed to contain '{}'", title,
                                     shown(header.name)),
                         "", 0, rule);
        };
        if (header.flags & ~harmless_flags)
            return forbidden("it is encrypted, or its size follows after the data");
        if (header.method != 0 && header.method != 8)
            return forbidden("only the methods 'stored' and 'deflate' can be used");
        if (extra_size != 0 || note_size != 0)
            return forbidden("extra fields and comments cannot be used");

        // The same again, before the data
        if (start != next || start > directory_start)
            return broken("there is a gap between its files, or they overlap");
        Reader local(data.slice(start, directory_start));
        Header repeated;
        bool is_local = local.u32() == local_signature;
        (void)local.u16();
        repeated.flags = local.u16();
        repeated.method = local.u16();
        (void)local.u32();
        repeated.crc = local.u32();
        repeated.packed_size = local.u32();
        repeated.size = local.u32();
        usize repeated_name_size = local.u16(), repeated_extra_size = local.u16();
        repeated.name = local.bytes(repeated_name_size);
        if (repeated_extra_size != 0)
            return forbidden("extra fields and comments cannot be used");
        auto packed = local.bytes(header.packed_size);
        if (!is_local || local.is_short() || repeated != header)
            return broken("the information about a file is not the same in both places");
        next = start + local.position();

        auto name = String::from_utf8(header.name);
        if (!name)
            return forbidden("names must be UTF-8");
        auto inside = text::strip_prefix(*name, top);
        if (!inside || !text::starts_with(*inside, "/"))
            return forbidden(fmt::format("everything must be in the directory '{}'", top));
        Str path = inside->slice_from(1);
        bool is_directory = text::ends_with(*name, "/");
        // 3 is Unix and 19 macOS. The type is the same as in the permissions of a file there.
        usize type = system == 3 || system == 19 ? attributes >> 28 : 0;
        if (type != 0 && type != (is_directory ? 4u : 8u))
            return forbidden("it is a link, or not an ordinary file");
        if (is_directory) {
            if (header.size != 0 || header.packed_size != 0)
                return forbidden("a directory cannot have contents");
            path = text::strip_suffix(path, "/").value_or(path);
            if (path.is_empty())
                continue;  // the top directory
        }
        if (Str reason = check_published_path(path); !reason.is_empty())
            return forbidden(reason);
        for (auto slash = text::last_position_of(path, "/"); slash;
             slash = text::last_position_of(path.slice(0, *slash), "/")) {
            if (files.contains(path.slice(0, *slash)))
                return forbidden("a part of its path is a file");
            directories.insert(String(path.slice(0, *slash)));
        }
        if (files.contains(path) || (!is_directory && directories.contains(path)))
            return forbidden("there are two files with this name");
        (is_directory ? directories : files).insert(String(path));

        if (header.method == 0 && header.size != header.packed_size)
            return broken("the size of a file is wrong");
        total += header.size;
        if (total > unpacked_limit)
            return broken("its files are too large");
        entries.push({String(path), is_directory, static_cast<u32>(header.crc), header.method == 8,
                      header.size, packed});
    }
    if (central.position() != directory_size || next != directory_start)
        return broken("there is something that does not belong to any file");
    return entries;
}

Result<void> unpack_archive(Span<const u8> data, Str title, Str top, Str to) {
    auto broken = [&](Str reason) {
        return Error(fmt::format("the archive of {} cannot be unpacked", title), "", 0, reason);
    };
    if (data.size() > archive_limit)
        return broken("it is too large");
    auto entries = list_entries(data, title, top, broken);
    if (!entries)
        return entries.error();
    if (auto r = os::make_new_directory(to); !r)
        return r;
    for (const Entry& entry : *entries) {
        String target = fs::join(to, entry.path);
        if (auto r = os::make_directories(entry.is_directory ? target.as_str() : *fs::parent(target)); !r)
            return r;
        if (entry.is_directory)
            continue;
        Vec<u8> unpacked;
        Span<const u8> contents = entry.data;
        if (entry.is_compressed) {
            auto result = zlib::decompress(entry.data, zlib::Format::raw, entry.size);
            if (!result)
                return broken(fmt::format("'{}': {}", shown(core::bytes_of(entry.path)), result.error()));
            unpacked = *core::move(result);
            contents = unpacked;
        }
        if (contents.size() != entry.size || zlib::crc32(contents) != entry.crc)
            return broken(fmt::format("'{}' is damaged", shown(core::bytes_of(entry.path))));
        if (auto r = os::write_file(target, contents); !r)
            return r;
    }
    return {};
}

}  // namespace cxx
