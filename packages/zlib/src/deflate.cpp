// After deflate.c and trees.c of zlib, by Jean-loup Gailly. The hash, the search for matches and
// the choice of blocks are the same, and so is the output, byte for byte.
module zlib;

import core;
import alloc;
import collections;

namespace zlib {

static constexpr usize most_per_step = usize(1) << 30;

// A tree node: a frequency, then a code, in fc; a parent, then a length, in dl.
struct DeflateNode {
    u16 fc;
    u16 dl;
};

struct DeflateStaticDesc {
    const DeflateNode* static_tree;  // or null
    const int* extra_bits;           // per code, or null
    int extra_base;                  // first code with extra bits
    int elems;                       // most elements in the tree
    int max_length;                  // longest code
};

struct DeflateTreeDesc {
    DeflateNode* dyn_tree;
    int max_code;  // largest code of non-zero frequency
    const DeflateStaticDesc* stat_desc;
};

static constexpr int length_codes = 29;
static constexpr int literals = 256;
static constexpr int l_codes = literals + 1 + length_codes;
static constexpr int d_codes = 30;
static constexpr int bl_codes = 19;
static constexpr int heap_size = 2 * l_codes + 1;
static constexpr int max_bits = 15;
static constexpr int max_bl_bits = 7;
static constexpr int buffer_bits = 16;
static constexpr int end_block = 256;
static constexpr int repeat_3_6 = 16;
static constexpr int zeros_3_10 = 17;
static constexpr int zeros_11_138 = 18;
static constexpr int min_match = 3;
static constexpr int max_match = 258;
static constexpr u32 min_lookahead = max_match + min_match + 1;
static constexpr u32 window_init = max_match;
static constexpr int max_mem_level = 9;
static constexpr u32 too_far = 4096;
static constexpr u32 max_stored = 65535;
static constexpr int dist_code_size = 512;
static constexpr u32 nil = 0;
static constexpr u32 preset_dictionary = 0x20;
static constexpr u32 deflate_method = 8;
static constexpr u8 unix_system = 3;  // Unix

static constexpr int stored_block = 0;
static constexpr int fixed_block = 1;
static constexpr int dynamic_block = 2;

static constexpr int init_state = 42;
static constexpr int gzip_state = 57;
static constexpr int busy_state = 113;
static constexpr int finish_state = 666;

static constexpr int extra_length_bits[length_codes] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                                        2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static constexpr int extra_distance_bits[d_codes] = {0, 0, 0,  0,  1,  1,  2,  2,  3,  3,
                                                     4, 4, 5,  5,  6,  6,  7,  7,  8,  8,
                                                     9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
static constexpr int extra_bl_bits[bl_codes] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                                0, 0, 0, 0, 0, 0, 2, 3, 7};
static constexpr u8 bl_order[bl_codes] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                          11, 4,  12, 3, 13, 2, 14, 1, 15};

static constexpr unsigned bi_reverse(unsigned code, int len) {
    unsigned res = 0;
    do {
        res |= code & 1;
        code >>= 1, res <<= 1;
    } while (--len > 0);
    return res >> 1;
}

// Assigns each code of `tree` its bits from the counts of each length.
static constexpr void gen_codes(DeflateNode* tree, int max_code, const u16* bl_count) {
    u16 next_code[max_bits + 1]{};
    unsigned code = 0;
    for (int bits = 1; bits <= max_bits; bits++) {
        code = (code + bl_count[bits - 1]) << 1;
        next_code[bits] = u16(code);
    }
    for (int n = 0; n <= max_code; n++) {
        int len = tree[n].dl;
        if (len == 0)
            continue;
        tree[n].fc = u16(bi_reverse(next_code[len]++, len));
    }
}

struct StaticTrees {
    DeflateNode ltree[l_codes + 2];
    DeflateNode dtree[d_codes];
    u8 dist_code[dist_code_size];
    u8 length_code[max_match - min_match + 1];
    int base_length[length_codes];
    int base_dist[d_codes];
};

// tr_static_init() of trees.c, run by the compiler.
static constexpr StaticTrees make_trees() {
    StaticTrees t{};
    int n, code, length = 0, dist = 0;
    u16 bl_count[max_bits + 1]{};

    for (code = 0; code < length_codes - 1; code++) {
        t.base_length[code] = length;
        for (n = 0; n < (1 << extra_length_bits[code]); n++)
            t.length_code[length++] = u8(code);
    }
    t.length_code[length - 1] = u8(code);

    for (code = 0; code < 16; code++) {
        t.base_dist[code] = dist;
        for (n = 0; n < (1 << extra_distance_bits[code]); n++)
            t.dist_code[dist++] = u8(code);
    }
    dist >>= 7;
    for (; code < d_codes; code++) {
        t.base_dist[code] = dist << 7;
        for (n = 0; n < (1 << (extra_distance_bits[code] - 7)); n++)
            t.dist_code[256 + dist++] = u8(code);
    }

    n = 0;
    while (n <= 143)
        t.ltree[n++].dl = 8, bl_count[8]++;
    while (n <= 255)
        t.ltree[n++].dl = 9, bl_count[9]++;
    while (n <= 279)
        t.ltree[n++].dl = 7, bl_count[7]++;
    while (n <= 287)
        t.ltree[n++].dl = 8, bl_count[8]++;
    gen_codes(t.ltree, l_codes + 1, bl_count);

    for (n = 0; n < d_codes; n++) {
        t.dtree[n].dl = 5;
        t.dtree[n].fc = u16(bi_reverse(unsigned(n), 5));
    }
    return t;
}

static constexpr StaticTrees fixed_trees = make_trees();

static constexpr DeflateStaticDesc static_l_desc = {fixed_trees.ltree, extra_length_bits,
                                                    literals + 1, l_codes, max_bits};
static constexpr DeflateStaticDesc static_d_desc = {fixed_trees.dtree, extra_distance_bits, 0,
                                                    d_codes, max_bits};
static constexpr DeflateStaticDesc static_bl_desc = {nullptr, extra_bl_bits, 0, bl_codes,
                                                     max_bl_bits};

enum class Func : u8 { stored, fast, slow };

struct Config {
    u16 good_length;  // reduce lazy search above this match length
    u16 max_lazy;     // do not perform lazy search above this match length
    u16 nice_length;  // quit search above this match length
    u16 max_chain;
    Func func;
};

static constexpr Config configuration[10] = {
    {0, 0, 0, 0, Func::stored},        // 0: store only
    {4, 4, 8, 4, Func::fast},          // 1: max speed, no lazy matches
    {4, 5, 16, 8, Func::fast},         //
    {4, 6, 32, 32, Func::fast},        //
    {4, 4, 16, 16, Func::slow},        // 4: lazy matches
    {8, 16, 32, 32, Func::slow},       //
    {8, 16, 128, 128, Func::slow},     //
    {8, 32, 128, 256, Func::slow},     //
    {32, 128, 258, 1024, Func::slow},  //
    {32, 258, 258, 4096, Func::slow},  // 9: max compression
};

