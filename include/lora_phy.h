// SPDX-License-Identifier: MIT
// LoRa PHY timing and SX126x CAD parameter math (Semtech AN1200.13 / AN1200.48).
// Adapted from geekgarage/dualmesh (MIT License).
#pragma once
#include <stdint.h>

namespace nexus {
namespace phy {

struct LoraProfile {
  const char* name;
  float freq_mhz;
  float bw_khz;
  uint8_t sf;
  uint8_t cr;            // denominator: 5..8 (4/5 .. 4/8)
  uint8_t sync_word;
  uint16_t preamble_syms;
  uint16_t min_air_preamble_syms; // 0 => use preamble_syms
  bool crc_on;
  bool implicit_header;
};

struct CadParams {
  uint8_t symbols;
  uint8_t det_peak;
  uint8_t det_min;
};

inline double symbolUs(const LoraProfile& p) {
  return double(1u << p.sf) * 1000.0 / double(p.bw_khz);
}

// Low Data Rate Optimization is mandatory when symbol time >= 16.38 ms.
inline bool ldro(const LoraProfile& p) {
  return symbolUs(p) >= 16380.0;
}

inline uint16_t planPreambleSyms(const LoraProfile& p) {
  return p.min_air_preamble_syms ? p.min_air_preamble_syms : p.preamble_syms;
}

inline double preambleUs(const LoraProfile& p) {
  return double(p.preamble_syms) * symbolUs(p);
}

inline double planPreambleUs(const LoraProfile& p) {
  return double(planPreambleSyms(p)) * symbolUs(p);
}

inline double syncSyms(const LoraProfile& p) {
  return p.sf < 7 ? 6.25 : 4.25;
}

inline uint32_t airtimeUs(const LoraProfile& p, uint16_t payload_len) {
  const double ts = symbolUs(p);
  const int sf = p.sf, crc = p.crc_on ? 1 : 0, ih = p.implicit_header ? 1 : 0;
  const int de = ldro(p) ? 1 : 0, cr = p.cr - 4;
  const int pl = payload_len;
  int num, den;
  if (sf >= 7) {
    num = 8 * pl - 4 * sf + 28 + 16 * crc - 20 * ih;
    den = 4 * (sf - 2 * de);
  } else {
    num = 8 * pl - 4 * sf + 8 + 16 * crc - 20 * ih;
    den = 4 * sf;
  }
  const int blocks = num > 0 ? (num + den - 1) / den : 0;
  const double n_payload = 8.0 + blocks * (cr + 4);
  const double n_pre = double(p.preamble_syms) + syncSyms(p);
  return uint32_t((n_pre + n_payload) * ts + 0.5);
}

// Semtech AN1200.48 / DS.SX1261-2.W.APP rev 1.1 p.92 CAD parameters.
// Wide-BW profiles (>=250 kHz, e.g. Meshtastic LongFast 250k/SF11 and 2.8 LongTurbo 500k/SF11)
// use 2-symbol CAD (10.2 ms on LongTurbo, 20.5 ms on LongFast) so 65.5 ms LongTurbo preambles
// retain >=10 symbols for sync-word lock AND simultaneous 3-profile (LongFast + LongTurbo + MC)
// EDF CAD stays comfortably under 75% radio utilization.
inline CadParams defaultCad(const LoraProfile& p) {
  if (p.bw_khz >= 250.0f && p.sf <= 11) {
    uint8_t peak = (p.sf <= 8) ? 22 : uint8_t(p.sf + 13); // SF9->22, SF10->23, SF11->24
    return {2, peak, 10};
  }
  switch (p.sf) {
    case 5: case 6: case 7: case 8: return {2, 22, 10};
    case 9:  return {4, 23, 10};
    case 10: return {4, 24, 10};
    case 11: return {4, 24, 10};
    default: return {4, 25, 10};
  }
}

inline uint32_t cadUs(const LoraProfile& p, const CadParams& c, uint32_t fixed_us = 150) {
  return uint32_t((double(c.symbols) + 0.5) * symbolUs(p) + double(fixed_us) + 0.5);
}

}  // namespace phy
}  // namespace nexus
