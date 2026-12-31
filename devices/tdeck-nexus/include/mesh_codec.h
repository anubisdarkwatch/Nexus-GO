#pragma once
// Self-contained, zero-dependency Meshtastic (AES-128-CTR + protobuf) and
// MeshCore GRP_TXT (AES-128-ECB + HMAC-SHA256) LoRa wire codec.
// Identical implementation runs on ESP32-S3 and in C++20 host unit tests.

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace nexus::codec {

// ---------- Minimal FIPS-180-4 SHA-256 & RFC-2104 HMAC-SHA256 ----------
namespace detail {

inline uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

inline void sha256(const uint8_t* data, size_t len, uint8_t out[32]) {
  static constexpr uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
  };
  uint32_t h[8] = {
    0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
    0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19
  };
  auto compress = [&](const uint8_t blk[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
      w[i] = (uint32_t(blk[i * 4]) << 24) | (uint32_t(blk[i * 4 + 1]) << 16) |
             (uint32_t(blk[i * 4 + 2]) << 8) | uint32_t(blk[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
      uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) {
      uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
      uint32_t ch = (e & f) ^ ((~e) & g);
      uint32_t t1 = hh + S1 + ch + K[i] + w[i];
      uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = S0 + maj;
      hh = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  };

  size_t off = 0;
  while (len - off >= 64) {
    compress(data + off);
    off += 64;
  }
  uint8_t tail[128] = {0};
  size_t rem = len - off;
  if (rem) memcpy(tail, data + off, rem);
  tail[rem] = 0x80;
  size_t padLen = (rem + 1 + 8 <= 64) ? 64 : 128;
  uint64_t bits = uint64_t(len) * 8ULL;
  for (int i = 0; i < 8; ++i) tail[padLen - 1 - i] = uint8_t((bits >> (i * 8)) & 0xFF);
  compress(tail);
  if (padLen == 128) compress(tail + 64);

  for (int i = 0; i < 8; ++i) {
    out[i * 4]     = uint8_t((h[i] >> 24) & 0xFF);
    out[i * 4 + 1] = uint8_t((h[i] >> 16) & 0xFF);
    out[i * 4 + 2] = uint8_t((h[i] >> 8) & 0xFF);
    out[i * 4 + 3] = uint8_t(h[i] & 0xFF);
  }
}

inline void hmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t out[32]) {
  uint8_t k[64] = {0};
  if (keyLen > 64) {
    sha256(key, keyLen, k);
  } else {
    memcpy(k, key, keyLen);
  }
  // Inner hash (up to 320-byte LoRa frames fit easily on stack)
  uint8_t ipad[64 + 320];
  if (msgLen > 320) msgLen = 320;
  for (int i = 0; i < 64; ++i) ipad[i] = k[i] ^ 0x36;
  if (msgLen) memcpy(ipad + 64, msg, msgLen);
  uint8_t inner[32];
  sha256(ipad, 64 + msgLen, inner);

  uint8_t opad[64 + 32];
  for (int i = 0; i < 64; ++i) opad[i] = k[i] ^ 0x5c;
  memcpy(opad + 64, inner, 32);
  sha256(opad, 96, out);
}

// ---------- Compact FIPS-197 AES-128 (ECB encrypt/decrypt + CTR) ----------
static constexpr uint8_t SBOX[256] = {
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

static constexpr uint8_t INV_SBOX[256] = {
  0x52,0x09,0x6a,0xd5,0x30,0x36,0xa5,0x38,0xbf,0x40,0xa3,0x9e,0x81,0xf3,0xd7,0xfb,
  0x7c,0xe3,0x39,0x82,0x9b,0x2f,0xff,0x87,0x34,0x8e,0x43,0x44,0xc4,0xde,0xe9,0xcb,
  0x54,0x7b,0x94,0x32,0xa6,0xc2,0x23,0x3d,0xee,0x4c,0x95,0x0b,0x42,0xfa,0xc3,0x4e,
  0x08,0x2e,0xa1,0x66,0x28,0xd9,0x24,0xb2,0x76,0x5b,0xa2,0x49,0x6d,0x8b,0xd1,0x25,
  0x72,0xf8,0xf6,0x64,0x86,0x68,0x98,0x16,0xd4,0xa4,0x5c,0xcc,0x5d,0x65,0xb6,0x92,
  0x6c,0x70,0x48,0x50,0xfd,0xed,0xb9,0xda,0x5e,0x15,0x46,0x57,0xa7,0x8d,0x9d,0x84,
  0x90,0xd8,0xab,0x00,0x8c,0xbc,0xd3,0x0a,0xf7,0xe4,0x58,0x05,0xb8,0xb3,0x45,0x06,
  0xd0,0x2c,0x1e,0x8f,0xca,0x3f,0x0f,0x02,0xc1,0xaf,0xbd,0x03,0x01,0x13,0x8a,0x6b,
  0x3a,0x91,0x11,0x41,0x4f,0x67,0xdc,0xea,0x97,0xf2,0xcf,0xce,0xf0,0xb4,0xe6,0x73,
  0x96,0xac,0x74,0x22,0xe7,0xad,0x35,0x85,0xe2,0xf9,0x37,0xe8,0x1c,0x75,0xdf,0x6e,
  0x47,0xf1,0x1a,0x71,0x1d,0x29,0xc5,0x89,0x6f,0xb7,0x62,0x0e,0xaa,0x18,0xbe,0x1b,
  0xfc,0x56,0x3e,0x4b,0xc6,0xd2,0x79,0x20,0x9a,0xdb,0xc0,0xfe,0x78,0xcd,0x5a,0xf4,
  0x1f,0xdd,0xa8,0x33,0x88,0x07,0xc7,0x31,0xb1,0x12,0x10,0x59,0x27,0x80,0xec,0x5f,
  0x60,0x51,0x7f,0xa9,0x19,0xb5,0x4a,0x0d,0x2d,0xe5,0x7a,0x9f,0x93,0xc9,0x9c,0xef,
  0xa0,0xe0,0x3b,0x4d,0xae,0x2a,0xf5,0xb0,0xc8,0xeb,0xbb,0x3c,0x83,0x53,0x99,0x61,
  0x17,0x2b,0x04,0x7e,0xba,0x77,0xd6,0x26,0xe1,0x69,0x14,0x63,0x55,0x21,0x0c,0x7d
};

inline uint8_t xtime(uint8_t x) { return uint8_t((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }
inline uint8_t gmul(uint8_t a, uint8_t b) {
  uint8_t p = 0;
  for (int i = 0; i < 8; ++i) {
    if (b & 1) p ^= a;
    a = xtime(a);
    b >>= 1;
  }
  return p;
}

inline void aes128Expand(const uint8_t key[16], uint8_t rk[176]) {
  static constexpr uint8_t RCON[10] = {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36};
  memcpy(rk, key, 16);
  for (int i = 4; i < 44; ++i) {
    uint8_t t[4] = {rk[(i - 1) * 4], rk[(i - 1) * 4 + 1], rk[(i - 1) * 4 + 2], rk[(i - 1) * 4 + 3]};
    if (i % 4 == 0) {
      uint8_t tmp = t[0];
      t[0] = SBOX[t[1]] ^ RCON[i / 4 - 1];
      t[1] = SBOX[t[2]];
      t[2] = SBOX[t[3]];
      t[3] = SBOX[tmp];
    }
    for (int j = 0; j < 4; ++j) rk[i * 4 + j] = rk[(i - 4) * 4 + j] ^ t[j];
  }
}

inline void aes128EncryptBlock(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16]) {
  uint8_t s[16];
  for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[i];
  for (int r = 1; r <= 10; ++r) {
    for (int i = 0; i < 16; ++i) s[i] = SBOX[s[i]];
    // ShiftRows
    uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
    t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
    t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
    if (r < 10) {
      for (int c = 0; c < 4; ++c) {
        uint8_t a0 = s[c * 4], a1 = s[c * 4 + 1], a2 = s[c * 4 + 2], a3 = s[c * 4 + 3];
        uint8_t x = a0 ^ a1 ^ a2 ^ a3;
        s[c * 4]     = a0 ^ x ^ xtime(a0 ^ a1);
        s[c * 4 + 1] = a1 ^ x ^ xtime(a1 ^ a2);
        s[c * 4 + 2] = a2 ^ x ^ xtime(a2 ^ a3);
        s[c * 4 + 3] = a3 ^ x ^ xtime(a3 ^ a0);
      }
    }
    for (int i = 0; i < 16; ++i) s[i] ^= rk[r * 16 + i];
  }
  memcpy(out, s, 16);
}

inline void aes128DecryptBlock(const uint8_t rk[176], const uint8_t in[16], uint8_t out[16]) {
  uint8_t s[16];
  for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[160 + i];
  for (int r = 9; r >= 0; --r) {
    // InvShiftRows
    uint8_t t = s[13]; s[13] = s[9]; s[9] = s[5]; s[5] = s[1]; s[1] = t;
    t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
    t = s[3]; s[3] = s[7]; s[7] = s[11]; s[11] = s[15]; s[15] = t;
    for (int i = 0; i < 16; ++i) s[i] = INV_SBOX[s[i]] ^ rk[r * 16 + i];
    if (r > 0) {
      for (int c = 0; c < 4; ++c) {
        uint8_t a0 = s[c * 4], a1 = s[c * 4 + 1], a2 = s[c * 4 + 2], a3 = s[c * 4 + 3];
        s[c * 4]     = gmul(a0, 14) ^ gmul(a1, 11) ^ gmul(a2, 13) ^ gmul(a3, 9);
        s[c * 4 + 1] = gmul(a0, 9)  ^ gmul(a1, 14) ^ gmul(a2, 11) ^ gmul(a3, 13);
        s[c * 4 + 2] = gmul(a0, 13) ^ gmul(a1, 9)  ^ gmul(a2, 14) ^ gmul(a3, 11);
        s[c * 4 + 3] = gmul(a0, 11) ^ gmul(a1, 13) ^ gmul(a2, 9)  ^ gmul(a3, 14);
      }
    }
  }
  memcpy(out, s, 16);
}

inline void aes256Expand(const uint8_t key[32], uint8_t rk[240]) {
  static constexpr uint8_t RCON[10] = {0x01,0x02,0x04,0x08,0x10,0x20,0x40,0x80,0x1b,0x36};
  memcpy(rk, key, 32);
  for (int i = 8; i < 60; ++i) {
    uint8_t t[4] = {rk[(i - 1) * 4], rk[(i - 1) * 4 + 1], rk[(i - 1) * 4 + 2], rk[(i - 1) * 4 + 3]};
    if (i % 8 == 0) {
      uint8_t tmp = t[0];
      t[0] = SBOX[t[1]] ^ RCON[i / 8 - 1];
      t[1] = SBOX[t[2]];
      t[2] = SBOX[t[3]];
      t[3] = SBOX[tmp];
    } else if (i % 8 == 4) {
      t[0] = SBOX[t[0]];
      t[1] = SBOX[t[1]];
      t[2] = SBOX[t[2]];
      t[3] = SBOX[t[3]];
    }
    for (int j = 0; j < 4; ++j) rk[i * 4 + j] = rk[(i - 8) * 4 + j] ^ t[j];
  }
}

inline void aes256EncryptBlock(const uint8_t rk[240], const uint8_t in[16], uint8_t out[16]) {
  uint8_t s[16];
  for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[i];
  for (int r = 1; r <= 14; ++r) {
    for (int i = 0; i < 16; ++i) s[i] = SBOX[s[i]];
    uint8_t t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
    t = s[2]; s[2] = s[10]; s[10] = t; t = s[6]; s[6] = s[14]; s[14] = t;
    t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
    if (r < 14) {
      for (int c = 0; c < 4; ++c) {
        uint8_t a0 = s[c * 4], a1 = s[c * 4 + 1], a2 = s[c * 4 + 2], a3 = s[c * 4 + 3];
        uint8_t x = a0 ^ a1 ^ a2 ^ a3;
        s[c * 4]     = a0 ^ x ^ xtime(a0 ^ a1);
        s[c * 4 + 1] = a1 ^ x ^ xtime(a1 ^ a2);
        s[c * 4 + 2] = a2 ^ x ^ xtime(a2 ^ a3);
        s[c * 4 + 3] = a3 ^ x ^ xtime(a3 ^ a0);
      }
    }
    for (int i = 0; i < 16; ++i) s[i] ^= rk[r * 16 + i];
  }
  memcpy(out, s, 16);
}

inline void aesCtr(const uint8_t* key, size_t keyLen, const uint8_t nonce[16], const uint8_t* in, uint8_t* out, size_t len) {
  uint8_t ctr[16], ks[16];
  memcpy(ctr, nonce, 16);
  if (keyLen == 32) {
    uint8_t rk[240];
    aes256Expand(key, rk);
    for (size_t off = 0; off < len; off += 16) {
      aes256EncryptBlock(rk, ctr, ks);
      size_t n = (len - off < 16) ? (len - off) : 16;
      for (size_t i = 0; i < n; ++i) out[off + i] = in[off + i] ^ ks[i];
      for (int j = 15; j >= 0; --j) { if (++ctr[j] != 0) break; }
    }
    return;
  }
  uint8_t rk[176];
  aes128Expand(key, rk);
  for (size_t off = 0; off < len; off += 16) {
    aes128EncryptBlock(rk, ctr, ks);
    size_t n = (len - off < 16) ? (len - off) : 16;
    for (size_t i = 0; i < n; ++i) out[off + i] = in[off + i] ^ ks[i];
    for (int j = 15; j >= 0; --j) { if (++ctr[j] != 0) break; }
  }
}

inline void aes128Ctr(const uint8_t key[16], const uint8_t nonce[16], const uint8_t* in, uint8_t* out, size_t len) {
  aesCtr(key, 16, nonce, in, out, len);
}

// ---------- Meshtastic 2.8+ RFC-3610 AES-CCM (L=2, M=12, 13-byte nonce, <=30B AAD) ----------
inline void aesEncrypt16(const uint8_t* rk, size_t keyLen, const uint8_t in[16], uint8_t out[16]) {
  if (keyLen == 32) aes256EncryptBlock(rk, in, out);
  else              aes128EncryptBlock(rk, in, out);
}

inline void aesCcmMac(const uint8_t* rk, size_t keyLen, size_t M, const uint8_t nonce13[13],
                      const uint8_t* aad, size_t aadLen, const uint8_t* plain, size_t plainLen,
                      uint8_t x[16]) {
  uint8_t b[16] = {0};
  b[0] = uint8_t((aadLen ? 0x40u : 0u) | (((M - 2u) / 2u) << 3) | 1u); // L=2 => L'=1
  memcpy(b + 1, nonce13, 13);
  b[14] = uint8_t((plainLen >> 8) & 0xFFu);
  b[15] = uint8_t(plainLen & 0xFFu);
  aesEncrypt16(rk, keyLen, b, x);
  if (aadLen > 0) {
    uint8_t ab[32] = {0};
    ab[0] = uint8_t((aadLen >> 8) & 0xFFu);
    ab[1] = uint8_t(aadLen & 0xFFu);
    memcpy(ab + 2, aad, aadLen);
    for (int i = 0; i < 16; ++i) ab[i] ^= x[i];
    aesEncrypt16(rk, keyLen, ab, x);
    if (aadLen > 14) {
      for (int i = 0; i < 16; ++i) ab[16 + i] ^= x[i];
      aesEncrypt16(rk, keyLen, ab + 16, x);
    }
  }
  size_t full = plainLen / 16u;
  size_t rem  = plainLen % 16u;
  for (size_t blk = 0; blk < full; ++blk) {
    for (int i = 0; i < 16; ++i) x[i] ^= plain[blk * 16u + i];
    aesEncrypt16(rk, keyLen, x, x);
  }
  if (rem > 0) {
    for (size_t i = 0; i < rem; ++i) x[i] ^= plain[full * 16u + i];
    aesEncrypt16(rk, keyLen, x, x);
  }
}

inline void aesCcmCtrCrypt(const uint8_t* rk, size_t keyLen, const uint8_t nonce13[13],
                           const uint8_t* in, uint8_t* out, size_t len, uint8_t s0[16]) {
  uint8_t a[16] = {0};
  a[0] = 1u; // L=2 => L'=1
  memcpy(a + 1, nonce13, 13);
  a[14] = 0; a[15] = 0;
  aesEncrypt16(rk, keyLen, a, s0);
  uint16_t ctr = 1;
  for (size_t off = 0; off < len; off += 16u, ++ctr) {
    a[14] = uint8_t((ctr >> 8) & 0xFFu);
    a[15] = uint8_t(ctr & 0xFFu);
    uint8_t ks[16];
    aesEncrypt16(rk, keyLen, a, ks);
    size_t n = (len - off < 16u) ? (len - off) : 16u;
    for (size_t i = 0; i < n; ++i) out[off + i] = in[off + i] ^ ks[i];
  }
}

inline bool aesCcmEncrypt(const uint8_t* key, size_t keyLen, const uint8_t nonce13[13],
                          const uint8_t* aad, size_t aadLen,
                          const uint8_t* plain, size_t plainLen,
                          uint8_t* cipherAndTag, size_t tagLen = 12) {
  if ((keyLen != 16 && keyLen != 32) || aadLen > 30 || tagLen < 4 || tagLen > 16 || (tagLen & 1)) return false;
  uint8_t rk[240];
  if (keyLen == 32) aes256Expand(key, rk);
  else              aes128Expand(key, rk);
  uint8_t x[16], s0[16];
  aesCcmMac(rk, keyLen, tagLen, nonce13, aad, aadLen, plain, plainLen, x);
  aesCcmCtrCrypt(rk, keyLen, nonce13, plain, cipherAndTag, plainLen, s0);
  for (size_t i = 0; i < tagLen; ++i) cipherAndTag[plainLen + i] = x[i] ^ s0[i];
  return true;
}

inline bool aesCcmDecrypt(const uint8_t* key, size_t keyLen, const uint8_t nonce13[13],
                          const uint8_t* aad, size_t aadLen,
                          const uint8_t* cipherAndTag, size_t totalLen,
                          uint8_t* plainOut, size_t tagLen = 12) {
  if ((keyLen != 16 && keyLen != 32) || aadLen > 30 || totalLen <= tagLen ||
      tagLen < 4 || tagLen > 16 || (tagLen & 1)) return false;
  uint8_t rk[240];
  if (keyLen == 32) aes256Expand(key, rk);
  else              aes128Expand(key, rk);
  size_t cLen = totalLen - tagLen;
  uint8_t x[16], s0[16];
  aesCcmCtrCrypt(rk, keyLen, nonce13, cipherAndTag, plainOut, cLen, s0);
  aesCcmMac(rk, keyLen, tagLen, nonce13, aad, aadLen, plainOut, cLen, x);
  volatile uint8_t diff = 0;
  const uint8_t* tag = cipherAndTag + cLen;
  for (size_t i = 0; i < tagLen; ++i) diff |= uint8_t((x[i] ^ s0[i]) ^ tag[i]);
  return diff == 0;
}

inline uint32_t rd32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline void wr32(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v & 0xFF);
  p[1] = uint8_t((v >> 8) & 0xFF);
  p[2] = uint8_t((v >> 16) & 0xFF);
  p[3] = uint8_t((v >> 24) & 0xFF);
}

inline size_t writeVarint(uint8_t* p, uint32_t v) {
  size_t n = 0;
  do {
    uint8_t b = uint8_t(v & 0x7F);
    v >>= 7;
    if (v) b |= 0x80;
    p[n++] = b;
  } while (v);
  return n;
}

inline bool readVarint(const uint8_t* buf, size_t len, size_t& pos, uint32_t& out) {
  out = 0;
  uint64_t acc = 0;
  for (uint32_t i = 0; i < 10; ++i) {
    if (pos >= len) return false;
    uint8_t b = buf[pos++];
    acc |= uint64_t(b & 0x7Fu) << (i * 7u);
    if (b < 0x80u) {
      if (i == 9 && b > 0x01u) return false; // 10th byte of 64-bit protobuf varint holds at most 1 bit
      out = uint32_t(acc & 0xFFFFFFFFULL);
      return true;
    }
  }
  return false;
}

inline int32_t zigzagDecode32(uint32_t v) {
  return int32_t((v >> 1) ^ uint32_t(-int32_t(v & 1u)));
}

// 8-round AES-128 Feistel non-repeating Packet-ID permutation (adapted from jstockdale/meshy [SEC-03])
inline uint32_t permutePacketId(const uint8_t key16[16], uint32_t counterVal) {
  uint8_t rk[176];
  aes128Expand(key16, rk);
  uint32_t x = counterVal;
  for (int attempt = 0; attempt < 2; ++attempt) {
    uint16_t left  = uint16_t(x >> 16);
    uint16_t right = uint16_t(x & 0xFFFFu);
    for (uint8_t r = 0; r < 8; ++r) {
      uint8_t blk[16] = {'i', 'd', r, uint8_t(right & 0xFFu), uint8_t(right >> 8), 0};
      uint8_t enc[16];
      aes128EncryptBlock(rk, blk, enc);
      uint16_t f = uint16_t(enc[0] | (uint16_t(enc[1]) << 8));
      uint16_t next = uint16_t(left ^ f);
      left = right;
      right = next;
    }
    uint32_t id = (uint32_t(left) << 16) | uint32_t(right);
    if (id != 0) return id;
    ++x;
  }
  return 1u;
}

} // namespace detail

// ---------- Default Keys ----------
static constexpr uint8_t MT_DEFAULT_PSK[16] = {
  0xd4,0xf1,0xbb,0x3a,0x20,0x29,0x07,0x59,0xf0,0xbc,0xff,0xab,0xcf,0x4e,0x69,0x01
};
static constexpr uint8_t MC_PUBLIC_PSK[16] = {
  0x8b,0x33,0x87,0xe9,0xc5,0xcd,0xea,0x6a,0xc9,0xe5,0xed,0xba,0xa1,0x15,0xcd,0x72
};

// ---------- Meshtastic Codec ----------
struct MtDecoded {
  uint32_t dest = 0;
  uint32_t src = 0;
  uint32_t pktId = 0;
  uint8_t channelHash = 0;
  uint8_t hops = 0;
  uint8_t relayNode = 0;   // Meshtastic 2.6+/2.8 header byte 15 (last relay low byte)
  bool wantAck = false;
  bool viaMqtt = false;
  bool wantResponse = false;
  bool isBroadcast = false;
  bool decrypted = false;
  bool aead = false;       // true when authenticated via Meshtastic 2.8+ AES-CCM (use_aead)
  uint32_t portnum = 0;    // 1=TEXT, 3=POS, 4=NODEINFO, 5=ROUTING_APP, 70=TRACEROUTE_APP
  uint32_t requestId = 0;  // Data.request_id (field 6) for ACKs/replies
  int32_t routingErr = -1; // Routing.error_reason (0=NONE/ACK, >0=NAK, -1=not routing)
  char text[160] = {0};
  // NODEINFO_APP (portnum=4) decoded User fields
  char userShort[6] = {0};
  char userLong[36] = {0};
  uint8_t userRole = 0;
  bool hasPubKey = false;
  uint8_t pubKey[32] = {0};
  // POSITION_APP (portnum=3) decoded WGS84 fields (deg * 1e7, meters)
  bool hasPos = false;
  int32_t latE7 = 0;
  int32_t lonE7 = 0;
  int32_t altM  = 0;
  // TRACEROUTE_APP (portnum=70) RouteDiscovery fields (SNR scaled x4)
  uint8_t traceFwdCount  = 0;
  uint32_t traceFwd[6]   = {0};
  int8_t traceSnrFwd[6]  = {0};
  uint8_t traceBackCount = 0;
  uint32_t traceBack[6]  = {0};
  int8_t traceSnrBack[6] = {0};
};

inline uint8_t mtChannelHash(const char* name, const uint8_t* psk, size_t pskLen = 16) {
  const char* eff = (name && *name) ? name : "LongFast";
  uint8_t h = 0;
  for (const char* p = eff; *p; ++p) h ^= uint8_t(*p);
  for (size_t i = 0; i < pskLen; ++i) h ^= psk[i];
  return h;
}

static constexpr uint8_t MT_AEAD_HASH_XOR = 0xAE;
static constexpr size_t  MT_AEAD_TAG_LEN  = 12;

inline uint8_t mtAeadChannelHash(const char* name, const uint8_t* psk, size_t pskLen = 16) {
  return uint8_t(mtChannelHash(name, psk, pskLen) ^ MT_AEAD_HASH_XOR);
}

// Official Meshtastic 1-byte simple PSK expansion (pskId 1..10 -> AQ==..Cg==; 0 = unencrypted)
inline void mtExpandSimplePsk(uint8_t pskId, uint8_t out[16]) {
  if (pskId == 0) {
    memset(out, 0, 16);
    return;
  }
  memcpy(out, MT_DEFAULT_PSK, 16);
  out[15] = uint8_t(MT_DEFAULT_PSK[15] + (pskId - 1));
}

// Decode 32-char (16B) or 64-char (32B) hex key string
inline bool parseHexKey(const char* hex, uint8_t out[32], uint8_t& outLen) {
  outLen = 0;
  if (!hex) return false;
  size_t n = strlen(hex);
  if (n != 32 && n != 64) return false;
  auto nib = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  size_t bytes = n / 2;
  for (size_t i = 0; i < bytes; ++i) {
    int hi = nib(hex[i * 2]), lo = nib(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) return false;
    out[i] = uint8_t((hi << 4) | lo);
  }
  outLen = uint8_t(bytes);
  return true;
}

// Decode 32-char hex string into 16 bytes (returns true on valid 32 hex chars)
inline bool parseHex16(const char* hex, uint8_t out[16]) {
  uint8_t tmp[32];
  uint8_t n = 0;
  if (!parseHexKey(hex, tmp, n) || n != 16) return false;
  memcpy(out, tmp, 16);
  return true;
}

// Decode standard or URL-safe Base64 key into 16 or 32 bytes (Meshtastic / MeshCore private keys)
inline bool parseBase64Key(const char* b64, uint8_t out[32], uint8_t& outLen) {
  outLen = 0;
  if (!b64) return false;
  size_t len = strlen(b64);
  if (len < 22 || len > 48) return false;
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
  };
  uint8_t buf[36];
  size_t bi = 0;
  uint32_t acc = 0;
  int bits = 0;
  for (size_t i = 0; i < len; ++i) {
    char c = b64[i];
    if (c == '=') break;
    int v = val(c);
    if (v < 0) return false;
    acc = (acc << 6) | uint32_t(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (bi >= sizeof(buf)) return false;
      buf[bi++] = uint8_t((acc >> bits) & 0xFF);
    }
  }
  if (bi != 16 && bi != 32) return false;
  memcpy(out, buf, bi);
  outLen = uint8_t(bi);
  return true;
}

// Parse either Hex (32/64 chars) or Base64 (16B/32B) private key
inline bool parsePrivateKey(const char* s, uint8_t out[32], uint8_t& outLen) {
  if (parseHexKey(s, out, outLen)) return true;
  if (parseBase64Key(s, out, outLen)) return true;
  return false;
}

// Official MeshCore channel key derivation:
// "Public" (or empty) -> MC_PUBLIC_PSK; 32-hex or 16B Base64 -> raw key; "#name" -> SHA256("#lowercase")[0..15]
inline void mcDeriveChannelPsk(const char* name, uint8_t out[16]) {
  if (!name || !*name) {
    memcpy(out, MC_PUBLIC_PSK, 16);
    return;
  }
  // Case-insensitive check for "Public"
  if ((name[0] == 'P' || name[0] == 'p') && (name[1] == 'u' || name[1] == 'U') &&
      (name[2] == 'b' || name[2] == 'B') && (name[3] == 'l' || name[3] == 'L') &&
      (name[4] == 'i' || name[4] == 'I') && (name[5] == 'c' || name[5] == 'C') && name[6] == '\0') {
    memcpy(out, MC_PUBLIC_PSK, 16);
    return;
  }
  uint8_t rawKey[32];
  uint8_t rawLen = 0;
  if (parsePrivateKey(name, rawKey, rawLen) && rawLen == 16) {
    memcpy(out, rawKey, 16);
    return;
  }

  char norm[48];
  size_t pos = 0;
  if (name[0] != '#') norm[pos++] = '#';
  for (size_t i = 0; name[i] && pos < sizeof(norm) - 1; ++i) {
    char c = name[i];
    if (c >= 'A' && c <= 'Z') c = char(c + 32);
    norm[pos++] = c;
  }
  norm[pos] = '\0';
  uint8_t digest[32];
  detail::sha256(reinterpret_cast<const uint8_t*>(norm), pos, digest);
  memcpy(out, digest, 16);
}

inline void mtNonce(uint32_t pktId, uint32_t src, uint8_t nonce[16]) {
  memset(nonce, 0, 16);
  detail::wr32(nonce + 0, pktId);
  detail::wr32(nonce + 8, src);
}

inline size_t mtEncodeText(
    uint8_t* out,
    size_t maxLen,
    uint32_t srcNodeId,
    uint32_t pktId,
    const char* text,
    const uint8_t* psk = MT_DEFAULT_PSK,
    const char* channelName = "LongFast",
    uint8_t hopLimit = 3,
    bool wantAck = true,
    size_t pskLen = 16) {
  if (!out || !text || srcNodeId == 0 || srcNodeId == 0xFFFFFFFFu) return 0;
  size_t textLen = strlen(text);
  if (textLen == 0 || textLen > 180) return 0;

  // Build protobuf meshtastic.Data { field 1: portnum=1 (TEXT_MESSAGE_APP), field 2: payload=text }
  uint8_t pb[200];
  size_t pbLen = 0;
  pb[pbLen++] = (1 << 3) | 0; // tag 1, varint
  pb[pbLen++] = 1;            // TEXT_MESSAGE_APP
  pb[pbLen++] = (2 << 3) | 2; // tag 2, length-delimited
  pbLen += detail::writeVarint(pb + pbLen, uint32_t(textLen));
  memcpy(pb + pbLen, text, textLen);
  pbLen += textLen;

  if (16 + pbLen > maxLen) return 0;

  // 16-byte Meshtastic LoRa header
  detail::wr32(out + 0, 0xFFFFFFFFu); // broadcast ^all
  detail::wr32(out + 4, srcNodeId);
  detail::wr32(out + 8, pktId);
  uint8_t hl = hopLimit & 0x07;
  out[12] = uint8_t((hl << 5) | (wantAck ? 0x08 : 0x00) | hl); // hop_start=hl, want_ack, hop_limit=hl
  out[13] = mtChannelHash(channelName, psk, pskLen);
  out[14] = 0; // next_hop
  out[15] = 0; // relay_node

  uint8_t nonce[16];
  mtNonce(pktId, srcNodeId, nonce);
  detail::aesCtr(psk, pskLen, nonce, pb, out + 16, pbLen);
  return 16 + pbLen;
}

// Meshtastic Auto-ACK eligibility rules (adapted from jstockdale/meshy [SEC-08]/[SEC-15]/[AUD-05]):
// Only ACK decrypted unicast packets addressed to us, never id==0, never from ourselves,
// never via_mqtt, and never an ACK/NAK routing response (prevents infinite ACK ping-pong).
inline bool mtShouldAutoAck(const MtDecoded& d, uint32_t myNodeId) {
  if (!d.decrypted || myNodeId == 0 || myNodeId == 0xFFFFFFFFu) return false;
  if (d.dest != myNodeId || d.src == myNodeId || d.pktId == 0) return false;
  if (!d.wantAck || d.viaMqtt) return false;
  if (d.portnum == 5 && d.requestId != 0) return false;
  return true;
}

// Build a wire-compatible Meshtastic ROUTING_APP ACK (error_reason = NONE) for reqPktId.
// Supports both standard AES-CTR and Meshtastic 2.8+ AES-CCM channel AEAD.
inline size_t mtEncodeRoutingAck(
    uint8_t* out,
    size_t maxLen,
    uint32_t myNodeId,
    uint32_t toNodeId,
    uint32_t ackPktId,
    uint32_t reqPktId,
    const uint8_t* psk = MT_DEFAULT_PSK,
    const char* channelName = "LongFast",
    uint8_t hopLimit = 3,
    size_t pskLen = 16,
    bool useAead = false) {
  if (!out || myNodeId == 0 || toNodeId == 0 || toNodeId == 0xFFFFFFFFu || ackPktId == 0 || reqPktId == 0)
    return 0;
  // Data { portnum=5 (ROUTING_APP), payload={field 3 varint 0 => 0x18 0x00}, request_id=fixed32(reqPktId) }
  uint8_t pb[20];
  size_t pbLen = 0;
  pb[pbLen++] = (1 << 3) | 0; pb[pbLen++] = 5;    // portnum = ROUTING_APP
  pb[pbLen++] = (2 << 3) | 2; pb[pbLen++] = 2;    // payload length = 2
  pb[pbLen++] = (3 << 3) | 0; pb[pbLen++] = 0;    // Routing.error_reason = NONE (0)
  pb[pbLen++] = (6 << 3) | 5;                     // Data.request_id (fixed32)
  detail::wr32(pb + pbLen, reqPktId); pbLen += 4;

  size_t wireBodyLen = pbLen + (useAead ? MT_AEAD_TAG_LEN : 0);
  if (16 + wireBodyLen > maxLen) return 0;

  detail::wr32(out + 0, toNodeId);
  detail::wr32(out + 4, myNodeId);
  detail::wr32(out + 8, ackPktId);
  uint8_t hl = hopLimit & 0x07;
  out[12] = uint8_t((hl << 5) | hl); // want_ack = 0 on an ACK
  out[13] = useAead ? mtAeadChannelHash(channelName, psk, pskLen)
                    : mtChannelHash(channelName, psk, pskLen);
  out[14] = 0;
  out[15] = 0;

  uint8_t nonce[16];
  mtNonce(ackPktId, myNodeId, nonce);
  if (useAead) {
    uint8_t aad[8];
    detail::wr32(aad + 0, myNodeId);
    detail::wr32(aad + 4, toNodeId);
    if (!detail::aesCcmEncrypt(psk, pskLen, nonce, aad, sizeof(aad), pb, pbLen, out + 16, MT_AEAD_TAG_LEN))
      return 0;
  } else {
    detail::aesCtr(psk, pskLen, nonce, pb, out + 16, pbLen);
  }
  return 16 + wireBodyLen;
}

// Build a wire-compatible Meshtastic TRACEROUTE_APP (portnum=70) RouteDiscovery request.
// Supports both standard AES-CTR and Meshtastic 2.8+ AES-CCM channel AEAD.
inline size_t mtEncodeTraceroute(
    uint8_t* out,
    size_t maxLen,
    uint32_t myNodeId,
    uint32_t toNodeId,
    uint32_t pktId,
    const uint8_t* psk = MT_DEFAULT_PSK,
    const char* channelName = "LongFast",
    uint8_t hopLimit = 5,
    size_t pskLen = 16,
    bool useAead = false) {
  if (!out || myNodeId == 0 || toNodeId == 0 || toNodeId == 0xFFFFFFFFu || pktId == 0)
    return 0;
  // Data { portnum=70 (TRACEROUTE_APP), payload="" (empty RouteDiscovery), want_response=true }
  uint8_t pb[12];
  size_t pbLen = 0;
  pb[pbLen++] = (1 << 3) | 0; pb[pbLen++] = 70; // portnum = TRACEROUTE_APP
  pb[pbLen++] = (2 << 3) | 2; pb[pbLen++] = 0;  // payload length = 0
  pb[pbLen++] = (3 << 3) | 0; pb[pbLen++] = 1;  // want_response = true

  size_t wireBodyLen = pbLen + (useAead ? MT_AEAD_TAG_LEN : 0);
  if (16 + wireBodyLen > maxLen) return 0;

  detail::wr32(out + 0, toNodeId);
  detail::wr32(out + 4, myNodeId);
  detail::wr32(out + 8, pktId);
  uint8_t hl = hopLimit & 0x07;
  out[12] = uint8_t((hl << 5) | 0x08 | hl); // want_ack = 1
  out[13] = useAead ? mtAeadChannelHash(channelName, psk, pskLen)
                    : mtChannelHash(channelName, psk, pskLen);
  out[14] = 0;
  out[15] = 0;

  uint8_t nonce[16];
  mtNonce(pktId, myNodeId, nonce);
  if (useAead) {
    uint8_t aad[8];
    detail::wr32(aad + 0, myNodeId);
    detail::wr32(aad + 4, toNodeId);
    if (!detail::aesCcmEncrypt(psk, pskLen, nonce, aad, sizeof(aad), pb, pbLen, out + 16, MT_AEAD_TAG_LEN))
      return 0;
  } else {
    detail::aesCtr(psk, pskLen, nonce, pb, out + 16, pbLen);
  }
  return 16 + wireBodyLen;
}

// Build a Meshtastic NODEINFO_APP (portnum=4) User broadcast/reply announcing our callsign.
inline size_t mtEncodeNodeInfo(
    uint8_t* out,
    size_t maxLen,
    uint32_t srcNodeId,
    uint32_t pktId,
    const char* longName,
    const char* shortName = nullptr,
    uint32_t destNodeId = 0xFFFFFFFFu,
    const uint8_t* psk = MT_DEFAULT_PSK,
    const char* channelName = "LongFast",
    uint8_t hopLimit = 3,
    size_t pskLen = 16) {
  if (!out || srcNodeId == 0 || srcNodeId == 0xFFFFFFFFu || !longName || !*longName) return 0;
  char idStr[16];
  // "!%08x" lowercase hex user id
  static constexpr const char* kHexDigits = "0123456789abcdef";
  idStr[0] = '!';
  for (int i = 0; i < 8; ++i) idStr[1 + i] = kHexDigits[(srcNodeId >> ((7 - i) * 4)) & 0x0Fu];
  idStr[9] = '\0';

  char sName[5] = {0};
  if (shortName && *shortName) {
    strncpy(sName, shortName, 4);
  } else {
    strncpy(sName, longName, 4);
  }
  sName[4] = '\0';

  uint8_t userPb[96];
  size_t up = 0;
  auto putStr = [&](uint8_t fnum, const char* s) {
    size_t sl = strlen(s);
    userPb[up++] = uint8_t((fnum << 3) | 2);
    up += detail::writeVarint(userPb + up, uint32_t(sl));
    memcpy(userPb + up, s, sl);
    up += sl;
  };
  putStr(1, idStr);
  putStr(2, longName);
  putStr(3, sName);
  userPb[up++] = (5 << 3) | 0; // hw_model = 50 (T_DECK) / generic
  up += detail::writeVarint(userPb + up, 50u);

  uint8_t pb[128];
  size_t pbLen = 0;
  pb[pbLen++] = (1 << 3) | 0; pb[pbLen++] = 4; // portnum = NODEINFO_APP (4)
  pb[pbLen++] = (2 << 3) | 2;
  pbLen += detail::writeVarint(pb + pbLen, uint32_t(up));
  memcpy(pb + pbLen, userPb, up);
  pbLen += up;

  if (16 + pbLen > maxLen) return 0;
  detail::wr32(out + 0, destNodeId);
  detail::wr32(out + 4, srcNodeId);
  detail::wr32(out + 8, pktId);
  uint8_t hl = hopLimit & 0x07;
  out[12] = uint8_t((hl << 5) | hl);
  out[13] = mtChannelHash(channelName, psk, pskLen);
  out[14] = 0;
  out[15] = 0;

  uint8_t nonce[16];
  mtNonce(pktId, srcNodeId, nonce);
  detail::aesCtr(psk, pskLen, nonce, pb, out + 16, pbLen);
  return 16 + pbLen;
}

inline bool mtDecodeFrame(
    const uint8_t* raw,
    size_t len,
    MtDecoded& out,
    const uint8_t* psk = MT_DEFAULT_PSK,
    const char* channelName = "LongFast",
    size_t pskLen = 16) {
  out = MtDecoded{};
  if (!raw || len <= 16) return false;
  out.dest = detail::rd32(raw + 0);
  out.src = detail::rd32(raw + 4);
  out.pktId = detail::rd32(raw + 8);
  if (out.src == 0 || out.src == 0xFFFFFFFFu) return false;
  uint8_t flags = raw[12];
  uint8_t hopLimit = flags & 0x07;
  uint8_t hopStart = (flags >> 5) & 0x07;
  out.wantAck = (flags & 0x08) != 0;
  out.viaMqtt = (flags & 0x10) != 0;
  out.hops = (hopStart >= hopLimit) ? uint8_t(hopStart - hopLimit) : 0;
  out.channelHash = raw[13];
  out.relayNode = raw[15];
  out.isBroadcast = (out.dest == 0xFFFFFFFFu);

  const uint8_t ctrHash  = mtChannelHash(channelName, psk, pskLen);
  const uint8_t aeadHash = uint8_t(ctrHash ^ MT_AEAD_HASH_XOR);
  if (out.channelHash != ctrHash && out.channelHash != aeadHash) return true;

  size_t rawPayloadLen = len - 16;
  if (rawPayloadLen > 255) return true;
  uint8_t plain[256];
  uint8_t nonce[16];
  mtNonce(out.pktId, out.src, nonce);
  size_t ctLen = rawPayloadLen;
  if (out.channelHash == aeadHash && rawPayloadLen > MT_AEAD_TAG_LEN) {
    // Meshtastic 2.8+ AES-CCM channel AEAD: L=2, M=12, AAD = [from LE32][to LE32]
    uint8_t aad[8];
    detail::wr32(aad + 0, out.src);
    detail::wr32(aad + 4, out.dest);
    if (detail::aesCcmDecrypt(psk, pskLen, nonce, aad, sizeof(aad), raw + 16, rawPayloadLen, plain, MT_AEAD_TAG_LEN)) {
      ctLen = rawPayloadLen - MT_AEAD_TAG_LEN;
      out.aead = true;
    } else if (out.channelHash == ctrHash) {
      detail::aesCtr(psk, pskLen, nonce, raw + 16, plain, ctLen);
    } else {
      return true;
    }
  } else if (out.channelHash == ctrHash) {
    detail::aesCtr(psk, pskLen, nonce, raw + 16, plain, ctLen);
  } else {
    return true;
  }

  // Parse protobuf meshtastic.Data fields (1=portnum, 2=payload, 6=request_id fixed32)
  size_t pos = 0;
  const uint8_t* body = nullptr;
  size_t bodyLen = 0;
  bool gotPort = false;
  while (pos < ctLen) {
    uint32_t tag = 0;
    if (!detail::readVarint(plain, ctLen, pos, tag)) return true;
    uint32_t fnum = tag >> 3;
    uint32_t wire = tag & 7;
    if (fnum == 0) return true;
    if (wire == 0) {
      uint32_t v = 0;
      if (!detail::readVarint(plain, ctLen, pos, v)) return true;
      if (fnum == 1) { out.portnum = v; gotPort = true; }
      else if (fnum == 3) { out.wantResponse = (v != 0); }
      else if (fnum == 9 && (v & 0x02u)) { out.wantResponse = true; }
    } else if (wire == 2) {
      uint32_t sz = 0;
      if (!detail::readVarint(plain, ctLen, pos, sz) || pos + sz > ctLen) return true;
      if (fnum == 2) { body = plain + pos; bodyLen = sz; }
      pos += sz;
    } else if (wire == 5) {
      if (pos + 4 > ctLen) return true;
      if (fnum == 6) out.requestId = detail::rd32(plain + pos);
      pos += 4;
    } else if (wire == 1) {
      if (pos + 8 > ctLen) return true;
      pos += 8;
    } else {
      return true;
    }
  }
  if (!gotPort) return true;
  out.decrypted = true;
  if (out.portnum == 1 && body && bodyLen > 0) {
    size_t n = bodyLen < sizeof(out.text) - 1 ? bodyLen : sizeof(out.text) - 1;
    memcpy(out.text, body, n);
    out.text[n] = '\0';
  } else if (out.portnum == 3 && body && bodyLen > 0) {
    // POSITION_APP (portnum=3): field 1=latitude_i (sfixed32), 2=longitude_i (sfixed32),
    // field 3=altitude (int32 varint), field 9=altitude_hae (sint32 zigzag)
    bool gotAlt = false;
    size_t pp = 0;
    while (pp < bodyLen) {
      uint32_t ptag = 0;
      if (!detail::readVarint(body, bodyLen, pp, ptag)) break;
      uint32_t pf = ptag >> 3, pw = ptag & 7;
      if (pw == 5) {
        if (pp + 4 > bodyLen) break;
        int32_t sv = int32_t(detail::rd32(body + pp));
        if (pf == 1) out.latE7 = sv;
        else if (pf == 2) out.lonE7 = sv;
        pp += 4;
      } else if (pw == 0) {
        uint32_t pv = 0;
        if (!detail::readVarint(body, bodyLen, pp, pv)) break;
        if (pf == 3) { out.altM = int32_t(pv); gotAlt = true; }
        else if (pf == 9 && !gotAlt) { out.altM = detail::zigzagDecode32(pv); }
      } else if (pw == 2) {
        uint32_t psz = 0;
        if (!detail::readVarint(body, bodyLen, pp, psz) || pp + psz > bodyLen) break;
        pp += psz;
      } else if (pw == 1) {
        if (pp + 8 > bodyLen) break;
        pp += 8;
      } else {
        break;
      }
    }
    out.hasPos = (out.latE7 != 0 || out.lonE7 != 0);
  } else if (out.portnum == 4 && body && bodyLen > 0) {
    // NODEINFO_APP (portnum=4): User{2=long_name, 3=short_name, 7=role, 8=public_key(32)}
    size_t up = 0;
    while (up < bodyLen) {
      uint32_t utag = 0;
      if (!detail::readVarint(body, bodyLen, up, utag)) break;
      uint32_t uf = utag >> 3, uw = utag & 7;
      if (uw == 2) {
        uint32_t usz = 0;
        if (!detail::readVarint(body, bodyLen, up, usz) || up + usz > bodyLen) break;
        if (uf == 2 && usz > 0) {
          size_t n = usz < sizeof(out.userLong) - 1 ? usz : sizeof(out.userLong) - 1;
          memcpy(out.userLong, body + up, n);
          out.userLong[n] = '\0';
        } else if (uf == 3 && usz > 0) {
          size_t n = usz < sizeof(out.userShort) - 1 ? usz : sizeof(out.userShort) - 1;
          memcpy(out.userShort, body + up, n);
          out.userShort[n] = '\0';
        } else if (uf == 8 && usz == 32) {
          memcpy(out.pubKey, body + up, 32);
          out.hasPubKey = true;
        }
        up += usz;
      } else if (uw == 0) {
        uint32_t uv = 0;
        if (!detail::readVarint(body, bodyLen, up, uv)) break;
        if (uf == 7) out.userRole = uint8_t(uv > 0xFFu ? 0xFFu : uv);
      } else if (uw == 5) {
        if (up + 4 > bodyLen) break;
        up += 4;
      } else if (uw == 1) {
        if (up + 8 > bodyLen) break;
        up += 8;
      } else {
        break;
      }
    }
  } else if (out.portnum == 70 && body) {
    // TRACEROUTE_APP (portnum=70): RouteDiscovery {
    //   1: repeated fixed32 route, 2: repeated int32 snr_towards,
    //   3: repeated fixed32 route_back, 4: repeated int32 snr_back }
    size_t tp = 0;
    while (tp < bodyLen) {
      uint32_t ttag = 0;
      if (!detail::readVarint(body, bodyLen, tp, ttag)) break;
      uint32_t tf = ttag >> 3, tw = ttag & 7;
      if (tw == 5) {
        if (tp + 4 > bodyLen) break;
        uint32_t id = detail::rd32(body + tp);
        if (tf == 1 && out.traceFwdCount < 6)  out.traceFwd[out.traceFwdCount++] = id;
        if (tf == 3 && out.traceBackCount < 6) out.traceBack[out.traceBackCount++] = id;
        tp += 4;
      } else if (tw == 0) {
        uint32_t sv = 0;
        if (!detail::readVarint(body, bodyLen, tp, sv)) break;
        int8_t s8 = int8_t(int32_t(sv));
        if (tf == 2 && out.traceFwdCount > 0 && out.traceFwdCount <= 6)  out.traceSnrFwd[out.traceFwdCount - 1] = s8;
        if (tf == 4 && out.traceBackCount > 0 && out.traceBackCount <= 6) out.traceSnrBack[out.traceBackCount - 1] = s8;
      } else if (tw == 2) {
        uint32_t tsz = 0;
        if (!detail::readVarint(body, bodyLen, tp, tsz) || tp + tsz > bodyLen) break;
        size_t end = tp + tsz;
        if (tf == 1 || tf == 3) {
          while (tp + 4 <= end) {
            uint32_t id = detail::rd32(body + tp);
            if (tf == 1 && out.traceFwdCount < 6)  out.traceFwd[out.traceFwdCount++] = id;
            if (tf == 3 && out.traceBackCount < 6) out.traceBack[out.traceBackCount++] = id;
            tp += 4;
          }
        } else if (tf == 2 || tf == 4) {
          uint8_t si = 0;
          while (tp < end && si < 6) {
            uint32_t sv = 0;
            if (!detail::readVarint(body, end, tp, sv)) break;
            if (tf == 2) out.traceSnrFwd[si++] = int8_t(int32_t(sv));
            else         out.traceSnrBack[si++] = int8_t(int32_t(sv));
          }
        }
        tp = end;
      } else if (tw == 1) {
        if (tp + 8 > bodyLen) break;
        tp += 8;
      } else {
        break;
      }
    }
  } else if (out.portnum == 5) {
    // ROUTING_APP: decode Routing.error_reason (field 3, varint; absent or 0 = NONE / ACK)
    out.routingErr = 0;
    size_t rp = 0;
    while (body && rp < bodyLen) {
      uint32_t rtag = 0;
      if (!detail::readVarint(body, bodyLen, rp, rtag)) break;
      uint32_t rf = rtag >> 3, rw = rtag & 7;
      if (rw == 0) {
        uint32_t rv = 0;
        if (!detail::readVarint(body, bodyLen, rp, rv)) break;
        if (rf == 3) out.routingErr = int32_t(rv);
      } else if (rw == 2) {
        uint32_t rsz = 0;
        if (!detail::readVarint(body, bodyLen, rp, rsz) || rp + rsz > bodyLen) break;
        rp += rsz;
      } else if (rw == 5) {
        if (rp + 4 > bodyLen) break;
        rp += 4;
      } else if (rw == 1) {
        if (rp + 8 > bodyLen) break;
        rp += 8;
      } else {
        break;
      }
    }
  }
  return true;
}

// ---------- MeshCore GRP_TXT & ADVERT Codec ----------
struct McDecoded {
  uint8_t routeType = 0;
  uint8_t payloadType = 0; // 2=TXT_MSG, 3=ACK, 4=ADVERT, 5=GRP_TXT
  uint8_t pathHashBytes = 1; // 1, 2, or 3 bytes per hop
  uint8_t hops = 0;
  uint8_t hopPathCount = 0;
  uint8_t hopPath[4] = {0};  // first byte of up to 4 relay hashes in path
  uint8_t channelHash = 0;
  uint8_t advertType = 0;  // §13: 1=Chat, 2=Repeater, 3=RoomServer, 4=Sensor
  uint32_t pubkeyPrefix = 0;
  uint32_t timestamp = 0;
  bool decrypted = false;
  bool hasPos = false;
  int32_t latE7 = 0;
  int32_t lonE7 = 0;
  char sender[36] = {0};
  char text[160] = {0};
};

inline uint8_t mcChannelHash(const uint8_t psk[16]) {
  uint8_t digest[32];
  detail::sha256(psk, 16, digest);
  return digest[0];
}

inline size_t mcEncodeGrpTxt(
    uint8_t* out,
    size_t maxLen,
    const char* senderName,
    const char* text,
    uint32_t timestamp,
    const uint8_t psk[16] = MC_PUBLIC_PSK,
    uint8_t pathHashBytes = 1) {
  if (!out || !text || !*text) return 0;
  if (pathHashBytes < 1 || pathHashBytes > 3) pathHashBytes = 1;
  uint8_t plain[208] = {0};
  detail::wr32(plain + 0, timestamp);
  plain[4] = 0; // flags = plain text
  size_t pos = 5;
  if (senderName && *senderName) {
    size_t sl = strlen(senderName);
    if (sl > 24) sl = 24;
    memcpy(plain + pos, senderName, sl);
    pos += sl;
    plain[pos++] = ':';
    plain[pos++] = ' ';
  }
  size_t tl = strlen(text);
  if (pos + tl > 192) tl = 192 - pos;
  memcpy(plain + pos, text, tl);
  pos += tl;

  size_t ctLen = (pos + 15) & ~size_t(15);
  if (ctLen == 0) ctLen = 16;
  if (2 + 3 + ctLen > maxLen) return 0;

  uint8_t rk[176];
  detail::aes128Expand(psk, rk);
  uint8_t ct[208];
  for (size_t off = 0; off < ctLen; off += 16) {
    detail::aes128EncryptBlock(rk, plain + off, ct + off);
  }
  uint8_t mac[32];
  detail::hmacSha256(psk, 16, ct, ctLen, mac);

  out[0] = uint8_t((5 << 2) | 1); // payload_type=5 (GRP_TXT), route_type=1 (FLOOD)
  // MeshCore v1.14+ path_len byte: bits 7..6 = (hash_size - 1), bits 5..0 = hop_count (0 on TX)
  out[1] = uint8_t(((pathHashBytes - 1) & 0x03) << 6);
  out[2] = mcChannelHash(psk);
  out[3] = mac[0];
  out[4] = mac[1];
  memcpy(out + 5, ct, ctLen);
  return 5 + ctLen;
}

inline bool mcDecodeFrame(
    const uint8_t* raw,
    size_t len,
    McDecoded& out,
    const uint8_t psk[16] = MC_PUBLIC_PSK) {
  out = McDecoded{};
  if (!raw || len < 3) return false;
  uint8_t hdr = raw[0];
  out.routeType = hdr & 0x03;
  out.payloadType = (hdr >> 2) & 0x0F;
  size_t pathPos = (out.routeType == 0 || out.routeType == 3) ? 5 : 1;
  if (pathPos >= len) return false;
  uint8_t pathField = raw[pathPos];
  uint8_t hashSize = uint8_t(((pathField >> 6) & 0x03) + 1);
  if (hashSize > 3) return false;
  out.pathHashBytes = hashSize;
  out.hops = pathField & 0x3F;
  size_t off = pathPos + 1 + size_t(out.hops) * size_t(hashSize);
  if (off >= len) return false;
  out.hopPathCount = (out.hops > 4) ? 4 : out.hops;
  for (uint8_t h = 0; h < out.hopPathCount; ++h) {
    out.hopPath[h] = raw[pathPos + 1 + size_t(h) * size_t(hashSize)];
  }

  const uint8_t* body = raw + off;
  size_t bodyLen = len - off;

  // MeshCore §11.7 ADVERT (payloadType == 4): pubkey(32) || timestamp_le(4) || sig(64) || app_data(0..32)
  if (out.payloadType == 4 && bodyLen >= 100 && bodyLen <= 132) {
    out.pubkeyPrefix = detail::rd32(body + 0);
    out.timestamp    = detail::rd32(body + 32);
    out.decrypted    = true; // cleartext signed identity beacon
    size_t adLen = bodyLen - 100;
    if (adLen > 0) {
      const uint8_t* ad = body + 100;
      uint8_t flags = ad[0];
      out.advertType = flags & 0x0Fu;
      bool hasLatLon = (flags & 0x10u) != 0;
      bool hasFeat1  = (flags & 0x20u) != 0;
      bool hasFeat2  = (flags & 0x40u) != 0;
      bool hasName   = (flags & 0x80u) != 0;
      size_t ao = 1;
      if (hasLatLon) {
        if (adLen - ao < 8) return true;
        int32_t latE6 = int32_t(detail::rd32(ad + ao));
        int32_t lonE6 = int32_t(detail::rd32(ad + ao + 4));
        ao += 8;
        if (latE6 != 0 || lonE6 != 0) {
          out.hasPos = true;
          out.latE7  = latE6 * 10;
          out.lonE7  = lonE6 * 10;
        }
      }
      if (hasFeat1) { if (adLen - ao < 2) return true; ao += 2; }
      if (hasFeat2) { if (adLen - ao < 2) return true; ao += 2; }
      if (hasName && ao < adLen) {
        size_t nl = adLen - ao;
        if (nl >= sizeof(out.sender)) nl = sizeof(out.sender) - 1;
        memcpy(out.sender, ad + ao, nl);
        out.sender[nl] = '\0';
      }
    }
    return true;
  }

  if (out.payloadType != 5 || bodyLen < 3 + 16) return true;

  out.channelHash = body[0];
  if (out.channelHash != mcChannelHash(psk)) return true;

  size_t ctLen = bodyLen - 3;
  if (ctLen % 16 != 0 || ctLen > 224) return true;

  uint8_t mac[32];
  detail::hmacSha256(psk, 16, body + 3, ctLen, mac);
  if (mac[0] != body[1] || mac[1] != body[2]) return true;

  uint8_t rk[176];
  detail::aes128Expand(psk, rk);
  uint8_t plain[224];
  for (size_t i = 0; i < ctLen; i += 16) {
    detail::aes128DecryptBlock(rk, body + 3 + i, plain + i);
  }
  out.timestamp = detail::rd32(plain);
  out.decrypted = true;

  // Null-terminated UTF-8 payload starts at byte 5
  size_t maxStr = ctLen - 5;
  size_t strLen = 0;
  while (strLen < maxStr && plain[5 + strLen] != 0) ++strLen;
  const char* s = reinterpret_cast<const char*>(plain + 5);

  // Split "<Sender>: <Body>" if present
  const char* sep = nullptr;
  for (size_t i = 1; i + 1 < strLen && i <= 32; ++i) {
    if (s[i] == ':' && s[i + 1] == ' ') { sep = s + i; break; }
  }
  if (sep) {
    size_t sl = size_t(sep - s);
    if (sl >= sizeof(out.sender)) sl = sizeof(out.sender) - 1;
    memcpy(out.sender, s, sl);
    out.sender[sl] = '\0';
    const char* msgStart = sep + 2;
    size_t ml = strLen - size_t(msgStart - s);
    if (ml >= sizeof(out.text)) ml = sizeof(out.text) - 1;
    memcpy(out.text, msgStart, ml);
    out.text[ml] = '\0';
  } else {
    size_t ml = strLen < sizeof(out.text) - 1 ? strLen : sizeof(out.text) - 1;
    memcpy(out.text, s, ml);
    out.text[ml] = '\0';
  }
  return true;
}

} // namespace nexus::codec
