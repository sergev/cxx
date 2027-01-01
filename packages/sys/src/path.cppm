// Not exported: paths in the form that the system expects.
module sys:path;

import core;
import :error;

// A copy of a path with a zero byte at the end.
class CPath {
public:
    explicit CPath(core::Str path) {
        valid_ = path.size() > 0 && path.size() < sizeof text_;
        if (!valid_)
            return;
        for (core::usize i = 0; i < path.size(); i++) {
            text_[i] = path.data()[i];
            valid_ &= text_[i] != '\0';
        }
        text_[path.size()] = '\0';
    }

    bool is_valid() const { return valid_; }
    const char* data() const { return text_; }

private:
    char text_[4096];
    bool valid_;
};
