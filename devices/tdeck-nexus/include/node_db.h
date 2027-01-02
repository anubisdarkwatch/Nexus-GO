#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Lightweight 64-node Dual-Mesh NodeDB (Meshtastic NODEINFO/POSITION + MeshCore ADVERT)
// and Haversine GPS distance/bearing helpers for Nexus GO Inbox & Foxhunt.
// Inspired by jstockdale/meshy (BSD-3-Clause). Header-only & host-testable in C++17/C++20.

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace nexus::nodedb {

struct NodeEntry {
  bool     used = false;
  uint8_t  net = 0;          // 0 = Meshtastic, 1 = MeshCore
  uint32_t id = 0;           // MT 32-bit NodeNum, or MC pubkeyPrefix / FNV-1a(name)
  char     shortName[6] = {0};
  char     longName[24] = {0};
  uint8_t  role = 0;         // MT User.role or MC AdvertType (1=Chat, 2=Repeater, 3=Room, 4=Sensor)
  bool     hasPubKey = false;
  uint8_t  pubKey[32] = {0};
  bool     hasPos = false;
  int32_t  latE7 = 0;        // degrees * 1e7
  int32_t  lonE7 = 0;        // degrees * 1e7
  int32_t  altM = 0;
  float    lastRssi = -128.0f;
  float    lastSnr = 0.0f;
  uint8_t  lastHops = 0;
  uint32_t lastSeenSec = 0;
};

inline uint32_t hashNameKey(const char* s) {
  uint32_t h = 2166136261u;
  if (!s) return 0;
  for (size_t i = 0; s[i]; ++i) {
    char c = s[i];
    if (c >= 'A' && c <= 'Z') c = char(c + 32);
    h ^= uint8_t(c);
    h *= 16777619u;
  }
  return h ? h : 1u;
}

// Haversine great-circle distance in meters between two WGS84 points (deg * 1e7)
inline float haversineMeters(int32_t lat1E7, int32_t lon1E7, int32_t lat2E7, int32_t lon2E7) {
  static constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
  static constexpr double kEarthR   = 6371000.0;
  double lat1 = (double(lat1E7) * 1e-7) * kDegToRad;
  double lon1 = (double(lon1E7) * 1e-7) * kDegToRad;
  double lat2 = (double(lat2E7) * 1e-7) * kDegToRad;
  double lon2 = (double(lon2E7) * 1e-7) * kDegToRad;
  double dLat = lat2 - lat1;
  double dLon = lon2 - lon1;
  double sdLat = sin(dLat * 0.5);
  double sdLon = sin(dLon * 0.5);
  double a = sdLat * sdLat + cos(lat1) * cos(lat2) * sdLon * sdLon;
  if (a < 0.0) a = 0.0;
  if (a > 1.0) a = 1.0;
  return float(2.0 * kEarthR * asin(sqrt(a)));
}

// Initial forward azimuth in degrees [0..360) from point 1 -> point 2 (0=N, 90=E, 180=S, 270=W)
inline int initialBearingDeg(int32_t lat1E7, int32_t lon1E7, int32_t lat2E7, int32_t lon2E7) {
  static constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
  static constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;
  double lat1 = (double(lat1E7) * 1e-7) * kDegToRad;
  double lon1 = (double(lon1E7) * 1e-7) * kDegToRad;
  double lat2 = (double(lat2E7) * 1e-7) * kDegToRad;
  double lon2 = (double(lon2E7) * 1e-7) * kDegToRad;
  double dLon = lon2 - lon1;
  double y = sin(dLon) * cos(lat2);
  double x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dLon);
  double deg = atan2(y, x) * kRadToDeg;
  int b = int(lround(deg)) % 360;
  if (b < 0) b += 360;
  return b;
}

inline const char* cardinal8(int bearingDeg) {
  static constexpr const char* DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int idx = (((bearingDeg % 360) + 360 + 22) / 45) & 7;
  return DIRS[idx];
}

