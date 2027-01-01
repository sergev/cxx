// After the files int/i31_*.c and int/i32_div32.c of BearSSL.
module crypto;

import core;

static constexpr u32 low31 = 0x7fffffff;

static u32 add_or_subtract(bool is_add, u32 condition, u32* a, const u32* b) {
    u32 carry = 0;
    for (usize i = 1, end = length_of(a); i <= end; i++) {
        u32 sum = is_add ? a[i] + b[i] + carry : a[i] - b[i] - carry;
        carry = sum >> 31;
        a[i] = select(condition, sum & low31, a[i]);
    }
    return carry;
}
u32 add_if(u32 condition, u32* a, const u32* b) { return add_or_subtract(true, condition, a, b); }
u32 subtract_if(u32 condition, u32* a, const u32* b) {
    return add_or_subtract(false, condition, a, b);
}

u32 is_zero(const u32* x) {
    u32 all = 0;
    for (usize i = length_of(x); i > 0; i--)
        all |= x[i];
    return is_equal(all, 0);
}

static u32 bit_length(u32 x) {
    u32 result = is_different(x, 0);
    for (u32 shift : {16, 8, 4, 2, 1}) {
        u32 is_large = is_different(x >> shift, 0);
        x = select(is_large, x >> shift, x);
        result += is_large * shift;
    }
    return result;
}

void decode(u32* x, Span<const u8> bytes) {
    usize at = 1;
    u32 collected = 0;
    int bits = 0;
    for (usize i = bytes.size(); i-- > 0;) {
        u32 b = bytes.data()[i];
        collected |= b << bits;
        bits += 8;
        if (bits >= 31) {
            x[at++] = collected & low31;
            bits -= 31;
            collected = b >> (8 - bits);
        }
    }
    if (bits != 0)
        x[at++] = collected;
    // The size is that of the number without zeros at the start.
    u32 top = 0, top_index = 0;
    for (usize i = at - 1; i > 0; i--) {
        u32 is_first = is_equal(top, 0);
        top = select(is_first, x[i], top);
        top_index = select(is_first, static_cast<u32>(i - 1), top_index);
    }
    x[0] = (top_index << 5) + bit_length(top);
}

u32 decode_below(u32* x, Span<const u8> bytes, const u32* m) {
    // Also reads zeros before the start, so that all elements are complete. The first pass compares,
    // the second one writes.
    const usize count = length_of(m), total = core::max(4 * count, bytes.size()) + 4;
    u32 is_less = 0, is_more = 0;
    for (int pass = 0; pass < 2; pass++) {
        usize at = 1;
        u32 collected = 0;
        int bits = 0;
        for (usize i = 0; i < total; i++) {
            u32 b = i < bytes.size() ? bytes.data()[bytes.size() - 1 - i] : 0;
            collected |= b << bits;
            bits += 8;
            if (bits < 31)
                continue;
            u32 element = collected & low31;
            bits -= 31;
            collected = b >> (8 - bits);
            if (pass == 1) {
                if (at <= count)
                    x[at] = select(is_less, element, 0);
            } else {
                // A higher element decides, unless it is the same.
                u32 limit = at <= count ? m[at] : 0;
                u32 more = is_greater(element, limit), less = is_greater(limit, element);
                is_more = select(less | more, more, is_more);
                is_less = select(less | more, less, is_less);
            }
            at++;
        }
    }
    x[0] = m[0];
    return is_less;
}

void encode(Span<u8> bytes, const u32* x) {
    const usize count = length_of(x);
    u64 collected = 0;
    int bits = 0;
    usize next = 1;
    for (usize i = bytes.size(); i-- > 0;) {
        if (bits < 8) {
            collected |= u64(next <= count ? x[next] : 0) << bits;
            next++;
            bits += 31;
        }
        bytes.data()[i] = static_cast<u8>(collected);
        collected >>= 8;
        bits -= 8;
    }
}

void shift_right(u32* x, int count) {
    usize size = length_of(x);
    for (usize i = 1; i <= size; i++) {
        u32 higher = i < size ? x[i + 1] : 0;
        x[i] = (x[i] >> count | u32(u64(higher) << (31 - count))) & low31;
    }
}

