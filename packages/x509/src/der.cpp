module x509;

import core;

namespace x509 {

Option<DerValue> DerReader::take() {
    const usize available = rest_.size();
    if (available < 2)
        return core::none;
    const u8 tag = rest_[0];
    if ((tag & 31) == 31)
        return core::none;  // the number of the tag follows; never used in certificates
    usize size = rest_[1], start = 2;
    if (size >= 0x80) {
        const usize count = size & 0x7f;
        if (count == 0 || count > 4 || available - 2 < count || rest_[2] == 0)
            return core::none;
        size = 0;
        for (usize i = 0; i < count; i++)
            size = size << 8 | rest_[2 + i];
        if (size < 0x80)
            return core::none;
        start += count;
    }
    if (available - start < size)
        return core::none;
    DerValue result{tag, rest_.slice(start, start + size), rest_.slice(0, start + size)};
    rest_ = rest_.slice_from(start + size);
    return result;
}

Option<Span<const u8>> DerReader::take(u8 tag) {
    if (!has(tag))
        return core::none;
    auto value = take();
    if (!value)
        return core::none;
    return value->content;
}

Option<bool> DerReader::take_boolean() {
    DerReader copy = *this;
    auto content = copy.take(tag::boolean);
    if (!content || content->size() != 1 || ((*content)[0] != 0 && (*content)[0] != 0xff))
        return core::none;
    *this = copy;
    return (*content)[0] != 0;
}

Option<u32> DerReader::take_small_number() {
    DerReader copy = *this;
    auto content = copy.take(tag::integer);
    if (!content || content->is_empty() || content->size() > 4 || (*content)[0] >= 0x80 ||
        (content->size() > 1 && (*content)[0] == 0 && (*content)[1] < 0x80))
        return core::none;
    u32 result = 0;
    for (u8 byte : *content)
        result = result << 8 | byte;
    *this = copy;
    return result;
}

}  // namespace x509
