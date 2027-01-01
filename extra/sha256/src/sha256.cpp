module sha256;

import core;
import text;

namespace sha256 {

static constexpr u32 k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static constexpr u32 rotate(u32 value, int count) {
    return value >> count | value << (32 - count);
}

void Hasher::add_block(const u8* block) {
    u32 w[64];
    for (int i = 0; i < 16; i++)
        w[i] = u32(block[4 * i]) << 24 | u32(block[4 * i + 1]) << 16 | u32(block[4 * i + 2]) << 8 |
               block[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        u32 a = w[i - 15], b = w[i - 2];
        w[i] = w[i - 16] + (rotate(a, 7) ^ rotate(a, 18) ^ a >> 3) + w[i - 7] +
               (rotate(b, 17) ^ rotate(b, 19) ^ b >> 10);
    }
    auto [a, b, c, d, e, f, g, h] = state_;
    for (int i = 0; i < 64; i++) {
        u32 t1 = h + (rotate(e, 6) ^ rotate(e, 11) ^ rotate(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
        u32 t2 = (rotate(a, 2) ^ rotate(a, 13) ^ rotate(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g, g = f, f = e, e = d + t1, d = c, c = b, b = a, a = t1 + t2;
    }
    const u32 added[8] = {a, b, c, d, e, f, g, h};
    for (int i = 0; i < 8; i++)
        state_[i] += added[i];
}

Hasher& Hasher::add(Span<const u8> data) {
    usize used = size_ % 64;
    size_ += data.size();
    if (used > 0) {
        usize count = core::min(64 - used, data.size());
        if (count > 0)
            __builtin_memcpy(rest_ + used, data.data(), count);
        if (used + count < 64)
            return *this;
        add_block(rest_);
        data = data.slice_from(count);
    }
    const u8* at = data.data();
    usize rest = data.size();
    for (; rest >= 64; at += 64, rest -= 64)
        add_block(at);
    if (rest > 0)
        __builtin_memcpy(rest_, at, rest);
    return *this;
}

Digest Hasher::finish() const {
    // A 1 bit, zeros up to the end of a block, and the size in bits.
    Hasher last = *this;
    usize used = size_ % 64;
    u8 end[72] = {0x80};
    usize zeros = used < 56 ? 56 - used : 120 - used;
    for (usize i = 0; i < 8; i++)
        end[zeros + i] = static_cast<u8>(size_ * 8 >> (56 - 8 * i));
    last.add({end, zeros + 8});
    Digest result;
    for (usize i = 0; i < 32; i++)
        result.bytes[i] = static_cast<u8>(last.state_[i / 4] >> (24 - 8 * (i % 4)));
    return result;
}

String Hasher::finish_hex() const {
    constexpr Str digits = "0123456789abcdef";
    char text[64];
    Digest digest = finish();
    for (usize i = 0; i < 32; i++) {
        text[2 * i] = digits.data()[digest.bytes[i] >> 4];
        text[2 * i + 1] = digits.data()[digest.bytes[i] & 15];
    }
    return String(Str(text, 64));
}

}  // namespace sha256
