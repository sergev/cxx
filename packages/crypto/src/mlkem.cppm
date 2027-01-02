// Nothing here is exported. ML-KEM-768 (FIPS 203): one side makes a key, the other side encrypts a
// secret with it. As far as known, quantum computers do not help against this.
//
// It is only used together with X25519, because it is much younger.
export module crypto:mlkem;

import core;
import :bits;

namespace mlkem {

inline constexpr usize seed_size = 64;
inline constexpr usize public_size = 1184;
inline constexpr usize answer_size = 1088;
inline constexpr usize shared_size = 32;

// The public key that belongs to 64 random bytes. Those are the secret key.
void make_public_key(const u8* seed, u8* public_key);

// Decrypts the secret that the other side has sent. If it has sent something wrong, the result is a
// number that nobody knows, as FIPS 203 demands. So there is no error.
void decrypt(const u8* seed, const u8* public_key, const u8* answer, u8* shared);

// Makes a secret from 32 random bytes, and encrypts it with the public key of the other side. Returns
// false if the key is not valid.
bool encrypt(const u8* public_key, const u8* random, u8* answer, u8* shared);

}  // namespace mlkem