enum class BlockState : u8 { need_more, block_done, finish_started, finish_done };

struct DeflateState {
    // The buffers, and what was used of all so far.
    const u8* next_in;
    u32 avail_in;
    u64 total_in;
    u8* next_out;
    u32 avail_out;
    u64 total_out;
    u32 adler;

    int status;
    u8* pending_buf;
    u32 pending_buf_size;
    u8* pending_out;  // next pending byte to output
    u32 pending;      // bytes in the pending buffer
    int wrap;         // bit 0 zlib, bit 1 gzip; negative once the trailer is out
    int last_flush;

    u32 w_size;  // LZ77 window size
    u32 w_bits;
    u32 w_mask;

    // Input is read into the second half and moved to the first, so that a
    // match may reach back w_size less min_lookahead.
    u8* window;
    u32 window_size;  // 2 * w_size

    u16* prev;  // older string with the same hash, for the last w_size strings
    u16* head;  // heads of the hash chains, or nil

    u32 ins_h;  // hash of the string to insert
    u32 hash_size;
    u32 hash_bits;
    u32 hash_mask;
    u32 hash_shift;  // after min_match steps the oldest byte is out of the hash

    i32 block_start;  // window position of the current block; negative once slid

    u32 match_length;
    u32 prev_match;
    int match_available;
    u32 strstart;
    u32 match_start;
    u32 lookahead;
    u32 prev_length;       // best match at the previous step
    u32 max_chain_length;  // hash chains are never searched beyond this
    u32 max_lazy_match;    // levels 4..9; max_insert_length for 1..3
    int level;
    Strategy strategy;
    u32 good_match;  // search faster above this
    int nice_match;  // stop searching above this

    DeflateNode dyn_ltree[heap_size];
    DeflateNode dyn_dtree[2 * d_codes + 1];
    DeflateNode bl_tree[2 * bl_codes + 1];

    DeflateTreeDesc l_desc;
    DeflateTreeDesc d_desc;
    DeflateTreeDesc bl_desc;

    u16 bl_count[max_bits + 1];
    int heap[2 * l_codes + 1];
    int heap_len;
    int heap_max;
    u8 depth[2 * l_codes + 1];

    u8* sym_buf;  // distances and literals/lengths, three bytes a symbol
    u32 lit_bufsize;
    u32 sym_next;
    u32 sym_end;

    u32 opt_len;     // bits of the current block with optimal trees
    u32 static_len;  // bits of the current block with static trees
    u32 matches;     // stored: pending slide_hash calls
    u32 insert;      // bytes at the end of the window left to insert

    u16 bi_buf;    // bits go in at the bottom
    int bi_valid;  // valid bits in bi_buf

    u32 high_water;  // window bytes past this have never been written

    // What the pointers above refer to.
    Vec<u8> window_memory;
    Vec<u16> prev_memory;
    Vec<u16> head_memory;
    Vec<u8> pending_memory;
};

using D = DeflateState;

// From trees.c

static inline void put_byte(D* s, unsigned c) { s->pending_buf[s->pending++] = u8(c); }

static inline void put_short(D* s, unsigned w) {
    put_byte(s, w & 0xff);
    put_byte(s, u16(w) >> 8);
}

static inline void send_bits(D* s, int value, int length) {
    if (s->bi_valid > buffer_bits - length) {
        s->bi_buf |= u16(u16(value) << s->bi_valid);
        put_short(s, s->bi_buf);
        s->bi_buf = u16(u16(value) >> (buffer_bits - s->bi_valid));
        s->bi_valid += length - buffer_bits;
    } else {
        s->bi_buf |= u16(u16(value) << s->bi_valid);
        s->bi_valid += length;
    }
}

static inline void send_code(D* s, int c, const DeflateNode* tree) {
    send_bits(s, tree[c].fc, tree[c].dl);
}

static inline u8 d_code(unsigned dist) {
    return dist < 256 ? fixed_trees.dist_code[dist] : fixed_trees.dist_code[256 + (dist >> 7)];
}

static void bi_flush(D* s) {
    if (s->bi_valid == 16) {
        put_short(s, s->bi_buf);
        s->bi_buf = 0;
        s->bi_valid = 0;
    } else if (s->bi_valid >= 8) {
        put_byte(s, u8(s->bi_buf));
        s->bi_buf >>= 8;
        s->bi_valid -= 8;
    }
}

static void bi_windup(D* s) {
    if (s->bi_valid > 8)
        put_short(s, s->bi_buf);
    else if (s->bi_valid > 0)
        put_byte(s, u8(s->bi_buf));
    s->bi_buf = 0;
    s->bi_valid = 0;
}

static void init_block(D* s) {
    for (int n = 0; n < l_codes; n++)
        s->dyn_ltree[n].fc = 0;
    for (int n = 0; n < d_codes; n++)
        s->dyn_dtree[n].fc = 0;
    for (int n = 0; n < bl_codes; n++)
        s->bl_tree[n].fc = 0;

    s->dyn_ltree[end_block].fc = 1;
    s->opt_len = s->static_len = 0;
    s->sym_next = s->matches = 0;
}

static void tr_init(D* s) {
    s->l_desc.dyn_tree = s->dyn_ltree;
    s->l_desc.stat_desc = &static_l_desc;
    s->d_desc.dyn_tree = s->dyn_dtree;
    s->d_desc.stat_desc = &static_d_desc;
    s->bl_desc.dyn_tree = s->bl_tree;
    s->bl_desc.stat_desc = &static_bl_desc;

    s->bi_buf = 0;
    s->bi_valid = 0;
    init_block(s);
}

static constexpr int smallest = 1;

static inline bool smaller(const DeflateNode* tree, int n, int m, const u8* depth) {
    return tree[n].fc < tree[m].fc || (tree[n].fc == tree[m].fc && depth[n] <= depth[m]);
}

// Restores the heap property below k.
static void pqdownheap(D* s, const DeflateNode* tree, int k) {
    int v = s->heap[k];
    int j = k << 1;
    while (j <= s->heap_len) {
        if (j < s->heap_len && smaller(tree, s->heap[j + 1], s->heap[j], s->depth))
            j++;
        if (smaller(tree, v, s->heap[j], s->depth))
            break;
        s->heap[k] = s->heap[j];
        k = j;
        j <<= 1;
    }
    s->heap[k] = v;
}

