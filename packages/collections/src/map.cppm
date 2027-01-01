// A hash table that remembers the order of its entries.
export module collections:map;

import core;
import alloc;
import :memory;
import :vec;

export namespace collections {

using core::u32, core::u64;

// Values that are found by their keys. Each key occurs once.
//
// Going through a Map gives the entries in the order in which their keys were first added:
//
//     for (auto [key, value] : map) ...
//
// Removing entries keeps the order of the others. Keys need operator== and a hash; see
// `core::Hasher`. A function that searches accepts every type that can be compared to the
// keys, so text is found in a Map<String, V> without making a String.
template <class K, class V>
class [[nodiscard]] Map {
    static_assert(core::Hashable<K>, "the key needs a function hash_to(core::Hasher&, const K&)");
    static_assert(core::Equatable<K>, "the key needs operator==");

    // The entries are in one array, in their order. The table contains only their numbers.
    struct Slot {
        u64 hash;  // 0 for an entry that was removed
        union {
            K key;
        };
        union {
            V value;
        };

        Slot(u64 h, K&& k, V&& v) : hash(h), key(core::move(k)), value(core::move(v)) {}
        Slot(Slot&& other) : hash(other.hash) {
            if (hash) {
                construct(&key, core::move(other.key));
                construct(&value, core::move(other.value));
            }
        }
        ~Slot() { destroy(); }
        void destroy() {
            if (hash) {
                key.~K();
                value.~V();
                hash = 0;
            }
        }
    };

public:
    // What an iterator gives.
    template <class Value> struct EntryOf {
        const K& key;
        Value& value;
    };
    using Entry = EntryOf<V>;
    // For lists of entries in braces.
    struct Item {
        K key;
        V value;
    };

    enum class Part { entry, key, value };
    template <class SlotType, Part part>
    class Iterator {
    public:
        Iterator(SlotType* slot, SlotType* end) : slot_(slot), end_(end) { skip_removed(); }
        decltype(auto) operator*() const {
            if constexpr (part == Part::entry)
                return EntryOf<core::RemoveReference<decltype((slot_->value))>>{slot_->key,
                                                                               slot_->value};
            else if constexpr (part == Part::key)
                return static_cast<const K&>(slot_->key);
            else
                return (slot_->value);
        }
        Iterator& operator++() {
            slot_++;
            skip_removed();
            return *this;
        }
        friend bool operator==(const Iterator& a, const Iterator& b) { return a.slot_ == b.slot_; }

    private:
        void skip_removed() {
            while (slot_ != end_ && slot_->hash == 0)
                slot_++;
        }
        SlotType* slot_;
        SlotType* end_;
    };
    template <class SlotType, Part part>
    class Range {
    public:
        explicit Range(Span<SlotType> slots) : slots_(slots) {}
        auto begin() const { return Iterator<SlotType, part>(slots_.begin(), slots_.end()); }
        auto end() const { return Iterator<SlotType, part>(slots_.end(), slots_.end()); }

    private:
        Span<SlotType> slots_;
    };

    constexpr Map() = default;
    // Map<Str, i32>{{"one", 1}, {"two", 2}}. The entries are copied.
    Map(std::initializer_list<Item> items) {
        reserve(items.size());
        for (const Item& item : items)
            insert(core::clone(item.key), core::clone(item.value));
    }
    Map(Map&& other)
        : slots_(core::move(other.slots_)),
          table_(core::move(other.table_)),
          size_(core::exchange(other.size_, 0)) {}
    Map& operator=(Map&& other) {
        Map old = core::move(other);
        core::swap(slots_, old.slots_);
        core::swap(table_, old.table_);
        core::swap(size_, old.size_);
        return *this;
    }

    Map clone() const requires(core::Cloneable<K> && core::Cloneable<V>) {
        Map result;
        result.reserve(size_);
        for (const Slot& slot : slots_)
            if (slot.hash)
                result.add(slot.hash, core::clone(slot.key), core::clone(slot.value));
        return result;
    }

    usize size() const { return size_; }
    bool is_empty() const { return size_ == 0; }

