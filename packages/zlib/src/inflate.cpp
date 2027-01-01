// After inflate.c, inffast.c and inftrees.c of zlib, by Mark Adler. The states are the same, so
// that decompressing can stop anywhere and go on later.
module zlib;

import core;
import alloc;
import collections;

namespace zlib {

static constexpr usize most_per_step = usize(1) << 30;

// A decoding table entry: a literal, a length or distance base with its extra
// bits, a link to a sub-table, the end of a block, or an invalid code.
struct InflateCode {
    u8 op;    // 0 literal, 0000tttt link, 0001eeee base, 01100000 end, 01000000 bad
    u8 bits;  // bits this part of the code takes
    u16 val;  // literal, base, or offset to the sub-table
};

static constexpr u32 max_bits = 15;
static constexpr u32 enough_lens = 852;   // "enough 286 9 15"
static constexpr u32 enough_dists = 592;  // "enough 30 6 15"
static constexpr u32 enough = enough_lens + enough_dists;
static constexpr u32 deflate_method = 8;

enum class CodeType : u8 { codes, lens, dists };

static constexpr u16 length_base[31] = {3,  4,   5,   6,   7,   8,   9,   10, 11, 13, 15,
                                        17, 19,  23,  27,  31,  35,  43,  51, 59, 67, 83,
                                        99, 115, 131, 163, 195, 227, 258, 0,  0};
static constexpr u16 length_extra[31] = {16, 16, 16, 16, 16, 16, 16, 16, 17, 17, 17,
                                         17, 18, 18, 18, 18, 19, 19, 19, 19, 20, 20,
                                         20, 20, 21, 21, 21, 21, 16, 68, 193};
static constexpr u16 distance_base[32] = {
    1,   2,   3,   4,   5,    7,    9,    13,   17,   25,   33,   49,    65,    97,    129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577, 0,   0};
static constexpr u16 distance_extra[32] = {16, 16, 16, 16, 17, 17, 18, 18, 19, 19, 20,
                                           20, 21, 21, 22, 22, 23, 23, 24, 24, 25, 25,
                                           26, 26, 27, 27, 28, 28, 29, 29, 64, 64};

// Builds the tables for the canonical code whose lengths are lens[0..codes).
// 0 on success, -1 for an invalid code, 1 when enough is not enough. *table
// is advanced past what was used; *bits is the root table's index bits.
static constexpr int inflate_table(CodeType type, const u16* lens, u32 codes, InflateCode** table,
                                   u32* bits, u16* work) {
    u32 len, sym, min, max, root, curr, drop, used, huff, incr, fill, low, mask;
    int left;
    InflateCode here{};
    InflateCode* next;
    const u16* base = nullptr;
    const u16* extra = nullptr;
    u32 match = 0;
    u16 count[max_bits + 1]{};
    u16 offs[max_bits + 1]{};

    for (len = 0; len <= max_bits; len++)
        count[len] = 0;
    for (sym = 0; sym < codes; sym++)
        count[lens[sym]]++;

    root = *bits;
    for (max = max_bits; max >= 1; max--)
        if (count[max] != 0)
            break;
    if (root > max)
        root = max;
    if (max == 0) {
        here.op = 64;
        here.bits = 1;
        here.val = 0;
        *(*table)++ = here;
        *(*table)++ = here;
        *bits = 1;
        return 0;
    }
    for (min = 1; min < max; min++)
        if (count[min] != 0)
            break;
    if (root < min)
        root = min;

    left = 1;
    for (len = 1; len <= max_bits; len++) {
        left <<= 1;
        left -= count[len];
        if (left < 0)
            return -1;
    }
    if (left > 0 && (type == CodeType::codes || max != 1))
        return -1;

    offs[1] = 0;
    for (len = 1; len < max_bits; len++)
        offs[len + 1] = u16(offs[len] + count[len]);

    for (sym = 0; sym < codes; sym++)
        if (lens[sym] != 0)
            work[offs[lens[sym]]++] = u16(sym);

    switch (type) {
    case CodeType::codes:
        match = 20;
        break;
    case CodeType::lens:
        base = length_base;
        extra = length_extra;
        match = 257;
        break;
    case CodeType::dists:
        base = distance_base;
        extra = distance_extra;
    }

    huff = 0;
    sym = 0;
    len = min;
    next = *table;
    curr = root;
    drop = 0;
    low = u32(-1);
    used = 1U << root;
    mask = used - 1;

    if ((type == CodeType::lens && used > enough_lens) ||
        (type == CodeType::dists && used > enough_dists))
        return 1;

    for (;;) {
        here.bits = u8(len - drop);
        if (work[sym] + 1U < match) {
            here.op = 0;
            here.val = work[sym];
        } else if (work[sym] >= match) {
            here.op = u8(extra[work[sym] - match]);
            here.val = base[work[sym] - match];
        } else {
            here.op = 32 + 64;
            here.val = 0;
        }

        incr = 1U << (len - drop);
        fill = 1U << curr;
        min = fill;
        do {
            fill -= incr;
            next[(huff >> drop) + fill] = here;
        } while (fill != 0);

        incr = 1U << (len - 1);
        while (huff & incr)
            incr >>= 1;
        if (incr != 0) {
            huff &= incr - 1;
            huff += incr;
        } else
            huff = 0;

        sym++;
        if (--(count[len]) == 0) {
            if (len == max)
                break;
            len = lens[work[sym]];
        }

        if (len > root && (huff & mask) != low) {
            if (drop == 0)
                drop = root;
            next += min;

            curr = len - drop;
            left = int(1 << curr);
            while (curr + drop < max) {
                left -= count[curr + drop];
                if (left <= 0)
                    break;
                curr++;
                left <<= 1;
            }

            used += 1U << curr;
            if ((type == CodeType::lens && used > enough_lens) ||
                (type == CodeType::dists && used > enough_dists))
                return 1;

            low = huff & mask;
            (*table)[low].op = u8(curr);
            (*table)[low].bits = u8(root);
            (*table)[low].val = u16(next - *table);
        }
    }

    if (huff != 0) {
        here.op = 64;
        here.bits = u8(len - drop);
        here.val = 0;
        next[huff] = here;
    }

    *table += used;
    *bits = root;
    return 0;
}

struct FixedTables {
    InflateCode len[512];
    InflateCode dist[32];
};

static constexpr FixedTables make_fixed() {
    FixedTables f{};
    u16 lens[288]{};
    u16 work[288]{};
    u32 sym = 0;
    while (sym < 144)
        lens[sym++] = 8;
    while (sym < 256)
        lens[sym++] = 9;
    while (sym < 280)
        lens[sym++] = 7;
    while (sym < 288)
        lens[sym++] = 8;
    InflateCode* next = f.len;
    u32 bits = 9;
    inflate_table(CodeType::lens, lens, 288, &next, &bits, work);

    for (sym = 0; sym < 32; sym++)
        lens[sym] = 5;
    next = f.dist;
    bits = 5;
    inflate_table(CodeType::dists, lens, 32, &next, &bits, work);
    return f;
}

static constexpr FixedTables fixed_tables = make_fixed();

static constexpr u16 length_order[19] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                         11, 4,  12, 3, 13, 2, 14, 1, 15};

