// Instructions of the processor for AES, GCM and SHA-256. Nearly all processors have them, but on
// some systems a program must ask first.
export module crypto:engine;

import core;
import :secret;

export namespace crypto {

// How to calculate. The results are always the same.
enum class Engine : u8 {
    best,      // with the instructions of the processor, if it has them
    portable,  // without them; for tests, and to compare the speed
};

// Whether the processor has instructions for AES and GCM. Then AES is faster than ChaCha20, and
// otherwise much slower.
bool has_aes_instructions();
// Whether it has instructions for SHA-256.
bool has_sha256_instructions();

}  // namespace crypto

// The rest is not exported. Call these functions only if the processor has the instructions.

struct AesKeys {
    core::u8 rounds[15][16];
    core::u8 powers[8][16];  // of the key for GHASH
};

// Calculates the powers from the 16 bytes of the key for GHASH.
void prepare_ghash(AesKeys& keys, const core::u8* hash_key);
// Adds zeros up to a multiple of 16 bytes.
void fast_ghash(core::u8* sum, const AesKeys& keys, core::Span<const core::u8> data);
// Adds the encrypted numbers counter, counter + 1 and so on to the data.
void fast_aes_stream(const AesKeys& keys, core::u32 rounds, const core::u8* nonce,
                     core::u32 counter, core::Span<core::u8> data);

// Adds blocks of 64 bytes. `constants` are the 64 numbers of SHA-256.
void fast_add_blocks_256(core::u32* state, const core::u32* constants, const core::u8* blocks,
                         core::usize count);
