#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Nexus GO RF Suite:
//  1) Sub-GHz Mesh Spectrum & Waterfall (SX1262 / LR1110 instantaneous RSSI sweep)
//  2) LoRa Foxhunt Signal Tracker (bell-curve + Warmer/Colder trend math inspired by
//     deamonmist/WhereFiCYD-2, MIT License, adapted for 0-hop LoRa RSSI + SNR)
//  3) 256-point Complex I/Q FFT -> 76-bin Waterfall reducer for ESP-SDR 1.85-2.55 GHz
// Header-only & host-testable in C++17/C++20 with zero Arduino dependencies.

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

namespace nexus::rf {

static constexpr int SPEC_BINS = 76; // 76 * 4 px = 304 px exact Nexus GO card width
static constexpr int WF_ROWS   = 40; // 40 waterfall scanlines
static constexpr int FFT_N     = 256;

enum RfToolTab : uint8_t {
  RF_TAB_SUBGHZ  = 0, // 410-930 MHz SX1262/LR1110 ISM band waterfall
  RF_TAB_FOXHUNT = 1, // LoRa Foxhunt bell-curve & Warmer/Colder tracker
  RF_TAB_SDR24   = 2, // 1.85-2.55 GHz ESP-SDR I/Q FFT (S3) / 2.4 GHz Wi-Fi 6 scan (P4)
};

enum FoxTrend : uint8_t {
  FOX_WAIT   = 0,
  FOX_STEADY = 1,
  FOX_WARMER = 2,
  FOX_COLDER = 3,
  FOX_LOST   = 4,
};

// Map dBm [minDbm..maxDbm] -> 0..255 waterfall intensity
inline uint8_t dbmToNorm(float dbm, float minDbm = -122.0f, float maxDbm = -42.0f) {
  if (maxDbm <= minDbm) return 0;
  float t = (dbm - minDbm) * 255.0f / (maxDbm - minDbm);
  if (t <= 0.0f) return 0;
  if (t >= 255.0f) return 255;
  return uint8_t(t + 0.5f);
}

// Anubis Darkwatch RGB565 heat map: obsidian -> cobalt -> cyan -> emerald -> gold -> crimson-hot
inline uint16_t heatColor565(uint8_t v) {
  static constexpr uint8_t STOPS[6][3] = {
    {  6,   4,  14}, // 0: deep obsidian noise floor
    { 18,  44, 132}, // 1: electric cobalt
    { 32, 188, 255}, // 2: bright cyan
    { 30, 232, 144}, // 3: meshtastic emerald
    {255, 176,  32}, // 4: warm gold
    {255,  48,  84}, // 5: hot darkwatch crimson
  };
  float f = (float(v) / 255.0f) * 5.0f;
  int idx = int(f);
  if (idx >= 5) { idx = 4; f = 1.0f; }
  else { f -= float(idx); }
  uint8_t r = uint8_t(STOPS[idx][0] + (STOPS[idx + 1][0] - STOPS[idx][0]) * f);
  uint8_t g = uint8_t(STOPS[idx][1] + (STOPS[idx + 1][1] - STOPS[idx][1]) * f);
  uint8_t b = uint8_t(STOPS[idx][2] + (STOPS[idx + 1][2] - STOPS[idx][2]) * f);
  return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

struct SpectrumWaterfall {
  float startMhz = 902.0f;
  float endMhz   = 928.0f;
  float minDbm   = -122.0f;
  float maxDbm   = -42.0f;
  int8_t curDbm[SPEC_BINS]  = {0};
  int8_t peakDbm[SPEC_BINS] = {0};
  uint8_t wf[WF_ROWS][SPEC_BINS] = {{0}};
  uint8_t wfHead = 0; // most recent row index
  uint32_t sweeps = 0;
  uint8_t peakBin = 0;
  int8_t floorDbm = -118;

  void reset(float fStart, float fEnd, float loDbm = -122.0f, float hiDbm = -42.0f) {
    startMhz = fStart;
    endMhz = (fEnd > fStart + 0.1f) ? fEnd : (fStart + 1.0f);
    minDbm = loDbm;
    maxDbm = hiDbm;
    int8_t initVal = int8_t(loDbm);
    for (int i = 0; i < SPEC_BINS; ++i) {
      curDbm[i] = initVal;
      peakDbm[i] = initVal;
    }
    memset(wf, 0, sizeof(wf));
    wfHead = 0;
    sweeps = 0;
    peakBin = 0;
    floorDbm = initVal;
  }

  float binFreqMhz(int bin) const {
    if (bin <= 0) return startMhz;
    if (bin >= SPEC_BINS - 1) return endMhz;
    return startMhz + (endMhz - startMhz) * (float(bin) + 0.5f) / float(SPEC_BINS);
  }

  int freqToBin(float freqMhz) const {
    if (endMhz <= startMhz) return 0;
    float t = (freqMhz - startMhz) / (endMhz - startMhz);
    int b = int(t * float(SPEC_BINS));
    if (b < 0) return -1;
    if (b >= SPEC_BINS) return -1;
    return b;
  }

  void clearPeaks() {
    for (int i = 0; i < SPEC_BINS; ++i) peakDbm[i] = curDbm[i];
  }

  void pushSweep(const int8_t bins[SPEC_BINS]) {
    wfHead = uint8_t((wfHead + 1) % WF_ROWS);
    int8_t bestVal = -127;
    uint8_t bestIdx = 0;
    int32_t sum = 0;
    for (int i = 0; i < SPEC_BINS; ++i) {
      int8_t v = bins[i];
      curDbm[i] = v;
      if (sweeps == 0 || v >= peakDbm[i]) {
        peakDbm[i] = v;
      } else if ((sweeps & 7u) == 0 && peakDbm[i] > v) {
        // Gentle 1 dB peak decay every 8 sweeps so ghost spikes fade naturally
        peakDbm[i] = int8_t(peakDbm[i] - 1);
      }
      wf[wfHead][i] = dbmToNorm(float(v), minDbm, maxDbm);
      if (v > bestVal) { bestVal = v; bestIdx = uint8_t(i); }
      sum += v;
    }
    peakBin = bestIdx;
    floorDbm = int8_t(sum / SPEC_BINS);
    sweeps++;
  }

  // Row age 0 = newest, WF_ROWS-1 = oldest
  const uint8_t* rowByAge(int age) const {
    int idx = (int(wfHead) - age + WF_ROWS * 2) % WF_ROWS;
    return wf[idx];
  }
};

// ---------- 256-Point In-Place Radix-2 Complex FFT (for ESP-SDR Raw I/Q) ----------
inline void fft256Complex(float re[FFT_N], float im[FFT_N]) {
  // Bit-reversal permutation
  for (int i = 1, j = 0; i < FFT_N; ++i) {
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float tr = re[i]; re[i] = re[j]; re[j] = tr;
      float ti = im[i]; im[i] = im[j]; im[j] = ti;
    }
  }
  // Danielson-Lanczos butterflies
  static constexpr float PI_F = 3.14159265358979323846f;
  for (int len = 2; len <= FFT_N; len <<= 1) {
    float ang = -2.0f * PI_F / float(len);
    float wlenRe = cosf(ang);
    float wlenIm = sinf(ang);
    int half = len >> 1;
    for (int i = 0; i < FFT_N; i += len) {
      float wRe = 1.0f, wIm = 0.0f;
      for (int j = 0; j < half; ++j) {
        int u = i + j;
        int v = u + half;
        float vr = re[v] * wRe - im[v] * wIm;
        float vi = re[v] * wIm + im[v] * wRe;
        re[v] = re[u] - vr;
        im[v] = im[u] - vi;
        re[u] += vr;
        im[u] += vi;
        float nwRe = wRe * wlenRe - wIm * wlenIm;
        wIm = wRe * wlenIm + wIm * wlenRe;
        wRe = nwRe;
      }
    }
  }
}

// Sign-extend 10-bit signed integer
inline int16_t signExtend10(uint32_t v10) {
  int32_t s = int32_t(v10 & 0x3FFu);
  return int16_t((s & 0x200) ? (s - 1024) : s);
}

// Convert 256 ESP-SDR 32-bit IQ10 dump words (bits 0..9 = I, bits 10..19 = Q)
// into 76 FFT-shifted relative dBm spectrum bins (-115 .. -25 pseudo-dBm).
inline void iqWordsToSpectrum76(const uint32_t iqWords[FFT_N], int8_t outBins[SPEC_BINS]) {
  float re[FFT_N];
  float im[FFT_N];
  float meanI = 0.0f, meanQ = 0.0f;
  for (int i = 0; i < FFT_N; ++i) {
    uint32_t w = iqWords[i];
    float iv = float(signExtend10(w));
    float qv = float(signExtend10(w >> 10));
    re[i] = iv;
    im[i] = qv;
    meanI += iv;
    meanQ += qv;
  }
  meanI /= float(FFT_N);
  meanQ /= float(FFT_N);

  // Remove DC LO spike & apply Hann window
  static constexpr float kTwoPi = 6.28318530717958647692f;
  for (int i = 0; i < FFT_N; ++i) {
    float win = 0.5f * (1.0f - cosf(kTwoPi * float(i) / float(FFT_N - 1)));
    re[i] = (re[i] - meanI) * win;
    im[i] = (im[i] - meanQ) * win;
  }

  fft256Complex(re, im);

  // FFT-shift (-Fs/2 .. +Fs/2) & max-pool into SPEC_BINS (76) display columns
  // Reference full-scale (amplitude 512 * N/2 = 65536 -> mag2 ~ 4.3e9 -> ~96.3 dB)
  for (int b = 0; b < SPEC_BINS; ++b) {
    int k0 = (b * FFT_N) / SPEC_BINS;
    int k1 = ((b + 1) * FFT_N) / SPEC_BINS;
    if (k1 <= k0) k1 = k0 + 1;
    float maxPwr = 1.0f;
    for (int k = k0; k < k1; ++k) {
      int fftIdx = (k + (FFT_N / 2)) & (FFT_N - 1);
      // Suppress residual 0-Hz bin +/-0 by averaging neighbors if exact DC bin
      if (fftIdx == 0) {
        float pL = re[FFT_N - 1] * re[FFT_N - 1] + im[FFT_N - 1] * im[FFT_N - 1];
        float pR = re[1] * re[1] + im[1] * im[1];
        float pAvg = 0.5f * (pL + pR);
        if (pAvg > maxPwr) maxPwr = pAvg;
      } else {
        float p = re[fftIdx] * re[fftIdx] + im[fftIdx] * im[fftIdx];
        if (p > maxPwr) maxPwr = p;
      }
    }
    // Map power [1 .. 4.3e9] -> [-115 .. -25] display scale
    float dbFs = 10.0f * log10f(maxPwr) - 96.3f; // 0 dBFS at full-scale tone
    float pseudoDbm = -25.0f + dbFs;
    if (pseudoDbm < -118.0f) pseudoDbm = -118.0f;
    if (pseudoDbm > -25.0f) pseudoDbm = -25.0f;
    outBins[b] = int8_t(lroundf(pseudoDbm));
  }
}

// ---------- LoRa Foxhunt Signal Tracker (WhereFiCYD-2 style Bell Curve + 0-Hop Guard) ----------
inline int loraRssiToPct(float dbm) {
  // Calibrated for sub-GHz LoRa (-125 dBm barely audible -> 0%, -45 dBm right on top -> 100%)
  float p = (dbm + 125.0f) * 100.0f / 80.0f;
  if (p < 0.0f) return 0;
  if (p > 100.0f) return 100;
  return int(p + 0.5f);
}

inline const char* foxProximityWord(int pct) {
  if (pct >= 85) return "RIGHT HERE";
  if (pct >= 65) return "VERY CLOSE";
  if (pct >= 45) return "CLOSE";
  if (pct >= 25) return "MEDIUM";
  return "FAR AWAY";
}

inline const char* foxTrendWord(FoxTrend t) {
  switch (t) {
    case FOX_WARMER: return "WARMER";
    case FOX_COLDER: return "COLDER";
    case FOX_STEADY: return "STEADY";
    case FOX_LOST:   return "LOST";
    default:         return "WAITING";
  }
}

inline const char* loraSnrVerdict(float snrDb) {
  if (snrDb >= 5.0f)  return "CLEAN LOS";
  if (snrDb >= -3.0f) return "MULTIPATH";
  return "DEEP NOISE";
}

struct FoxhuntTracker {
  uint8_t targetNet = 2;     // 0=MT, 1=MC, 2=ANY (MT+MC)
  char targetSender[24] = {0}; // "" = any sender, else exact "!1d77d9f7" or MC name
  bool directOnly = true;    // true = only score 0-hop packets so nearby repeaters don't spoof RSSI
  bool soundClicks = true;   // Geiger audio ticks on boards with buzzer
  bool hasSignal = false;
  float fastRssi = -125.0f;
  float slowRssi = -125.0f;  // trailing baseline for Warmer/Colder delta
  float prevRssi = -125.0f;  // previous bell-curve outline
  float bestRssi = -199.0f;  // session peak watermark
  float lastSnr  = 0.0f;
  char lastSender[24] = {0};
  uint32_t directHits = 0;
  uint32_t relayIgnored = 0;
  uint32_t lastHitMs = 0;
  FoxTrend trend = FOX_WAIT;