    auto begin() { return Iterator<Slot, Part::entry>(slots_.begin(), slots_.end()); }
    auto end() { return Iterator<Slot, Part::entry>(slots_.end(), slots_.end()); }
    auto begin() const { return Iterator<const Slot, Part::entry>(slots_.begin(), slots_.end()); }
    auto end() const { return Iterator<const Slot, Part::entry>(slots_.end(), slots_.end()); }

    // Only the keys or the values, for use in a range-for.
    auto keys() const { return Range<const Slot, Part::key>(slots_); }
    auto values() { return Range<Slot, Part::value>(slots_); }
    auto values() const { return Range<const Slot, Part::value>(slots_); }

    // The value of a key, if it is there.
    template <class Q>
    Option<V&> find(const Q& key) {
        usize index = find_slot(key);
        if (index == absent)
            return core::none;
        return slots_.data()[index].value;
    }
    template <class Q>
    Option<const V&> find(const Q& key) const {
        usize index = find_slot(key);
        if (index == absent)
            return core::none;
        return slots_.data()[index].value;
    }
    // The key as it is stored in the Map.
    template <class Q>
    Option<const K&> find_key(const Q& key) const {
        usize index = find_slot(key);
        if (index == absent)
            return core::none;
        return slots_.data()[index].key;
    }
    template <class Q>
    bool contains(const Q& key) const {
        return find_slot(key) != absent;
    }

    // The value of a key that must be there. Panics if it is not.
    template <class Q>
    V& operator[](const Q& key, Location at = Location::here()) {
        usize index = find_slot(key);
        core::check(index != absent, "the key is not in the Map", at);
        return slots_.data()[index].value;
    }
    template <class Q>
    const V& operator[](const Q& key, Location at = Location::here()) const {
        usize index = find_slot(key);
        core::check(index != absent, "the key is not in the Map", at);
        return slots_.data()[index].value;
    }

    // Adds an entry. If the key is there already, replaces its value and returns false.
    bool insert(K key, V value) { return !replace(core::move(key), core::move(value)); }
    // The same, but returns the old value, if there was one.
    Option<V> replace(K key, V value) {
        u64 hash = hash_of(key);
        usize index = find_slot(key, hash);
        if (index == absent) {
            add(hash, core::move(key), core::move(value));
            return core::none;
        }
        return core::exchange(slots_.data()[index].value, core::move(value));
    }
    // The value of a key. If it is not there, first adds the one that the function returns, or
    // V() without a function:
    //
    //     counts.find_or_insert(word)++;
    template <class F>
    V& find_or_insert(K key, F&& make) {
        u64 hash = hash_of(key);
        usize index = find_slot(key, hash);
        if (index != absent)
            return slots_.data()[index].value;
        V value = make();  // may change this Map, but must not add the key
        return add(hash, core::move(key), core::move(value));
    }
    V& find_or_insert(K key) {
        return find_or_insert(core::move(key), [] { return V(); });
    }

    // Removes an entry. Returns whether it was there.
    template <class Q>
    bool remove(const Q& key) {
        return bool(take(key));
    }
    // Removes an entry, and returns its value if it was there.
    template <class Q>
    Option<V> take(const Q& key) {
        usize index = find_slot(key);
        if (index == absent)
            return core::none;
        Slot& slot = slots_.data()[index];
        V value = core::move(slot.value);
        forget(index);
        slot.destroy();
        size_--;
        while (!slots_.is_empty() && slots_.last()->hash == 0)
            slots_.truncate(slots_.size() - 1);
        // Skipping removed entries must not take longer than using the others.
        if (slots_.size() > 2 * size_ + 16)
            rebuild(size_);
        return value;
    }
    // Keeps only the entries for which the function returns true. It gets the key and the value.
    template <class F>
    void retain(F&& keep) {
        for (Slot& slot : slots_) {
            if (slot.hash && !keep(static_cast<const K&>(slot.key), slot.value)) {
                slot.destroy();
                size_--;
            }
        }
        rebuild(size_);
    }

    // Removes everything, but keeps the memory.
    void clear() {
        slots_.clear();
        for (u32& entry : table_)
            entry = 0;
        size_ = 0;
    }
    // Makes sure that `additional` more entries fit without getting more memory.
    void reserve(usize additional) {
        core::check(additional <= max_entries, "the Map is too large");
        if (slots_.size() + additional > table_.size() / 4 * 3)
            rebuild(size_ + additional);
        slots_.reserve(additional);
    }

