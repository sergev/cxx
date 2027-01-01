// A set that remembers the order of its elements.
export module collections:set;

import core;
import :map;

struct Nothing {
    // Not a friend: importers do not see this type, and Clang 21 would not find the operator.
    bool operator==(const Nothing&) const { return true; }
};

export namespace collections {

// Different values, which can be found quickly. What `Map` says about order and keys is true
// for these values too.
template <class T>
class [[nodiscard]] Set {
public:
    using Value = T;

    constexpr Set() = default;
    // Set<i32>{1, 2, 3}. The values are copied.
    Set(std::initializer_list<T> values) {
        map_.reserve(values.size());
        for (const T& value : values)
            insert(core::clone(value));
    }

    Set clone() const requires core::Cloneable<T> {
        Set result;
        result.map_ = map_.clone();
        return result;
    }

    usize size() const { return map_.size(); }
    bool is_empty() const { return map_.is_empty(); }

    auto begin() const { return map_.keys().begin(); }
    auto end() const { return map_.keys().end(); }

    template <class Q> bool contains(const Q& value) const { return map_.contains(value); }
    // The equal value in the Set.
    template <class Q> Option<const T&> find(const Q& value) const { return map_.find_key(value); }
    // Whether all values of the other Set are in this one.
    bool contains_all(const Set& other) const {
        for (const T& value : other)
            if (!contains(value))
                return false;
        return true;
    }

    // Returns false, and changes nothing, if the value is there already.
    bool insert(T value) {
        usize old = size();
        (void)map_.find_or_insert(core::move(value));
        return size() != old;
    }
    // Returns whether the value was there.
    template <class Q> bool remove(const Q& value) { return map_.remove(value); }
    // Keeps only the values for which the function returns true.
    template <class F>
    void retain(F&& keep) {
        map_.retain([&](const T& value, Nothing) { return keep(value); });
    }

    void clear() { map_.clear(); }
    void reserve(usize additional) { map_.reserve(additional); }

    // Whether both have the same values, in any order.
    friend bool operator==(const Set& a, const Set& b) { return a.map_ == b.map_; }

private:
    Map<T, Nothing> map_;
};

}  // namespace collections
