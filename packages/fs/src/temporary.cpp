module fs;

import core;
import sys;
import env;
import fmt;
import text;
import io;

namespace fs {

// A name that nobody else can guess or use. Since it is random, a second attempt is needed only
// when something is wrong.
static String new_path(Str directory) {
    u64 random;
    sys::random_bytes({reinterpret_cast<u8*>(&random), sizeof random});
    return join(directory, fmt::format(".tmp-{:016x}", random));
}

Result<TemporaryDirectory> TemporaryDirectory::create() {
    return create_in(env::temporary_directory());
}

Result<TemporaryDirectory> TemporaryDirectory::create_in(Str directory) {
    String path = new_path(directory);
    if (auto r = make_directory(path); !r)
        return r.error();
    return TemporaryDirectory(core::move(path));
}

TemporaryDirectory& TemporaryDirectory::operator=(TemporaryDirectory&& other) {
    TemporaryDirectory old = core::move(other);
    core::swap(path_, old.path_);
    return *this;
}

TemporaryDirectory::~TemporaryDirectory() {
    if (!path_.is_empty())
        (void)remove_tree(path_);
}

Result<TemporaryFile> TemporaryFile::create() {
    return create_in(env::temporary_directory());
}

Result<TemporaryFile> TemporaryFile::create_in(Str directory) {
    String path = new_path(directory);
    auto created = File::create_new(path);
    if (!created)
        return created.error();
    TemporaryFile result(*core::move(created), core::move(path));
    // `create_new` gives a file only for writing.
    auto file = File::open_update(result.path_);
    if (!file)
        return file.error();
    result.file_ = *core::move(file);
    return result;
}

TemporaryFile& TemporaryFile::operator=(TemporaryFile&& other) {
    TemporaryFile old = core::move(other);
    core::swap(file_, old.file_);
    core::swap(path_, old.path_);
    return *this;
}

TemporaryFile::~TemporaryFile() {
    if (!path_.is_empty())
        (void)remove_file(path_);
}

Result<void> TemporaryFile::keep_as(Str path) {
    if (auto r = rename(path_, path); !r)
        return r;
    path_ = String();
    return {};
}

}  // namespace fs