// The optimal bit lengths, limited to max_length; opt_len and static_len.
static void gen_bitlen(D* s, DeflateTreeDesc* desc) {
    DeflateNode* tree = desc->dyn_tree;
    int max_code = desc->max_code;
    const DeflateNode* stree = desc->stat_desc->static_tree;
    const int* extra = desc->stat_desc->extra_bits;
    int base = desc->stat_desc->extra_base;
    int max_length = desc->stat_desc->max_length;
    int h, n, m, bits, xbits;
    u16 f;
    int overflow = 0;

    for (bits = 0; bits <= max_bits; bits++)
        s->bl_count[bits] = 0;

    tree[s->heap[s->heap_max]].dl = 0;

    for (h = s->heap_max + 1; h < heap_size; h++) {
        n = s->heap[h];
        bits = tree[tree[n].dl].dl + 1;
        if (bits > max_length)
            bits = max_length, overflow++;
        tree[n].dl = u16(bits);

        if (n > max_code)
            continue;

        s->bl_count[bits]++;
        xbits = 0;
        if (n >= base)
            xbits = extra[n - base];
        f = tree[n].fc;
        s->opt_len += u32(f) * unsigned(bits + xbits);
        if (stree)
            s->static_len += u32(f) * unsigned(stree[n].dl + xbits);
    }
    if (overflow == 0)
        return;

    do {
        bits = max_length - 1;
        while (s->bl_count[bits] == 0)
            bits--;
        s->bl_count[bits]--;
        s->bl_count[bits + 1] += 2;
        s->bl_count[max_length]--;
        overflow -= 2;
    } while (overflow > 0);

    for (bits = max_length; bits != 0; bits--) {
        n = s->bl_count[bits];
        while (n != 0) {
            m = s->heap[--h];
            if (m > max_code)
                continue;
            if (unsigned(tree[m].dl) != unsigned(bits)) {
                s->opt_len += (u32(bits) - tree[m].dl) * tree[m].fc;
                tree[m].dl = u16(bits);
            }
            n--;
        }
    }
}

// A Huffman tree for desc's frequencies: its lengths and its codes.
static void build_tree(D* s, DeflateTreeDesc* desc) {
    DeflateNode* tree = desc->dyn_tree;
    const DeflateNode* stree = desc->stat_desc->static_tree;
    int elems = desc->stat_desc->elems;
    int n, m;
    int max_code = -1;
    int node;

    s->heap_len = 0, s->heap_max = heap_size;

    for (n = 0; n < elems; n++) {
        if (tree[n].fc != 0) {
            s->heap[++(s->heap_len)] = max_code = n;
            s->depth[n] = 0;
        } else {
            tree[n].dl = 0;
        }
    }

    // At least two codes of non-zero frequency, so that one bit is sent.
    while (s->heap_len < 2) {
        node = s->heap[++(s->heap_len)] = (max_code < 2 ? ++max_code : 0);
        tree[node].fc = 1;
        s->depth[node] = 0;
        s->opt_len--;
        if (stree)
            s->static_len -= stree[node].dl;
    }
    desc->max_code = max_code;

    for (n = s->heap_len / 2; n >= 1; n--)
        pqdownheap(s, tree, n);

    node = elems;
    do {
        n = s->heap[smallest];
        s->heap[smallest] = s->heap[s->heap_len--];
        pqdownheap(s, tree, smallest);
        m = s->heap[smallest];

        s->heap[--(s->heap_max)] = n;
        s->heap[--(s->heap_max)] = m;

        tree[node].fc = u16(tree[n].fc + tree[m].fc);
        s->depth[node] = u8((s->depth[n] >= s->depth[m] ? s->depth[n] : s->depth[m]) + 1);
        tree[n].dl = tree[m].dl = u16(node);

        s->heap[smallest] = node++;
        pqdownheap(s, tree, smallest);
    } while (s->heap_len >= 2);

    s->heap[--(s->heap_max)] = s->heap[smallest];

    gen_bitlen(s, desc);
    gen_codes(tree, max_code, s->bl_count);
}

// Counts the bit-length codes a tree's lengths will need.
static void scan_tree(D* s, DeflateNode* tree, int max_code) {
    int prevlen = -1;
    int curlen;
    int nextlen = tree[0].dl;
    int count = 0;
    int max_count = 7;
    int min_count = 4;

    if (nextlen == 0)
        max_count = 138, min_count = 3;
    tree[max_code + 1].dl = u16(0xffff);

    for (int n = 0; n <= max_code; n++) {
        curlen = nextlen;
        nextlen = tree[n + 1].dl;
        if (++count < max_count && curlen == nextlen) {
            continue;
        } else if (count < min_count) {
            s->bl_tree[curlen].fc = u16(s->bl_tree[curlen].fc + count);
        } else if (curlen != 0) {
            if (curlen != prevlen)
                s->bl_tree[curlen].fc++;
            s->bl_tree[repeat_3_6].fc++;
        } else if (count <= 10) {
            s->bl_tree[zeros_3_10].fc++;
        } else {
            s->bl_tree[zeros_11_138].fc++;
        }
        count = 0;
        prevlen = curlen;
        if (nextlen == 0)
            max_count = 138, min_count = 3;
        else if (curlen == nextlen)
            max_count = 6, min_count = 3;
        else
            max_count = 7, min_count = 4;
    }
}

// Sends a tree's lengths in the bit-length code.
static void send_tree(D* s, const DeflateNode* tree, int max_code) {
    int prevlen = -1;
    int curlen;
    int nextlen = tree[0].dl;
    int count = 0;
    int max_count = 7;
    int min_count = 4;

    if (nextlen == 0)
        max_count = 138, min_count = 3;

    for (int n = 0; n <= max_code; n++) {
        curlen = nextlen;
        nextlen = tree[n + 1].dl;
        if (++count < max_count && curlen == nextlen) {
            continue;
        } else if (count < min_count) {
            do {
                send_code(s, curlen, s->bl_tree);
            } while (--count != 0);
        } else if (curlen != 0) {
            if (curlen != prevlen) {
                send_code(s, curlen, s->bl_tree);
                count--;
            }
            send_code(s, repeat_3_6, s->bl_tree);
            send_bits(s, count - 3, 2);
        } else if (count <= 10) {
            send_code(s, zeros_3_10, s->bl_tree);
            send_bits(s, count - 3, 3);
        } else {
            send_code(s, zeros_11_138, s->bl_tree);
            send_bits(s, count - 11, 7);
        }
        count = 0;
        prevlen = curlen;
        if (nextlen == 0)
            max_count = 138, min_count = 3;
        else if (curlen == nextlen)
            max_count = 6, min_count = 3;
        else
            max_count = 7, min_count = 4;
    }
}

// The bit-length tree; returns the index in bl_order of the last code sent.
static int build_bl_tree(D* s) {
    int max_blindex;

    scan_tree(s, s->dyn_ltree, s->l_desc.max_code);
    scan_tree(s, s->dyn_dtree, s->d_desc.max_code);
    build_tree(s, &s->bl_desc);

    // At least four bit-length codes are sent.
    for (max_blindex = bl_codes - 1; max_blindex >= 3; max_blindex--)
        if (s->bl_tree[bl_order[max_blindex]].dl != 0)
            break;
    s->opt_len += 3 * (u32(max_blindex) + 1) + 5 + 5 + 4;
    return max_blindex;
}

