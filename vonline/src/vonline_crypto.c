/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Self-contained RSA-2048 (CRT Montgomery + SHA-1 OAEP / X9.31) and AES-CWC-128 for Virtual Online. */
#include "orbis_vonline/vonline_crypto.h"
#include "vonline_rsa_key.inc"

#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

const char *vonline_rsa_pubkey_pem(void) {
    return kVOnlinePubKeyPem;
}

void vonline_rand_bytes(uint8_t *buf, size_t len) {
#ifdef _WIN32
    BCryptGenRandom(NULL, buf, (ULONG)len, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
#else
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd >= 0) {
        size_t off = 0;
        while (off < len) {
            ssize_t r = read(fd, buf + off, len - off);
            if (r <= 0) break;
            off += (size_t)r;
        }
        close(fd);
    }
#endif
}

/* =========================================================================
 * SHA-1 (for RSA-OAEP MGF1)
 * ========================================================================= */
typedef struct {
    uint32_t h[5];
    uint64_t bits;
    uint8_t  buf[64];
    size_t   idx;
} Sha1Ctx;

static inline uint32_t rol32(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32u - n));
}

static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static inline void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static void sha1_compress(uint32_t h[5], const uint8_t block[64]) {
    uint32_t w[80];
    for (int i = 0; i < 16; ++i) w[i] = rd_be32(block + i * 4);
    for (int i = 16; i < 80; ++i) w[i] = rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
        uint32_t f, k;
        if (i < 20)      { f = (b & c) | ((~b) & d);           k = 0x5A827999u; }
        else if (i < 40) { f = b ^ c ^ d;                      k = 0x6ED9EBA1u; }
        else if (i < 60) { f = (b & c) | (b & d) | (c & d);    k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;                      k = 0xCA62C1D6u; }
        uint32_t t = rol32(a, 5) + f + e + k + w[i];
        e = d; d = c; c = rol32(b, 30); b = a; a = t;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static void sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
    Sha1Ctx ctx;
    ctx.h[0] = 0x67452301u; ctx.h[1] = 0xEFCDAB89u; ctx.h[2] = 0x98BADCFEu;
    ctx.h[3] = 0x10325476u; ctx.h[4] = 0xC3D2E1F0u;
    ctx.bits = (uint64_t)len * 8u;
    ctx.idx = 0;
    for (size_t i = 0; i < len; ++i) {
        ctx.buf[ctx.idx++] = data[i];
        if (ctx.idx == 64) { sha1_compress(ctx.h, ctx.buf); ctx.idx = 0; }
    }
    ctx.buf[ctx.idx++] = 0x80;
    if (ctx.idx > 56) {
        memset(ctx.buf + ctx.idx, 0, 64 - ctx.idx);
        sha1_compress(ctx.h, ctx.buf);
        ctx.idx = 0;
    }
    memset(ctx.buf + ctx.idx, 0, 56 - ctx.idx);
    for (int i = 0; i < 8; ++i) ctx.buf[56 + i] = (uint8_t)(ctx.bits >> (56 - i * 8));
    sha1_compress(ctx.h, ctx.buf);
    for (int i = 0; i < 5; ++i) wr_be32(out + i * 4, ctx.h[i]);
}

static void mgf1_sha1_xor(uint8_t *dst, size_t dst_len, const uint8_t *seed, size_t seed_len) {
    uint8_t tmp[256 + 4];
    uint8_t dig[20];
    memcpy(tmp, seed, seed_len);
    uint32_t ctr = 0;
    size_t off = 0;
    while (off < dst_len) {
        wr_be32(tmp + seed_len, ctr++);
        sha1(tmp, seed_len + 4, dig);
        for (size_t i = 0; i < 20 && off < dst_len; ++i, ++off)
            dst[off] ^= dig[i];
    }
}

/* =========================================================================
 * 1024-bit Montgomery Modular Exponentiation + RSA-2048 CRT
 * ========================================================================= */