  void reset(uint8_t net = 2, const char* sender = nullptr) {
    targetNet = (net <= 2) ? net : 2;
    if (sender && *sender) {
      strncpy(targetSender, sender, sizeof(targetSender) - 1);
      targetSender[sizeof(targetSender) - 1] = '\0';
    } else {
      targetSender[0] = '\0';
    }
    resetMeasurements();
  }

  void resetMeasurements() {
    hasSignal = false;
    fastRssi = -125.0f;
    slowRssi = -125.0f;
    prevRssi = -125.0f;
    bestRssi = -199.0f;
    lastSnr = 0.0f;
    lastSender[0] = '\0';
    directHits = 0;
    relayIgnored = 0;
    lastHitMs = 0;
    trend = FOX_WAIT;
  }

  // Returns true if this packet matched the hunt target and updated the direct signal meter
  bool onPacket(uint8_t net, const char* sender, uint8_t hops, float rssi, float snr, uint32_t nowMs) {
    if (targetNet != 2 && net != targetNet) return false;
    if (targetSender[0] != '\0') {
      if (!sender || strcmp(sender, targetSender) != 0) return false;
    }
    if (directOnly && hops > 0) {
      relayIgnored++;
      return false;
    }

    if (sender && *sender) {
      strncpy(lastSender, sender, sizeof(lastSender) - 1);
      lastSender[sizeof(lastSender) - 1] = '\0';
    } else {
      strcpy(lastSender, net == 0 ? "MT-NODE" : "MC-NODE");
    }

    if (!hasSignal) {
      fastRssi = rssi;
      slowRssi = rssi;
      prevRssi = rssi;
      bestRssi = rssi;
      hasSignal = true;
      trend = FOX_WAIT;
    } else {
      prevRssi = slowRssi;
      fastRssi = fastRssi * 0.60f + rssi * 0.40f;
      slowRssi = slowRssi * 0.85f + rssi * 0.15f;
      if (fastRssi > bestRssi) bestRssi = fastRssi;
      float diff = fastRssi - prevRssi;
      if (diff >= 1.6f)       trend = FOX_WARMER;
      else if (diff <= -1.6f) trend = FOX_COLDER;
      else                    trend = FOX_STEADY;
    }
    lastSnr = snr;
    directHits++;
    lastHitMs = nowMs;
    return true;
  }

  void tickTimeout(uint32_t nowMs, uint32_t lostAfterMs = 25000u) {
    if (hasSignal && (nowMs - lastHitMs) > lostAfterMs) {
      trend = FOX_LOST;
    }
  }

  float diffDb() const { return hasSignal ? (fastRssi - prevRssi) : 0.0f; }
};

} // namespace nexus::rf