static void send_all_trees(D* s, int lcodes, int dcodes, int blcodes) {
    send_bits(s, lcodes - 257, 5);
    send_bits(s, dcodes - 1, 5);
    send_bits(s, blcodes - 4, 4);
    for (int rank = 0; rank < blcodes; rank++)
        send_bits(s, s->bl_tree[bl_order[rank]].dl, 3);
    send_tree(s, s->dyn_ltree, lcodes - 1);
    send_tree(s, s->dyn_dtree, dcodes - 1);
}

static void tr_stored_block(D* s, const u8* buf, u32 stored_len, int last) {
    send_bits(s, (stored_block << 1) + last, 3);
    bi_windup(s);
    put_short(s, u16(stored_len));
    put_short(s, u16(~stored_len));
    if (stored_len)
        __builtin_memcpy(s->pending_buf + s->pending, buf, stored_len);
    s->pending += stored_len;
}

static void tr_flush_bits(D* s) { bi_flush(s); }

static void tr_align(D* s) {
    send_bits(s, fixed_block << 1, 3);
    send_code(s, end_block, fixed_trees.ltree);
    bi_flush(s);
}

static void compress_block(D* s, const DeflateNode* ltree, const DeflateNode* dtree) {
    unsigned dist;
    int lc;
    unsigned sx = 0;
    unsigned code;
    int extra;

    if (s->sym_next != 0)
        do {
            dist = s->sym_buf[sx++] & 0xff;
            dist += unsigned(s->sym_buf[sx++] & 0xff) << 8;
            lc = s->sym_buf[sx++];
            if (dist == 0) {
                send_code(s, lc, ltree);
            } else {
                code = fixed_trees.length_code[lc];
                send_code(s, int(code) + literals + 1, ltree);
                extra = extra_length_bits[code];
                if (extra != 0) {
                    lc -= fixed_trees.base_length[code];
                    send_bits(s, lc, extra);
                }
                dist--;
                code = d_code(dist);
                send_code(s, int(code), dtree);
                extra = extra_distance_bits[code];
                if (extra != 0) {
                    dist -= unsigned(fixed_trees.base_dist[code]);
                    send_bits(s, int(dist), extra);
                }
            }
        } while (sx < s->sym_next);

    send_code(s, end_block, ltree);
}

// The current block, stored, fixed or dynamic, whichever is smallest.
static void tr_flush_block(D* s, const u8* buf, u32 stored_len, int last) {
    u32 opt_lenb, static_lenb;
    int max_blindex = 0;

    if (s->level > 0) {
        build_tree(s, &s->l_desc);
        build_tree(s, &s->d_desc);
        max_blindex = build_bl_tree(s);

        opt_lenb = (s->opt_len + 3 + 7) >> 3;
        static_lenb = (s->static_len + 3 + 7) >> 3;

        if (static_lenb <= opt_lenb || s->strategy == Strategy::fixed)
            opt_lenb = static_lenb;
    } else {
        opt_lenb = static_lenb = stored_len + 5;
    }

    if (stored_len + 4 <= opt_lenb && buf != nullptr) {
        tr_stored_block(s, buf, stored_len, last);
    } else if (static_lenb == opt_lenb) {
        send_bits(s, (fixed_block << 1) + last, 3);
        compress_block(s, fixed_trees.ltree, fixed_trees.dtree);
    } else {
        send_bits(s, (dynamic_block << 1) + last, 3);
        send_all_trees(s, s->l_desc.max_code + 1, s->d_desc.max_code + 1, max_blindex + 1);
        compress_block(s, s->dyn_ltree, s->dyn_dtree);
    }
    init_block(s);

    if (last)
        bi_windup(s);
}

static inline bool tally_lit(D* s, u8 c) {
    s->sym_buf[s->sym_next++] = 0;
    s->sym_buf[s->sym_next++] = 0;
    s->sym_buf[s->sym_next++] = c;
    s->dyn_ltree[c].fc++;
    return s->sym_next == s->sym_end;
}

static inline bool tally_dist(D* s, unsigned distance, unsigned length) {
    u8 len = u8(length);
    u16 dist = u16(distance);
    s->sym_buf[s->sym_next++] = u8(dist);
    s->sym_buf[s->sym_next++] = u8(dist >> 8);
    s->sym_buf[s->sym_next++] = len;
    dist--;
    s->dyn_ltree[fixed_trees.length_code[len] + literals + 1].fc++;
    s->dyn_dtree[d_code(dist)].fc++;
    return s->sym_next == s->sym_end;
}

// From deflate.c

static inline void update_hash(D* s, u32& h, u8 c) {
    h = ((h << s->hash_shift) ^ c) & s->hash_mask;
}

// Inserts the string at str into the hash; returns the previous head.
static inline u32 insert_string(D* s, u32 str) {
    update_hash(s, s->ins_h, s->window[str + (min_match - 1)]);
    u32 match_head = s->prev[str & s->w_mask] = s->head[s->ins_h];
    s->head[s->ins_h] = u16(str);
    return match_head;
}

static void clear_hash(D* s) {
    s->head[s->hash_size - 1] = nil;
    __builtin_memset(s->head, 0, (s->hash_size - 1) * sizeof(*s->head));
}

// Slides the hash down with the window.
static void slide_hash(D* s) {
    unsigned n, m;
    u16* p;
    u32 wsize = s->w_size;

    n = s->hash_size;
    p = &s->head[n];
    do {
        m = *--p;
        *p = u16(m >= wsize ? m - wsize : nil);
    } while (--n);
    n = wsize;
    p = &s->prev[n];
    do {
        m = *--p;
        *p = u16(m >= wsize ? m - wsize : nil);
    } while (--n);
}

// Reads input, updating the check and the count.
static unsigned read_buf(D* s, u8* buf, unsigned size) {
    unsigned len = s->avail_in;
    if (len > size)
        len = size;
    if (len == 0)
        return 0;

    s->avail_in -= len;
    __builtin_memcpy(buf, s->next_in, len);
    if (s->wrap == 1)
        s->adler = adler32({buf, len}, s->adler);
    else if (s->wrap == 2)
        s->adler = crc32({buf, len}, s->adler);
    s->next_in += len;
    s->total_in += len;
    return len;
}