static constexpr u32 swap32(u32 q) {
    return ((q >> 24) & 0xff) + ((q >> 8) & 0xff00) + ((q & 0xff00) << 8) + ((q & 0xff) << 24);
}

struct InflateState {
    enum class Mode : u8 {
        head,        // waiting for magic header
        flags,       // gzip method and flags
        time,        // gzip modification time
        os,          // gzip extra flags and operating system
        exlen,       // gzip extra length
        extra,       // gzip extra bytes
        name,        // gzip file name
        comment,     // gzip comment
        hcrc,        // gzip header crc
        dictid,      // dictionary check value
        dict,        // waiting for set_dictionary()
        type,        // type bits, including last-flag bit
        typedo,      // the same, when called again
        stored,      // stored size, length and complement
        copy_start,  // copy, the first time
        copy,        // input or output to copy a stored block
        table,       // dynamic block table lengths
        lenlens,     // code length code lengths
        codelens,    // length/literal and distance code lengths
        len_start,   // len, the first time
        len,         // length/literal/end-of-block code
        lenext,      // length extra bits
        dist,        // distance code
        distext,     // distance extra bits
        match,       // output space to copy a string
        lit,         // output space for a literal
        check,       // 32-bit check value
        length,      // 32-bit length (gzip)
        done,        // finished check; remain here until reset
        bad,         // data error; remain here until reset
    };

    // The buffers, and what was used of all so far.
    const u8* next_in;
    u32 avail_in;
    u64 total_in;
    u8* next_out;
    u32 avail_out;
    u64 total_out;
    Str message;
    u32 adler;

    Mode mode;
    int last;      // processing the last block
    int wrap;      // bit 0 zlib, bit 1 gzip, bit 2 validate the check
    int havedict;  // dictionary provided
    int flags;     // gzip method and flags, 0 if zlib, -1 if raw or no header yet
    u32 dmax;      // zlib header max distance
    u32 check;     // the check value
    u32 total;     // the output count
    // sliding window
    u32 wbits;
    u32 wsize;
    u32 whave;
    u32 wnext;
    u8* window;  // in window_memory
    Vec<u8> window_memory;
    u32 asked_wbits;  // 0 to use those of the header
    // bit accumulator
    u32 hold;
    u32 bits;
    // string and stored block copying
    u32 length;
    u32 offset;
    u32 extra;
    // code tables
    const InflateCode* lencode;
    const InflateCode* distcode;
    u32 lenbits;
    u32 distbits;
    // dynamic table building
    u32 ncode;
    u32 nlen;
    u32 ndist;
    u32 have;
    InflateCode* next;
    u16 lens[320];
    u16 work[288];
    InflateCode codes[enough];
};

