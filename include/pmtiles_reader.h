// SPDX-License-Identifier: MIT
// PMTiles v3 offline map reader (header parser, Hilbert tile ID, varint directory lookup).
// Written from the public Protomaps PMTiles v3 specification; design inspired by geekgarage/dualmesh (MIT).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace nexus {
namespace pmtiles {

constexpr size_t HeaderSize = 127;

enum Compression : uint8_t {
  CompUnknown = 0,
  CompNone = 1,
  CompGzip = 2,
  CompBrotli = 3,
  CompZstd = 4
};

enum TileType : uint8_t {
  TileUnknown = 0,
  TileMvt = 1,
  TilePng = 2,
  TileJpeg = 3,
  TileWebp = 4,
  TileAvif = 5
};

struct Header {
  uint8_t version = 0;
  uint64_t rootOffset = 0, rootLength = 0;
  uint64_t metaOffset = 0, metaLength = 0;
  uint64_t leafOffset = 0, leafLength = 0;
  uint64_t dataOffset = 0, dataLength = 0;
  uint64_t addressedTiles = 0, tileEntries = 0, tileContents = 0;
  bool clustered = false;
  uint8_t internalCompression = 0;
  uint8_t tileCompression = 0;
  uint8_t tileType = 0;
  uint8_t minZoom = 0, maxZoom = 0;
  int32_t minLonE7 = 0, minLatE7 = 0, maxLonE7 = 0, maxLatE7 = 0;
  uint8_t centerZoom = 0;
  int32_t centerLonE7 = 0, centerLatE7 = 0;

  bool contains(double lat, double lon) const {
    int32_t la = int32_t(lat * 1e7), lo = int32_t(lon * 1e7);
    return la >= minLatE7 && la <= maxLatE7 && lo >= minLonE7 && lo <= maxLonE7;
  }
};

struct DirEntry {
  uint64_t tileId = 0;
  uint64_t offset = 0;
  uint32_t length = 0;
  uint32_t runLength = 0; // 0 => leaf directory pointer
};

inline uint64_t rd64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
  return v;
}

inline int32_t rd32s(const uint8_t* p) {
  uint32_t v = uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
  return int32_t(v);
}

inline bool parseHeader(const uint8_t* buf, size_t len, Header& h) {
  if (!buf || len < HeaderSize) return false;
  if (memcmp(buf, "PMTiles", 7) != 0) return false;
  if (buf[7] != 3) return false;
  h.version = buf[7];
  h.rootOffset = rd64(buf + 8);
  h.rootLength = rd64(buf + 16);
  h.metaOffset = rd64(buf + 24);
  h.metaLength = rd64(buf + 32);
  h.leafOffset = rd64(buf + 40);
  h.leafLength = rd64(buf + 48);
  h.dataOffset = rd64(buf + 56);
  h.dataLength = rd64(buf + 64);
  h.addressedTiles = rd64(buf + 72);
  h.tileEntries = rd64(buf + 80);
  h.tileContents = rd64(buf + 88);
  h.clustered = buf[96] == 1;
  h.internalCompression = buf[97];
  h.tileCompression = buf[98];
  h.tileType = buf[99];
  h.minZoom = buf[100];
  h.maxZoom = buf[101];
  h.minLonE7 = rd32s(buf + 102);
  h.minLatE7 = rd32s(buf + 106);
  h.maxLonE7 = rd32s(buf + 110);
  h.maxLatE7 = rd32s(buf + 114);
  h.centerZoom = buf[118];
  h.centerLonE7 = rd32s(buf + 119);
  h.centerLatE7 = rd32s(buf + 123);
  return h.minZoom <= h.maxZoom;
}

// Convert XYZ tile coordinate (z, x, y) to PMTiles v3 Hilbert TileID.
inline uint64_t zxyToTileId(uint8_t z, uint32_t x, uint32_t y) {
  if (z == 0) return 0;
  uint64_t base = 0;
  for (uint8_t i = 0; i < z; ++i) base += (uint64_t(1) << (2 * i));
  uint64_t n = uint64_t(1) << z;
  uint64_t tx = x, ty = y, d = 0;
  for (uint64_t s = n >> 1; s > 0; s >>= 1) {
    uint64_t rx = (tx & s) ? 1 : 0;
    uint64_t ry = (ty & s) ? 1 : 0;
    d += s * s * ((3 * rx) ^ ry);
    if (ry == 0) {
      if (rx == 1) {
        tx = n - 1 - tx;
        ty = n - 1 - ty;
      }
      uint64_t tmp = tx; tx = ty; ty = tmp;
    }
  }
  return base + d;
}

inline bool readVarint(const uint8_t* p, size_t len, size_t& pos, uint64_t& out) {
  out = 0;
  unsigned shift = 0;
  while (pos < len && shift < 64) {
    uint8_t b = p[pos++];
    out |= uint64_t(b & 0x7Fu) << shift;
    if ((b & 0x80u) == 0) return true;
    shift += 7;
  }
  return false;
}

// Decode an uncompressed PMTiles v3 directory block into caller-supplied DirEntry buffer.
inline size_t decodeDirectory(const uint8_t* buf, size_t len, DirEntry* out, size_t maxEntries) {
  size_t pos = 0;
  uint64_t n = 0;
  if (!readVarint(buf, len, pos, n) || n > maxEntries) return 0;
  uint64_t lastId = 0;
  for (size_t i = 0; i < n; ++i) {
    uint64_t delta = 0;
    if (!readVarint(buf, len, pos, delta)) return 0;
    lastId += delta;
    out[i].tileId = lastId;
  }
  for (size_t i = 0; i < n; ++i) {
    uint64_t run = 0;
    if (!readVarint(buf, len, pos, run)) return 0;
    out[i].runLength = uint32_t(run);
  }
  for (size_t i = 0; i < n; ++i) {
    uint64_t l = 0;
    if (!readVarint(buf, len, pos, l)) return 0;
    out[i].length = uint32_t(l);
  }
  for (size_t i = 0; i < n; ++i) {
    uint64_t rawOff = 0;
    if (!readVarint(buf, len, pos, rawOff)) return 0;
    if (rawOff == 0 && i > 0) out[i].offset = out[i - 1].offset + out[i - 1].length;
    else out[i].offset = rawOff > 0 ? rawOff - 1 : 0;
  }
  return size_t(n);
}

// Binary search a decoded directory for target tileId.
inline const DirEntry* findTile(const DirEntry* entries, size_t n, uint64_t tileId) {
  if (!entries || n == 0) return nullptr;
  size_t lo = 0, hi = n;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    if (entries[mid].tileId <= tileId) lo = mid + 1;
    else hi = mid;
  }
  if (lo == 0) return nullptr;
  const DirEntry& e = entries[lo - 1];
  if (e.runLength == 0) return &e; // leaf directory covers [e.tileId .. next.tileId)
  if (tileId < e.tileId + e.runLength) return &e;
  return nullptr;
}

}  // namespace pmtiles
}  // namespace nexus
