#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Nexus GO Sky-Spy: Passive ASTM F3411 / ASD-STAN OpenDroneID + UAV OUI + Camera Signature Recon
// Inspired by colonelpanichacks/Sky-Spy (MIT), opendroneid-core-c (Apache-2.0),
// colonelpanichacks/ouispy-detector (MIT), and kernelpanic0x11/Scout (MIT).
//  - Decodes ASTM F3411 OpenDroneID over 802.11 Beacon Vendor IE (FA:0B:BC / 0x0D),
//    802.11 Wi-Fi NAN Public Action frames (51:6F:9A:01:00:00, svc 88:69:19:9D:92:09),
//    and Bluetooth LE Service Data (UUID 0xFFFA, App 0x0D).
//  - Passively detects UAV / Drone manufacturer 802.11 OUIs & SSIDs (DJI, Autel, Parrot,
//    Skydio, Yuneec, Tello) AND wireless surveillance/LPR/body camera signatures (Flock Safety,
//    Axon, WatchGuard, Genetec, Utility) with High/Medium confidence tiers.
// Header-only & host-testable in C++17/C++20 with zero Arduino dependencies.

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

namespace nexus::skyspy {

static constexpr size_t ODID_MSG_LEN = 25;
static constexpr size_t ODID_ID_LEN  = 20;
static constexpr size_t ODID_STR_LEN = 23;

struct OuiVendor {
  uint8_t     oui[3];
  const char* vendor;
};

// Curated IEEE UAV / Drone hardware OUI prefixes (passive 802.11 beacon/probe recon)
static constexpr OuiVendor UAV_OUI_TABLE[] = {
  {{0x60, 0x60, 0x1F}, "DJI"},
  {{0x34, 0xD2, 0x62}, "DJI"},
  {{0x48, 0x1C, 0xB9}, "DJI"},
  {{0x04, 0xA8, 0x5A}, "DJI"},
  {{0x58, 0xB8, 0x58}, "DJI"},
  {{0x8C, 0x58, 0x23}, "DJI"},
  {{0x9C, 0x5A, 0x8A}, "DJI"},
  {{0xE4, 0x7A, 0x2C}, "DJI"},
  {{0xD4, 0xD9, 0x19}, "DJI"},
  {{0x18, 0xD7, 0x93}, "Autel"},
  {{0xEC, 0x5B, 0x73}, "Autel"},
  {{0x90, 0x03, 0xB7}, "Parrot"},
  {{0xA0, 0x14, 0x3D}, "Parrot"},
  {{0x00, 0x12, 0x1C}, "Parrot"},
  {{0x00, 0x26, 0x7E}, "Parrot"},
  {{0x38, 0x1D, 0x14}, "Skydio"},
  {{0x64, 0x69, 0x4E}, "Skydio"},
  {{0xE0, 0xB6, 0xF5}, "Yuneec"},
  {{0x90, 0x3A, 0xE6}, "DroneID"},
  {{0xFA, 0x0B, 0xBC}, "ASTM-RID"},
};

inline uint16_t rd16le(const uint8_t* p) {
  return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

inline int32_t rd32le_i(const uint8_t* p) {
  uint32_t u = uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
               (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
  return int32_t(u);
}

inline void copyCleanAscii(char* dst, size_t dstCap, const uint8_t* src, size_t srcLen) {
  if (!dst || dstCap == 0) return;
  size_t out = 0;
  for (size_t i = 0; i < srcLen && out + 1 < dstCap; ++i) {
    uint8_t c = src[i];
    if (c == 0) break;
    if (c >= 0x20 && c <= 0x7E) dst[out++] = char(c);
  }
  while (out > 0 && dst[out - 1] == ' ') --out;
  dst[out] = '\0';
}

inline bool startsWithIgnoreCase(const char* s, const char* prefix) {
  if (!s || !prefix) return false;
  while (*prefix) {
    char a = *s++;
    char b = *prefix++;
    if (a >= 'A' && a <= 'Z') a = char(a + 32);
    if (b >= 'A' && b <= 'Z') b = char(b + 32);
    if (a != b) return false;
  }
  return true;
}

inline bool containsIgnoreCase(const char* haystack, const char* needle) {
  if (!haystack || !needle || !*needle) return false;
  for (const char* p = haystack; *p; ++p) {
    if (startsWithIgnoreCase(p, needle)) return true;
  }
  return false;
}

inline bool isHexRun(const char* s, size_t minLen, bool exactLen = false) {
  if (!s) return false;
  size_t n = 0;
  while (s[n]) {
    char c = s[n];
    bool hx = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!hx) return false;
    ++n;
  }
  return exactLen ? (n == minLen) : (n >= minLen);
}

enum CamConfidence : uint8_t {
  CAM_NONE = 0,
  CAM_MED  = 1,
  CAM_HIGH = 2,
};

struct CamMatch {
  CamConfidence conf;
  const char*   vendor;
  const char*   reason;
  constexpr CamMatch(CamConfidence c = CAM_NONE, const char* v = nullptr, const char* r = nullptr)
      : conf(c), vendor(v), reason(r) {}
};

struct CamOuiEntry {
  uint8_t       oui[3];
  CamConfidence conf;
  const char*   vendor;
  const char*   reason;
};

// Curated surveillance / LPR / body camera OUI signatures (kernelpanic0x11/Scout, MIT)
static constexpr CamOuiEntry CAM_OUI_TABLE[] = {
  // Flock Safety's own IEEE registration (high confidence)
  {{0xB4, 0x1E, 0x52}, CAM_HIGH, "Flock", "flock oui"},
  // Field-observed camera radio & battery OUIs (medium confidence)
  {{0x24, 0xB2, 0xB9}, CAM_MED, "Flock", "radio oui"},
  {{0xF4, 0x6A, 0xDD}, CAM_MED, "Flock", "radio oui"},
  {{0xD8, 0xF3, 0xBC}, CAM_MED, "Flock", "radio oui"},
  {{0xC0, 0x35, 0x32}, CAM_MED, "Flock", "radio oui"},
  {{0x70, 0xC9, 0x4E}, CAM_MED, "Flock", "radio oui"},
  {{0x3C, 0x91, 0x80}, CAM_MED, "Flock", "radio oui"},
  {{0x08, 0x3A, 0x88}, CAM_MED, "Flock", "radio oui"},
  {{0x14, 0x5A, 0xFC}, CAM_MED, "Flock", "radio oui"},
  {{0x80, 0x30, 0x49}, CAM_MED, "Flock", "radio oui"},
  {{0x9C, 0x2F, 0x9D}, CAM_MED, "Flock", "radio oui"},
  {{0xE0, 0x0A, 0xF6}, CAM_MED, "Flock", "radio oui"},
  {{0xE4, 0xAA, 0xEA}, CAM_MED, "Flock", "radio oui"},
  {{0x00, 0xF4, 0x8D}, CAM_MED, "Flock", "radio oui"},
  {{0xB8, 0x35, 0x32}, CAM_MED, "Flock", "radio oui"},
  {{0x94, 0x08, 0x53}, CAM_MED, "Flock", "radio oui"},
  {{0x74, 0x4C, 0xA1}, CAM_MED, "Flock", "radio oui"},
  {{0xF8, 0xA2, 0xD6}, CAM_MED, "Flock", "radio oui"},
  {{0xE8, 0xD0, 0xFC}, CAM_MED, "Flock", "radio oui"},
  {{0xE0, 0x4F, 0x43}, CAM_MED, "Flock", "radio oui"},
  {{0xB8, 0x1E, 0xA4}, CAM_MED, "Flock", "radio oui"},
  {{0x70, 0x08, 0x94}, CAM_MED, "Flock", "radio oui"},
  {{0x3C, 0x71, 0xBF}, CAM_MED, "Flock", "radio oui"},
  {{0x64, 0x6E, 0x69}, CAM_MED, "Flock", "radio oui"},
  {{0x48, 0x27, 0xEA}, CAM_MED, "Flock", "radio oui"},
  {{0xA4, 0xCF, 0x12}, CAM_MED, "Flock", "radio oui"},
  {{0x58, 0x8E, 0x81}, CAM_MED, "Flock", "battery oui"},
  {{0xEC, 0x1B, 0xBD}, CAM_MED, "Flock", "battery oui"},
  {{0x90, 0x35, 0xEA}, CAM_MED, "Flock", "battery oui"},
  {{0x94, 0x34, 0x69}, CAM_MED, "Flock", "battery oui"},
  {{0xF0, 0x82, 0xC0}, CAM_MED, "Flock", "battery oui"},
  {{0xD0, 0x39, 0x57}, CAM_MED, "Flock", "radio oui"},
  {{0x58, 0x00, 0xE3}, CAM_MED, "Flock", "radio oui"},
  {{0x5C, 0x93, 0xA2}, CAM_MED, "Flock", "radio oui"},
  {{0x38, 0x5B, 0x44}, CAM_MED, "Flock", "radio oui"},
  {{0x14, 0xB5, 0xCD}, CAM_MED, "Flock", "radio oui"},
};

inline CamMatch lookupCameraSsid(const char* ssid) {
  if (!ssid || !*ssid) return {};
  // Downgrade benign "flock guest" / "flock freight" mentions before general "flock"
  if (startsWithIgnoreCase(ssid, "flock-") || startsWithIgnoreCase(ssid, "flock ")) {
    const char* rest = ssid + 6;
    while (*rest == '-' || *rest == ' ') ++rest;
    if (startsWithIgnoreCase(rest, "guest") || startsWithIgnoreCase(rest, "freight")) {
      return {CAM_MED, "Flock", "flock mention"};
    }
  }
  if (startsWithIgnoreCase(ssid, "flockcam"))   return {CAM_HIGH, "Flock", "flockcam ssid"};
  if (startsWithIgnoreCase(ssid, "pigvision"))  return {CAM_HIGH, "Flock", "pigvision ssid"};
  if (startsWithIgnoreCase(ssid, "flock-") && isHexRun(ssid + 6, 6, true))
    return {CAM_HIGH, "Flock", "flock ssid"};
  if (startsWithIgnoreCase(ssid, "flock"))      return {CAM_HIGH, "Flock", "flock ssid"};
  if (containsIgnoreCase(ssid, "flck"))         return {CAM_HIGH, "Flock", "flck ssid"};
  if (containsIgnoreCase(ssid, "fs ext battery")) return {CAM_HIGH, "Flock", "battery ssid"};
  if (startsWithIgnoreCase(ssid, "fs-") && isHexRun(ssid + 3, 4, false))
    return {CAM_HIGH, "Flock", "flock ssid"};
  if (containsIgnoreCase(ssid, "watchguard"))   return {CAM_MED, "WatchGuard", "watchguard"};
  if (containsIgnoreCase(ssid, "autovu"))       return {CAM_MED, "Genetec", "autovu ssid"};
  if (containsIgnoreCase(ssid, "genetec"))      return {CAM_MED, "Genetec", "genetec ssid"};
  if (containsIgnoreCase(ssid, "utility"))      return {CAM_MED, "Utility", "utility ssid"};
  if (containsIgnoreCase(ssid, "axon"))         return {CAM_MED, "Axon", "axon ssid"};
  return {};
}

inline CamMatch lookupCameraBleName(const char* name) {
  if (!name || !*name) return {};
  if (startsWithIgnoreCase(name, "penguin"))        return {CAM_HIGH, "Flock", "penguin ble"};
  if (startsWithIgnoreCase(name, "fs ext battery")) return {CAM_HIGH, "Flock", "battery ble"};
  if (startsWithIgnoreCase(name, "fs-") && isHexRun(name + 3, 4, false))
    return {CAM_HIGH, "Flock", "flock ble"};
  if (startsWithIgnoreCase(name, "flockcam"))       return {CAM_HIGH, "Flock", "flockcam ble"};
  if (startsWithIgnoreCase(name, "pigvision"))      return {CAM_HIGH, "Flock", "pigvision ble"};
  if (startsWithIgnoreCase(name, "flock"))          return {CAM_HIGH, "Flock", "flock ble"};
  if (startsWithIgnoreCase(name, "rwls-"))          return {CAM_HIGH, "Flock", "rwls ble"};
  if (startsWithIgnoreCase(name, "axon"))           return {CAM_MED,  "Axon",  "axon ble"};
  return {};
}

inline CamMatch lookupCameraBleCompany(uint16_t companyId) {
  if (companyId == 0x09C8u) return {CAM_HIGH, "Flock", "battery ble"};
  return {};
}

inline CamMatch lookupCameraOui(const uint8_t mac[6]) {
  if (!mac) return {};
  for (size_t i = 0; i < sizeof(CAM_OUI_TABLE) / sizeof(CAM_OUI_TABLE[0]); ++i) {
    if (mac[0] == CAM_OUI_TABLE[i].oui[0] &&
        mac[1] == CAM_OUI_TABLE[i].oui[1] &&
        mac[2] == CAM_OUI_TABLE[i].oui[2]) {
      return {CAM_OUI_TABLE[i].conf, CAM_OUI_TABLE[i].vendor, CAM_OUI_TABLE[i].reason};
    }
  }
  return {};
}

// High evidence always wins over medium evidence across SSID, BLE name, BLE company ID, and OUI.
inline CamMatch classifyCamera(const char* ssid, const char* bleName,
                               const uint8_t mac[6], uint16_t bleCompanyId = 0xFFFFu) {
  CamMatch c[4] = {
    lookupCameraSsid(ssid),
    lookupCameraBleName(bleName),
    lookupCameraBleCompany(bleCompanyId),
    lookupCameraOui(mac),
  };
  for (int i = 0; i < 4; ++i) if (c[i].conf == CAM_HIGH) return c[i];
  for (int i = 0; i < 4; ++i) if (c[i].conf == CAM_MED)  return c[i];
  return {};
}

inline const char* lookupUavOui(const uint8_t mac[6]) {
  if (!mac) return nullptr;
  for (size_t i = 0; i < sizeof(UAV_OUI_TABLE) / sizeof(UAV_OUI_TABLE[0]); ++i) {
    if (mac[0] == UAV_OUI_TABLE[i].oui[0] &&
        mac[1] == UAV_OUI_TABLE[i].oui[1] &&
        mac[2] == UAV_OUI_TABLE[i].oui[2]) {
      return UAV_OUI_TABLE[i].vendor;
    }
  }
  return nullptr;
}

inline const char* lookupUavSsid(const char* ssid) {
  if (!ssid || !*ssid) return nullptr;
  if (startsWithIgnoreCase(ssid, "RID-") || startsWithIgnoreCase(ssid, " UAS-") ||
      startsWithIgnoreCase(ssid, "UAS-")) return "RemoteID";
  if (startsWithIgnoreCase(ssid, "DJI-") || startsWithIgnoreCase(ssid, "MAVIC") ||
      startsWithIgnoreCase(ssid, "PHANTOM") || startsWithIgnoreCase(ssid, "SPARK-") ||
      startsWithIgnoreCase(ssid, "TELLO-")) return "DJI";
  if (startsWithIgnoreCase(ssid, "AUTEL") || startsWithIgnoreCase(ssid, "EVO-")) return "Autel";
  if (startsWithIgnoreCase(ssid, "SKYDIO")) return "Skydio";
  if (startsWithIgnoreCase(ssid, "ANAFI") || startsWithIgnoreCase(ssid, "BEBOP")) return "Parrot";
  return nullptr;
}

inline const char* uaTypeShort(uint8_t uaType) {
  switch (uaType & 0x0Fu) {
    case 1:  return "FIXED";
    case 2:  return "QUAD";
    case 3:  return "GYRO";
    case 4:  return "VTOL";
    case 6:  return "GLIDR";
    case 12: return "RCKT";
    default: return "UAV";
  }
}

struct SkyParsedFrame {
  bool     isRemoteId  = false;
  bool     isOuiMatch  = false;
  bool     isCamera    = false;
  uint8_t  camConf     = CAM_NONE;
  uint8_t  mac[6]      = {0};
  int8_t   rssi        = -127;
  uint8_t  channel     = 0;
  uint8_t  uaType      = 0;
  uint8_t  idType      = 0;
  uint8_t  status      = 0; // 1=Ground, 2=Airborne, 3=Emergency
  char     vendor[12]  = {0};
  char     camReason[16] = {0};
  char     ssid[25]    = {0};
  char     uasId[21]   = {0};
  char     opId[21]    = {0};
  char     selfDesc[24]= {0};
  bool     hasPos      = false;
  int32_t  latE7       = 0;
  int32_t  lonE7       = 0;
  int16_t  altGeoM     = -1000;
  int16_t  heightAglM  = -1000;
  float    speedMps    = -1.0f;
  float    vSpeedMps   = 0.0f;
  uint16_t headingDeg  = 361; // 0..359 valid, 361 unknown
  bool     hasPilotPos = false;
  int32_t  pilotLatE7  = 0;
  int32_t  pilotLonE7  = 0;
};

// Decode one 25-byte ASTM F3411 OpenDroneID message
inline bool decodeOdidMessage25(const uint8_t msg[ODID_MSG_LEN], SkyParsedFrame& out) {
  if (!msg) return false;
  const uint8_t msgType = (msg[0] >> 4) & 0x0Fu;
  switch (msgType) {
    case 0: { // BASIC_ID
      uint8_t uaT = msg[1] & 0x0Fu;
      uint8_t idT = (msg[1] >> 4) & 0x0Fu;
      char idBuf[21] = {0};
      copyCleanAscii(idBuf, sizeof(idBuf), msg + 2, ODID_ID_LEN);
      if (idBuf[0] == '\0' && idT == 0) return false;
      // Prefer Serial Number (1) or CAA Reg (2) over UTM/Session IDs if multiple BasicIDs exist
      if (out.uasId[0] == '\0' || idT == 1 || idT == 2) {
        strncpy(out.uasId, idBuf, sizeof(out.uasId) - 1);
        out.uasId[sizeof(out.uasId) - 1] = '\0';
        out.idType = idT;
        if (uaT != 0) out.uaType = uaT;
      }
      out.isRemoteId = true;
      return true;
    }
    case 1: { // LOCATION
      const uint8_t flags = msg[1];
      const bool speedMult = (flags & 0x01u) != 0;
      const bool ewDir     = (flags & 0x02u) != 0;
      out.status = (flags >> 4) & 0x0Fu;

      uint16_t hdg = uint16_t(msg[2]) + (ewDir ? 180u : 0u);
      out.headingDeg = (hdg < 360u) ? hdg : 361u;

      if (msg[3] == 255u && speedMult) {
        out.speedMps = -1.0f;
      } else {
        out.speedMps = speedMult ? (float(msg[3]) * 0.75f + 255.0f * 0.25f)
                                 : (float(msg[3]) * 0.25f);
      }
      int8_t vs = int8_t(msg[4]);
      out.vSpeedMps = (vs == 63) ? 0.0f : (float(vs) * 0.5f);

      int32_t lat = rd32le_i(msg + 5);
      int32_t lon = rd32le_i(msg + 9);
      if ((lat != 0 || lon != 0) &&
          lat >= -900000000 && lat <= 900000000 &&
          lon >= -1800000000 && lon <= 1800000000) {
        out.latE7  = lat;
        out.lonE7  = lon;
        out.hasPos = true;
      }
      out.altGeoM    = int16_t(lroundf(float(rd16le(msg + 15)) * 0.5f - 1000.0f));
      out.heightAglM = int16_t(lroundf(float(rd16le(msg + 17)) * 0.5f - 1000.0f));
      out.isRemoteId = true;
      return true;
    }
    case 2: { // AUTH (valid ODID presence marker)
      out.isRemoteId = true;
      return true;
    }
    case 3: { // SELF_ID
      copyCleanAscii(out.selfDesc, sizeof(out.selfDesc), msg + 2, ODID_STR_LEN);
      out.isRemoteId = true;
      return true;
    }
    case 4: { // SYSTEM (Operator / Takeoff Location)
      int32_t olat = rd32le_i(msg + 2);
      int32_t olon = rd32le_i(msg + 6);
      if ((olat != 0 || olon != 0) &&
          olat >= -900000000 && olat <= 900000000 &&
          olon >= -1800000000 && olon <= 1800000000) {
        out.pilotLatE7  = olat;
        out.pilotLonE7  = olon;
        out.hasPilotPos = true;
      }
      out.isRemoteId = true;
      return true;
    }
    case 5: { // OPERATOR_ID
      copyCleanAscii(out.opId, sizeof(out.opId), msg + 2, ODID_ID_LEN);
      out.isRemoteId = true;
      return true;
    }
    default:
      return false;
  }
}

// Decode either a packed ASTM F3411 MessagePack (0xF_) or a single 25-byte ODID message
inline bool decodeOdidPayload(const uint8_t* odid, size_t len, SkyParsedFrame& out) {
  if (!odid || len < ODID_MSG_LEN) return false;
  const uint8_t topType = (odid[0] >> 4) & 0x0Fu;
  if (topType == 0x0Fu) {
    uint8_t singleSz = odid[1];
    uint8_t count    = odid[2];
    if (singleSz != ODID_MSG_LEN || count == 0 || count > 9) return false;
    if (3u + size_t(count) * ODID_MSG_LEN > len) return false;
    bool any = false;
    for (uint8_t i = 0; i < count; ++i) {
      if (decodeOdidMessage25(odid + 3u + size_t(i) * ODID_MSG_LEN, out)) any = true;
    }
    return any;
  }
  return decodeOdidMessage25(odid, out);
}

// Parse Bluetooth LE Advertising Data (AD structures) for ASTM F3411 Service Data (UUID 0xFFFA, App 0x0D)
// AND passive camera BLE signatures (local name + manufacturer company ID 0x09C8).
inline bool parseBleAdvForOdid(const uint8_t* adv, size_t len, const uint8_t mac[6],
                               int8_t rssi, SkyParsedFrame& out) {
  out = SkyParsedFrame{};
  if (!adv || len < 3) return false;
  size_t pos = 0;
  bool hitOdid = false;
  char bleName[25] = {0};
  uint16_t bleCompany = 0xFFFFu;
  while (pos + 1 < len) {
    uint8_t adLen = adv[pos];
    if (adLen == 0 || pos + 1u + adLen > len) break;
    uint8_t adType = adv[pos + 1];
    // 0x16 = Service Data - 16-bit UUID: [0xFA, 0xFF, 0x0D (App Code), msgCounter, 25B+ ODID]
    if (adType == 0x16 && adLen >= 5 + ODID_MSG_LEN &&
        adv[pos + 2] == 0xFA && adv[pos + 3] == 0xFF && adv[pos + 4] == 0x0D) {
      if (decodeOdidPayload(adv + pos + 6, size_t(adLen) - 5u, out)) hitOdid = true;
    } else if ((adType == 0x08 || adType == 0x09) && adLen > 1) {
      copyCleanAscii(bleName, sizeof(bleName), adv + pos + 2, size_t(adLen) - 1u);
    } else if (adType == 0xFF && adLen >= 3) {
      bleCompany = rd16le(adv + pos + 2);
    }
    pos += 1u + adLen;
  }
  if (mac) memcpy(out.mac, mac, 6);
  out.rssi = rssi;
  if (hitOdid) {
    if (const char* v = lookupUavOui(out.mac)) {
      strncpy(out.vendor, v, sizeof(out.vendor) - 1);
    } else {
      strcpy(out.vendor, "BLE-RID");
    }
    return true;
  }
  CamMatch cm = classifyCamera(nullptr, bleName, out.mac, bleCompany);
  if (cm.conf != CAM_NONE) {
    out.isCamera = true;
    out.camConf  = uint8_t(cm.conf);
    if (cm.vendor) strncpy(out.vendor, cm.vendor, sizeof(out.vendor) - 1);
    if (cm.reason) strncpy(out.camReason, cm.reason, sizeof(out.camReason) - 1);
    if (bleName[0]) strncpy(out.ssid, bleName, sizeof(out.ssid) - 1);
    return true;
  }
  return false;
}

// Parse an IEEE 802.11 Management Frame (Beacon 0x80, ProbeResp 0x50, ProbeReq 0x40, NAN Action 0xD0)
// for ASTM F3411 OpenDroneID AND passive UAV OUI/SSID signatures.
inline bool parse80211MgmtFrame(const uint8_t* frame, size_t len, int8_t rssi,
                                uint8_t rxChannel, SkyParsedFrame& out) {
  out = SkyParsedFrame{};
  if (!frame || len < 24) return false;
  // Frame Control byte 0: bits 3..2 = type (00 = Management), bits 7..4 = subtype
  if ((frame[0] & 0x0Cu) != 0x00u) return false;
  const uint8_t subtype = frame[0] & 0xF0u;

  const uint8_t* da    = frame + 4;
  const uint8_t* sa    = frame + 10;
  const uint8_t* bssid = frame + 16;
  memcpy(out.mac, sa, 6);
  out.rssi    = rssi;
  out.channel = rxChannel;

  // 1. Wi-Fi NAN Public Action Frame (DA = 51:6F:9A:01:00:00, Public Action 0x04/0x09, OUI 50:6F:9A:13)
  static constexpr uint8_t NAN_DA[6]     = {0x51, 0x6F, 0x9A, 0x01, 0x00, 0x00};
  static constexpr uint8_t NAN_OUI[4]    = {0x50, 0x6F, 0x9A, 0x13};
  static constexpr uint8_t ODID_SVCID[6] = {0x88, 0x69, 0x19, 0x9D, 0x92, 0x09};
  if (subtype == 0xD0u && len >= 33 && memcmp(da, NAN_DA, 6) == 0) {
    if (frame[24] == 0x04u && frame[25] == 0x09u && memcmp(frame + 26, NAN_OUI, 4) == 0) {
      size_t off = 30;
      while (off + 3 <= len) {
        uint8_t  attrId  = frame[off];
        uint16_t attrLen = rd16le(frame + off + 1);
        off += 3;
        if (off + attrLen > len) break;
        // Service Descriptor Attribute (0x03): [service_id 6B][inst 1B][req_inst 1B][ctrl 1B][info_len 1B][msg_ctr 1B][pack...]
        if (attrId == 0x03u && attrLen >= 11u && memcmp(frame + off, ODID_SVCID, 6) == 0) {
          uint8_t svcCtrl = frame[off + 8];
          if ((svcCtrl & 0x10u) != 0) {
            uint8_t sInfoLen = frame[off + 9];
            if (sInfoLen >= 1u + ODID_MSG_LEN && 10u + size_t(sInfoLen) <= attrLen) {
              decodeOdidPayload(frame + off + 11, size_t(sInfoLen) - 1u, out);
            }
          }
        }
        off += attrLen;
      }
    }
  }

  // 2. Beacon (0x80), Probe Response (0x50), or Probe Request (0x40) Tagged IEs
  if (subtype == 0x80u || subtype == 0x50u || subtype == 0x40u) {
    size_t off = (subtype == 0x40u) ? 24u : 36u;
    while (off + 2 <= len) {
      uint8_t ieId  = frame[off];
      uint8_t ieLen = frame[off + 1];
      off += 2;
      if (off + ieLen > len) break;
      const uint8_t* ie = frame + off;
      if (ieId == 0x00u && ieLen > 0 && ieLen <= 32) {
        copyCleanAscii(out.ssid, sizeof(out.ssid), ie, ieLen);
      } else if (ieId == 0x03u && ieLen == 1 && out.channel == 0) {
        out.channel = ie[0];
      } else if (ieId == 0xDDu && ieLen >= 5) {
        // ASD-STAN / ASTM OpenDroneID Vendor IE: OUI FA:0B:BC, OUI Type 0x0D, [msg_counter], [ODID msg/pack]
        if (ie[0] == 0xFAu && ie[1] == 0x0Bu && ie[2] == 0xBCu && ie[3] == 0x0Du && ieLen >= 5 + ODID_MSG_LEN) {
          decodeOdidPayload(ie + 5, size_t(ieLen) - 5u, out);
        } else if (ie[0] == 0x90u && ie[1] == 0x3Au && ie[2] == 0xE6u) {
          if (ieLen >= 5 + ODID_MSG_LEN) decodeOdidPayload(ie + 5, size_t(ieLen) - 5u, out);
          out.isOuiMatch = true;
          if (!out.vendor[0]) strcpy(out.vendor, "DroneID");
        }
      }
      off += ieLen;
    }
  }

  // 3. Passive UAV Vendor OUI & SSID Watchlist (ouispy-detector style)
  const char* vSa = lookupUavOui(sa);
  const char* vBs = (!vSa && (subtype == 0x80u || subtype == 0x50u)) ? lookupUavOui(bssid) : nullptr;
  const char* vSs = lookupUavSsid(out.ssid);
  const char* matchedVendor = vSa ? vSa : (vBs ? vBs : vSs);
  if (matchedVendor) {
    out.isOuiMatch = true;
    strncpy(out.vendor, matchedVendor, sizeof(out.vendor) - 1);
    out.vendor[sizeof(out.vendor) - 1] = '\0';
  } else if (out.isRemoteId && !out.vendor[0]) {
    strcpy(out.vendor, "RID-UAV");
  }

  // 4. Passive Wireless Camera Signatures (Scout: Flock Safety, Axon, WatchGuard, Genetec, Utility)
  if (!out.isRemoteId && !out.isOuiMatch) {
    CamMatch cm = classifyCamera(out.ssid, nullptr, sa);
    if (cm.conf == CAM_NONE && (subtype == 0x80u || subtype == 0x50u)) {
      cm = classifyCamera(nullptr, nullptr, bssid);
    }
    if (cm.conf != CAM_NONE) {
      out.isCamera = true;
      out.camConf  = uint8_t(cm.conf);
      if (cm.vendor) {
        strncpy(out.vendor, cm.vendor, sizeof(out.vendor) - 1);
        out.vendor[sizeof(out.vendor) - 1] = '\0';
      }
      if (cm.reason) {
        strncpy(out.camReason, cm.reason, sizeof(out.camReason) - 1);
        out.camReason[sizeof(out.camReason) - 1] = '\0';
      }
    }
  }

  return out.isRemoteId || out.isOuiMatch || out.isCamera;
}

struct SkyTrack {
  bool     used        = false;
  bool     isRemoteId  = false;
  bool     isOuiMatch  = false;
  bool     isCamera    = false;
  uint8_t  camConf     = CAM_NONE;
  uint8_t  mac[6]      = {0};
  int8_t   rssi        = -127;
  int8_t   peakRssi    = -127;
  uint8_t  channel     = 0;
  uint8_t  uaType      = 0;
  uint8_t  status      = 0;
  char     vendor[12]  = {0};
  char     camReason[16] = {0};
  char     ssid[25]    = {0};
  char     uasId[21]   = {0};
  char     opId[21]    = {0};
  char     selfDesc[24]= {0};
  bool     hasPos      = false;
  int32_t  latE7       = 0;
  int32_t  lonE7       = 0;
  int16_t  altGeoM     = -1000;
  int16_t  heightAglM  = -1000;
  float    speedMps    = -1.0f;
  uint16_t headingDeg  = 361;
  bool     hasPilotPos = false;
  int32_t  pilotLatE7  = 0;
  int32_t  pilotLonE7  = 0;
  uint32_t packets     = 0;
  uint32_t lastSeenMs  = 0;
};

template <size_t Cap = 16>
class SkyTrackTable {
public:
  void clear() {
    for (size_t i = 0; i < Cap; ++i) tracks_[i] = SkyTrack{};
    totalFrames_ = 0;
  }

  size_t count() const {
    size_t n = 0;
    for (size_t i = 0; i < Cap; ++i) if (tracks_[i].used) ++n;
    return n;
  }

  size_t remoteIdCount() const {
    size_t n = 0;
    for (size_t i = 0; i < Cap; ++i) if (tracks_[i].used && tracks_[i].isRemoteId) ++n;
    return n;
  }

  size_t cameraCount() const {
    size_t n = 0;
    for (size_t i = 0; i < Cap; ++i) if (tracks_[i].used && tracks_[i].isCamera) ++n;
    return n;
  }

  size_t uavCount() const {
    size_t n = 0;
    for (size_t i = 0; i < Cap; ++i) if (tracks_[i].used && !tracks_[i].isCamera) ++n;
    return n;
  }

  uint32_t totalFrames() const { return totalFrames_; }

  // Access i-th active track sorted newest-first (0 = most recently heard)
  const SkyTrack* byRecency(size_t rank) const {
    bool picked[Cap] = {false};
    for (size_t r = 0; r <= rank && r < Cap; ++r) {
      int best = -1;
      for (size_t i = 0; i < Cap; ++i) {
        if (!tracks_[i].used || picked[i]) continue;
        if (best < 0 || tracks_[i].lastSeenMs >= tracks_[best].lastSeenMs) best = int(i);
      }
      if (best < 0) return nullptr;
      picked[best] = true;
      if (r == rank) return &tracks_[best];
    }
    return nullptr;
  }

  // Returns true when this detection represents a brand-new aircraft/OUI track (for 3-chirp alert)
  bool upsert(const SkyParsedFrame& f, uint32_t nowMs) {
    totalFrames_++;
    int slot = -1;
    for (size_t i = 0; i < Cap; ++i) {
      if (tracks_[i].used && memcmp(tracks_[i].mac, f.mac, 6) == 0) {
        slot = int(i);
        break;
      }
    }
    bool isNew = (slot < 0);
    if (isNew) {
      for (size_t i = 0; i < Cap; ++i) {
        if (!tracks_[i].used) { slot = int(i); break; }
      }
      if (slot < 0) {
        slot = 0;
        for (size_t i = 1; i < Cap; ++i) {
          if (tracks_[i].lastSeenMs < tracks_[slot].lastSeenMs) slot = int(i);
        }
      }
      tracks_[slot] = SkyTrack{};
      tracks_[slot].used = true;
      memcpy(tracks_[slot].mac, f.mac, 6);
      tracks_[slot].peakRssi = f.rssi;
    }

    SkyTrack& t = tracks_[slot];
    t.isRemoteId = t.isRemoteId || f.isRemoteId;
    t.isOuiMatch = t.isOuiMatch || f.isOuiMatch;
    if (f.isCamera && !t.isRemoteId && !t.isOuiMatch) {
      t.isCamera = true;
      if (f.camConf >= t.camConf) {
        t.camConf = f.camConf;
        if (f.camReason[0]) {
          strncpy(t.camReason, f.camReason, sizeof(t.camReason) - 1);
          t.camReason[sizeof(t.camReason) - 1] = '\0';
        }
      }
    }
    t.rssi = f.rssi;
    if (f.rssi > t.peakRssi) t.peakRssi = f.rssi;
    if (f.channel) t.channel = f.channel;
    if (f.uaType)  t.uaType  = f.uaType;
    if (f.status)  t.status  = f.status;
    if (f.vendor[0])   { strncpy(t.vendor,   f.vendor,   sizeof(t.vendor) - 1);   t.vendor[sizeof(t.vendor) - 1] = '\0'; }
    if (f.ssid[0])     { strncpy(t.ssid,     f.ssid,     sizeof(t.ssid) - 1);     t.ssid[sizeof(t.ssid) - 1] = '\0'; }
    if (f.uasId[0])    { strncpy(t.uasId,    f.uasId,    sizeof(t.uasId) - 1);    t.uasId[sizeof(t.uasId) - 1] = '\0'; }
    if (f.opId[0])     { strncpy(t.opId,     f.opId,     sizeof(t.opId) - 1);     t.opId[sizeof(t.opId) - 1] = '\0'; }
    if (f.selfDesc[0]) { strncpy(t.selfDesc, f.selfDesc, sizeof(t.selfDesc) - 1); t.selfDesc[sizeof(t.selfDesc) - 1] = '\0'; }
    if (f.hasPos) {
      t.hasPos     = true;
      t.latE7      = f.latE7;
      t.lonE7      = f.lonE7;
      t.altGeoM    = f.altGeoM;
      t.heightAglM = f.heightAglM;
      if (f.speedMps >= 0.0f) t.speedMps = f.speedMps;
      if (f.headingDeg < 360u) t.headingDeg = f.headingDeg;
    }
    if (f.hasPilotPos) {
      t.hasPilotPos = true;
      t.pilotLatE7  = f.pilotLatE7;
      t.pilotLonE7  = f.pilotLonE7;
    }
    t.packets++;
    t.lastSeenMs = nowMs;
    return isNew;
  }

private:
  SkyTrack tracks_[Cap]{};
  uint32_t totalFrames_ = 0;
};

// Format a compact <= 118-char LoRa Mesh Alert string ready to transmit on Meshtastic or MeshCore
inline void formatSkyMeshAlert(const SkyTrack& t, char* out, size_t cap) {
  if (!out || cap == 0) return;
  char macTail[12];
  snprintf(macTail, sizeof(macTail), "%02X:%02X:%02X",
           unsigned(t.mac[3]), unsigned(t.mac[4]), unsigned(t.mac[5]));
  const char* id = t.uasId[0] ? t.uasId : (t.ssid[0] ? t.ssid : macTail);
  if (t.isRemoteId && t.hasPos) {
    int alt = (t.heightAglM > -900) ? int(t.heightAglM) : int(t.altGeoM);
    int spd = (t.speedMps >= 0.0f) ? int(lroundf(t.speedMps)) : 0;
    if (t.hasPilotPos) {
      snprintf(out, cap, "[SKY] RID %.14s %dm %dm/s %.4f,%.4f Op:%.4f,%.4f %ddBm",
               id, alt, spd,
               double(t.latE7) * 1e-7, double(t.lonE7) * 1e-7,
               double(t.pilotLatE7) * 1e-7, double(t.pilotLonE7) * 1e-7,
               int(t.rssi));
    } else {
      snprintf(out, cap, "[SKY] RID %.16s %dm %dm/s @ %.5f,%.5f (%ddBm CH%u)",
               id, alt, spd,
               double(t.latE7) * 1e-7, double(t.lonE7) * 1e-7,
               int(t.rssi), unsigned(t.channel));
    }
  } else if (t.isRemoteId) {
    snprintf(out, cap, "[SKY] RID %.18s (%s) CH%u %ddBm MAC ..:%s",
             id, uaTypeShort(t.uaType), unsigned(t.channel), int(t.rssi), macTail);
  } else if (t.isCamera) {
    snprintf(out, cap, "[CAM-%s] %s (%s) CH%u %ddBm MAC %02X:%02X:%02X:%s",
             t.camConf >= CAM_HIGH ? "HI" : "MED",
             t.vendor[0] ? t.vendor : "Camera",
             t.ssid[0] ? t.ssid : (t.camReason[0] ? t.camReason : "sig"),
             unsigned(t.channel), int(t.rssi),
             unsigned(t.mac[0]), unsigned(t.mac[1]), unsigned(t.mac[2]), macTail);
  } else {
    snprintf(out, cap, "[SKY] UAV-OUI %s (%.16s) CH%u %ddBm MAC %02X:%02X:%02X:%s",
             t.vendor[0] ? t.vendor : "UAV",
             t.ssid[0] ? t.ssid : "probe/bcn",
             unsigned(t.channel), int(t.rssi),
             unsigned(t.mac[0]), unsigned(t.mac[1]), unsigned(t.mac[2]), macTail);
  }
}

} // namespace nexus::skyspy