inline void formatRangeBearing(int32_t refLatE7, int32_t refLonE7,
                               int32_t tgtLatE7, int32_t tgtLonE7,
                               char* out, size_t cap) {
  if (!out || cap == 0) return;
  float distM = haversineMeters(refLatE7, refLonE7, tgtLatE7, tgtLonE7);
  int brg = initialBearingDeg(refLatE7, refLonE7, tgtLatE7, tgtLonE7);
  const char* dir = cardinal8(brg);
  if (distM < 1000.0f) {
    snprintf(out, cap, "%.0fm %s (%d deg)", distM, dir, brg);
  } else {
    snprintf(out, cap, "%.2fkm %s (%d deg)", distM / 1000.0f, dir, brg);
  }
}

template <size_t Cap = 64>
class NodeTable {
public:
  void clear() {
    for (size_t i = 0; i < Cap; ++i) entries_[i] = NodeEntry{};
    clock_ = 0;
  }

  size_t count() const {
    size_t n = 0;
    for (size_t i = 0; i < Cap; ++i) {
      if (entries_[i].used) ++n;
    }
    return n;
  }

  // Number of known peers on one network (0 = Meshtastic, 1 = MeshCore)
  size_t countNet(uint8_t net) const {
    size_t n = 0;
    for (size_t i = 0; i < Cap; ++i) {
      if (entries_[i].used && entries_[i].net == net) ++n;
    }
    return n;
  }

  const NodeEntry* findMt(uint32_t nodeId) const {
    if (nodeId == 0 || nodeId == 0xFFFFFFFFu) return nullptr;
    for (size_t i = 0; i < Cap; ++i) {
      if (entries_[i].used && entries_[i].net == 0 && entries_[i].id == nodeId) {
        return &entries_[i];
      }
    }
    return nullptr;
  }

  const NodeEntry* findMc(const char* name, uint32_t pubPrefix = 0) const {
    uint32_t nk = (name && *name) ? hashNameKey(name) : 0;
    for (size_t i = 0; i < Cap; ++i) {
      if (!entries_[i].used || entries_[i].net != 1) continue;
      if (pubPrefix != 0 && entries_[i].id == pubPrefix) return &entries_[i];
      if (nk != 0 && hashNameKey(entries_[i].longName) == nk) return &entries_[i];
    }
    return nullptr;
  }

