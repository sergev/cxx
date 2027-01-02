// After the description in FIPS 202. There are no tables or jumps that depend on the data.
module crypto;

import core;

static constexpr u64 rotate_left(u64 value, int count) {
    return count == 0 ? value : value << count | value >> (64 - count);
}

Sponge::Sponge(Kind kind) {
    switch (kind) {
    case Kind::sha3_256: block_ = 136, end_ = 0x06; break;
    case Kind::sha3_512: block_ = 72, end_ = 0x06; break;
    case Kind::shake128: block_ = 168, end_ = 0x1f; break;
    case Kind::shake256: block_ = 136, end_ = 0x1f; break;
    }
}

Sponge::~Sponge() { crypto::erase(state_, sizeof state_); }

// Keccak-f[1600]. The names of the steps are those of section 3.2.
void Sponge::permute() {
    static constexpr u64 constants[24] = {
        0x0000000000000001, 0x0000000000008082, 0x800000000000808a, 0x8000000080008000,
        0x000000000000808b, 0x0000000080000001, 0x8000000080008081, 0x8000000000008009,
        0x000000000000008a, 0x0000000000000088, 0x0000000080008009, 0x000000008000000a,
        0x000000008000808b, 0x800000000000008b, 0x8000000000008089, 0x8000000000008003,
        0x8000000000008002, 0x8000000000000080, 0x000000000000800a, 0x800000008000000a,
        0x8000000080008081, 0x8000000000008080, 0x0000000080000001, 0x8000000080008008};
    // Where each number goes, and by how many bits it is turned, along one path through all but the
    // first.
    static constexpr u8 targets[24] = {10, 7,  11, 17, 18, 3, 5,  16, 8,  21, 24, 4,
                                       15, 23, 19, 13, 12, 2, 20, 14, 22, 9,  6,  1};
    static constexpr u8 turns[24] = {1,  3,  6,  10, 15, 21, 28, 36, 45, 55, 2,  14,
                                     27, 41, 56, 8,  25, 43, 62, 18, 39, 61, 20, 44};
    u64* s = state_;
    for (u64 constant : constants) {
        // theta
        u64 columns[5];
        for (int x = 0; x < 5; x++)
            columns[x] = s[x] ^ s[x + 5] ^ s[x + 10] ^ s[x + 15] ^ s[x + 20];
        for (int x = 0; x < 5; x++) {
            const u64 change = columns[(x + 4) % 5] ^ rotate_left(columns[(x + 1) % 5], 1);
            for (int y = 0; y < 25; y += 5)
                s[x + y] ^= change;
        }
        // rho and pi
        u64 moved = s[1];
        for (int i = 0; i < 24; i++) {
            const u64 next = s[targets[i]];
            s[targets[i]] = rotate_left(moved, turns[i]);
            moved = next;
        }
        // chi
        for (int y = 0; y < 25; y += 5) {
            const u64 row[5] = {s[y], s[y + 1], s[y + 2], s[y + 3], s[y + 4]};
            for (int x = 0; x < 5; x++)
                s[y + x] = row[x] ^ (~row[(x + 1) % 5] & row[(x + 2) % 5]);
        }
        // iota
        s[0] ^= constant;
    }
}

Sponge& Sponge::add(Span<const u8> data) {
    core::check(!is_taking_, "the end of the data was already marked");
    for (u8 byte : data) {
        state_[used_ / 8] ^= u64(byte) << 8 * (used_ % 8);
        if (++used_ == block_) {
            permute();
            used_ = 0;
        }
    }
    return *this;
}

void Sponge::take(Span<u8> output) {
    if (!is_taking_) {
        is_taking_ = true;
        state_[used_ / 8] ^= u64(end_) << 8 * (used_ % 8);
        state_[block_ / 8 - 1] ^= u64(1) << 63;
        used_ = block_;
    }
    for (u8& byte : output) {
        if (used_ == block_) {
            permute();
            used_ = 0;
        }
        byte = static_cast<u8>(state_[used_ / 8] >> 8 * (used_ % 8));
        used_++;
    }
}
