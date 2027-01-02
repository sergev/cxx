// Nothing here is exported. SHA-3 and SHAKE (FIPS 202), which ML-KEM needs.
export module crypto:keccak;

import core;
import :bits;

// Takes bytes, and then gives as many as one likes.
class Sponge {
public:
    enum class Kind : u8 { sha3_256, sha3_512, shake128, shake256 };

    explicit Sponge(Kind kind);
    Sponge(const Sponge&) = delete;
    Sponge& operator=(const Sponge&) = delete;
    ~Sponge();

    Sponge& add(Span<const u8> data);
    // After this, nothing can be added.
    void take(Span<u8> output);

private:
    void permute();

    u64 state_[25] = {};
    usize block_;     // how many bytes of the state are used for data
    usize used_ = 0;  // in this block
    u8 end_;          // marks the end of the data, and the kind
    bool is_taking_ = false;
};