  // Match an Inbox/Foxhunt sender label ("!1d77d9f7", "LoneWolf (!d9f7)", or MC callsign)
  const NodeEntry* findBySenderLabel(uint8_t net, const char* label) const {
    if (!label || !*label) return nullptr;
    if (net == 0 || net == 2) {
      // Parse hex "!1d77d9f7" or trailing "(!d9f7)"
      const char* bang = strchr(label, '!');
      if (bang) {
        uint32_t parsed = 0;
        int digits = 0;
        for (const char* p = bang + 1; *p && digits < 8; ++p) {
          char c = *p;
          int v = (c >= '0' && c <= '9') ? (c - '0')
                : (c >= 'a' && c <= 'f') ? (c - 'a' + 10)
                : (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : -1;
          if (v < 0) break;
          parsed = (parsed << 4) | uint32_t(v);
          digits++;
        }
        if (digits == 8) {
          if (const NodeEntry* e = findMt(parsed)) return e;
        } else if (digits == 4) {
          for (size_t i = 0; i < Cap; ++i) {
            if (entries_[i].used && entries_[i].net == 0 && (entries_[i].id & 0xFFFFu) == parsed) {
              return &entries_[i];
            }
          }
        }
      }
      for (size_t i = 0; i < Cap; ++i) {
        if (!entries_[i].used || entries_[i].net != 0) continue;
        if (entries_[i].longName[0] && strncmp(label, entries_[i].longName, strlen(entries_[i].longName)) == 0)
          return &entries_[i];
        if (entries_[i].shortName[0] && strncmp(label, entries_[i].shortName, strlen(entries_[i].shortName)) == 0)
          return &entries_[i];
      }
    }
    if (net == 1 || net == 2) {
      if (const NodeEntry* e = findMc(label, 0)) return e;
    }
    return nullptr;
  }

  NodeEntry& upsertMtUser(uint32_t nodeId, const char* shortName, const char* longName,
                          uint8_t role, bool hasPub, const uint8_t* pubKey32,
                          float rssi, float snr, uint8_t hops, uint32_t nowSec) {
    NodeEntry& e = allocOrGet(0, nodeId, nowSec);
    if (shortName && *shortName) {
      strncpy(e.shortName, shortName, sizeof(e.shortName) - 1);
      e.shortName[sizeof(e.shortName) - 1] = '\0';
    }
    if (longName && *longName) {
      strncpy(e.longName, longName, sizeof(e.longName) - 1);
      e.longName[sizeof(e.longName) - 1] = '\0';
    }
    e.role = role;
    // Trust-on-first-use (TOFU) public-key pinning per meshy [SEC-02]
    if (hasPub && pubKey32 && !e.hasPubKey) {
      memcpy(e.pubKey, pubKey32, 32);
      e.hasPubKey = true;
    }
    touchRf(e, rssi, snr, hops, nowSec);
    return e;
  }

  NodeEntry& upsertMtPosition(uint32_t nodeId, int32_t latE7, int32_t lonE7, int32_t altM,
                              float rssi, float snr, uint8_t hops, uint32_t nowSec) {
    NodeEntry& e = allocOrGet(0, nodeId, nowSec);
    if (latE7 != 0 || lonE7 != 0) {
      e.hasPos = true;
      e.latE7 = latE7;
      e.lonE7 = lonE7;
      e.altM  = altM;
    }
    touchRf(e, rssi, snr, hops, nowSec);
    return e;
  }

  static constexpr size_t capacity() { return Cap; }

  const NodeEntry* at(size_t i) const {
    return (i < Cap && entries_[i].used) ? &entries_[i] : nullptr;
  }

  static bool isRepeater(const NodeEntry& e) {
    if (e.net == 0) return (e.role == 2 || e.role == 3 || e.role == 4 || e.role == 11);
    return (e.role == 2 || e.role == 3);
  }

  NodeEntry& upsertMcAdvert(const char* name, uint8_t advertType, uint32_t pubPrefix,
                            bool hasPos, int32_t latE7, int32_t lonE7,
                            float rssi, float snr, uint8_t hops, uint32_t nowSec,
                            const uint8_t* pubKey32 = nullptr) {
    uint32_t key = pubPrefix ? pubPrefix : hashNameKey(name);
    NodeEntry& e = allocOrGet(1, key ? key : 1u, nowSec);
    if (name && *name) {
      strncpy(e.longName, name, sizeof(e.longName) - 1);
      e.longName[sizeof(e.longName) - 1] = '\0';
      strncpy(e.shortName, name, 4);
      e.shortName[4] = '\0';
    }
    e.role = advertType;
    if (pubKey32) {
      uint8_t acc = 0;
      for (int i = 0; i < 32; ++i) acc |= pubKey32[i];
      if (acc != 0) {
        memcpy(e.pubKey, pubKey32, 32);
        e.hasPubKey = true;
      }
    }
    if (hasPos && (latE7 != 0 || lonE7 != 0)) {
      e.hasPos = true;
      e.latE7 = latE7;
      e.lonE7 = lonE7;
    }
    touchRf(e, rssi, snr, hops, nowSec);
    return e;
  }

  // Format Meshtastic sender for Inbox: "Callsign (!d9f7)" when known, else "!1d77d9f7"
  void formatMtSender(uint32_t nodeId, char* out, size_t cap) const {
    if (!out || cap == 0) return;
    const NodeEntry* e = findMt(nodeId);
    const char* name = (e && e->longName[0]) ? e->longName
                     : ((e && e->shortName[0]) ? e->shortName : nullptr);
    if (name && *name) {
      snprintf(out, cap, "%.16s (!%04lx)", name, (unsigned long)(nodeId & 0xFFFFu));
    } else {
      snprintf(out, cap, "!%08lx", (unsigned long)nodeId);
    }
  }

private:
  NodeEntry& allocOrGet(uint8_t net, uint32_t id, uint32_t nowSec) {
    for (size_t i = 0; i < Cap; ++i) {
      if (entries_[i].used && entries_[i].net == net && entries_[i].id == id) {
        return entries_[i];
      }
    }
    size_t victim = 0;
    bool foundFree = false;
    for (size_t i = 0; i < Cap; ++i) {
      if (!entries_[i].used) { victim = i; foundFree = true; break; }
    }
    if (!foundFree) {
      uint32_t oldest = entries_[0].lastSeenSec;
      for (size_t i = 1; i < Cap; ++i) {
        if (entries_[i].lastSeenSec < oldest) {
          oldest = entries_[i].lastSeenSec;
          victim = i;
        }
      }
    }
    entries_[victim] = NodeEntry{};
    entries_[victim].used = true;
    entries_[victim].net  = net;
    entries_[victim].id   = id;
    entries_[victim].lastSeenSec = nowSec ? nowSec : ++clock_;
    return entries_[victim];
  }

  void touchRf(NodeEntry& e, float rssi, float snr, uint8_t hops, uint32_t nowSec) {
    e.lastRssi = rssi;
    e.lastSnr  = snr;
    e.lastHops = hops;
    e.lastSeenSec = nowSec ? nowSec : ++clock_;
  }

  NodeEntry entries_[Cap]{};
  uint32_t clock_ = 0;
};

// ---------- Dual-Mesh Inbox Network Filter Helpers (ALL / Meshtastic / MeshCore) ----------
enum InboxFilter : uint8_t { INBOX_ALL = 0, INBOX_MT = 1, INBOX_MC = 2 };

template <typename EntryT>
inline bool inboxEntryMatches(const EntryT& e, InboxFilter f) {
  return (f == INBOX_ALL) || (f == INBOX_MT && e.net == 0) || (f == INBOX_MC && e.net == 1);
}

template <typename EntryT, size_t Cap>
inline int inboxCountFiltered(const EntryT (&ring)[Cap], int head, int totalCount, InboxFilter f) {
  int n = 0;
  for (int i = 0; i < totalCount; ++i) {
    int raw = (head - 1 - i + int(Cap)) % int(Cap);
    if (inboxEntryMatches(ring[raw], f)) ++n;
  }
  return n;
}

template <typename EntryT, size_t Cap>
inline int inboxFilteredToRaw(const EntryT (&ring)[Cap], int head, int totalCount, int visRow, InboxFilter f) {
  if (visRow < 0) return -1;
  int seen = 0;
  for (int i = 0; i < totalCount; ++i) {
    int raw = (head - 1 - i + int(Cap)) % int(Cap);
    if (inboxEntryMatches(ring[raw], f)) {
      if (seen == visRow) return raw;
      ++seen;
    }
  }
  return -1;
}

// ---------- Firmware Semver Comparison Helpers (for Quiet Cloud Update Checks) ----------
inline bool parseSemver3(const char* s, int& maj, int& min, int& pat) {
  maj = min = pat = 0;
  if (!s || !*s) return false;
  if (*s == 'v' || *s == 'V') ++s;
  int vals[3] = {0, 0, 0};
  int part = 0;
  bool anyDigit = false;
  for (; *s && part < 3; ++s) {
    if (*s >= '0' && *s <= '9') {
      vals[part] = vals[part] * 10 + (*s - '0');
      anyDigit = true;
    } else if (*s == '.') {
      ++part;
    } else {
      break; // stop at "-aio", "-comm", etc.
    }
  }
  if (!anyDigit) return false;
  maj = vals[0]; min = vals[1]; pat = vals[2];
  return true;
}

// Returns true strictly when remoteVer > curVer (guards against stale CDN downgrades)
inline bool isNewerVersion(const char* remoteVer, const char* curVer) {
  int rMaj, rMin, rPat, cMaj, cMin, cPat;
  if (!parseSemver3(remoteVer, rMaj, rMin, rPat)) return false;
  if (!parseSemver3(curVer, cMaj, cMin, cPat)) return false;
  if (rMaj != cMaj) return rMaj > cMaj;
  if (rMin != cMin) return rMin > cMin;
  return rPat > cPat;
}

inline void shortVersionDigits(const char* ver, char* out, size_t cap) {
  if (!out || cap == 0) return;
  out[0] = '\0';
  if (!ver) return;
  if (*ver == 'v' || *ver == 'V') ++ver;
  size_t n = 0;
  while (ver[n] && ver[n] != '-' && n + 1 < cap) {
    out[n] = ver[n];
    ++n;
  }
  out[n] = '\0';
}

} // namespace nexus::nodedb
