"""The calculations of TLS in the simplest way, for both tests with other programs: interop.py has a
server that breaks the rules, and server_interop.py a client. One cipher and one group are enough."""
import hashlib
import hmac

p = 2**255 - 19


def x25519(k, u):
    k = int.from_bytes(bytes([k[0] & 248]) + k[1:31] + bytes([k[31] & 127 | 64]), "little")
    x1 = (int.from_bytes(u, "little") & (1 << 255) - 1) % p
    a, b, c, d = 1, 0, x1, 1
    for bit in range(254, -1, -1):
        if k >> bit & 1:
            a, b, c, d = c, d, a, b
        s, t = (a + b)**2 % p, (a - b)**2 % p
        e, da, cb = s - t, (c - d) * (a + b), (c + d) * (a - b)
        a, b, c, d = s * t % p, e * (s + 121665 * e) % p, (da + cb)**2 % p, x1 * (da - cb)**2 % p
        if k >> bit & 1:
            a, b, c, d = c, d, a, b
    return (a * pow(b, -1, p) % p).to_bytes(32, "little")


def chacha20(key, nonce, counter, data):
    words = lambda b: [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b), 4)]
    result = bytearray()
    for at in range(0, len(data), 64):
        start = words(b"expand 32-byte k") + words(key) + [counter + at // 64] + words(nonce)
        s = start[:]
        for i in range(80):
            k, diagonal = i % 4, i // 4 % 2
            x = (k, 4 + (k + diagonal) % 4, 8 + (k + 2 * diagonal) % 4, 12 + (k + 3 * diagonal) % 4)
            for a, b, c, bits in (0, 1, 3, 16), (2, 3, 1, 12), (0, 1, 3, 8), (2, 3, 1, 7):
                s[x[a]] = s[x[a]] + s[x[b]] & 0xFFFFFFFF
                v = s[x[c]] ^ s[x[a]]
                s[x[c]] = (v << bits | v >> 32 - bits) & 0xFFFFFFFF
        stream = b"".join((a + b & 0xFFFFFFFF).to_bytes(4, "little") for a, b in zip(s, start))
        result += bytes(a ^ b for a, b in zip(data[at:at + 64], stream))
    return bytes(result)


def tag(key, nonce, extra, packed):
    one_time = chacha20(key, nonce, 0, bytes(32))
    pad = lambda b: b + bytes(-len(b) % 16)
    blocks = pad(extra) + pad(packed) + len(extra).to_bytes(8, "little") + len(packed).to_bytes(8, "little")
    r, total = int.from_bytes(one_time[:16], "little") & 0x0FFFFFFC0FFFFFFC0FFFFFFC0FFFFFFF, 0
    for at in range(0, len(blocks), 16):
        total = (total + int.from_bytes(blocks[at:at + 16] + b"\1", "little")) * r % (2**130 - 5)
    return ((total + int.from_bytes(one_time[16:], "little")) % 2**128).to_bytes(16, "little")


n16 = lambda n: n.to_bytes(2, "big")
block = lambda size, *parts: len(b"".join(parts)).to_bytes(size, "big") + b"".join(parts)
message = lambda type, *parts: bytes([type]) + block(3, *parts)
sha = lambda data: hashlib.sha256(data).digest()
mac = lambda key, data: hmac.new(key, data, hashlib.sha256).digest()


def expand_label(secret, label, context=b"", size=32):
    info = n16(size) + block(1, b"tls13 " + label) + block(1, context)
    return mac(secret, info + b"\1")[:size]


def prf(secret, label, seed, size):
    seed, a, result = label + seed, label + seed, b""
    while len(result) < size:
        a = mac(secret, a)
        result += mac(secret, a + seed)
    return result[:size]


class Direction:
    def __init__(self, key=None, iv=None, is_13=True, secret=None):
        if secret:
            key, iv = expand_label(secret, b"key"), expand_label(secret, b"iv", size=12)
        self.key, self.iv, self.is_13, self.secret, self.sequence = key, iv, is_13, secret, 0

    def following(self):
        return Direction(secret=expand_label(self.secret, b"traffic upd"))

    def crypt(self, type, data, is_sealing):
        number = self.sequence.to_bytes(8, "big")
        nonce = self.iv[:4] + bytes(a ^ b for a, b in zip(self.iv[4:], number))
        self.sequence += 1
        size = len(data) if is_sealing else len(data) - 16
        extra = bytes([23, 3, 3]) + n16(size + 16) if self.is_13 else number + bytes([type, 3, 3]) + n16(size)
        if is_sealing:
            packed = chacha20(self.key, nonce, 1, data)
            return packed + tag(self.key, nonce, extra, packed)
        assert tag(self.key, nonce, extra, data[:-16]) == data[-16:], "this was encrypted in a wrong way"
        return chacha20(self.key, nonce, 1, data[:-16])
