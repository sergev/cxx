module store;

import core;
import algo;
import collections;
import text;
import time;

namespace store {

static bool is_valid(const Value& value, Timestamp now) { return !value.expires || *value.expires > now; }

Option<Str> Table::get(Str key, Timestamp now) const {
    auto value = values_.find(key);
    if (!value || !is_valid(*value, now))
        return core::none;
    return value->text.as_str();
}

void Table::set(Str key, Str value, Option<Timestamp> expires) {
    values_.insert(String(key), {String(value), expires});
}

bool Table::remove(Str key, Timestamp now) {
    bool was_there = bool(get(key, now));
    values_.remove(key);
    return was_there;
}

bool Table::set_expiry(Str key, Timestamp expires, Timestamp now) {
    if (!get(key, now))
        return false;
    values_[key].expires = expires;
    return true;
}

Vec<String> Table::keys(Str prefix, Timestamp now) const {
    Vec<String> result;
    for (auto [key, value] : values_)
        if (text::starts_with(key, prefix) && is_valid(value, now))
            result.push(key.clone());
    algo::sort(result);
    return result;
}

usize Table::clean(Timestamp now) {
    usize before = values_.size();
    values_.retain([&](const String&, const Value& value) { return is_valid(value, now); });
    return before - values_.size();
}

}  // namespace store