#define L32 32 /* 32 * 32 = 1024 bits */

static int bn_cmp(const uint32_t *a, const uint32_t *b, int n) {
    for (int i = n - 1; i >= 0; --i) {
        if (a[i] != b[i]) return a[i] > b[i] ? 1 : -1;
    }
    return 0;
}

static uint32_t bn_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
    uint64_t borrow = 0;
    for (int i = 0; i < n; ++i) {
        uint64_t diff = (uint64_t)a[i] - b[i] - borrow;
        r[i] = (uint32_t)diff;
        borrow = (diff >> 63) & 1u;
    }
    return (uint32_t)borrow;
}

static uint32_t bn_add(uint32_t *r, const uint32_t *a, const uint32_t *b, int n) {
    uint64_t carry = 0;
    for (int i = 0; i < n; ++i) {
        uint64_t s = (uint64_t)a[i] + b[i] + carry;
        r[i] = (uint32_t)s;
        carry = s >> 32;
    }
    return (uint32_t)carry;
}

/* Montgomery multiply: r = a * b * R^-1 mod mod (n = L32 = 32 limbs) */
static void mont_mul(uint32_t r[L32], const uint32_t a[L32], const uint32_t b[L32],
                     const uint32_t mod[L32], uint32_t n0inv) {
    uint32_t t[L32 + 2];
    memset(t, 0, sizeof(t));
    for (int i = 0; i < L32; ++i) {
        uint64_t carry = 0;
        uint64_t ai = a[i];
        for (int j = 0; j < L32; ++j) {
            uint64_t prod = ai * b[j] + t[j] + carry;
            t[j] = (uint32_t)prod;
            carry = prod >> 32;
        }
        uint64_t s = (uint64_t)t[L32] + carry;
        t[L32] = (uint32_t)s;
        t[L32 + 1] = (uint32_t)(s >> 32);

        uint32_t m = t[0] * n0inv;
        carry = ((uint64_t)m * mod[0] + t[0]) >> 32;
        for (int j = 1; j < L32; ++j) {
            uint64_t prod = (uint64_t)m * mod[j] + t[j] + carry;
            t[j - 1] = (uint32_t)prod;
            carry = prod >> 32;
        }
        s = (uint64_t)t[L32] + carry;
        t[L32 - 1] = (uint32_t)s;
        t[L32] = t[L32 + 1] + (uint32_t)(s >> 32);
        t[L32 + 1] = 0;
    }
    if (t[L32] || bn_cmp(t, mod, L32) >= 0) {
        bn_sub(r, t, mod, L32);
    } else {
        memcpy(r, t, L32 * sizeof(uint32_t));
    }
}

/* Reduce 2048-bit (64 limbs) big-endian input modulo 1024-bit `mod` via Montgomery:
 * x = x_hi * 2^1024 + x_lo = (x_hi * R + x_lo) mod mod. */
static void bn_mod_2048(uint32_t out[L32], const uint32_t in[64],
                        const uint32_t mod[L32], const uint32_t r2[L32], uint32_t n0inv) {
    uint32_t lo[L32], hi[L32], hi_r[L32];
    memcpy(lo, in, L32 * sizeof(uint32_t));
    memcpy(hi, in + L32, L32 * sizeof(uint32_t));
    while (bn_cmp(lo, mod, L32) >= 0) bn_sub(lo, lo, mod, L32);
    while (bn_cmp(hi, mod, L32) >= 0) bn_sub(hi, hi, mod, L32);
    /* hi * R mod mod = mont_mul(hi, R^2) */
    mont_mul(hi_r, hi, r2, mod, n0inv);
    uint32_t c = bn_add(out, lo, hi_r, L32);
    if (c || bn_cmp(out, mod, L32) >= 0) bn_sub(out, out, mod, L32);
}

