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

static constexpr int SPEC_BINS   = 76;   // 76 * 4 px = 304 px exact Nexus GO card width
static constexpr int WF_ROWS     = 40;   // 40 waterfall scanlines
static constexpr int FFT_N       = 256;
static constexpr int IQ_BURST_N  = 1024; // 4 x 256 Welch blocks = 64 us @ 16 MS/s (+6 dB SNR & BLE sync)
static constexpr uint16_t SDR_S3_MIN_MHZ = 1830; // Measured ESP32-S3 synthesizer lock floor
static constexpr uint16_t SDR_S3_MAX_MHZ = 2799; // Measured ESP32-S3 synthesizer lock ceiling

enum RfToolTab : uint8_t {
  RF_TAB_SUBGHZ  = 0, // 410-930 MHz SX1262/LR1110 ISM band waterfall
  RF_TAB_FOXHUNT = 1, // LoRa Foxhunt bell-curve, Warmer/Colder & Geiger cadence tracker
  RF_TAB_SDR24   = 2, // 1.83-2.80 GHz ESP-SDR I/Q FFT (S3) / 2.4 GHz Wi-Fi 6 scan (P4)
  RF_TAB_SKYSPY  = 3, // Passive Drone Remote ID (ASTM F3411) + UAV Wi-Fi OUI Recon
  RF_TAB_RADAR   = 4, // Polar Node Radar + Encrypted DM Launcher (MT PKI & MC Ed25519)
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

// Convert 256 ESP-SDR 32-bit IQ10 dump words (bits 0..9 = I, bits 10..19 = -Q on wire!)
// into 76 FFT-shifted relative dBm spectrum bins (-115 .. -25 pseudo-dBm).
// Per esp32-space-observatory (firmware/README.md): ESP-SDR hardware outputs (I, -Q)
// (iq_invert=1), so negating Q restores true RF frequency order [LO - 8 MHz .. LO + 8 MHz].
inline void iqWordsToSpectrum76(const uint32_t iqWords[FFT_N], int8_t outBins[SPEC_BINS], bool invertQ = true) {
  float re[FFT_N];
  float im[FFT_N];
  float meanI = 0.0f, meanQ = 0.0f;
  const float qSign = invertQ ? -1.0f : 1.0f;
  for (int i = 0; i < FFT_N; ++i) {
    uint32_t w = iqWords[i];
    float iv = float(signExtend10(w));
    float qv = qSign * float(signExtend10(w >> 10));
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

// ---------- Observatory-Grade 1024-Sample Welch Spectrum + BLE GFSK & Band Classifier ----------
struct SdrSignalStats {
  bool     bleDetected = false;
  uint8_t  bleChannel  = 0;     // 37 (2402), 38 (2426), or 39 (2480)
  uint8_t  blePduType  = 0xFF;  // 0=ADV_IND, 2=NONCONN, 4=SCAN_RSP, 6=SCAN_IND, 7=ADV_EXT
  uint32_t bleTotal    = 0;     // cumulative BLE advertising bursts matched in session
  bool     isClockSpur = false; // narrowband multiple of 8 MHz internal board clock
  float    occBwMhz    = 0.0f;  // -6 dB occupied bandwidth around peak
  char     tag[16]     = "FLOOR";
};

inline const char* blePduShortName(uint8_t pduType) {
  switch (pduType & 0x0Fu) {
    case 0: return "ADV_IND";
    case 1: return "DIRECT";
    case 2: return "NONCONN";
    case 3: return "SCAN_REQ";
    case 4: return "SCAN_RSP";
    case 6: return "SCAN_IND";
    case 7: return "ADV_EXT";
    default: return "BLE_ADV";
  }
}

// Correlate 1024 complex 16 MS/s IQ10 samples (64 us = 64 BLE bits) for a 1 Mbit/s Bluetooth LE
// advertising packet (8-bit preamble 0xAA + 32-bit Access Address 0x8E89BED6 + 16-bit whitened header).
// Adapted from Keven-Crick / jstockdale esp32-space-observatory decoders/c6_band_det.c (GPL-3.0).
inline bool detectBleAdvInIq1024(const uint32_t iqWords[IQ_BURST_N], uint16_t loMhz,
                                 uint8_t& outCh, uint8_t& outPduType, bool invertQ = true) {
  static constexpr uint16_t BLE_CH_MHZ[3] = {2402, 2426, 2480};
  static constexpr uint8_t  BLE_CH_NUM[3] = {37, 38, 39};
  int targetIdx = -1;
  int bestDist = 999;
  for (int i = 0; i < 3; ++i) {
    int d = int(BLE_CH_MHZ[i]) - int(loMhz);
    int ad = d < 0 ? -d : d;
    if (ad <= 6 && ad < bestDist) { bestDist = ad; targetIdx = i; }
  }
  if (targetIdx < 0) return false;

  const uint8_t ch = BLE_CH_NUM[targetIdx];
  const float freqOffMhz = float(int(BLE_CH_MHZ[targetIdx]) - int(loMhz));
  const float qSign = invertQ ? -1.0f : 1.0f;

  float meanI = 0.0f, meanQ = 0.0f;
  for (int k = 0; k < IQ_BURST_N; ++k) {
    meanI += float(signExtend10(iqWords[k]));
    meanQ += qSign * float(signExtend10(iqWords[k] >> 10));
  }
  meanI /= float(IQ_BURST_N);
  meanQ /= float(IQ_BURST_N);

  // Mix target BLE channel to baseband & apply 16-tap (~1 MHz) boxcar LPF
  float lpRe[IQ_BURST_N];
  float lpIm[IQ_BURST_N];
  static constexpr float kTwoPiF = 6.28318530717958647692f;
  const float wStep = -kTwoPiF * freqOffMhz / 16.0f;
  const float cStep = cosf(wStep), sStep = sinf(wStep);
  float rotRe = 1.0f, rotIm = 0.0f;

  float winRe[16] = {0}, winIm[16] = {0};
  float sumRe = 0.0f, sumIm = 0.0f;
  for (int k = 0; k < IQ_BURST_N; ++k) {
    float iv = float(signExtend10(iqWords[k])) - meanI;
    float qv = qSign * float(signExtend10(iqWords[k] >> 10)) - meanQ;
    float mRe = iv * rotRe - qv * rotIm;
    float mIm = iv * rotIm + qv * rotRe;
    float nr = rotRe * cStep - rotIm * sStep;
    rotIm = rotRe * sStep + rotIm * cStep;
    rotRe = nr;
    if ((k & 255) == 255) {
      float mag = sqrtf(rotRe * rotRe + rotIm * rotIm);
      if (mag > 0.001f) { rotRe /= mag; rotIm /= mag; }
    }
    int slot = k & 15;
    sumRe += mRe - winRe[slot];
    sumIm += mIm - winIm[slot];
    winRe[slot] = mRe;
    winIm[slot] = mIm;
    lpRe[k] = sumRe;
    lpIm[k] = sumIm;
  }

  // Half-bit (8-sample = 0.5 us) differential phase discriminator, smoothed over 8 samples
  static constexpr int DISC_LEN = IQ_BURST_N - 8;
  float disc[IQ_BURST_N] = {0};
  float sm[IQ_BURST_N] = {0};
  for (int k = 15; k < DISC_LEN; ++k) {
    // Im(y[k+8] * conj(y[k])) normalized by instantaneous envelope power
    float cross = lpIm[k + 8] * lpRe[k] - lpRe[k + 8] * lpIm[k];
    float env = sqrtf((lpRe[k + 8] * lpRe[k + 8] + lpIm[k + 8] * lpIm[k + 8]) *
                      (lpRe[k] * lpRe[k] + lpIm[k] * lpIm[k])) + 1.0f;
    disc[k] = cross / env;
  }
  float dSum = 0.0f;
  for (int k = 16; k < DISC_LEN; ++k) {
    dSum += disc[k] - ((k >= 24) ? disc[k - 8] : 0.0f);
    sm[k] = dSum * 0.125f;
  }

  // 40-bit BLE preamble (0,1,0,1,0,1,0,1) + Access Address 0x8E89BED6 template in {-1, +1}
  int8_t tmpl[40];
  int tmplSum = 0;
  for (int i = 0; i < 40; ++i) {
    int bit = (i < 8) ? (i & 1) : int((0x8E89BED6u >> (i - 8)) & 1u);
    tmpl[i] = bit ? 1 : -1;
    tmplSum += tmpl[i];
  }

  // First 16 BLE whitening bits for PDU header (7-bit LFSR x^7 + x^4 + 1)
  uint8_t wh[16];
  {
    uint8_t r[7] = {1,
                    uint8_t((ch >> 5) & 1u), uint8_t((ch >> 4) & 1u), uint8_t((ch >> 3) & 1u),
                    uint8_t((ch >> 2) & 1u), uint8_t((ch >> 1) & 1u), uint8_t(ch & 1u)};
    for (int n = 0; n < 16; ++n) {
      uint8_t x = r[6];
      wh[n] = x;
      for (int i = 6; i > 0; --i) r[i] = r[i - 1];
      r[0] = x;
      r[4] ^= x;
    }
  }

  // Search available bit-start offsets (need 40 sync bits + 16 header bits = 56 * 16 = 896 samples)
  int bestK = -1;
  float bestScore = 0.74f;
  float bestMean = 0.0f;
  for (int k = 20; k + 56 * 16 < DISC_LEN; ++k) {
    float c = 0.0f, m = 0.0f, q = 0.0f;
    for (int j = 0; j < 40; ++j) {
      float v = sm[k + 16 * j];
      c += v * float(tmpl[j]);
      m += v;
      q += v * v;
    }
    m *= 0.025f;
    float var = q * 0.025f - m * m;
    if (var < 1e-4f) continue; // reject dead zero-signal noise
    float score = (c - m * float(tmplSum)) / (40.0f * sqrtf(var));
    if (score > bestScore) {
      bestScore = score;
      bestK = k;
      bestMean = m;
    }
  }
  if (bestK < 0) return false;

  // Decode & de-whiten 16-bit BLE advertising PDU header (4-bit pduType, 8-bit payload length 6..37)
  const int b0 = bestK + 40 * 16;
  uint8_t pduType = 0;
  uint8_t pduLen  = 0;
  for (int j = 0; j < 4; ++j) {
    uint8_t bit = uint8_t((sm[b0 + 16 * j] > bestMean ? 1u : 0u) ^ wh[j]);
    pduType |= uint8_t(bit << j);
  }
  for (int j = 0; j < 8; ++j) {
    uint8_t bit = uint8_t((sm[b0 + 16 * (8 + j)] > bestMean ? 1u : 0u) ^ wh[8 + j]);
    pduLen |= uint8_t(bit << j);
  }
  if (pduLen < 6 || pduLen > 37 || pduType > 7) return false;

  outCh = ch;
  outPduType = pduType;
  return true;
}

inline void classifySdrSpectrum(uint16_t centerMhz, const int8_t bins[SPEC_BINS], SdrSignalStats& st) {
  // Compute median-like floor (average of lower half) + peak + -6 dB occupied width
  int8_t sorted[SPEC_BINS];
  memcpy(sorted, bins, SPEC_BINS);
  for (int i = 1; i < SPEC_BINS; ++i) {
    int8_t key = sorted[i];
    int j = i - 1;
    while (j >= 0 && sorted[j] > key) { sorted[j + 1] = sorted[j]; --j; }
    sorted[j + 1] = key;
  }
  int8_t medDbm = sorted[SPEC_BINS / 3];
  int pkIdx = 0;
  for (int i = 1; i < SPEC_BINS; ++i) {
    if (bins[i] > bins[pkIdx]) pkIdx = i;
  }
  int promDb = int(bins[pkIdx]) - int(medDbm);
  int occBins = 0;
  int thresh = int(bins[pkIdx]) - 6;
  for (int i = 0; i < SPEC_BINS; ++i) {
    if (int(bins[i]) >= thresh && int(bins[i]) >= int(medDbm) + 5) occBins++;
  }
  st.occBwMhz = float(occBins) * (16.0f / float(SPEC_BINS));

  float pkMhz = (float(centerMhz) - 8.0f) + 16.0f * (float(pkIdx) + 0.5f) / float(SPEC_BINS);
  float rem8 = fabsf(pkMhz - roundf(pkMhz / 8.0f) * 8.0f);
  st.isClockSpur = (promDb >= 6 && occBins <= 3 && rem8 <= 0.22f);

  if (st.bleDetected) {
    snprintf(st.tag, sizeof(st.tag), "BLE%u %s", unsigned(st.bleChannel), blePduShortName(st.blePduType));
    return;
  }
  if (promDb < 6) {
    strcpy(st.tag, "QUIET FLOOR");
    return;
  }
  if (st.isClockSpur) {
    strcpy(st.tag, "8M CLK SPUR");
    return;
  }
  if (centerMhz >= 2400 && centerMhz <= 2485 && occBins >= 16) {
    strcpy(st.tag, "WIFI 20M");
    return;
  }
  bool cellBand = (centerMhz >= 1830 && centerMhz <= 1998) ||
                  (centerMhz >= 2110 && centerMhz <= 2185) ||
                  (centerMhz >= 2300 && centerMhz <= 2400) ||
                  (centerMhz >= 2496 && centerMhz <= 2695);
  if (cellBand && occBins >= 10) {
    if (centerMhz >= 1990 && centerMhz <= 1996) strcpy(st.tag, "PCS/D2C DL");
    else if (centerMhz >= 2496)                 strcpy(st.tag, "5G/B41/B7 DL");
    else                                        strcpy(st.tag, "LTE/5G DL");
    return;
  }
  if (centerMhz >= 2320 && centerMhz <= 2346 && occBins >= 4) {
    strcpy(st.tag, "2.33G SDARS");
    return;
  }
  strcpy(st.tag, occBins <= 4 ? "NARROW CW" : "WIDEBAND RF");
}

// Welch 4x256-sample spectrum reducer + BLE GFSK packet detector + carrier classifier
inline void iq1024ToSpectrum76AndClassify(const uint32_t iqWords[IQ_BURST_N],
                                          uint16_t centerMhz,
                                          int8_t outBins[SPEC_BINS],
                                          SdrSignalStats& stats,
                                          bool invertQ = true) {
  int16_t accum[SPEC_BINS] = {0};
  int8_t blkBins[SPEC_BINS];
  for (int blk = 0; blk < 4; ++blk) {
    iqWordsToSpectrum76(iqWords + blk * FFT_N, blkBins, invertQ);
    for (int b = 0; b < SPEC_BINS; ++b) {
      // Average 3/4 mean + 1/4 peak hold across the 64 us burst so both steady LTE OFDM
      // and brief BLE/Wi-Fi packets render crisply with 6 dB lower noise floor variance
      accum[b] = int16_t(accum[b] + blkBins[b]);
    }
  }
  for (int b = 0; b < SPEC_BINS; ++b) {
    outBins[b] = int8_t(accum[b] / 4);
  }
  stats.bleDetected = false;
  uint8_t ch = 0, pdu = 0xFF;
  if (detectBleAdvInIq1024(iqWords, centerMhz, ch, pdu, invertQ)) {
    stats.bleDetected = true;
    stats.bleChannel  = ch;
    stats.blePduType  = pdu;
    stats.bleTotal++;
  }
  classifySdrSpectrum(centerMhz, outBins, stats);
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

// Continuous RSSI-driven Geiger-counter cadence (inspired by colonelpanichacks/ouispy-foxhunter, MIT):
// Maps proximity percentage [0..100] -> inter-pulse interval in milliseconds (55 ms machine-gun .. 850 ms slow)
inline uint32_t geigerIntervalMs(int pct) {
  if (pct >= 90) return 55u;   // INSANE SPEED / RIGHT HERE
  if (pct >= 75) return 110u;  // ULTRA FAST / VERY CLOSE
  if (pct >= 60) return 200u;  // FAST / CLOSE
  if (pct >= 40) return 360u;  // MEDIUM
  if (pct >= 20) return 580u;  // SLOW
  return 850u;                 // VERY SLOW / FAR
}

inline uint16_t geigerToneHz(int pct) {
  int p = (pct < 0) ? 0 : ((pct > 100) ? 100 : pct);
  return uint16_t(700 + p * 12); // 700 Hz far -> 1900 Hz right on top
}

struct FoxhuntTracker {
  uint8_t targetNet = 2;     // 0=MT, 1=MC, 2=ANY (MT+MC)
  char targetSender[24] = {0}; // "" = any sender, else exact "!1d77d9f7" or MC name
  bool directOnly = true;    // true = only score 0-hop packets so nearby repeaters don't spoof RSSI
  bool soundClicks = true;   // Continuous Geiger audio/LED ticks (ouispy-foxhunter style)
  bool geigerPulseOn = false;// Visual strobe state toggled on each Geiger tick
  uint32_t lastGeigerMs = 0; // Last Geiger tick timestamp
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
      geigerPulseOn = false;
    }
  }

  // Non-blocking Geiger scheduler: returns true when a proximity tick should fire right now.
  // Automatically silences once target goes stale (> staleSilenceMs) so it never drones on lost targets.
  bool pollGeigerTick(uint32_t nowMs, uint16_t& outFreqHz, uint32_t staleSilenceMs = 15000u) {
    if (!soundClicks || !hasSignal || trend == FOX_LOST || (nowMs - lastHitMs) > staleSilenceMs) {
      geigerPulseOn = false;
      return false;
    }
    int pct = loraRssiToPct(fastRssi);
    uint32_t iv = geigerIntervalMs(pct);
    if ((nowMs - lastGeigerMs) < iv) {
      if (geigerPulseOn && (nowMs - lastGeigerMs) >= 32u) geigerPulseOn = false;
      return false;
    }
    lastGeigerMs = nowMs;
    geigerPulseOn = true;
    outFreqHz = geigerToneHz(pct);
    return true;
  }

  float diffDb() const { return hasSignal ? (fastRssi - prevRssi) : 0.0f; }
};

} // namespace nexus::rf