// Fills the window when the lookahead runs short. On entry lookahead is under
// min_lookahead; on return strstart <= window_size - min_lookahead.
static void fill_window(D* s) {
    unsigned n;
    unsigned more;
    u32 wsize = s->w_size;

    do {
        more = unsigned(s->window_size - s->lookahead - s->strstart);

        if (s->strstart >= wsize + (s->w_size - min_lookahead)) {
            __builtin_memcpy(s->window, s->window + wsize, wsize - more);
            s->match_start -= wsize;
            s->strstart -= wsize;
            s->block_start -= i32(wsize);
            if (s->insert > s->strstart)
                s->insert = s->strstart;
            slide_hash(s);
            more += wsize;
        }
        if (s->avail_in == 0)
            break;

        n = read_buf(s, s->window + s->strstart + s->lookahead, more);
        s->lookahead += n;

        if (s->lookahead + s->insert >= u32(min_match)) {
            u32 str = s->strstart - s->insert;
            s->ins_h = s->window[str];
            update_hash(s, s->ins_h, s->window[str + 1]);
            while (s->insert) {
                update_hash(s, s->ins_h, s->window[str + min_match - 1]);
                s->prev[str & s->w_mask] = s->head[s->ins_h];
                s->head[s->ins_h] = u16(str);
                str++;
                s->insert--;
                if (s->lookahead + s->insert < u32(min_match))
                    break;
            }
        }
    } while (s->lookahead < min_lookahead && s->avail_in != 0);

    // Zero window_init bytes past the data, once, for the match routines' reads.
    if (s->high_water < s->window_size) {
        u32 curr = s->strstart + s->lookahead;
        u32 init;

        if (s->high_water < curr) {
            init = s->window_size - curr;
            if (init > window_init)
                init = window_init;
            __builtin_memset(s->window + curr, 0, init);
            s->high_water = curr + init;
        } else if (s->high_water < curr + window_init) {
            init = curr + window_init - s->high_water;
            if (init > s->window_size - s->high_water)
                init = s->window_size - s->high_water;
            __builtin_memset(s->window + s->high_water, 0, init);
            s->high_water += init;
        }
    }
}

static void reset_keep(D* s) {
    s->total_in = s->total_out = 0;

    s->pending = 0;
    s->pending_out = s->pending_buf;

    if (s->wrap < 0)
        s->wrap = -s->wrap;
    s->status = s->wrap == 2 ? gzip_state : init_state;
    s->adler = s->wrap == 2 ? 0 : 1;
    s->last_flush = -2;

    tr_init(s);
}

static void lm_init(D* s) {
    s->window_size = 2 * s->w_size;
    clear_hash(s);

    s->max_lazy_match = configuration[s->level].max_lazy;
    s->good_match = configuration[s->level].good_length;
    s->nice_match = configuration[s->level].nice_length;
    s->max_chain_length = configuration[s->level].max_chain;

    s->strstart = 0;
    s->block_start = 0;
    s->lookahead = 0;
    s->insert = 0;
    s->match_length = s->prev_length = min_match - 1;
    s->match_available = 0;
    s->ins_h = 0;
}

static void start(D* s) {
    reset_keep(s);
    lm_init(s);
}

static inline void put_short_msb(D* s, u32 b) {
    put_byte(s, u8(b >> 8));
    put_byte(s, u8(b & 0xff));
}

// Hands as much pending output to next_out as fits.
static void flush_pending(D* s) {
    tr_flush_bits(s);
    unsigned len = s->pending > s->avail_out ? s->avail_out : s->pending;
    if (len == 0)
        return;

    __builtin_memcpy(s->next_out, s->pending_out, len);
    s->next_out += len;
    s->pending_out += len;
    s->total_out += len;
    s->avail_out -= len;
    s->pending -= len;
    if (s->pending == 0)
        s->pending_out = s->pending_buf;
}

// The longest match at strstart along the chain from cur_match, longer than
// prev_length; sets match_start. Never more than the lookahead.
static u32 longest_match(D* s, u32 cur_match) {
    unsigned chain_length = s->max_chain_length;
    u8* scan = s->window + s->strstart;
    u8* match;
    int len;
    int best_len = int(s->prev_length);
    int nice_match = s->nice_match;
    u32 max_dist = s->w_size - min_lookahead;
    u32 limit = s->strstart > max_dist ? s->strstart - max_dist : nil;
    u16* prev = s->prev;
    u32 wmask = s->w_mask;
    u8* strend = s->window + s->strstart + max_match;
    u8 scan_end1 = scan[best_len - 1];
    u8 scan_end = scan[best_len];

    if (s->prev_length >= s->good_match)
        chain_length >>= 2;
    if (u32(nice_match) > s->lookahead)
        nice_match = int(s->lookahead);

    do {
        match = s->window + cur_match;

        if (match[best_len] != scan_end || match[best_len - 1] != scan_end1 || *match != *scan ||
            *++match != scan[1])
            continue;

        scan += 2, match++;

        do {
        } while (*++scan == *++match && *++scan == *++match && *++scan == *++match &&
                 *++scan == *++match && *++scan == *++match && *++scan == *++match &&
                 *++scan == *++match && *++scan == *++match && scan < strend);

        len = max_match - int(strend - scan);
        scan = strend - max_match;

        if (len > best_len) {
            s->match_start = cur_match;
            best_len = len;
            if (len >= nice_match)
                break;
            scan_end1 = scan[best_len - 1];
            scan_end = scan[best_len];
        }
    } while ((cur_match = prev[cur_match & wmask]) > limit && --chain_length != 0);

    if (u32(best_len) <= s->lookahead)
        return u32(best_len);
    return s->lookahead;
}

#define FLUSH_BLOCK_ONLY(s, last)                                                                  \
    do {                                                                                           \
        tr_flush_block(s,                                                                          \
                       (s)->block_start >= 0 ? &(s)->window[unsigned((s)->block_start)] : nullptr, \
                       u32(i32((s)->strstart) - (s)->block_start), (last));                        \
        (s)->block_start = i32((s)->strstart);                                                     \
        flush_pending(s);                                                                          \
    } while (0)

#define FLUSH_BLOCK(s, last)                                                    \
    do {                                                                        \
        FLUSH_BLOCK_ONLY(s, last);                                              \
        if ((s)->avail_out == 0)                                                \
            return (last) ? BlockState::finish_started : BlockState::need_more; \
    } while (0)