static void mont_pow(uint32_t out[L32], const uint32_t base[L32], const uint32_t exp[L32],
                     const uint32_t mod[L32], const uint32_t r2[L32], uint32_t n0inv) {
    uint32_t one[L32] = {1};
    uint32_t acc[L32], bm[L32];
    mont_mul(acc, one, r2, mod, n0inv);   /* acc = 1 * R mod mod */
    mont_mul(bm, base, r2, mod, n0inv);   /* bm  = base * R mod mod */
    for (int i = L32 - 1; i >= 0; --i) {
        uint32_t w = exp[i];
        for (int bit = 31; bit >= 0; --bit) {
            mont_mul(acc, acc, acc, mod, n0inv);
            if ((w >> bit) & 1u) mont_mul(acc, acc, bm, mod, n0inv);
        }
    }
    mont_mul(out, acc, one, mod, n0inv);  /* out = acc * R^-1 mod mod */
}

/* RSA-2048 private exponentiation: out = in^d mod n (using CRT with p, q, dp, dq, qinv). */
static void rsa2048_priv_op(const uint8_t in_be[256], uint8_t out_be[256]) {
    uint32_t x[64];
    for (int i = 0; i < 64; ++i) x[63 - i] = rd_be32(in_be + i * 4);

    uint32_t xp[L32], xq[L32], m1[L32], m2[L32];
    bn_mod_2048(xp, x, kRsaP, kRsaPR2, kRsaPN0Inv);
    bn_mod_2048(xq, x, kRsaQ, kRsaQR2, kRsaQN0Inv);

    mont_pow(m1, xp, kRsaDP, kRsaP, kRsaPR2, kRsaPN0Inv);
    mont_pow(m2, xq, kRsaDQ, kRsaQ, kRsaQR2, kRsaQN0Inv);

    /* h = ((m1 - m2) mod p) * qinv mod p */
    uint32_t diff[L32], m2p[L32];
    memcpy(m2p, m2, sizeof(m2p));
    while (bn_cmp(m2p, kRsaP, L32) >= 0) bn_sub(m2p, m2p, kRsaP, L32);
    if (bn_cmp(m1, m2p, L32) >= 0) {
        bn_sub(diff, m1, m2p, L32);
    } else {
        uint32_t tmp[L32];
        bn_sub(tmp, m2p, m1, L32);
        bn_sub(diff, kRsaP, tmp, L32);
    }
    uint32_t diff_m[L32], h[L32];
    mont_mul(diff_m, diff, kRsaPR2, kRsaP, kRsaPN0Inv);
    mont_mul(h, diff_m, kRsaQInv, kRsaP, kRsaPN0Inv);

    /* result = m2 + h * q (64 limbs) */
    uint32_t res[64];
    memset(res, 0, sizeof(res));
    for (int i = 0; i < L32; ++i) {
        uint64_t carry = 0;
        uint64_t hi = h[i];
        for (int j = 0; j < L32; ++j) {
            uint64_t prod = hi * kRsaQ[j] + res[i + j] + carry;
            res[i + j] = (uint32_t)prod;
            carry = prod >> 32;
        }
        res[i + L32] += (uint32_t)carry;
    }
    uint64_t carry = 0;
    for (int i = 0; i < L32; ++i) {
        uint64_t s = (uint64_t)res[i] + m2[i] + carry;
        res[i] = (uint32_t)s;
        carry = s >> 32;
    }
    for (int i = L32; i < 64 && carry; ++i) {
        uint64_t s = (uint64_t)res[i] + carry;
        res[i] = (uint32_t)s;
        carry = s >> 32;
    }
    for (int i = 0; i < 64; ++i) wr_be32(out_be + i * 4, res[63 - i]);
}

