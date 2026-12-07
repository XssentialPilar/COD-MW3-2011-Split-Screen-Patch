#pragma once
#include <stdint.h>
#include <stddef.h>

// Freestanding memory helpers for -nostdlib Win32 XP-11 builds.
extern "C" {
inline void* __cdecl mw3_memcpy(void* dst, const void* src, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    while (n--) *d++ = *s++;
    return dst;
}
inline void* __cdecl mw3_memset(void* dst, int v, size_t n) {
    unsigned char* d = (unsigned char*)dst;
    unsigned char b = (unsigned char)v;
    while (n--) *d++ = b;
    return dst;
}
}

inline bool mem_eq(const void* a, const void* b, size_t n) {
    const uint8_t* x = (const uint8_t*)a;
    const uint8_t* y = (const uint8_t*)b;
    for (size_t i = 0; i < n; ++i) {
        if (x[i] != y[i]) return false;
    }
    return true;
}

// ============================================================================
// Freestanding SHA-256 (zero CRT dependencies)
// ============================================================================
struct Sha256Ctx {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    uint32_t datalen;
};

inline uint32_t sha_rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

inline void sha256_transform(Sha256Ctx* ctx, const uint8_t data[64]) {
    static const uint32_t k[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t m[64];
    for (int i = 0, j = 0; i < 16; ++i, j += 4) {
        m[i] = ((uint32_t)data[j] << 24) | ((uint32_t)data[j + 1] << 16) |
               ((uint32_t)data[j + 2] << 8) | ((uint32_t)data[j + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        uint32_t s0 = sha_rotr(m[i - 15], 7) ^ sha_rotr(m[i - 15], 18) ^ (m[i - 15] >> 3);
        uint32_t s1 = sha_rotr(m[i - 2], 17) ^ sha_rotr(m[i - 2], 19) ^ (m[i - 2] >> 10);
        m[i] = m[i - 16] + s0 + m[i - 7] + s1;
    }
    uint32_t a = ctx->state[0], b = ctx->state[1], c = ctx->state[2], d = ctx->state[3];
    uint32_t e = ctx->state[4], f = ctx->state[5], g = ctx->state[6], h = ctx->state[7];
    for (int i = 0; i < 64; ++i) {
        uint32_t S1 = sha_rotr(e, 6) ^ sha_rotr(e, 11) ^ sha_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k[i] + m[i];
        uint32_t S0 = sha_rotr(a, 2) ^ sha_rotr(a, 13) ^ sha_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

inline void sha256_init(Sha256Ctx* ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
}

inline void sha256_update(Sha256Ctx* ctx, const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen++] = data[i];
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

inline void sha256_final(Sha256Ctx* ctx, uint8_t hash[32]) {
    uint32_t i = ctx->datalen;
    if (ctx->datalen < 56) {
        ctx->data[i++] = 0x80;
        while (i < 56) ctx->data[i++] = 0x00;
    } else {
        ctx->data[i++] = 0x80;
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        mw3_memset(ctx->data, 0, 56);
    }
    ctx->bitlen += (uint64_t)ctx->datalen * 8u;
    for (int j = 0; j < 8; ++j) {
        ctx->data[63 - j] = (uint8_t)(ctx->bitlen >> (j * 8));
    }
    sha256_transform(ctx, ctx->data);
    for (int j = 0; j < 8; ++j) {
        hash[j * 4 + 0] = (uint8_t)(ctx->state[j] >> 24);
        hash[j * 4 + 1] = (uint8_t)(ctx->state[j] >> 16);
        hash[j * 4 + 2] = (uint8_t)(ctx->state[j] >> 8);
        hash[j * 4 + 3] = (uint8_t)(ctx->state[j]);
    }
}

inline void sha256_compute(const uint8_t* data, size_t len, uint8_t out[32]) {
    Sha256Ctx ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, data, len);
    sha256_final(&ctx, out);
}

// ============================================================================
// Freestanding RFC 1951 raw DEFLATE decompressor (zero CRT dependencies)
// ============================================================================
struct InflateHuff {
    uint16_t count[16];
    uint16_t symbol[288];
};

struct InflateState {
    const uint8_t* src;
    size_t src_len;
    size_t src_pos;
    uint32_t bitbuf;
    int bitcnt;
    uint8_t* dst;
    size_t dst_cap;
    size_t dst_pos;
    bool error;
};

inline uint32_t inf_bits(InflateState* s, int n) {
    while (s->bitcnt < n) {
        if (s->src_pos >= s->src_len) {
            s->error = true;
            return 0;
        }
        s->bitbuf |= ((uint32_t)s->src[s->src_pos++]) << s->bitcnt;
        s->bitcnt += 8;
    }
    uint32_t v = s->bitbuf & ((1u << n) - 1u);
    s->bitbuf >>= n;
    s->bitcnt -= n;
    return v;
}

inline bool inf_build_huff(InflateHuff* h, const uint8_t* lengths, int num) {
    uint16_t offs[16];
    for (int i = 0; i < 16; ++i) h->count[i] = 0;
    for (int i = 0; i < num; ++i) {
        if (lengths[i] > 15) return false;
        h->count[lengths[i]]++;
    }
    h->count[0] = 0;
    uint16_t total = 0;
    for (int i = 1; i < 16; ++i) {
        offs[i] = total;
        total = (uint16_t)(total + h->count[i]);
    }
    for (int i = 0; i < num; ++i) {
        if (lengths[i]) {
            h->symbol[offs[lengths[i]]++] = (uint16_t)i;
        }
    }
    return true;
}

inline int inf_decode(InflateState* s, const InflateHuff* h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
        code |= (int)inf_bits(s, 1);
        if (s->error) return -1;
        int count = h->count[len];
        if (code - count < first) {
            return h->symbol[index + (code - first)];
        }
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    s->error = true;
    return -1;
}

inline bool inf_codes(InflateState* s, const InflateHuff* lencode, const InflateHuff* distcode) {
    static const uint16_t lens[29] = {
        3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
    };
    static const uint8_t lext[29] = {
        0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
    };
    static const uint16_t dists[30] = {
        1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
        1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
    };
    static const uint8_t dext[30] = {
        0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
    };
    for (;;) {
        int sym = inf_decode(s, lencode);
        if (sym < 0 || s->error) return false;
        if (sym < 256) {
            if (s->dst_pos >= s->dst_cap) return false;
            s->dst[s->dst_pos++] = (uint8_t)sym;
        } else if (sym == 256) {
            return true;
        } else {
            sym -= 257;
            if (sym >= 29) return false;
            uint32_t length = lens[sym] + inf_bits(s, lext[sym]);
            int dsym = inf_decode(s, distcode);
            if (dsym < 0 || dsym >= 30 || s->error) return false;
            uint32_t dist = dists[dsym] + inf_bits(s, dext[dsym]);
            if (s->error || dist == 0 || dist > s->dst_pos || s->dst_pos + length > s->dst_cap) {
                return false;
            }
            while (length--) {
                s->dst[s->dst_pos] = s->dst[s->dst_pos - dist];
                s->dst_pos++;
            }
        }
    }
}

inline bool inflate_raw(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_cap, size_t* out_len) {
    InflateState s;
    s.src = src; s.src_len = src_len; s.src_pos = 0;
    s.bitbuf = 0; s.bitcnt = 0;
    s.dst = dst; s.dst_cap = dst_cap; s.dst_pos = 0;
    s.error = false;

    uint32_t last = 0;
    do {
        last = inf_bits(&s, 1);
        uint32_t type = inf_bits(&s, 2);
        if (s.error) return false;
        if (type == 0) {
            // Stored block
            s.bitbuf = 0;
            s.bitcnt = 0;
            if (s.src_pos + 4 > s.src_len) return false;
            uint16_t len = (uint16_t)(s.src[s.src_pos] | (s.src[s.src_pos + 1] << 8));
            uint16_t nlen = (uint16_t)(s.src[s.src_pos + 2] | (s.src[s.src_pos + 3] << 8));
            s.src_pos += 4;
            if ((uint16_t)~len != nlen) return false;
            if (s.src_pos + len > s.src_len || s.dst_pos + len > s.dst_cap) return false;
            mw3_memcpy(s.dst + s.dst_pos, s.src + s.src_pos, len);
            s.src_pos += len;
            s.dst_pos += len;
        } else if (type == 1) {
            // Fixed Huffman
            uint8_t ll[288], dl[30];
            for (int i = 0; i < 144; ++i) ll[i] = 8;
            for (int i = 144; i < 256; ++i) ll[i] = 9;
            for (int i = 256; i < 280; ++i) ll[i] = 7;
            for (int i = 280; i < 288; ++i) ll[i] = 8;
            for (int i = 0; i < 30; ++i) dl[i] = 5;
            InflateHuff lh, dh;
            inf_build_huff(&lh, ll, 288);
            inf_build_huff(&dh, dl, 30);
            if (!inf_codes(&s, &lh, &dh)) return false;
        } else if (type == 2) {
            // Dynamic Huffman
            static const uint8_t order[19] = {
                16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
            };
            int nlen = (int)inf_bits(&s, 5) + 257;
            int ndist = (int)inf_bits(&s, 5) + 1;
            int ncode = (int)inf_bits(&s, 4) + 4;
            if (s.error || nlen > 286 || ndist > 30) return false;
            uint8_t clens[19];
            for (int i = 0; i < 19; ++i) clens[i] = 0;
            for (int i = 0; i < ncode; ++i) clens[order[i]] = (uint8_t)inf_bits(&s, 3);
            if (s.error) return false;
            InflateHuff ch;
            if (!inf_build_huff(&ch, clens, 19)) return false;

            uint8_t lengths[316];
            int idx = 0;
            int total = nlen + ndist;
            while (idx < total) {
                int sym = inf_decode(&s, &ch);
                if (sym < 0 || s.error) return false;
                if (sym < 16) {
                    lengths[idx++] = (uint8_t)sym;
                } else {
                    uint8_t rep_val = 0;
                    int rep_len = 0;
                    if (sym == 16) {
                        if (idx == 0) return false;
                        rep_val = lengths[idx - 1];
                        rep_len = 3 + (int)inf_bits(&s, 2);
                    } else if (sym == 17) {
                        rep_len = 3 + (int)inf_bits(&s, 3);
                    } else {
                        rep_len = 11 + (int)inf_bits(&s, 7);
                    }
                    if (s.error || idx + rep_len > total) return false;
                    while (rep_len--) lengths[idx++] = rep_val;
                }
            }
            InflateHuff lh, dh;
            if (!inf_build_huff(&lh, lengths, nlen)) return false;
            if (!inf_build_huff(&dh, lengths + nlen, ndist)) return false;
            if (!inf_codes(&s, &lh, &dh)) return false;
        } else {
            return false;
        }
    } while (!last);

    if (out_len) *out_len = s.dst_pos;
    return true;
}
