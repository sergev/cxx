module cxx;

import core;
import crypto;

namespace cxx {

String hex_of(const crypto::Digest& digest) { return text::to_hex(digest.bytes()); }

}  // namespace cxx