int vonline_rsa_oaep_decrypt(const uint8_t ct[256], uint8_t *out, size_t out_cap) {
    uint8_t em[256];
    rsa2048_priv_op(ct, em);
    if (em[0] != 0x00) return -1;

    uint8_t *masked_seed = em + 1;
    uint8_t *masked_db   = em + 21;
    mgf1_sha1_xor(masked_seed, 20, masked_db, 235);
    mgf1_sha1_xor(masked_db, 235, masked_seed, 20);

    /* SHA-1("") = da39a3ee 5e6b4b0d 3255bfef 95601890 afd80709 */
    static const uint8_t kEmptySha1[20] = {
        0xda,0x39,0xa3,0xee,0x5e,0x6b,0x4b,0x0d,0x32,0x55,
        0xbf,0xef,0x95,0x60,0x18,0x90,0xaf,0xd8,0x07,0x09
    };
    if (memcmp(masked_db, kEmptySha1, 20) != 0) return -1;

    size_t i = 20;
    while (i < 235 && masked_db[i] == 0x00) ++i;
    if (i >= 235 || masked_db[i] != 0x01) return -1;
    ++i;
    size_t pt_len = 235 - i;
    if (pt_len > out_cap) return -1;
    memcpy(out, masked_db + i, pt_len);
    return (int)pt_len;
}

int vonline_rsa_x931_encrypt(const uint8_t *pt, size_t pt_len, uint8_t out[256]) {
    if (pt_len + 3 > 256) return -1;
    uint8_t em[256];
    size_t pad_len = 256 - pt_len - 3;
    if (pad_len == 0) {
        em[0] = 0x6a;
        memcpy(em + 1, pt, pt_len);
        em[255] = 0xcc;
    } else {
        em[0] = 0x6b;
        memset(em + 1, 0xbb, pad_len);
        em[1 + pad_len] = 0xba;
        memcpy(em + 2 + pad_len, pt, pt_len);
        em[255] = 0xcc;
    }
    rsa2048_priv_op(em, out);
    return 0;
}

/* =========================================================================
 * AES-128 Encryption + CWC-128 (Kohno-Viega-Whiting, GF(2^127 - 1))
 * ========================================================================= */
static const uint8_t kAesSbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static uint8_t xtime(uint8_t x) {
    return (uint8_t)((x << 1) ^ ((x & 0x80u) ? 0x1bu : 0x00u));
}

static void aes128_expand(const uint8_t key[16], uint8_t rk[176]) {
    static const uint8_t rcon[10] = {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36};
    memcpy(rk, key, 16);
    for (int r = 0; r < 10; ++r) {
        const uint8_t *prev = rk + r * 16;
        uint8_t *cur = rk + (r + 1) * 16;
        cur[0] = prev[0] ^ kAesSbox[prev[13]] ^ rcon[r];
        cur[1] = prev[1] ^ kAesSbox[prev[14]];
        cur[2] = prev[2] ^ kAesSbox[prev[15]];
        cur[3] = prev[3] ^ kAesSbox[prev[12]];
        for (int i = 4; i < 16; ++i) cur[i] = prev[i] ^ cur[i - 4];
    }
}

static void aes128_encrypt_block(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16]) {
    uint8_t s[16];
    for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[i];
    for (int r = 1; r <= 10; ++r) {
        uint8_t t[16];
        /* SubBytes + ShiftRows */
        t[0]  = kAesSbox[s[0]];  t[1]  = kAesSbox[s[5]];  t[2]  = kAesSbox[s[10]]; t[3]  = kAesSbox[s[15]];
        t[4]  = kAesSbox[s[4]];  t[5]  = kAesSbox[s[9]];  t[6]  = kAesSbox[s[14]]; t[7]  = kAesSbox[s[3]];
        t[8]  = kAesSbox[s[8]];  t[9]  = kAesSbox[s[13]]; t[10] = kAesSbox[s[2]];  t[11] = kAesSbox[s[7]];
        t[12] = kAesSbox[s[12]]; t[13] = kAesSbox[s[1]];  t[14] = kAesSbox[s[6]];  t[15] = kAesSbox[s[11]];
        if (r < 10) {
            for (int c = 0; c < 4; ++c) {
                uint8_t a0 = t[c*4+0], a1 = t[c*4+1], a2 = t[c*4+2], a3 = t[c*4+3];
                uint8_t u = a0 ^ a1 ^ a2 ^ a3;
                s[c*4+0] = a0 ^ u ^ xtime(a0 ^ a1);
                s[c*4+1] = a1 ^ u ^ xtime(a1 ^ a2);
                s[c*4+2] = a2 ^ u ^ xtime(a2 ^ a3);
                s[c*4+3] = a3 ^ u ^ xtime(a3 ^ a0);
            }
        } else {
            memcpy(s, t, 16);
        }
        const uint8_t *k = rk + r * 16;
        for (int i = 0; i < 16; ++i) s[i] ^= k[i];
    }
    memcpy(out, s, 16);
}