    // Whether both have the same keys with the same values, in any order.
    friend bool operator==(const Map& a, const Map& b) requires core::Equatable<V> {
        if (a.size_ != b.size_)
            return false;
        for (const Slot& slot : a.slots_) {
            if (slot.hash == 0)
                continue;
            usize index = b.find_slot(slot.key, slot.hash);
            if (index == absent || !(slot.value == b.slots_.data()[index].value))
                return false;
        }
        return true;
    }

private:
    static constexpr usize absent = core::max_of<usize>;
    static constexpr usize max_entries = usize(1) << 31;

    template <class Q>
    static u64 hash_of(const Q& key) {
        static_assert(core::Hashable<Q> && core::Equatable<K, Q>, "the key has another type");
        return core::hash_of(key) | u64(1) << 63;  // never 0
    }
    template <class Q>
    usize find_slot(const Q& key) const {
        // Numbers of different types have different hashes, so convert them first.
        if constexpr (!core::Same<K, Q> && (core::Integer<K> || core::Character<K>))
            return find_slot(static_cast<K>(key), hash_of(static_cast<K>(key)));
        else
            return find_slot(key, hash_of(key));
    }
    // The number of the entry, or `absent`.
    template <class Q>
    usize find_slot(const Q& key, u64 hash) const {
        if (size_ == 0)
            return absent;
        const u32* table = table_.data();
        const Slot* slots = slots_.data();
        usize mask = table_.size() - 1;
        for (usize i = hash & mask; table[i] != 0; i = (i + 1) & mask) {
            const Slot& slot = slots[table[i] - 1];
            if (slot.hash == hash && slot.key == key)
                return table[i] - 1;
        }
        return absent;
    }

    V& add(u64 hash, K&& key, V&& value) {
        // At most three quarters of the table are used, so searching soon finds a free place.
        if (slots_.size() + 1 > table_.size() / 4 * 3)
            rebuild(size_ + size_ / 4 + 1);  // with some room, so that this is not soon repeated
        Slot& slot = slots_.emplace(hash, core::move(key), core::move(value));
        enter(hash, slots_.size());
        size_++;
        return slot.value;
    }
    void enter(u64 hash, usize number) {
        u32* table = table_.data();
        usize mask = table_.size() - 1;
        usize i = hash & mask;
        while (table[i] != 0)
            i = (i + 1) & mask;
        table[i] = static_cast<u32>(number);
    }
    // Removes an entry from the table, and closes the gap so that all others can be found.
    void forget(usize index) {
        u32* table = table_.data();
        const Slot* slots = slots_.data();
        usize mask = table_.size() - 1;
        usize gap = slots[index].hash & mask;
        while (table[gap] != index + 1)
            gap = (gap + 1) & mask;
        for (usize i = (gap + 1) & mask; table[i] != 0; i = (i + 1) & mask) {
            usize wanted = slots[table[i] - 1].hash & mask;
            // Move the entry if the gap is between its wanted place and its current one.
            if (((i - wanted) & mask) >= ((i - gap) & mask)) {
                table[gap] = table[i];
                gap = i;
            }
        }
        table[gap] = 0;
    }
    // Drops removed entries and makes a new table that is large enough for `count` entries.
    void rebuild(usize count) {
        core::check(count <= max_entries, "the Map is too large");
        if (slots_.size() != size_)
            slots_.retain([](const Slot& slot) { return slot.hash != 0; });
        usize size = core::max(table_.size(), 8);
        while (count > size / 4 * 3)
            size *= 2;
        if (size != table_.size()) {
            table_ = Vec<u32>::filled(size, 0);
        } else {
            for (u32& entry : table_)
                entry = 0;
        }
        for (usize i = 0; i < slots_.size(); i++)
            enter(slots_.data()[i].hash, i + 1);
    }

    Vec<Slot> slots_;
    Vec<u32> table_;  // numbers of entries plus 1, or 0
    usize size_ = 0;
};

}  // namespace collections