u32 montgomery_factor(const u32* m) {
    u32 x = m[1], y = 2 - x;
    for (int i = 0; i < 4; i++)
        y *= 2 - y * x;
    return select(x & 1, -y, 0) & low31;
}

void montgomery_multiply(u32* d, const u32* a, const u32* b, const u32* m, u32 m0) {
    // Each step calculates d = (d + a[i] * b + f * m) / 2^31, where f makes this a whole number. d is
    // always less than 2 * m, so `high` is 0 or 1.
    const usize count = length_of(m);
    set_zero(d, m[0]);
    u32 high = 0;
    for (usize i = 1; i <= count; i++) {
        u64 factor = a[i];
        u64 f = ((d[1] + a[i] * b[1]) & low31) * m0 & low31;
        u64 carry = 0;
        for (usize k = 1; k <= count; k++) {
            u64 z = d[k] + factor * b[k] + f * m[k] + carry;
            carry = z >> 31;
            if (k > 1)
                d[k - 1] = static_cast<u32>(z) & low31;
        }
        high += static_cast<u32>(carry);
        d[count] = high & low31;
        high >>= 31;
    }
    subtract_if(is_different(high, 0) | not_(subtract_if(0, d, m)), d, m);
}

void from_montgomery(u32* x, const u32* m, u32 m0) {
    const usize count = length_of(m);
    for (usize i = 0; i < count; i++) {
        u64 f = x[1] * m0 & low31, carry = 0;
        for (usize k = 1; k <= count; k++) {
            u64 z = x[k] + f * m[k] + carry;
            carry = z >> 31;
            if (k > 1)
                x[k - 1] = static_cast<u32>(z) & low31;
        }
        x[count] = static_cast<u32>(carry);
    }
    subtract_if(not_(subtract_if(0, x, m)), x, m);
}

void to_montgomery(u32* x, const u32* m) {
    // Doubles once for each bit of R. This is slower than a division, but it is needed only once or
    // twice for each key, and there is nothing to estimate.
    for (usize i = 31 * length_of(m); i > 0; i--) {
        u32 carry = add_if(1, x, x);
        subtract_if(carry | not_(subtract_if(0, x, m)), x, m);
    }
}

void power(u32* x, Span<const u8> exponent, const u32* m, u32 m0, u32* t1, u32* t2) {
    const usize size = length_of(m) + 1;
    copy_bytes(t1, x, size * sizeof *x);
    to_montgomery(t1, m);
    set_zero(x, m[0]);
    x[1] = 1;  // the result is never in the Montgomery form, only t1 is
    for (usize i = 0; i < 8 * exponent.size(); i++) {
        u32 bit = exponent.data()[exponent.size() - 1 - i / 8] >> i % 8 & 1;
        montgomery_multiply(t2, x, t1, m, m0);
        copy_if(bit, x, t2, size);
        montgomery_multiply(t2, t1, t1, m, m0);
        copy_bytes(t1, t2, size * sizeof *x);
    }
}

void public_power(u32* x, Span<const u8> exponent, const u32* m, u32 m0, u32* t1, u32* t2) {
    const usize size = length_of(m) + 1;
    to_montgomery(x, m);
    copy_bytes(t1, x, size * sizeof *x);
    bool started = false;  // the highest bit is done by starting with x
    for (usize i = 8 * exponent.size(); i-- > 0;) {
        bool bit = exponent.data()[exponent.size() - 1 - i / 8] >> i % 8 & 1;
        if (started) {
            montgomery_multiply(t2, x, x, m, m0);
            if (bit)
                montgomery_multiply(x, t2, t1, m, m0);
            else
                copy_bytes(x, t2, size * sizeof *x);
        }
        started |= bit;
    }
    from_montgomery(x, m, m0);
}

void invert(u32* x, const u32* m, u32 m0, u32* t1, u32* t2) {
    // Fermat: x^(m - 1) = 1
    u8 exponent[48];
    Span<u8> bytes(exponent, byte_size_of(m));
    encode(bytes, m);
    exponent[bytes.size() - 1] -= 2;
    power(x, bytes, m, m0, t1, t2);
}