/* CWC modular arithmetic mod P = 2^127 - 1 using __uint128_t */
typedef unsigned __int128 u128;

static inline u128 cwc_add_mod(u128 a, u128 b) {
    const u128 mask = ((u128)1 << 127) - 1;
    u128 s = a + b;
    s = (s & mask) + (s >> 127);
    if (s >= mask) s -= mask;
    return s;
}

static u128 cwc_mul_mod(u128 a, u128 b) {
    const u128 mask = ((u128)1 << 127) - 1;
    uint64_t a0 = (uint64_t)a, a1 = (uint64_t)(a >> 64);
    uint64_t b0 = (uint64_t)b, b1 = (uint64_t)(b >> 64);
    u128 p00 = (u128)a0 * b0;
    u128 p01 = (u128)a0 * b1;
    u128 p10 = (u128)a1 * b0;
    u128 p11 = (u128)a1 * b1;

    /* Combine 256-bit product: lo (bits 0..127) and hi (bits 128..255) */
    u128 mid = (p00 >> 64) + (uint64_t)p01 + (uint64_t)p10;
    u128 lo = (uint64_t)p00 | (mid << 64);
    u128 hi = p11 + (p01 >> 64) + (p10 >> 64) + (mid >> 64);

    /* mod (2^127 - 1): 2^128 == 2, so value = (lo & mask) + (lo >> 127) + 2*hi */
    u128 res = (lo & mask) + (lo >> 127);
    u128 hi2 = (hi << 1);
    res += (hi2 & mask) + (hi2 >> 127);
    res = (res & mask) + (res >> 127);
    if (res >= mask) res -= mask;
    return res;
}

static inline uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void cwc_hash_blocks(u128 *h, u128 z, const uint8_t *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        uint8_t blk[12];
        memset(blk, 0, sizeof(blk));
        size_t n = (len - off >= 12) ? 12 : (len - off);
        memcpy(blk, data + off, n);
        /* Match Gladman's cwc.c on little-endian: three LE uint32 words in [0]=hi, [1]=mid, [2]=lo. */
        u128 v = ((u128)rd_le32(blk) << 64) | ((u128)rd_le32(blk + 4) << 32) | (u128)rd_le32(blk + 8);
        *h = cwc_mul_mod(cwc_add_mod(*h, v), z);
        off += 12;
    }
}

static void cwc_compute_tag_raw(const uint8_t rk[176], const uint8_t iv11[11],
                                const uint8_t *aad, size_t aad_len,
                                const uint8_t *ct, size_t ct_len, uint8_t tag[16]) {
    uint8_t z_in[16] = {0xC0};
    uint8_t z_out[16];
    aes128_encrypt_block(rk, z_in, z_out);
    u128 z = 0;
    for (int i = 0; i < 16; ++i) z = (z << 8) | z_out[i];
    z &= ((u128)1 << 127) - 1;

    u128 h = 0;
    cwc_hash_blocks(&h, z, aad, aad_len);
    cwc_hash_blocks(&h, z, ct, ct_len);

    u128 len_blk = ((u128)aad_len << 64) | (u128)ct_len;
    h = cwc_add_mod(h, len_blk);

    uint8_t h_be[16], h_enc[16];
    for (int i = 15; i >= 0; --i) { h_be[i] = (uint8_t)h; h >>= 8; }
    aes128_encrypt_block(rk, h_be, h_enc);

    uint8_t r_in[16], r_enc[16];
    r_in[0] = 0x80;
    memcpy(r_in + 1, iv11, 11);
    memset(r_in + 12, 0, 4);
    aes128_encrypt_block(rk, r_in, r_enc);

    for (int i = 0; i < 16; ++i) tag[i] = h_enc[i] ^ r_enc[i];
}

