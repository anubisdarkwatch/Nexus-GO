#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Dual-Network Encrypted Direct Messages for Nexus GO:
//   - Meshtastic 2.5+/2.8 PKI Direct Messages (X25519 + SHA-256 + AES-256-CCM, channel 0)
//   - MeshCore Direct Messages (Ed25519 identity, signed Adverts, X25519 shared secret,
//     AES-128-ECB + 2-byte HMAC-SHA256, 4-byte ACK)
// Crypto & wire framing adapted from JonnyNeutron/duo & SquachWatch-CYD (GPL-3.0).

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "lora_crypto.h"
#include "mesh_codec.h"

namespace nexus::dm {

static constexpr size_t MT_PKI_OVERHEAD = 12; // 8-byte CCM tag + 4-byte extraNonce
static constexpr uint8_t MC_ROUTE_FLOOD = 0x01;
static constexpr uint8_t MC_TYPE_TXT    = 0x02;
static constexpr uint8_t MC_TYPE_ACK    = 0x03;
static constexpr uint8_t MC_TYPE_ADVERT = 0x04;

struct Identity {
  bool    mtReady = false;
  uint8_t mtPriv[32] = {0};
  uint8_t mtPub[32]  = {0};

  bool    mcReady = false;
  uint8_t mcSeed[32] = {0};
  uint8_t mcPub[32]  = {0};
  uint8_t mcPrv[64]  = {0};
};

inline bool isAllZero(const uint8_t* p, size_t n) {
  uint8_t acc = 0;
  for (size_t i = 0; i < n; ++i) acc |= p[i];
  return acc == 0;
}

typedef void (*RandomFillFn)(uint8_t* out, size_t len);

// Returns true if a fresh key was generated and should be persisted to NVS.
inline bool initMtIdentity(Identity& id, const uint8_t* savedPriv32, RandomFillFn rnd) {
  bool fresh = false;
  if (savedPriv32 && !isAllZero(savedPriv32, 32)) {
    memcpy(id.mtPriv, savedPriv32, 32);
  } else if (rnd) {
    rnd(id.mtPriv, 32);
    fresh = true;
  } else {
    return false;
  }
  LoraCrypto::x25519Base(id.mtPub, id.mtPriv);
  id.mtReady = true;
  return fresh;
}

inline bool initMcIdentity(Identity& id, const uint8_t* savedSeed32, RandomFillFn rnd) {
  bool fresh = false;
  if (savedSeed32 && !isAllZero(savedSeed32, 32)) {
    memcpy(id.mcSeed, savedSeed32, 32);
  } else if (rnd) {
    rnd(id.mcSeed, 32);
    fresh = true;
  } else {
    return false;
  }
  LoraCrypto::ed25519KeyPair(id.mcSeed, id.mcPub, id.mcPrv);
  id.mcReady = true;
  return fresh;
}

// ---------- Meshtastic 2.5+/2.8 PKI Direct Messages ----------

inline void mtPkiNonce(uint32_t from, uint32_t pktId, uint32_t extraNonce, uint8_t nonce[13]) {
  memset(nonce, 0, 13);
  LoraCrypto::wr32le(nonce + 0, pktId);
  LoraCrypto::wr32le(nonce + 4, extraNonce);
  LoraCrypto::wr32le(nonce + 8, from);
}

inline bool mtDerivePkiKey(const uint8_t myPriv[32], const uint8_t theirPub[32], uint8_t keyOut[32]) {
  uint8_t shared[32];
  if (!LoraCrypto::x25519(shared, myPriv, theirPub)) return false;
  LoraCrypto::sha256(shared, 32, keyOut);
  memset(shared, 0, sizeof(shared));
  return true;
}

inline size_t mtEncodePkiDm(const Identity& id, const uint8_t theirPub[32],
                            uint32_t fromId, uint32_t toId, uint32_t pktId,
                            uint8_t hops, uint32_t extraNonce,
                            const char* text, uint8_t* out, size_t cap) {
  if (!id.mtReady || !theirPub || !text || !text[0] || !out || toId == 0 || toId == 0xFFFFFFFFu) return 0;
  uint8_t key[32];
  if (!mtDerivePkiKey(id.mtPriv, theirPub, key)) return 0;

  // Build Meshtastic Data protobuf: field 1 = portnum (1=TEXT_MESSAGE_APP), field 2 = payload
  size_t tlen = strlen(text);
  if (tlen > 180) tlen = 180;
  uint8_t pb[200];
  size_t p = 0;
  pb[p++] = 0x08; pb[p++] = 0x01; // portnum = 1 (TEXT_MESSAGE_APP)
  pb[p++] = 0x12;                 // field 2 (bytes)
  if (tlen < 128) {
    pb[p++] = uint8_t(tlen);
  } else {
    pb[p++] = uint8_t((tlen & 0x7F) | 0x80);
    pb[p++] = uint8_t(tlen >> 7);
  }
  memcpy(pb + p, text, tlen);
  p += tlen;

  size_t total = 16 + p + MT_PKI_OVERHEAD;
  if (total > cap || total > 255) { memset(key, 0, sizeof(key)); return 0; }

  // 16-byte Meshtastic LoRa header: to, from, id, flags (hopLimit | wantAck=0x08 | hopStart<<5), chHash=0
  LoraCrypto::wr32le(out + 0, toId);
  LoraCrypto::wr32le(out + 4, fromId);
  LoraCrypto::wr32le(out + 8, pktId);
  uint8_t h = (hops > 7) ? 7 : hops;
  out[12] = uint8_t((h & 0x07) | 0x08 | ((h & 0x07) << 5));
  out[13] = 0x00; // channel 0 = PKI
  out[14] = 0x00;
  out[15] = 0x00;

  uint8_t nonce[13];
  mtPkiNonce(fromId, pktId, extraNonce, nonce);
  LoraCrypto::Aes256 aes;
  aes.setKey(key);
  LoraCrypto::ccmSeal(aes, nonce, pb, p, out + 16, out + 16 + p);
  LoraCrypto::wr32le(out + 16 + p + 8, extraNonce);
  memset(&aes, 0, sizeof(aes));
  memset(key, 0, sizeof(key));
  return total;
}

// Attempt to open an incoming Meshtastic PKI DM (chHash == 0, to == myId).
inline bool mtDecodePkiDm(const Identity& id, const uint8_t theirPub[32],
                          const uint8_t* frame, size_t len,
                          char* outText, size_t textCap,
                          uint32_t& outPortNum) {
  if (!id.mtReady || !theirPub || !frame || len <= 16 + MT_PKI_OVERHEAD || !outText || textCap < 2) return false;
  uint32_t from = LoraCrypto::rd32le(frame + 4);
  uint32_t pktId = LoraCrypto::rd32le(frame + 8);
  const uint8_t* ct = frame + 16;
  size_t ctLen = len - 16 - MT_PKI_OVERHEAD;
  if (ctLen == 0 || ctLen > 230) return false;
  const uint8_t* tag = ct + ctLen;
  uint32_t extraNonce = LoraCrypto::rd32le(ct + ctLen + 8);

  uint8_t key[32];
  if (!mtDerivePkiKey(id.mtPriv, theirPub, key)) return false;
  uint8_t nonce[13];
  mtPkiNonce(from, pktId, extraNonce, nonce);
  uint8_t plain[232];
  LoraCrypto::Aes256 aes;
  aes.setKey(key);
  bool ok = LoraCrypto::ccmOpen(aes, nonce, ct, ctLen, tag, plain);
  memset(&aes, 0, sizeof(aes));
  memset(key, 0, sizeof(key));
  if (!ok) return false;

  // Minimal protobuf scan for Data.portnum (field 1) and Data.payload (field 2)
  outPortNum = 0;
  const uint8_t* payload = nullptr;
  size_t payloadLen = 0;
  size_t pos = 0;
  auto readVarint = [&](uint64_t& v) -> bool {
    v = 0;
    int shift = 0;
    while (pos < ctLen && shift < 64) {
      uint8_t b = plain[pos++];
      v |= uint64_t(b & 0x7F) << shift;
      if ((b & 0x80) == 0) return true;
      shift += 7;
    }
    return false;
  };
  while (pos < ctLen) {
    uint64_t tagv = 0;
    if (!readVarint(tagv)) break;
    uint32_t fnum = uint32_t(tagv >> 3);
    uint8_t wire = uint8_t(tagv & 7);
    if (wire == 0) {
      uint64_t v = 0;
      if (!readVarint(v)) break;
      if (fnum == 1) outPortNum = uint32_t(v);
    } else if (wire == 2) {
      uint64_t blen = 0;
      if (!readVarint(blen) || pos + blen > ctLen) break;
      if (fnum == 2) { payload = plain + pos; payloadLen = size_t(blen); }
      pos += size_t(blen);
    } else if (wire == 5) {
      if (pos + 4 > ctLen) break;
      pos += 4;
    } else if (wire == 1) {
      if (pos + 8 > ctLen) break;
      pos += 8;
    } else {
      break;
    }
  }
  if (outPortNum == 1 && payload && payloadLen > 0) {
    size_t copy = (payloadLen < textCap - 1) ? payloadLen : (textCap - 1);
    memcpy(outText, payload, copy);
    outText[copy] = '\0';
    return true;
  }
  return false;
}

// Broadcast Meshtastic NODEINFO_APP (port 4) carrying our X25519 public key (User field 8).
inline size_t mtEncodeNodeInfoWithKey(const Identity& id, uint32_t myId,
                                      const char* shortName, const char* longName,
                                      uint32_t pktId, uint8_t hops,
                                      uint8_t chHash, const uint8_t* psk, size_t pskLen,
                                      uint8_t* out, size_t cap) {
  if (!id.mtReady || !out || !psk || (pskLen != 16 && pskLen != 32)) return 0;
  char idStr[12];
  snprintf(idStr, sizeof(idStr), "!%08lx", (unsigned long)myId);
  char sn[5] = {0};
  strncpy(sn, (shortName && *shortName) ? shortName : "NXS", 4);
  char ln[24] = {0};
  strncpy(ln, (longName && *longName) ? longName : sn, 23);

  // User protobuf: 1=id(str), 2=long_name(str), 3=short_name(str), 8=public_key(32B)
  uint8_t user[120];
  size_t up = 0;
  auto pushStr = [&](uint8_t tag, const char* s) {
    size_t n = strlen(s);
    user[up++] = tag;
    user[up++] = uint8_t(n);
    memcpy(user + up, s, n);
    up += n;
  };
  pushStr(0x0A, idStr);
  pushStr(0x12, ln);
  pushStr(0x1A, sn);
  user[up++] = 0x42; // field 8 (public_key), wire 2
  user[up++] = 32;
  memcpy(user + up, id.mtPub, 32);
  up += 32;

  // Data protobuf: 1=portnum(4=NODEINFO_APP), 2=payload(user)
  uint8_t data[140];
  size_t dp = 0;
  data[dp++] = 0x08; data[dp++] = 0x04;
  data[dp++] = 0x12; data[dp++] = uint8_t(up);
  memcpy(data + dp, user, up);
  dp += up;

  if (16 + dp > cap) return 0;
  LoraCrypto::wr32le(out + 0, 0xFFFFFFFFu);
  LoraCrypto::wr32le(out + 4, myId);
  LoraCrypto::wr32le(out + 8, pktId);
  uint8_t h = (hops > 7) ? 7 : hops;
  out[12] = uint8_t((h & 0x07) | ((h & 0x07) << 5));
  out[13] = chHash;
  out[14] = 0x00;
  out[15] = 0x00;
  uint8_t nonce[16] = {0};
  LoraCrypto::wr32le(nonce + 0, pktId);
  LoraCrypto::wr32le(nonce + 8, myId);
  nexus::codec::detail::aesCtr(psk, pskLen, nonce, data, out + 16, dp);
  return 16 + dp;
}

// Send a Meshtastic ROUTING_APP (port 5) ACK for an incoming PKI DM.
inline size_t mtEncodeRoutingAck(uint32_t myId, uint32_t toId, uint32_t reqPktId,
                                 uint32_t ackPktId, uint8_t hops,
                                 uint8_t chHash, const uint8_t* psk, size_t pskLen,
                                 uint8_t* out, size_t cap) {
  if (!out || !psk || (pskLen != 16 && pskLen != 32)) return 0;
  // Data protobuf: 1=portnum(5=ROUTING_APP), 2=payload(Routing{error_reason=0}), 6=request_id(fixed32)
  uint8_t data[20];
  size_t dp = 0;
  data[dp++] = 0x08; data[dp++] = 0x05; // portnum = 5 (ROUTING_APP)
  data[dp++] = 0x12; data[dp++] = 0x02; data[dp++] = 0x18; data[dp++] = 0x00; // Routing.error_reason = NONE
  data[dp++] = 0x35; // field 6 (request_id), wire 5 (fixed32)
  LoraCrypto::wr32le(data + dp, reqPktId);
  dp += 4;

  if (16 + dp > cap) return 0;
  LoraCrypto::wr32le(out + 0, toId);
  LoraCrypto::wr32le(out + 4, myId);
  LoraCrypto::wr32le(out + 8, ackPktId);
  uint8_t h = (hops > 7) ? 7 : hops;
  out[12] = uint8_t((h & 0x07) | ((h & 0x07) << 5));
  out[13] = chHash;
  out[14] = 0x00;
  out[15] = 0x00;
  uint8_t nonce[16] = {0};
  LoraCrypto::wr32le(nonce + 0, ackPktId);
  LoraCrypto::wr32le(nonce + 8, myId);
  nexus::codec::detail::aesCtr(psk, pskLen, nonce, data, out + 16, dp);
  return 16 + dp;
}

// ---------- MeshCore Ed25519 Signed Adverts & Encrypted DMs ----------

inline uint16_t mcSealSecret(const uint8_t secret[32], const uint8_t* plain, uint16_t plen, uint8_t* out) {
  uint16_t clen = uint16_t((plen + 15) & ~15u);
  if (clen == 0 || clen > 192) return 0;
  uint8_t blk[192] = {0};
  memcpy(blk, plain, plen);
  LoraCrypto::Aes128 aes;
  aes.setKey(secret); // first 16 bytes of 32-byte shared secret
  for (uint16_t off = 0; off < clen; off += 16) {
    aes.encryptBlock(blk + off, out + 2 + off);
  }
  uint8_t mac[32];
  LoraCrypto::hmacSha256(secret, 32, out + 2, clen, mac);
  out[0] = mac[0];
  out[1] = mac[1];
  return uint16_t(2 + clen);
}

inline int mcOpenSecret(const uint8_t secret[32], const uint8_t* in, size_t len, uint8_t* plainOut) {
  if (len < 18 || ((len - 2) & 15u) != 0 || (len - 2) > 192) return -1;
  uint8_t mac[32];
  LoraCrypto::hmacSha256(secret, 32, in + 2, len - 2, mac);
  if (mac[0] != in[0] || mac[1] != in[1]) return -1;
  LoraCrypto::Aes128 aes;
  aes.setKey(secret);
  size_t clen = len - 2;
  for (size_t off = 0; off < clen; off += 16) {
    aes.decryptBlock(in + 2 + off, plainOut + off);
  }
  return int(clen);
}

inline size_t mcEncodeAdvert(const Identity& id, uint32_t stamp, const char* name, uint8_t* out, size_t cap) {
  if (!id.mcReady || !out) return 0;
  size_t nl = name ? strlen(name) : 0;
  if (nl > 24) nl = 24;
  size_t total = 2 + 32 + 4 + 64 + 1 + nl;
  if (total > cap) return 0;

  out[0] = uint8_t((MC_TYPE_ADVERT << 2) | MC_ROUTE_FLOOD);
  out[1] = 0x00; // path_len = 0
  uint8_t* p = out + 2;
  memcpy(p, id.mcPub, 32);
  LoraCrypto::wr32le(p + 32, stamp);
  uint8_t* sig = p + 36;
  uint8_t* app = p + 36 + 64;
  app[0] = uint8_t(0x80 | 0x01); // ADV_NAME_MASK | ADV_TYPE_CHAT
  if (nl) memcpy(app + 1, name, nl);
  size_t appLen = 1 + nl;

  uint8_t msg[32 + 4 + 32];
  memcpy(msg, id.mcPub, 32);
  LoraCrypto::wr32le(msg + 32, stamp);
  memcpy(msg + 36, app, appLen);
  LoraCrypto::ed25519Sign(sig, msg, 36 + appLen, id.mcPub, id.mcPrv);
  return total;
}

inline size_t mcEncodeDirectText(const Identity& id, const uint8_t theirPub[32],
                                 uint32_t stamp, uint8_t attempt, const char* text,
                                 uint8_t* out, size_t cap, uint8_t ack4Out[4]) {
  if (!id.mcReady || !theirPub || !text || !text[0] || !out) return 0;
  uint8_t secret[32];
  if (!LoraCrypto::ed25519KeyExchange(secret, theirPub, id.mcPrv)) return 0;
  size_t tlen = strlen(text);
  if (tlen > 150) tlen = 150;
  uint8_t plain[160];
  LoraCrypto::wr32le(plain, stamp);
  plain[4] = uint8_t(attempt & 3);
  memcpy(plain + 5, text, tlen);
  if (ack4Out) {
    uint8_t h[32];
    LoraCrypto::sha256Two(plain, 5 + tlen, id.mcPub, 32, h);
    memcpy(ack4Out, h, 4);
  }
  uint8_t body[200];
  uint16_t slen = mcSealSecret(secret, plain, uint16_t(5 + tlen), body);
  memset(secret, 0, sizeof(secret));
  if (!slen || size_t(4 + slen) > cap) return 0;
  out[0] = uint8_t((MC_TYPE_TXT << 2) | MC_ROUTE_FLOOD);
  out[1] = 0x00;
  out[2] = theirPub[0];
  out[3] = id.mcPub[0];
  memcpy(out + 4, body, slen);
  return 4 + slen;
}

// Decode incoming MeshCore TXT_MSG (type 0x02) after path bytes have been skipped.
inline bool mcDecodeDirectText(const Identity& id, const uint8_t theirPub[32],
                               const uint8_t* payload, size_t payloadLen,
                               char* outText, size_t textCap, uint8_t ack4Out[4]) {
  if (!id.mcReady || !theirPub || !payload || payloadLen < 20 || !outText || textCap < 2) return false;
  if (payload[0] != id.mcPub[0] || payload[1] != theirPub[0]) return false;
  uint8_t secret[32];
  if (!LoraCrypto::ed25519KeyExchange(secret, theirPub, id.mcPrv)) return false;
  uint8_t plain[200];
  int plen = mcOpenSecret(secret, payload + 2, payloadLen - 2, plain);
  memset(secret, 0, sizeof(secret));
  if (plen < 6) return false;
  size_t n = 0;
  while (5 + n < size_t(plen) && plain[5 + n] != 0 && n < textCap - 1) {
    outText[n] = char(plain[5 + n]);
    ++n;
  }
  outText[n] = '\0';
  if (n == 0) return false;
  if (ack4Out) {
    uint8_t h[32];
    LoraCrypto::sha256Two(plain, 5 + n, theirPub, 32, h);
    memcpy(ack4Out, h, 4);
  }
  return true;
}

inline size_t mcEncodeAck(const uint8_t ack4[4], uint8_t* out, size_t cap) {
  if (!ack4 || !out || cap < 6) return 0;
  out[0] = uint8_t((MC_TYPE_ACK << 2) | MC_ROUTE_FLOOD);
  out[1] = 0x00;
  memcpy(out + 2, ack4, 4);
  return 6;
}

} // namespace nexus::dm
