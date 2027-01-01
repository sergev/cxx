// SHA-256 checksums as text: 64 lowercase hexadecimal digits.
export module cxx:checksum;

import core;
import crypto;
import :error;

export namespace cxx {

String hex_of(const crypto::Digest& digest);
inline String checksum_of(Span<const u8> data) {
    return hex_of(crypto::hash(crypto::HashKind::sha256, data));
}
inline String checksum_of(Str text) { return checksum_of(core::bytes_of(text)); }

}  // namespace cxx