using S = InflateState;
using Mode = InflateState::Mode;

// Keeps the last wsize bytes written, making the window on first need.
static void update_window(S* s, const u8* end, u32 copy) {
    if (s->wsize == 0) {
        s->wsize = 1U << s->wbits;
        s->wnext = 0;
        s->whave = 0;
        if (s->window_memory.size() != s->wsize)
            s->window_memory = Vec<u8>::filled(s->wsize, 0);
        s->window = s->window_memory.data();
    }

    if (copy >= s->wsize) {
        __builtin_memcpy(s->window, end - s->wsize, s->wsize);
        s->wnext = 0;
        s->whave = s->wsize;
    } else {
        u32 dist = s->wsize - s->wnext;
        if (dist > copy)
            dist = copy;
        __builtin_memcpy(s->window + s->wnext, end - copy, dist);
        copy -= dist;
        if (copy) {
            __builtin_memcpy(s->window, end - copy, copy);
            s->wnext = copy;
            s->whave = s->wsize;
        } else {
            s->wnext += dist;
            if (s->wnext == s->wsize)
                s->wnext = 0;
            if (s->whave < s->wsize)
                s->whave += dist;
        }
    }
}

static u32 update_check(S* s, u32 check, const u8* buf, u32 len) {
    Span<const u8> b(buf, len);
    return s->flags ? crc32(b, check) : adler32(b, check);
}

static u32 crc_word(u32 check, u32 word, u32 n) {
    u8 hbuf[4] = {u8(word), u8(word >> 8), u8(word >> 16), u8(word >> 24)};
    return crc32({hbuf, n}, check);
}

// Decodes until the input or the output runs short, a block ends, or the data
// is bad. On entry: mode len, avail_in >= 6, avail_out >= 258, bits < 8.
static void inflate_fast(S* s, u32 start) {
    const u8* in = s->next_in;
    const u8* last = in + (s->avail_in - 5);
    u8* out = s->next_out;
    u8* beg = out - (start - s->avail_out);
    u8* end = out + (s->avail_out - 257);
    u32 wsize = s->wsize;
    u32 whave = s->whave;
    u32 wnext = s->wnext;
    u8* window = s->window;
    u32 hold = s->hold;
    u32 bits = s->bits;
    const InflateCode* lcode = s->lencode;
    const InflateCode* dcode = s->distcode;
    u32 lmask = (1U << s->lenbits) - 1;
    u32 dmask = (1U << s->distbits) - 1;
    const InflateCode* here;
    u32 op, len, dist;
    u8* from;

    do {
        if (bits < 15) {
            hold += u32(*in++) << bits;
            bits += 8;
            hold += u32(*in++) << bits;
            bits += 8;
        }
        here = lcode + (hold & lmask);
    dolen:
        op = here->bits;
        hold >>= op;
        bits -= op;
        op = here->op;
        if (op == 0) {
            *out++ = u8(here->val);
        } else if (op & 16) {
            len = here->val;
            op &= 15;
            if (op) {
                if (bits < op) {
                    hold += u32(*in++) << bits;
                    bits += 8;
                }
                len += hold & ((1U << op) - 1);
                hold >>= op;
                bits -= op;
            }
            if (bits < 15) {
                hold += u32(*in++) << bits;
                bits += 8;
                hold += u32(*in++) << bits;
                bits += 8;
            }
            here = dcode + (hold & dmask);
        dodist:
            op = here->bits;
            hold >>= op;
            bits -= op;
            op = here->op;
            if (op & 16) {
                dist = here->val;
                op &= 15;
                if (bits < op) {
                    hold += u32(*in++) << bits;
                    bits += 8;
                    if (bits < op) {
                        hold += u32(*in++) << bits;
                        bits += 8;
                    }
                }
                dist += hold & ((1U << op) - 1);
                hold >>= op;
                bits -= op;
                op = u32(out - beg);
                if (dist > op) {
                    op = dist - op;
                    if (op > whave) {
                        s->message = "invalid distance too far back";
                        s->mode = Mode::bad;
                        break;
                    }
                    from = window;
                    if (wnext == 0) {
                        from += wsize - op;
                        if (op < len) {
                            len -= op;
                            do {
                                *out++ = *from++;
                            } while (--op);
                            from = out - dist;
                        }
                    } else if (wnext < op) {
                        from += wsize + wnext - op;
                        op -= wnext;
                        if (op < len) {
                            len -= op;
                            do {
                                *out++ = *from++;
                            } while (--op);
                            from = window;
                            if (wnext < len) {
                                op = wnext;
                                len -= op;
                                do {
                                    *out++ = *from++;
                                } while (--op);
                                from = out - dist;
                            }
                        }
                    } else {
                        from += wnext - op;
                        if (op < len) {
                            len -= op;
                            do {
                                *out++ = *from++;
                            } while (--op);
                            from = out - dist;
                        }
                    }
                    while (len > 2) {
                        *out++ = *from++;
                        *out++ = *from++;
                        *out++ = *from++;
                        len -= 3;
                    }
                    if (len) {
                        *out++ = *from++;
                        if (len > 1)
                            *out++ = *from++;
                    }
                } else {
                    from = out - dist;
                    do {
                        *out++ = *from++;
                        *out++ = *from++;
                        *out++ = *from++;
                        len -= 3;
                    } while (len > 2);
                    if (len) {
                        *out++ = *from++;
                        if (len > 1)
                            *out++ = *from++;
                    }
                }
            } else if ((op & 64) == 0) {
                here = dcode + here->val + (hold & ((1U << op) - 1));
                goto dodist;
            } else {
                s->message = "invalid distance code";
                s->mode = Mode::bad;
                break;
            }
        } else if ((op & 64) == 0) {
            here = lcode + here->val + (hold & ((1U << op) - 1));
            goto dolen;
        } else if (op & 32) {
            s->mode = Mode::type;
            break;
        } else {
            s->message = "invalid literal/length code";
            s->mode = Mode::bad;
            break;
        }
    } while (in < last && out < end);

    // Return unused bytes; on entry bits < 8, so in cannot go too far back.
    len = bits >> 3;
    in -= len;
    bits -= len << 3;
    hold &= (1U << bits) - 1;

    s->next_in = in;
    s->next_out = out;
    s->avail_in = u32(in < last ? 5 + (last - in) : 5 - (in - last));
    s->avail_out = u32(out < end ? 257 + (end - out) : 257 - (out - end));
    s->hold = hold;
    s->bits = bits;
}