// Level 0: stored blocks, copied straight from next_in to next_out where the
// buffers allow. s->matches counts the hash slides owed if the level changes.
static BlockState deflate_stored(D* s, Flush flush) {
    unsigned min_block = core::min<u32>(s->pending_buf_size - 5, s->w_size);
    int last = 0;
    unsigned len, left, have;
    unsigned used = s->avail_in;
    do {
        len = max_stored;
        have = (unsigned(s->bi_valid) + 42) >> 3;
        if (s->avail_out < have)
            break;
        have = s->avail_out - have;
        left = unsigned(i32(s->strstart) - s->block_start);
        if (len > left + s->avail_in)
            len = left + s->avail_in;
        if (len > have)
            len = have;

        if (len < min_block && ((len == 0 && flush != Flush::finish) || flush == Flush::none ||
                                len != left + s->avail_in))
            break;

        last = flush == Flush::finish && len == left + s->avail_in ? 1 : 0;
        tr_stored_block(s, nullptr, 0, last);

        s->pending_buf[s->pending - 4] = u8(len);
        s->pending_buf[s->pending - 3] = u8(len >> 8);
        s->pending_buf[s->pending - 2] = u8(~len);
        s->pending_buf[s->pending - 1] = u8(~len >> 8);

        flush_pending(s);

        if (left) {
            if (left > len)
                left = len;
            __builtin_memcpy(s->next_out, s->window + s->block_start, left);
            s->next_out += left;
            s->avail_out -= left;
            s->total_out += left;
            s->block_start += i32(left);
            len -= left;
        }

        if (len) {
            read_buf(s, s->next_out, len);
            s->next_out += len;
            s->avail_out -= len;
            s->total_out += len;
        }
    } while (last == 0);

    used -= s->avail_in;
    if (used) {
        if (used >= s->w_size) {
            s->matches = 2;
            __builtin_memcpy(s->window, s->next_in - s->w_size, s->w_size);
            s->strstart = s->w_size;
            s->insert = s->strstart;
        } else {
            if (s->window_size - s->strstart <= used) {
                s->strstart -= s->w_size;
                __builtin_memcpy(s->window, s->window + s->w_size, s->strstart);
                if (s->matches < 2)
                    s->matches++;
                if (s->insert > s->strstart)
                    s->insert = s->strstart;
            }
            __builtin_memcpy(s->window + s->strstart, s->next_in - used, used);
            s->strstart += used;
            s->insert += core::min<u32>(used, s->w_size - s->insert);
        }
        s->block_start = i32(s->strstart);
    }
    if (s->high_water < s->strstart)
        s->high_water = s->strstart;

    if (last)
        return BlockState::finish_done;

    if (flush != Flush::none && flush != Flush::finish && s->avail_in == 0 &&
        i32(s->strstart) == s->block_start)
        return BlockState::block_done;

    have = s->window_size - s->strstart;
    if (s->avail_in > have && s->block_start >= i32(s->w_size)) {
        s->block_start -= i32(s->w_size);
        s->strstart -= s->w_size;
        __builtin_memcpy(s->window, s->window + s->w_size, s->strstart);
        if (s->matches < 2)
            s->matches++;
        have += s->w_size;
        if (s->insert > s->strstart)
            s->insert = s->strstart;
    }
    if (have > s->avail_in)
        have = s->avail_in;
    if (have) {
        read_buf(s, s->window + s->strstart, have);
        s->strstart += have;
        s->insert += core::min<u32>(have, s->w_size - s->insert);
    }
    if (s->high_water < s->strstart)
        s->high_water = s->strstart;

    have = (unsigned(s->bi_valid) + 42) >> 3;
    have = core::min<u32>(s->pending_buf_size - have, max_stored);
    min_block = core::min<u32>(have, s->w_size);
    left = unsigned(i32(s->strstart) - s->block_start);
    if (left >= min_block || ((left || flush == Flush::finish) && flush != Flush::none &&
                              s->avail_in == 0 && left <= have)) {
        len = core::min<u32>(left, have);
        last = flush == Flush::finish && s->avail_in == 0 && len == left ? 1 : 0;
        tr_stored_block(s, s->window + s->block_start, len, last);
        s->block_start += i32(len);
        flush_pending(s);
    }

    return last ? BlockState::finish_started : BlockState::need_more;
}

// Levels 1..3: no lazy evaluation, and short matches alone go into the hash.
static BlockState deflate_fast(D* s, Flush flush) {
    u32 hash_head;
    bool bflush;

    for (;;) {
        if (s->lookahead < min_lookahead) {
            fill_window(s);
            if (s->lookahead < min_lookahead && flush == Flush::none)
                return BlockState::need_more;
            if (s->lookahead == 0)
                break;
        }

        hash_head = nil;
        if (s->lookahead >= u32(min_match))
            hash_head = insert_string(s, s->strstart);

        if (hash_head != nil && s->strstart - hash_head <= s->w_size - min_lookahead)
            s->match_length = longest_match(s, hash_head);
        if (s->match_length >= u32(min_match)) {
            bflush = tally_dist(s, s->strstart - s->match_start, s->match_length - min_match);

            s->lookahead -= s->match_length;

            if (s->match_length <= s->max_lazy_match && s->lookahead >= u32(min_match)) {
                s->match_length--;
                do {
                    s->strstart++;
                    insert_string(s, s->strstart);
                } while (--s->match_length != 0);
                s->strstart++;
            } else {
                s->strstart += s->match_length;
                s->match_length = 0;
                s->ins_h = s->window[s->strstart];
                update_hash(s, s->ins_h, s->window[s->strstart + 1]);
            }
        } else {
            bflush = tally_lit(s, s->window[s->strstart]);
            s->lookahead--;
            s->strstart++;
        }
        if (bflush)
            FLUSH_BLOCK(s, 0);
    }
    s->insert = s->strstart < u32(min_match - 1) ? s->strstart : min_match - 1;
    if (flush == Flush::finish) {
        FLUSH_BLOCK(s, 1);
        return BlockState::finish_done;
    }
    if (s->sym_next)
        FLUSH_BLOCK(s, 0);
    return BlockState::block_done;
}

// Levels 4..9: a match is taken only if the next position has no better one.
static BlockState deflate_slow(D* s, Flush flush) {
    u32 hash_head;
    bool bflush;

    for (;;) {
        if (s->lookahead < min_lookahead) {
            fill_window(s);
            if (s->lookahead < min_lookahead && flush == Flush::none)
                return BlockState::need_more;
            if (s->lookahead == 0)
                break;
        }

        hash_head = nil;
        if (s->lookahead >= u32(min_match))
            hash_head = insert_string(s, s->strstart);

        s->prev_length = s->match_length, s->prev_match = s->match_start;
        s->match_length = min_match - 1;

        if (hash_head != nil && s->prev_length < s->max_lazy_match &&
            s->strstart - hash_head <= s->w_size - min_lookahead) {
            s->match_length = longest_match(s, hash_head);

            if (s->match_length <= 5 &&
                (s->strategy == Strategy::filtered ||
                 (s->match_length == u32(min_match) && s->strstart - s->match_start > too_far)))
                s->match_length = min_match - 1;
        }

        if (s->prev_length >= u32(min_match) && s->match_length <= s->prev_length) {
            u32 max_insert = s->strstart + s->lookahead - min_match;

            bflush = tally_dist(s, s->strstart - 1 - s->prev_match, s->prev_length - min_match);

            s->lookahead -= s->prev_length - 1;
            s->prev_length -= 2;
            do {
                if (++s->strstart <= max_insert)
                    insert_string(s, s->strstart);
            } while (--s->prev_length != 0);
            s->match_available = 0;
            s->match_length = min_match - 1;
            s->strstart++;

            if (bflush)
                FLUSH_BLOCK(s, 0);

        } else if (s->match_available) {
            bflush = tally_lit(s, s->window[s->strstart - 1]);
            if (bflush)
                FLUSH_BLOCK_ONLY(s, 0);
            s->strstart++;
            s->lookahead--;
            if (s->avail_out == 0)
                return BlockState::need_more;
        } else {
            s->match_available = 1;
            s->strstart++;
            s->lookahead--;
        }
    }
    if (s->match_available) {
        tally_lit(s, s->window[s->strstart - 1]);
        s->match_available = 0;
    }
    s->insert = s->strstart < u32(min_match - 1) ? s->strstart : min_match - 1;
    if (flush == Flush::finish) {
        FLUSH_BLOCK(s, 1);
        return BlockState::finish_done;
    }
    if (s->sym_next)
        FLUSH_BLOCK(s, 0);
    return BlockState::block_done;
}

