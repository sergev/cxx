// The values.
export module store:table;

import core;
import collections;
import text;
import time;

using collections::Map;
using collections::Vec;
using core::i64;
using core::Option;
using core::Str;
using core::u32;
using core::u64;
using core::usize;
using text::String;
using time::Timestamp;

export namespace store {

struct Value {
    String text{};
    Option<Timestamp> expires{};
};

class Table {
public:
    Option<Str> get(Str key, Timestamp now) const;
    void set(Str key, Str value, Option<Timestamp> expires = core::none);
    // Return false if the key is not there.
    bool remove(Str key, Timestamp now);
    bool set_expiry(Str key, Timestamp expires, Timestamp now);
    // In the order of the alphabet.
    Vec<String> keys(Str prefix, Timestamp now) const;
    // Forgets what has expired. Returns how many there were.
    usize clean(Timestamp now);

    usize size() const { return values_.size(); }
    const Map<String, Value>& values() const { return values_; }

private:
    Map<String, Value> values_;
};

}  // namespace store