// The state machine: zlib's inflate(), on zlib's return codes.
static Status inflate_run(S* s, Flush flush) {
    const u8* next;
    u8* put;
    u32 have, left;
    u32 hold;
    u32 bits;
    u32 in, out;
    u32 copy;
    u8* from;
    InflateCode here;
    InflateCode last;
    u32 len;
    Status ret;
    bool table_error;

#define LOAD()               \
    do {                     \
        put = s->next_out;   \
        left = s->avail_out; \
        next = s->next_in;   \
        have = s->avail_in;  \
        hold = s->hold;      \
        bits = s->bits;      \
    } while (0)

#define RESTORE()            \
    do {                     \
        s->next_out = put;   \
        s->avail_out = left; \
        s->next_in = next;   \
        s->avail_in = have;  \
        s->hold = hold;      \
        s->bits = bits;      \
    } while (0)

#define INITBITS() \
    do {           \
        hold = 0;  \
        bits = 0;  \
    } while (0)

#define PULLBYTE()                    \
    do {                              \
        if (have == 0)                \
            goto inf_leave;           \
        have--;                       \
        hold += u32(*next++) << bits; \
        bits += 8;                    \
    } while (0)

#define NEEDBITS(n)           \
    do {                      \
        while (bits < u32(n)) \
            PULLBYTE();       \
    } while (0)

#define BITS(n) (hold & ((1U << (n)) - 1))

#define DROPBITS(n)     \
    do {                \
        hold >>= (n);   \
        bits -= u32(n); \
    } while (0)

#define BYTEBITS()         \
    do {                   \
        hold >>= bits & 7; \
        bits -= bits & 7;  \
    } while (0)

    if (s->mode == Mode::type)
        s->mode = Mode::typedo;
    LOAD();
    in = have;
    out = left;
    ret = Status::ok;
    for (;;)
        switch (s->mode) {
        case Mode::head:
            if (s->wrap == 0) {
                s->mode = Mode::typedo;
                break;
            }
            NEEDBITS(16);
            if ((s->wrap & 2) && hold == 0x8b1f) {
                if (s->wbits == 0)
                    s->wbits = 15;
                s->check = 0;
                s->check = crc_word(s->check, hold, 2);
                INITBITS();
                s->mode = Mode::flags;
                break;
            }
            if (!(s->wrap & 1) || ((BITS(8) << 8) + (hold >> 8)) % 31) {
                s->message = "incorrect header check";
                s->mode = Mode::bad;
                break;
            }
            if (BITS(4) != deflate_method) {
                s->message = "unknown compression method";
                s->mode = Mode::bad;
                break;
            }
            DROPBITS(4);
            len = BITS(4) + 8;
            if (s->wbits == 0)
                s->wbits = len;
            if (len > 15 || len > s->wbits) {
                s->message = "invalid window size";
                s->mode = Mode::bad;
                break;
            }
            s->dmax = 1U << len;
            s->flags = 0;
            s->adler = s->check = 1;
            s->mode = hold & 0x200 ? Mode::dictid : Mode::type;
            INITBITS();
            break;
        case Mode::flags:
            NEEDBITS(16);
            s->flags = int(hold);
            if ((s->flags & 0xff) != int(deflate_method)) {
                s->message = "unknown compression method";
                s->mode = Mode::bad;
                break;
            }
            if (s->flags & 0xe000) {
                s->message = "unknown header flags set";
                s->mode = Mode::bad;
                break;
            }
            if ((s->flags & 0x0200) && s->wrap)
                s->check = crc_word(s->check, hold, 2);
            INITBITS();
            s->mode = Mode::time;
            [[fallthrough]];
        case Mode::time:
            NEEDBITS(32);
            if ((s->flags & 0x0200) && s->wrap)
                s->check = crc_word(s->check, hold, 4);
            INITBITS();
            s->mode = Mode::os;
            [[fallthrough]];
        case Mode::os:
            NEEDBITS(16);
            if ((s->flags & 0x0200) && s->wrap)
                s->check = crc_word(s->check, hold, 2);
            INITBITS();
            s->mode = Mode::exlen;
            [[fallthrough]];
        case Mode::exlen:
            if (s->flags & 0x0400) {
                NEEDBITS(16);
                s->length = hold;
                if ((s->flags & 0x0200) && s->wrap)
                    s->check = crc_word(s->check, hold, 2);
                INITBITS();
            }
            s->mode = Mode::extra;
            [[fallthrough]];
        case Mode::extra:
            if (s->flags & 0x0400) {
                copy = s->length;
                if (copy > have)
                    copy = have;
                if (copy) {
                    if ((s->flags & 0x0200) && s->wrap)
                        s->check = crc32({next, copy}, s->check);
                    have -= copy;
                    next += copy;
                    s->length -= copy;
                }
                if (s->length)
                    goto inf_leave;
            }
            s->length = 0;
            s->mode = Mode::name;
            [[fallthrough]];
        case Mode::name:
            if (s->flags & 0x0800) {
                if (have == 0)
                    goto inf_leave;
                copy = 0;
                do {
                    len = next[copy++];
                } while (len && copy < have);
                if ((s->flags & 0x0200) && s->wrap)
                    s->check = crc32({next, copy}, s->check);
                have -= copy;
                next += copy;
                if (len)
                    goto inf_leave;
            }
            s->length = 0;
            s->mode = Mode::comment;
            [[fallthrough]];
        case Mode::comment:
            if (s->flags & 0x1000) {
                if (have == 0)
                    goto inf_leave;
                copy = 0;
                do {
                    len = next[copy++];
                } while (len && copy < have);
                if ((s->flags & 0x0200) && s->wrap)
                    s->check = crc32({next, copy}, s->check);
                have -= copy;
                next += copy;
                if (len)
                    goto inf_leave;
            }
            s->mode = Mode::hcrc;
            [[fallthrough]];
        case Mode::hcrc:
            if (s->flags & 0x0200) {
                NEEDBITS(16);
                if (s->wrap && hold != (s->check & 0xffff)) {
                    s->message = "header crc mismatch";
                    s->mode = Mode::bad;
                    break;
                }
                INITBITS();
            }
            s->adler = s->check = 0;
            s->mode = Mode::type;
            break;
        case Mode::dictid:
            NEEDBITS(32);
            s->adler = s->check = swap32(hold);
            INITBITS();
            s->mode = Mode::dict;
            [[fallthrough]];
        case Mode::dict:
            if (s->havedict == 0) {
                RESTORE();
                return Status::needs_dictionary;
            }
            s->adler = s->check = 1;
            s->mode = Mode::type;
            [[fallthrough]];
        case Mode::type:
            [[fallthrough]];
        case Mode::typedo:
            if (s->last) {
                BYTEBITS();
                s->mode = Mode::check;
                break;
            }
            NEEDBITS(3);
            s->last = int(BITS(1));
            DROPBITS(1);
            switch (BITS(2)) {
            case 0:
                s->mode = Mode::stored;
                break;
            case 1:
                s->lencode = fixed_tables.len;
                s->lenbits = 9;
                s->distcode = fixed_tables.dist;
                s->distbits = 5;
                s->mode = Mode::len_start;
                break;
            case 2:
                s->mode = Mode::table;
                break;
            default:
                s->message = "invalid block type";
                s->mode = Mode::bad;
            }
            DROPBITS(2);
            break;
        case Mode::stored:
            BYTEBITS();
            NEEDBITS(32);
            if ((hold & 0xffff) != ((hold >> 16) ^ 0xffff)) {
                s->message = "invalid stored block lengths";
                s->mode = Mode::bad;
                break;
            }
            s->length = hold & 0xffff;
            INITBITS();
            s->mode = Mode::copy_start;
            [[fallthrough]];
        case Mode::copy_start:
            s->mode = Mode::copy;
            [[fallthrough]];
        case Mode::copy:
            copy = s->length;
            if (copy) {
                if (copy > have)
                    copy = have;
                if (copy > left)
                    copy = left;
                if (copy == 0)
                    goto inf_leave;
                __builtin_memcpy(put, next, copy);
                have -= copy;
                next += copy;
                left -= copy;
                put += copy;
                s->length -= copy;
                break;
            }
            s->mode = Mode::type;
            break;
        case Mode::table:
            NEEDBITS(14);
            s->nlen = BITS(5) + 257;
            DROPBITS(5);
            s->ndist = BITS(5) + 1;
            DROPBITS(5);
            s->ncode = BITS(4) + 4;
            DROPBITS(4);
            if (s->nlen > 286 || s->ndist > 30) {
                s->message = "too many length or distance symbols";
                s->mode = Mode::bad;
                break;
            }
            s->have = 0;
            s->mode = Mode::lenlens;
            [[fallthrough]];
        case Mode::lenlens:
            while (s->have < s->ncode) {
                NEEDBITS(3);
                s->lens[length_order[s->have++]] = u16(BITS(3));
                DROPBITS(3);
            }
            while (s->have < 19)
                s->lens[length_order[s->have++]] = 0;
            s->next = s->codes;
            s->lencode = s->distcode = s->next;
            s->lenbits = 7;
            table_error =
                inflate_table(CodeType::codes, s->lens, 19, &s->next, &s->lenbits, s->work) != 0;
            if (table_error) {
                s->message = "invalid code lengths set";
                s->mode = Mode::bad;
                break;
            }
            s->have = 0;
            s->mode = Mode::codelens;
            [[fallthrough]];
        case Mode::codelens:
            while (s->have < s->nlen + s->ndist) {
                for (;;) {
                    here = s->lencode[BITS(s->lenbits)];
                    if (u32(here.bits) <= bits)
                        break;
                    PULLBYTE();
                }
                if (here.val < 16) {
                    DROPBITS(here.bits);
                    s->lens[s->have++] = here.val;
                } else {
                    if (here.val == 16) {
                        NEEDBITS(here.bits + 2);
                        DROPBITS(here.bits);
                        if (s->have == 0) {
                            s->message = "invalid bit length repeat";
                            s->mode = Mode::bad;
                            break;
                        }
                        len = s->lens[s->have - 1];
                        copy = 3 + BITS(2);
                        DROPBITS(2);
                    } else if (here.val == 17) {
                        NEEDBITS(here.bits + 3);
                        DROPBITS(here.bits);
                        len = 0;
                        copy = 3 + BITS(3);
                        DROPBITS(3);
                    } else {
                        NEEDBITS(here.bits + 7);
                        DROPBITS(here.bits);
                        len = 0;
                        copy = 11 + BITS(7);
                        DROPBITS(7);
                    }
                    if (s->have + copy > s->nlen + s->ndist) {
                        s->message = "invalid bit length repeat";
                        s->mode = Mode::bad;
                        break;
                    }
                    while (copy--)
                        s->lens[s->have++] = u16(len);
                }
            }

            if (s->mode == Mode::bad)
                break;

            if (s->lens[256] == 0) {
                s->message = "invalid code -- missing end-of-block";
                s->mode = Mode::bad;
                break;
            }

            // 9 and 6 are what enough_lens and enough_dists were found for.
            s->next = s->codes;
            s->lencode = s->next;
            s->lenbits = 9;
            table_error = inflate_table(CodeType::lens, s->lens, s->nlen, &s->next, &s->lenbits,
                                        s->work) != 0;
            if (table_error) {
                s->message = "invalid literal/lengths set";
                s->mode = Mode::bad;
                break;
            }
            s->distcode = s->next;
            s->distbits = 6;
            table_error = inflate_table(CodeType::dists, s->lens + s->nlen, s->ndist, &s->next,
                                        &s->distbits, s->work) != 0;
            if (table_error) {
                s->message = "invalid distances set";
                s->mode = Mode::bad;
                break;
            }
            s->mode = Mode::len_start;
            [[fallthrough]];
        case Mode::len_start:
            s->mode = Mode::len;
            [[fallthrough]];
        case Mode::len:
            if (have >= 6 && left >= 258) {
                RESTORE();
                inflate_fast(s, out);
                LOAD();
                break;
            }
            for (;;) {
                here = s->lencode[BITS(s->lenbits)];
                if (u32(here.bits) <= bits)
                    break;
                PULLBYTE();
            }
            if (here.op && (here.op & 0xf0) == 0) {
                last = here;
                for (;;) {
                    here = s->lencode[last.val + (BITS(last.bits + last.op) >> last.bits)];
                    if (u32(last.bits + here.bits) <= bits)
                        break;
                    PULLBYTE();
                }
                DROPBITS(last.bits);
            }
            DROPBITS(here.bits);
            s->length = here.val;
            if (here.op == 0) {
                s->mode = Mode::lit;
                break;
            }
            if (here.op & 32) {
                s->mode = Mode::type;
                break;
            }
            if (here.op & 64) {
                s->message = "invalid literal/length code";
                s->mode = Mode::bad;
                break;
            }
            s->extra = u32(here.op) & 15;
            s->mode = Mode::lenext;
            [[fallthrough]];
        case Mode::lenext:
            if (s->extra) {
                NEEDBITS(s->extra);
                s->length += BITS(s->extra);
                DROPBITS(s->extra);
            }
            s->mode = Mode::dist;
            [[fallthrough]];
        case Mode::dist:
            for (;;) {
                here = s->distcode[BITS(s->distbits)];
                if (u32(here.bits) <= bits)
                    break;
                PULLBYTE();
            }
            if ((here.op & 0xf0) == 0) {
                last = here;
                for (;;) {
                    here = s->distcode[last.val + (BITS(last.bits + last.op) >> last.bits)];
                    if (u32(last.bits + here.bits) <= bits)
                        break;
                    PULLBYTE();
                }
                DROPBITS(last.bits);
            }
            DROPBITS(here.bits);
            if (here.op & 64) {
                s->message = "invalid distance code";
                s->mode = Mode::bad;
                break;
            }
            s->offset = here.val;
            s->extra = u32(here.op) & 15;
            s->mode = Mode::distext;
            [[fallthrough]];
        case Mode::distext:
            if (s->extra) {
                NEEDBITS(s->extra);
                s->offset += BITS(s->extra);
                DROPBITS(s->extra);
            }
            s->mode = Mode::match;
            [[fallthrough]];
        case Mode::match:
            if (left == 0)
                goto inf_leave;
            copy = out - left;
            if (s->offset > copy) {
                copy = s->offset - copy;
                if (copy > s->whave) {
                    s->message = "invalid distance too far back";
                    s->mode = Mode::bad;
                    break;
                }
                if (copy > s->wnext) {
                    copy -= s->wnext;
                    from = s->window + (s->wsize - copy);
                } else
                    from = s->window + (s->wnext - copy);
                if (copy > s->length)
                    copy = s->length;
            } else {
                from = put - s->offset;
                copy = s->length;
            }
            if (copy > left)
                copy = left;
            left -= copy;
            s->length -= copy;
            do {
                *put++ = *from++;
            } while (--copy);
            if (s->length == 0)
                s->mode = Mode::len;
            break;
        case Mode::lit:
            if (left == 0)
                goto inf_leave;
            *put++ = u8(s->length);
            left--;
            s->mode = Mode::len;
            break;
        case Mode::check:
            if (s->wrap) {
                NEEDBITS(32);
                out -= left;
                s->total_out += out;
                s->total += out;
                if (s->wrap && out)
                    s->adler = s->check = update_check(s, s->check, put - out, out);
                out = left;
                if (s->wrap && (s->flags ? hold : swap32(hold)) != s->check) {
                    s->message = "incorrect data check";
                    s->mode = Mode::bad;
                    break;
                }
                INITBITS();
            }
            s->mode = Mode::length;
            [[fallthrough]];
        case Mode::length:
            if (s->wrap && s->flags) {
                NEEDBITS(32);
                if (s->wrap && hold != s->total) {
                    s->message = "incorrect length check";
                    s->mode = Mode::bad;
                    break;
                }
                INITBITS();
            }
            s->mode = Mode::done;
            [[fallthrough]];
        case Mode::done:
            ret = Status::end;
            goto inf_leave;
        case Mode::bad:
            ret = Status::corrupt;
            goto inf_leave;
        }

inf_leave:
    RESTORE();
    if (s->wsize || (out != s->avail_out && s->mode < Mode::bad &&
                     (s->mode < Mode::check || flush != Flush::finish)))
        update_window(s, s->next_out, out - s->avail_out);
    in -= s->avail_in;
    out -= s->avail_out;
    s->total_in += in;
    s->total_out += out;
    s->total += out;
    if (s->wrap && out)
        s->adler = s->check = update_check(s, s->check, s->next_out - out, out);
    if (((in == 0 && out == 0) || flush == Flush::finish) && ret == Status::ok)
        ret = Status::stuck;
    return ret;

#undef LOAD
#undef RESTORE
#undef INITBITS
#undef PULLBYTE
#undef NEEDBITS
#undef BITS
#undef DROPBITS
#undef BYTEBITS
}