// Rle: runs of one byte, matched at distance one; no hash.
static BlockState deflate_rle(D* s, Flush flush) {
    bool bflush;
    u32 prev;
    u8 *scan, *strend;

    for (;;) {
        if (s->lookahead <= u32(max_match)) {
            fill_window(s);
            if (s->lookahead <= u32(max_match) && flush == Flush::none)
                return BlockState::need_more;
            if (s->lookahead == 0)
                break;
        }

        s->match_length = 0;
        if (s->lookahead >= u32(min_match) && s->strstart > 0) {
            scan = s->window + s->strstart - 1;
            prev = *scan;
            if (prev == *++scan && prev == *++scan && prev == *++scan) {
                strend = s->window + s->strstart + max_match;
                do {
                } while (prev == *++scan && prev == *++scan && prev == *++scan && prev == *++scan &&
                         prev == *++scan && prev == *++scan && prev == *++scan && prev == *++scan &&
                         scan < strend);
                s->match_length = max_match - u32(strend - scan);
                if (s->match_length > s->lookahead)
                    s->match_length = s->lookahead;
            }
        }

        if (s->match_length >= u32(min_match)) {
            bflush = tally_dist(s, 1, s->match_length - min_match);
            s->lookahead -= s->match_length;
            s->strstart += s->match_length;
            s->match_length = 0;
        } else {
            bflush = tally_lit(s, s->window[s->strstart]);
            s->lookahead--;
            s->strstart++;
        }
        if (bflush)
            FLUSH_BLOCK(s, 0);
    }
    s->insert = 0;
    if (flush == Flush::finish) {
        FLUSH_BLOCK(s, 1);
        return BlockState::finish_done;
    }
    if (s->sym_next)
        FLUSH_BLOCK(s, 0);
    return BlockState::block_done;
}

// Huffman only: literals and no matches; no hash.
static BlockState deflate_huff(D* s, Flush flush) {
    bool bflush;

    for (;;) {
        if (s->lookahead == 0) {
            fill_window(s);
            if (s->lookahead == 0) {
                if (flush == Flush::none)
                    return BlockState::need_more;
                break;
            }
        }

        s->match_length = 0;
        bflush = tally_lit(s, s->window[s->strstart]);
        s->lookahead--;
        s->strstart++;
        if (bflush)
            FLUSH_BLOCK(s, 0);
    }
    s->insert = 0;
    if (flush == Flush::finish) {
        FLUSH_BLOCK(s, 1);
        return BlockState::finish_done;
    }
    if (s->sym_next)
        FLUSH_BLOCK(s, 0);
    return BlockState::block_done;
}

#undef FLUSH_BLOCK
#undef FLUSH_BLOCK_ONLY

static BlockState run_func(D* s, Func f, Flush flush) {
    switch (f) {
    case Func::stored:
        return deflate_stored(s, flush);
    case Func::fast:
        return deflate_fast(s, flush);
    case Func::slow:
        break;
    }
    return deflate_slow(s, flush);
}

static Status deflate_run(D* s, Flush flush) {
    if (s->avail_out == 0)
        return Status::stuck;

    int old_flush = s->last_flush;
    s->last_flush = static_cast<int>(flush);

    if (s->pending != 0) {
        flush_pending(s);
        if (s->avail_out == 0) {
            // Called again with more room and perhaps nothing else: not an error.
            s->last_flush = -1;
            return Status::ok;
        }
    } else if (s->avail_in == 0 && static_cast<int>(flush) <= old_flush && flush != Flush::finish) {
        return Status::stuck;
    }

    if (s->status == finish_state && s->avail_in != 0)
        return Status::stuck;

    if (s->status == init_state && s->wrap == 0)
        s->status = busy_state;
    if (s->status == init_state) {
        u32 header = (deflate_method + ((s->w_bits - 8) << 4)) << 8;
        u32 level_flags;

        if (s->strategy >= Strategy::huffman || s->level < 2)
            level_flags = 0;
        else if (s->level < 6)
            level_flags = 1;
        else if (s->level == 6)
            level_flags = 2;
        else
            level_flags = 3;
        header |= (level_flags << 6);
        if (s->strstart != 0)
            header |= preset_dictionary;
        header += 31 - (header % 31);

        put_short_msb(s, header);

        if (s->strstart != 0) {
            put_short_msb(s, s->adler >> 16);
            put_short_msb(s, s->adler & 0xffff);
        }
        s->adler = 1;
        s->status = busy_state;

        flush_pending(s);
        if (s->pending != 0) {
            s->last_flush = -1;
            return Status::ok;
        }
    }
    if (s->status == gzip_state) {
        s->adler = 0;
        put_byte(s, 31);
        put_byte(s, 139);
        put_byte(s, 8);
        put_byte(s, 0);
        put_byte(s, 0);
        put_byte(s, 0);
        put_byte(s, 0);
        put_byte(s, 0);
        put_byte(s, s->level == 9 ? 2 : (s->strategy >= Strategy::huffman || s->level < 2 ? 4 : 0));
        put_byte(s, unix_system);
        s->status = busy_state;

        flush_pending(s);
        if (s->pending != 0) {
            s->last_flush = -1;
            return Status::ok;
        }
    }

    if (s->avail_in != 0 || s->lookahead != 0 ||
        (flush != Flush::none && s->status != finish_state)) {
        BlockState bstate = s->level == 0                      ? deflate_stored(s, flush)
                            : s->strategy == Strategy::huffman ? deflate_huff(s, flush)
                            : s->strategy == Strategy::run_lengths
                                ? deflate_rle(s, flush)
                                : run_func(s, configuration[s->level].func, flush);

        if (bstate == BlockState::finish_started || bstate == BlockState::finish_done)
            s->status = finish_state;
        if (bstate == BlockState::need_more || bstate == BlockState::finish_started) {
            if (s->avail_out == 0)
                s->last_flush = -1;
            return Status::ok;
        }
        if (bstate == BlockState::block_done) {
            if (flush == Flush::partial) {
                tr_align(s);
            } else {
                tr_stored_block(s, nullptr, 0, 0);
                if (flush == Flush::full) {
                    clear_hash(s);
                    if (s->lookahead == 0) {
                        s->strstart = 0;
                        s->block_start = 0;
                        s->insert = 0;
                    }
                }
            }
            flush_pending(s);
            if (s->avail_out == 0) {
                s->last_flush = -1;
                return Status::ok;
            }
        }
    }

    if (flush != Flush::finish)
        return Status::ok;
    if (s->wrap <= 0)
        return Status::end;

    if (s->wrap == 2) {
        put_byte(s, s->adler & 0xff);
        put_byte(s, (s->adler >> 8) & 0xff);
        put_byte(s, (s->adler >> 16) & 0xff);
        put_byte(s, (s->adler >> 24) & 0xff);
        put_byte(s, u32(s->total_in) & 0xff);
        put_byte(s, (u32(s->total_in) >> 8) & 0xff);
        put_byte(s, (u32(s->total_in) >> 16) & 0xff);
        put_byte(s, (u32(s->total_in) >> 24) & 0xff);
    } else {
        put_short_msb(s, s->adler >> 16);
        put_short_msb(s, s->adler & 0xffff);
    }
    flush_pending(s);
    if (s->wrap > 0)
        s->wrap = -s->wrap;  // the trailer only once
    return s->pending != 0 ? Status::ok : Status::end;
}

