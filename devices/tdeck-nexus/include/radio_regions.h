#pragma once
// Official Meshtastic & MeshCore regional LoRa band plans and modem presets.
// Header-only & host-testable (identical math runs on ESP32-S3 and C++20 tests).

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace nexus::regions {

struct RegionDef {
  const char* code;       // e.g. "US", "EU_868"
  const char* label;      // short UI display label
  float freqStartMhz;     // Meshtastic sub-band start
  float freqEndMhz;       // Meshtastic sub-band end
  int8_t maxTxDbm;        // regulatory cap (clamped to SX1262/LR1110 22 dBm)
  uint8_t defaultMcPreset;
  float spacingMhz;       // inter-channel guard gap (e.g. 0.4 MHz on EU_866)
  float paddingMhz;       // per-edge channel padding (e.g. 0.0375 on EU_866, 0.0104 on EU_N_868)
  uint8_t overrideSlot;   // >0 forces 1-based default slot (e.g. 1 on EU_N_868)
};

struct MtPresetDef {
  const char* name;
  const char* shortName;
  float bwKhz;
  uint8_t sf;
  uint8_t cr;             // RadioLib denominator: 5 = 4/5, 8 = 4/8
};

struct McPresetDef {
  const char* name;
  const char* shortName;
  float freqMhz;
  float bwKhz;
  uint8_t sf;
  uint8_t cr;             // RadioLib denominator: 5 = 4/5, 8 = 4/8
  uint16_t preamble;
};

static constexpr uint8_t REGION_COUNT = 8;
static constexpr RegionDef REGIONS[REGION_COUNT] = {
  // code,       label,             start,   end,     maxDbm, defaultMc, spacing, padding,  ovrSlot
  {"US",       "US (902-928)",     902.0f,  928.0f,  22,     0,         0.0f,    0.0f,     0},
  {"EU_868",   "EU_868 (869.5)",   869.4f,  869.65f, 22,     1,         0.0f,    0.0f,     0},
  {"UK_868",   "UK_868 (869.5)",   869.4f,  869.65f, 22,     1,         0.0f,    0.0f,     0},
  {"ANZ",      "ANZ (915-928)",    915.0f,  928.0f,  22,     3,         0.0f,    0.0f,     0},
  {"NZ_865",   "NZ_865 (864-868)", 864.0f,  868.0f,  22,     4,         0.0f,    0.0f,     0},
  {"EU_433",   "EU_433 (433-434)", 433.0f,  434.0f,  10,     5,         0.0f,    0.0f,     0},
  // Meshtastic 2.8+ European SRD / Narrow sub-bands (appended to preserve NVS indices 0..5)
  {"EU_866",   "EU_866 (865-867)", 865.6f,  867.6f,  22,     1,         0.4f,    0.0375f,  0},
  {"EU_N_868", "EU_N_868 (869.5)", 869.4f,  869.65f, 22,     1,         0.0f,    0.0104f,  1},
};

static constexpr uint8_t MT_PRESET_LONG_FAST  = 0;
static constexpr uint8_t MT_PRESET_LONG_TURBO = 8;

static constexpr uint8_t MT_PRESET_COUNT = 14;
static constexpr MtPresetDef MT_PRESETS[MT_PRESET_COUNT] = {
  {"LongFast",     "LF",  250.0f, 11, 5},
  {"MediumFast",   "MF",  250.0f,  9, 5},
  {"MediumSlow",   "MS",  250.0f, 10, 5},
  {"ShortFast",    "SF",  250.0f,  7, 5},
  {"ShortSlow",    "SS",  250.0f,  8, 5},
  {"LongMod",      "LM",  125.0f, 11, 8}, // Official Meshtastic DisplayFormatters wire/hash name ("LongMod")
  {"LongSlow",     "LS",  125.0f, 12, 8},
  {"ShortTurbo",   "ST",  500.0f,  7, 5},
  // Meshtastic 2.8+ presets (appended at 8..13 to preserve NVS indices 0..7; supported on SX1262 & LR1110)
  {"LongTurbo",    "LT",  500.0f, 11, 8}, // Meshtastic 2.8+ US default (Slot 14 = 908.750 MHz)
  {"MediumTurbo",  "MT",  500.0f,  9, 5},
  {"LiteFast",     "LiF", 125.0f,  9, 5},
  {"LiteSlow",     "LiS", 125.0f, 10, 5},
  {"NarrowFast",   "NF",   62.5f,  7, 6},
  {"NarrowSlow",   "NS",   62.5f,  8, 6},
};

static constexpr uint8_t MC_PRESET_COUNT = 7;
static constexpr McPresetDef MC_PRESETS[MC_PRESET_COUNT] = {
  {"US/CA Narrow",  "US",    910.525f,  62.5f,  7, 5, 32},
  {"EU/UK Narrow",  "EU-N",  869.618f,  62.5f,  8, 8, 32},
  {"EU/UK Long",    "EU-L",  869.525f, 250.0f, 11, 5, 16},
  {"AU/NZ Narrow",  "ANZ",   915.800f, 250.0f, 10, 5, 16},
  {"NZ Narrow",     "NZ",    864.625f,  62.5f,  7, 5, 32},
  {"EU 433 Narrow", "EU433", 433.650f,  62.5f,  8, 8, 32},
  {"US/CA SF8",     "US8",   910.525f,  62.5f,  8, 8, 32},
};

struct CustomRfOverride {
  bool enabled = false;
  float freqMhz = 906.875f;
  float bwKhz = 250.0f;
  uint8_t sf = 11;        // 7..12
  uint8_t cr = 5;         // 5..8 (4/5..4/8)
  uint16_t preamble = 16; // 8, 12, 16, 24, 32
};

static constexpr uint8_t RF_BW_COUNT = 4;
static constexpr float RF_BW_STEPS[RF_BW_COUNT] = {62.5f, 125.0f, 250.0f, 500.0f};
static constexpr uint8_t RF_PRE_COUNT = 5;
static constexpr uint16_t RF_PRE_STEPS[RF_PRE_COUNT] = {8, 12, 16, 24, 32};

inline float stepRfBw(float cur, int dir) {
  int best = 0;
  float bestDiff = 9999.0f;
  for (int i = 0; i < RF_BW_COUNT; ++i) {
    float d = cur > RF_BW_STEPS[i] ? (cur - RF_BW_STEPS[i]) : (RF_BW_STEPS[i] - cur);
    if (d < bestDiff) { bestDiff = d; best = i; }
  }
  return RF_BW_STEPS[(best + RF_BW_COUNT + dir) % RF_BW_COUNT];
}

inline uint16_t stepRfPreamble(uint16_t cur, int dir) {
  int best = 2;
  for (int i = 0; i < RF_PRE_COUNT; ++i) {
    if (RF_PRE_STEPS[i] == cur) { best = i; break; }
  }
  return RF_PRE_STEPS[(best + RF_PRE_COUNT + dir) % RF_PRE_COUNT];
}

inline float clampRfFreq(float f) {
  if (f < 410.0f) return 410.0f;
  if (f > 930.0f) return 930.0f;
  return f;
}

// Official Meshtastic djb2 hash for default frequency slot derivation
inline uint32_t djb2(const char* s) {
  uint32_t h = 5381u;
  if (!s) return h;
  while (*s) {
    h = ((h << 5) + h) + uint8_t(*s++);
  }
  return h;
}

inline uint16_t mtNumSlots(uint8_t regionIdx, uint8_t presetIdx) {
  const auto& r = REGIONS[regionIdx % REGION_COUNT];
  const auto& p = MT_PRESETS[presetIdx % MT_PRESET_COUNT];
  float bwMhz = p.bwKhz / 1000.0f;
  float edges = r.spacingMhz + (r.paddingMhz * 2.0f);
  float denom = edges + bwMhz;
  if (denom <= 0.0001f) return 1;
  int n = int(((r.freqEndMhz - r.freqStartMhz + r.spacingMhz) / denom) + 0.5f);
  return uint16_t(n < 1 ? 1 : n);
}

// Compute Meshtastic center frequency (MHz). customSlot == 0 means AUTO (overrideSlot or djb2 hash).
inline float mtCalcFreqMhz(uint8_t regionIdx, uint8_t presetIdx, uint16_t customSlot,
                           uint16_t& outSlot, uint16_t& outNumSlots,
                           const char* channelName = nullptr) {
  const auto& r = REGIONS[regionIdx % REGION_COUNT];
  const auto& p = MT_PRESETS[presetIdx % MT_PRESET_COUNT];
  float bwMhz = p.bwKhz / 1000.0f;
  float edges = r.spacingMhz + (r.paddingMhz * 2.0f);
  float slotWidth = bwMhz + edges;
  outNumSlots = mtNumSlots(regionIdx, presetIdx);
  if (customSlot >= 1 && customSlot <= outNumSlots) {
    outSlot = customSlot;
  } else if (r.overrideSlot >= 1 && r.overrideSlot <= outNumSlots) {
    outSlot = r.overrideSlot;
  } else {
    const char* hashKey = (channelName && *channelName) ? channelName : p.name;
    outSlot = uint16_t((djb2(hashKey) % outNumSlots) + 1u);
  }
  return r.freqStartMhz + (bwMhz * 0.5f) + r.paddingMhz + float(outSlot - 1u) * slotWidth;
}

inline int8_t findRegionByCode(const char* code) {
  if (!code || !*code) return -1;
  for (uint8_t i = 0; i < REGION_COUNT; ++i) {
    if (strcmp(REGIONS[i].code, code) == 0) return int8_t(i);
  }
  return -1;
}

inline int8_t findMtPresetByName(const char* name) {
  if (!name || !*name) return -1;
  if (strcmp(name, "LongModerate") == 0) return 5; // legacy display alias for "LongMod"
  for (uint8_t i = 0; i < MT_PRESET_COUNT; ++i) {
    if (strcmp(MT_PRESETS[i].name, name) == 0) return int8_t(i);
  }
  return -1;
}

// True when a primary Meshtastic channel name is blank or tracks a standard modem preset name
// (so switching between LongFast, LongTurbo, MediumFast, etc. auto-syncs CH0's channelHash).
inline bool isMtPresetChannelName(const char* name) {
  return !name || !*name || findMtPresetByName(name) >= 0;
}

// Returns the companion Meshtastic 2.7/2.8 default preset (LongTurbo 8 <-> LongFast 0) when
// the region band is wide enough for 500 kHz (>=1.0 MHz: US, ANZ, NZ_865, EU_433), else -1.
inline int8_t mtCompanion28Preset(uint8_t regionIdx, uint8_t activePresetIdx) {
  const auto& r = REGIONS[regionIdx % REGION_COUNT];
  if ((r.freqEndMhz - r.freqStartMhz) < 1.0f) return -1;
  uint8_t p = activePresetIdx % MT_PRESET_COUNT;
  if (p == MT_PRESET_LONG_FAST)  return int8_t(MT_PRESET_LONG_TURBO);
  if (p == MT_PRESET_LONG_TURBO) return int8_t(MT_PRESET_LONG_FAST);
  return -1;
}

inline int8_t findMcPresetByName(const char* name) {
  if (!name || !*name) return -1;
  for (uint8_t i = 0; i < MC_PRESET_COUNT; ++i) {
    if (strcmp(MC_PRESETS[i].name, name) == 0) return int8_t(i);
  }
  return -1;
}

} // namespace nexus::regions
