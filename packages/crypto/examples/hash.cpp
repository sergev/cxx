// Prints the checksum of a text, and then encrypts and decrypts it.
import core;
import crypto;
import io;
import sys;

int main() {
    core::Str text = "Hello, world!";
    for (core::u8 byte : crypto::hash(crypto::HashKind::sha256, core::bytes_of(text)).bytes())
        io::print("{:02x}", byte);
    io::println("");

    core::u8 key[32], data[13], tag[crypto::tag_size];
    sys::random_bytes(key);
    __builtin_memcpy(data, text.data(), sizeof data);
    const core::u8 nonce[crypto::nonce_size] = {};  // the key is used only once
    crypto::Cipher cipher(crypto::CipherKind::chacha20_poly1305, key);
    cipher.seal(nonce, {}, data, tag);
    bool is_unchanged = cipher.open(nonce, {}, data, tag);
    io::println("{}", is_unchanged ? core::Str(reinterpret_cast<const char*>(data), sizeof data)
                                   : core::Str("somebody has changed it"));
}