Deflater::Deflater(const DeflateOptions& options, Location at)
    : state_(alloc::Box<DeflateState>::make()) {
    core::check(options.format != Format::automatic, "choose a format for compressing", at);
    core::check(options.level >= 0 && options.level <= 9, "the level must be from 0 to 9", at);
    core::check(options.window_bits >= 9 && options.window_bits <= 15,
                "window_bits must be from 9 to 15", at);
    core::check(options.memory_level >= 1 && options.memory_level <= max_mem_level,
                "memory_level must be from 1 to 9", at);

    D* s = &*state_;
    s->wrap = options.format == Format::raw ? 0 : options.format == Format::zlib ? 1 : 2;
    s->w_bits = static_cast<u32>(options.window_bits);
    s->w_size = 1U << s->w_bits;
    s->w_mask = s->w_size - 1;

    s->hash_bits = static_cast<u32>(options.memory_level) + 7;
    s->hash_size = 1U << s->hash_bits;
    s->hash_mask = s->hash_size - 1;
    s->hash_shift = (s->hash_bits + min_match - 1) / min_match;

    // The symbols are in the same memory as the output: each has 3 bytes and becomes at most 31
    // bits, so what is written never reaches what is still to be read.
    s->lit_bufsize = 1U << (options.memory_level + 6);
    s->pending_buf_size = s->lit_bufsize * 4;
    s->sym_end = (s->lit_bufsize - 1) * 3;

    s->window_memory = Vec<u8>::filled(s->w_size * 2, 0);
    s->prev_memory = Vec<u16>::filled(s->w_size, 0);
    s->head_memory = Vec<u16>::filled(s->hash_size, 0);
    s->pending_memory = Vec<u8>::filled(s->pending_buf_size, 0);
    s->window = s->window_memory.data();
    s->prev = s->prev_memory.data();
    s->head = s->head_memory.data();
    s->pending_buf = s->pending_memory.data();
    s->sym_buf = s->pending_buf + s->lit_bufsize;

    s->level = options.level;
    s->strategy = options.strategy;
    start(s);
}

Deflater::Deflater(Deflater&& other) = default;
Deflater& Deflater::operator=(Deflater&& other) = default;
Deflater::~Deflater() = default;

Status Deflater::step(Span<const u8>& input, Span<u8>& output, Flush flush, Location at) {
    D* s = &*state_;
    core::check(s->status != finish_state || flush == Flush::finish,
                "the compressed data are already finished", at);
    for (;;) {
        // The state counts with 32 bits, so give it a part if there is more.
        u32 in_size = static_cast<u32>(core::min(input.size(), most_per_step));
        u32 out_size = static_cast<u32>(core::min(output.size(), most_per_step));
        s->next_in = input.data();
        s->avail_in = in_size;
        s->next_out = output.data();
        s->avail_out = out_size;
        Status status = deflate_run(s, in_size == input.size() ? flush : Flush::none);
        input = input.slice_from(in_size - s->avail_in);
        output = output.slice_from(out_size - s->avail_out);
        bool has_more = (s->avail_in == 0 && in_size > 0 && !input.is_empty()) ||
                        (s->avail_out == 0 && !output.is_empty());
        if (status != Status::ok || !has_more)
            return status;
    }
}

void Deflater::reset() { start(&*state_); }

void Deflater::set_dictionary(Span<const u8> dictionary, Location at) {
    D* s = &*state_;
    int wrap = s->wrap;
    core::check(wrap != 2, "the format gzip has no dictionaries", at);
    core::check(s->status == init_state && s->strstart == 0 && s->lookahead == 0,
                "a dictionary must be set before the first step", at);
    if (wrap == 1)
        s->adler = adler32(dictionary, s->adler);
    s->wrap = 0;  // the checksum of the data does not include it

    if (dictionary.size() > s->w_size)
        dictionary = dictionary.slice_from(dictionary.size() - s->w_size);
    s->next_in = dictionary.data();
    s->avail_in = static_cast<u32>(dictionary.size());
    fill_window(s);
    while (s->lookahead >= u32(min_match)) {
        u32 str = s->strstart;
        u32 n = s->lookahead - (min_match - 1);
        do {
            update_hash(s, s->ins_h, s->window[str + min_match - 1]);
            s->prev[str & s->w_mask] = s->head[s->ins_h];
            s->head[s->ins_h] = u16(str);
            str++;
        } while (--n);
        s->strstart = str;
        s->lookahead = min_match - 1;
        fill_window(s);
    }
    s->strstart += s->lookahead;
    s->block_start = i32(s->strstart);
    s->insert = s->lookahead;
    s->lookahead = 0;
    s->match_length = s->prev_length = min_match - 1;
    s->match_available = 0;
    s->total_in = 0;
    s->wrap = wrap;
}

usize Deflater::bound(usize size) const {
    const D& s = *state_;
    usize wrapper = s.wrap == 0 ? 0 : s.wrap == 1 || s.wrap == -1 ? 10 : 18;
    usize extra;
    if (s.w_bits == 15 && s.hash_bits == 15)
        extra = (size >> 12) + (size >> 14) + (size >> 25) + 7;
    else if (s.w_bits <= s.hash_bits && s.level > 0)
        extra = (size >> 3) + (size >> 8) + (size >> 9) + 4;  // literals of 9 bits
    else
        extra = (size >> 5) + (size >> 7) + (size >> 11) + 7;  // stored blocks of 127 bytes
    core::check(size <= core::max_of<usize> - extra - wrapper, "the size is too large");
    return size + extra + wrapper;
}

u64 Deflater::total_in() const { return state_->total_in; }
u64 Deflater::total_out() const { return state_->total_out; }

Vec<u8> compress(Span<const u8> data, const DeflateOptions& options, Location at) {
    Deflater deflater(options, at);
    Vec<u8> result;
    auto part = Vec<u8>::filled(65536, 0);
    for (;;) {
        Span<u8> output = part;
        Status status = deflater.step(data, output, Flush::finish);
        result.append(part.slice(0, part.size() - output.size()));
        if (status == Status::end)
            return result;
    }
}

}  // namespace zlib
