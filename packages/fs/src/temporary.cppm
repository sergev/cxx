// Files and directories that disappear after use.
export module fs:temporary;

import core;
import sys;
import text;
import io;
import :path;
import :file;
import :directory;

export namespace fs {

// A new directory, which the destructor removes with everything in it.
class [[nodiscard]] TemporaryDirectory {
public:
    // Creates it in the directory for temporary files.
    static Result<TemporaryDirectory> create();
    static Result<TemporaryDirectory> create_in(Str directory);

    TemporaryDirectory(TemporaryDirectory&& other) : path_(core::move(other.path_)) {}
    TemporaryDirectory& operator=(TemporaryDirectory&& other);
    ~TemporaryDirectory();

    Str path() const { return path_; }
    // The path of something in it.
    String join(Str name) const { return fs::join(path_, name); }
    // Keeps the directory. Returns its path.
    String keep() { return core::move(path_); }

private:
    explicit TemporaryDirectory(String path) : path_(core::move(path)) {}
    String path_;  // empty if there is nothing to remove
};

// A new file for writing and reading, which the destructor removes.
class [[nodiscard]] TemporaryFile {
public:
    static Result<TemporaryFile> create();
    static Result<TemporaryFile> create_in(Str directory);

    TemporaryFile(TemporaryFile&& other)
        : file_(core::move(other.file_)), path_(core::move(other.path_)) {}
    TemporaryFile& operator=(TemporaryFile&& other);
    ~TemporaryFile();

    Str path() const { return path_; }
    File& file() { return file_; }
    // Gives the file its final name on the same disk, and keeps it. Replaces another file.
    Result<void> keep_as(Str path);

private:
    TemporaryFile(File file, String path) : file_(core::move(file)), path_(core::move(path)) {}
    File file_;
    String path_;
};

}  // namespace fs