static void cwc_ctr_crypt(const uint8_t rk[176], const uint8_t iv11[11],
                          const uint8_t *in, uint8_t *out, size_t len) {
    uint8_t ctr_blk[16], ks[16];
    ctr_blk[0] = 0x80;
    memcpy(ctr_blk + 1, iv11, 11);
    uint32_t ctr = 1;
    size_t off = 0;
    while (off < len) {
        wr_be32(ctr_blk + 12, ctr++);
        aes128_encrypt_block(rk, ctr_blk, ks);
        size_t n = (len - off >= 16) ? 16 : (len - off);
        for (size_t i = 0; i < n; ++i) out[off + i] = in[off + i] ^ ks[i];
        off += n;
    }
}

int vonline_cwc_encrypt(const uint8_t key[16], const uint8_t *pt, size_t pt_len, uint8_t *out) {
    uint8_t rk[176];
    aes128_expand(key, rk);
    uint8_t iv[11];
    vonline_rand_bytes(iv, 11);
    memcpy(out, iv, 11);
    cwc_ctr_crypt(rk, iv, pt, out + 27, pt_len);
    cwc_compute_tag_raw(rk, iv, iv, 11, out + 27, pt_len, out + 11);
    return (int)(pt_len + 27);
}

int vonline_cwc_decrypt(const uint8_t key[16], const uint8_t *ct, size_t ct_len, uint8_t *out) {
    if (ct_len < 27) return -1;
    uint8_t rk[176];
    aes128_expand(key, rk);
    const uint8_t *iv = ct;
    const uint8_t *tag_in = ct + 11;
    const uint8_t *body = ct + 27;
    size_t body_len = ct_len - 27;

    uint8_t tag_calc[16];
    cwc_compute_tag_raw(rk, iv, iv, 11, body, body_len, tag_calc);
    uint8_t diff = 0;
    for (int i = 0; i < 16; ++i) diff |= tag_calc[i] ^ tag_in[i];
    if (diff != 0) return -1;

    cwc_ctr_crypt(rk, iv, body, out, body_len);
    return (int)body_len;
}

int vonline_cwc_udp_decrypt_client(const uint8_t key[16], const uint8_t *ct, size_t ct_len,
                                   uint8_t *out, uint8_t *pkt_type_out) {
    if (ct_len < 36) return -1;
    uint8_t rk[176];
    aes128_expand(key, rk);
    const uint8_t *tok = ct;
    const uint8_t *iv = ct + 8;
    const uint8_t *tag_in = ct + 19;
    uint8_t ptype = ct[35];
    if (pkt_type_out) *pkt_type_out = ptype;
    const uint8_t *body = ct + 36;
    size_t body_len = ct_len - 36;

    uint8_t aad[20];
    memcpy(aad, iv, 11);
    memcpy(aad + 11, tok, 8);
    aad[19] = ptype;

    uint8_t tag_calc[16];
    cwc_compute_tag_raw(rk, iv, aad, 20, body, body_len, tag_calc);
    uint8_t diff = 0;
    for (int i = 0; i < 16; ++i) diff |= tag_calc[i] ^ tag_in[i];
    if (diff != 0) return -1;

    cwc_ctr_crypt(rk, iv, body, out, body_len);
    return (int)body_len;
}