// Searches buf for 0, 0, 0xff, 0xff; *have is how much of it was already
// found. Returns the bytes looked at.

static void start(S* s) {
    s->total_in = s->total_out = 0;
    s->total = 0;
    s->message = {};
    s->mode = Mode::head;
    s->last = 0;
    s->havedict = 0;
    s->flags = -1;
    s->dmax = 32768U;
    s->hold = 0;
    s->bits = 0;
    s->lencode = s->distcode = s->next = s->codes;
    s->wbits = s->asked_wbits;
    s->wsize = s->whave = s->wnext = 0;
}

Inflater::Inflater(Format format) : state_(alloc::Box<InflateState>::make()) {
    // Bit 0 stands for zlib, bit 1 for gzip, and bit 2 for a checksum.
    switch (format) {
    case Format::raw:
        state_->wrap = 0;
        break;
    case Format::zlib:
        state_->wrap = 5;
        break;
    case Format::gzip:
        state_->wrap = 6;
        break;
    case Format::automatic:
        state_->wrap = 7;
        break;
    }
    state_->asked_wbits = format == Format::raw || format == Format::gzip ? 15 : 0;
    start(&*state_);
}

Inflater::Inflater(Inflater&& other) = default;
Inflater& Inflater::operator=(Inflater&& other) = default;
Inflater::~Inflater() = default;

Status Inflater::step(Span<const u8>& input, Span<u8>& output, Flush flush) {
    S* s = &*state_;
    for (;;) {
        // The state counts with 32 bits, so give it a part if there is more.
        u32 in_size = static_cast<u32>(core::min(input.size(), most_per_step));
        u32 out_size = static_cast<u32>(core::min(output.size(), most_per_step));
        bool is_all = in_size == input.size() && out_size == output.size();
        s->next_in = input.data();
        s->avail_in = in_size;
        s->next_out = output.data();
        s->avail_out = out_size;
        Status status = inflate_run(s, is_all ? flush : Flush::none);
        input = input.slice_from(in_size - s->avail_in);
        output = output.slice_from(out_size - s->avail_out);
        bool has_more =
            (s->avail_in == 0 && !input.is_empty()) || (s->avail_out == 0 && !output.is_empty());
        if (status != Status::ok || is_all)
            return status;
        if (!has_more)
            return flush == Flush::finish ? Status::stuck : Status::ok;
    }
}

void Inflater::reset() { start(&*state_); }

bool Inflater::set_dictionary(Span<const u8> dictionary, Location at) {
    S* s = &*state_;
    core::check(s->mode == Mode::dict || (s->wrap == 0 && s->mode == Mode::head),
                "no dictionary is expected here", at);
    if (s->mode == Mode::dict && adler32(dictionary) != s->check)
        return false;
    // Only the end fits into the window.
    usize size = core::min(dictionary.size(), most_per_step);
    if (size > 0)
        update_window(s, dictionary.data() + dictionary.size(), static_cast<u32>(size));
    s->havedict = 1;
    return true;
}

u64 Inflater::total_in() const { return state_->total_in; }
u64 Inflater::total_out() const { return state_->total_out; }
Str Inflater::message() const { return state_->message; }

core::Result<Vec<u8>, Error> decompress(Span<const u8> data, Format format, usize limit) {
    Inflater inflater(format);
    Vec<u8> result;
    auto part = Vec<u8>::filled(core::min(limit, usize(65536) - 1) + 1, 0);
    for (;;) {
        Span<u8> output = part;
        Status status = inflater.step(data, output);
        usize size = part.size() - output.size();
        if (size > limit - result.size())
            return Error{Error::Kind::too_large, "the data are larger than the limit"};
        result.append(part.slice(0, size));
        switch (status) {
        case Status::ok:
            break;
        case Status::end:
            if (!data.is_empty())
                return Error{Error::Kind::corrupt, "something follows after the end of the data"};
            return result;
        case Status::needs_dictionary:
            return Error{Error::Kind::needs_dictionary, "the data need a dictionary"};
        case Status::stuck:
            return Error{Error::Kind::incomplete, "the end of the data is missing"};
        case Status::corrupt:
            return Error{Error::Kind::corrupt, inflater.message()};
        }
    }
}

}  // namespace zlib
