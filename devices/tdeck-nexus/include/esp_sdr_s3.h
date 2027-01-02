#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Handheld 1.83-2.80 GHz Receive-Only SDR Snapshot Engine for Nexus GO (ESP32-S3)
// Adapted from ESPARGOS/esp-sdr & Keven-Crick/jstockdale esp32-space-observatory (GPL-3.0):
//  - Widened ESP32-S3 synthesizer range: 1830..2799 MHz (6/5 LO divider 1830..2209 MHz + 1:1 up to 2799 MHz)
//  - Boot-time physical 0x3fcd0000 SRAM aperture pinning (1024 words = 4 KB Welch/BLE burst, 256-word fallback)
//  - Strict receive-only interlock (stop_tx_tone + rom_pbus_xpd_tx_off on every retune)
//  - Automatic 2.4 GHz Wi-Fi Ch 1-14 RSSI spectrum fallback on ESP32-P4 (via C6 Wi-Fi 6)

#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include "rf_tools.h"

namespace nexus::espsdr {

#if defined(CONFIG_IDF_TARGET_ESP32S3)
  #include "soc/soc.h"
  #include "esp_rom_sys.h"

  static constexpr uintptr_t S3_IQ_APERTURE_ADDR = 0x3fcd0000u;
  static constexpr size_t    S3_IQ_APERTURE_MAX  = 4096u; // 1024 words = 4 KB (64 us @ 16 MS/s)
  static constexpr size_t    S3_IQ_APERTURE_MIN  = 1024u; // 256 words  = 1 KB fallback
  static constexpr uint32_t  S3_SRAM_OWNER_REG   = 0x600c101cu;

  extern "C" {
    void stop_tx_tone(unsigned);
    void rom_pbus_workmode(void);
    void rom_pbus_xpd_rx_on(unsigned);
    void rom_pbus_xpd_tx_off(void);
    void rom_set_rxclk_en(unsigned);
    void set_chanfreq(unsigned, unsigned);
    void set_rf_freq_offset(unsigned, unsigned, int);
    unsigned rom_chip_i2c_readReg(unsigned, unsigned, unsigned);
    void rom_chip_i2c_writeReg(unsigned, unsigned, unsigned, unsigned);
  }

  static bool g_s3ApertureOwned = false;
  static uint16_t g_s3ApertureWords = 0; // 1024 or 256
  static bool g_sdrActive = false;
  static bool g_s3FallbackScan = false;
  static uint16_t g_lastTunedMhz = 0;
  static uint32_t g_rxOnlyTuneAudits = 0;
  static int8_t g_s3WifiBins[rf::SPEC_BINS] = {0};

  // Call once at the very start of setup() before heap fragments:
  // Claims and permanently pins ONLY the ~4-6 KB internal DRAM block(s) overlapping
  // [0x3fcd0000, 0x3fcd1000), immediately freeing all other temporary probe blocks.
  static inline bool claimBootAperture() {
    if (g_s3ApertureOwned) return true;
    static constexpr int MAX_PROBES = 116;
    static constexpr size_t CHUNK = 2048;
    void* held[MAX_PROBES] = {nullptr};
    bool keep[MAX_PROBES] = {false};
    int count = 0;

    const uintptr_t needStart = S3_IQ_APERTURE_ADDR;
    const uintptr_t needEnd   = S3_IQ_APERTURE_ADDR + S3_IQ_APERTURE_MAX + 1024u;

    for (int i = 0; i < MAX_PROBES; ++i) {
      void* p = heap_caps_malloc(CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      if (!p) break;
      uintptr_t a = reinterpret_cast<uintptr_t>(p);
      uintptr_t b = a + CHUNK;
      held[count] = p;
      if (b > needStart && a < needEnd) {
        keep[count] = true;
      }
      count++;
      if (a > needEnd + 8192u) break;
    }

    auto coveredBytes = [&](size_t reqBytes) -> bool {
      for (uintptr_t addr = needStart; addr < needStart + reqBytes; addr += 4u) {
        bool hit = false;
        for (int i = 0; i < count; ++i) {
          if (!keep[i]) continue;
          uintptr_t a = reinterpret_cast<uintptr_t>(held[i]);
          if (addr >= a && (addr + 4u) <= (a + CHUNK)) { hit = true; break; }
        }
        if (!hit) return false;
      }
      return true;
    };

    bool ok1024 = coveredBytes(S3_IQ_APERTURE_MAX);
    bool ok256  = ok1024 || coveredBytes(S3_IQ_APERTURE_MIN);
    g_s3ApertureWords = ok1024 ? uint16_t(rf::IQ_BURST_N) : (ok256 ? uint16_t(rf::FFT_N) : 0u);
    g_s3ApertureOwned = (g_s3ApertureWords > 0);
    const uintptr_t activeEnd = needStart + size_t(g_s3ApertureWords) * 4u + 512u;

    for (int i = 0; i < count; ++i) {
      uintptr_t a = reinterpret_cast<uintptr_t>(held[i]);
      bool needed = g_s3ApertureOwned && keep[i] && (a < activeEnd);
      if (!needed) {
        heap_caps_free(held[i]);
        held[i] = nullptr;
      }
    }
    return g_s3ApertureOwned;
  }

  static inline bool hasRawIqSdr() { return g_s3ApertureOwned; }
  static inline uint16_t minTuneMhz() { return rf::SDR_S3_MIN_MHZ; }
  static inline uint16_t maxTuneMhz() { return rf::SDR_S3_MAX_MHZ; }
  static inline uint32_t rxOnlyAudits() { return g_rxOnlyTuneAudits; }

  // ESP-SDR 6/5 LO divider selector for 1830..2209 MHz tuning on ESP32-S3
  static inline void s3SelectAltLo(bool alternate) {
    unsigned old = rom_chip_i2c_readReg(0x65u, 1u, 0u);
    unsigned val = (old & ~0x10u) | (alternate ? 0x10u : 0u);
    if (val != old) rom_chip_i2c_writeReg(0x65u, 1u, 0u, val);
  }

  static inline void s3TuneMhz(uint16_t mhz) {
    if (mhz < rf::SDR_S3_MIN_MHZ) mhz = rf::SDR_S3_MIN_MHZ;
    if (mhz > rf::SDR_S3_MAX_MHZ) mhz = rf::SDR_S3_MAX_MHZ;
    bool alt = (mhz >= rf::SDR_S3_MIN_MHZ && mhz < 2210u);
    uint32_t khz = uint32_t(mhz) * (alt ? 1200u : 1000u);
    unsigned planMhz = unsigned(khz / 1000u);
    int offsetKhz = int(khz % 1000u);

    bool stdWifiCh = !alt && ((mhz >= 2412u && mhz <= 2472u && ((mhz - 2412u) % 5u) == 0u) || mhz == 2484u);
    s3SelectAltLo(false);
    if (stdWifiCh) {
      uint8_t ch = (mhz == 2484u) ? 14 : uint8_t((mhz - 2407u) / 5u);
      esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
      set_chanfreq(mhz, 0);
    } else {
      esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
      set_chanfreq(2412u, 0);
      set_rf_freq_offset(0, planMhz, offsetKhz);
    }
    // Receive-only TXAUDIT hardware interlock: immediately kill test tone & power down TX PA
    stop_tx_tone(1);
    rom_pbus_workmode();
    rom_pbus_xpd_tx_off();
    rom_pbus_xpd_rx_on(1);
    rom_set_rxclk_en(1);
    s3SelectAltLo(alt);
    esp_rom_delay_us(1500);
    g_lastTunedMhz = mhz;
    g_rxOnlyTuneAudits++;
  }

  static int64_t IRAM_ATTR __attribute__((noinline)) s3DumpTrigger(uint32_t lanes, uint32_t owner, uint32_t ctrl) {
    int64_t start = esp_timer_get_time();
    REG_WRITE(0x60033d5c, 0);
    REG_WRITE(0x60033d90, lanes);
    REG_WRITE(S3_SRAM_OWNER_REG, owner);
    REG_WRITE(0x60033d5c, ctrl);
    REG_WRITE(0x60033d5c, ctrl | (1u << 19));
    REG_WRITE(0x60033d5c, ctrl);
    return start;
  }

  static inline bool start() {
    if (g_sdrActive) return true;
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    esp_wifi_set_ps(WIFI_PS_NONE);
    if (g_s3ApertureOwned) {
      esp_wifi_set_promiscuous(true);
      delay(20);
    } else {
      for (int i = 0; i < rf::SPEC_BINS; ++i) g_s3WifiBins[i] = -112;
      WiFi.scanNetworks(true, true, true, 90);
      g_s3FallbackScan = true;
    }
    g_lastTunedMhz = 0;
    g_sdrActive = true;
    return true;
  }

  static inline void stop() {
    if (!g_sdrActive) return;
    if (g_s3ApertureOwned) {
      s3SelectAltLo(false);
      set_chanfreq(2412u, 0);
      esp_wifi_set_promiscuous(false);
    } else {
      WiFi.scanDelete();
      g_s3FallbackScan = false;
    }
    WiFi.mode(WIFI_OFF);
    g_sdrActive = false;
    g_lastTunedMhz = 0;
  }

  // Captures raw 10-bit IQ10 words (1024 or 256 samples @ 16 MS/s) into outWords.
  static inline bool captureRawIqBurst(uint16_t centerMhz, uint32_t outWords[rf::IQ_BURST_N], uint16_t* outCount) {
    if (!g_sdrActive && !start()) return false;
    if (!g_s3ApertureOwned) return false;
    if (g_lastTunedMhz != centerMhz) {
      s3TuneMhz(centerMhz);
    }

    const uint16_t nWords = (g_s3ApertureWords >= rf::IQ_BURST_N) ? uint16_t(rf::IQ_BURST_N) : uint16_t(rf::FFT_N);
    volatile uint32_t* iqBuf = reinterpret_cast<volatile uint32_t*>(S3_IQ_APERTURE_ADDR);
    static constexpr uint32_t SENTINEL = 0xa5a0055au;
    for (unsigned j = 0; j < nWords; ++j) iqBuf[j] = SENTINEL;

    uint32_t owner = REG_READ(S3_SRAM_OWNER_REG);
    uint32_t rate16Msps = (1u << 16); // divider=6 -> 16 MS/s native hardware path
    uint32_t ctrl = 0x80000000u | rate16Msps | uint32_t(nWords);
    uint32_t lanes = 0u | (1u << 6) | (2u << 12) | (3u << 18);

    int64_t t0 = s3DumpTrigger(lanes, (owner & ~15u) | 4u, ctrl);
    while (!(REG_READ(0x60033d5c) & (1u << 18)) && (esp_timer_get_time() - t0) < 5000) {}
    bool done = (REG_READ(0x60033d5c) & (1u << 18)) != 0;
    REG_WRITE(0x60033d5c, 0);
    REG_WRITE(S3_SRAM_OWNER_REG, owner);

    if (!done) return false;
    for (unsigned j = 0; j < nWords; ++j) {
      uint32_t w = iqBuf[j];
      if (w == SENTINEL) return false;
      outWords[j] = w;
    }
    if (outCount) *outCount = nWords;
    return true;
  }

  // Streams one framed raw IQ10 burst over USB Serial ("NXIQ" 16-byte header + nWords * 4B payload)
  // and optionally computes the 76-bin waterfall + signal classifier from the exact same capture.
  static inline bool streamIqSnapshotUsb(uint16_t centerMhz, int8_t* outBins = nullptr,
                                         rf::SdrSignalStats* outStats = nullptr) {
    static uint32_t s_usbWords[rf::IQ_BURST_N];
    uint16_t nWords = 0;
    if (!captureRawIqBurst(centerMhz, s_usbWords, &nWords)) return false;

    uint8_t hdr[16];
    hdr[0] = 'N'; hdr[1] = 'X'; hdr[2] = 'I'; hdr[3] = 'Q';
    uint16_t ver = 1u;
    uint16_t rateKhz = 16000u;
    uint32_t tsUs = uint32_t(esp_timer_get_time());
    memcpy(hdr + 4,  &ver,       2);
    memcpy(hdr + 6,  &centerMhz, 2);
    memcpy(hdr + 8,  &rateKhz,   2);
    memcpy(hdr + 10, &nWords,    2);
    memcpy(hdr + 12, &tsUs,      4);
    Serial.write(hdr, sizeof(hdr));
    Serial.write(reinterpret_cast<const uint8_t*>(s_usbWords), size_t(nWords) * 4u);

    if (outBins) {
      if (nWords == rf::IQ_BURST_N) {
        rf::SdrSignalStats tmpStats{};
        rf::SdrSignalStats& dst = outStats ? *outStats : tmpStats;
        rf::iq1024ToSpectrum76AndClassify(s_usbWords, centerMhz, outBins, dst, true);
      } else {
        rf::iqWordsToSpectrum76(s_usbWords, outBins, true);
        if (outStats) {
          outStats->bleDetected = false;
          rf::classifySdrSpectrum(centerMhz, outBins, *outStats);
        }
      }
    }
    return true;
  }

  // Captures 1024 (or 256) complex I/Q samples @ 16 MS/s (16 MHz span centered on centerMhz),
  // computes 76 Welch-averaged spectrum bins, and runs on-chip BLE GFSK & LTE/5G classification.
  static inline bool captureSpectrum16MHz(uint16_t centerMhz, int8_t outBins[rf::SPEC_BINS],
                                          rf::SdrSignalStats* outStats = nullptr) {
    if (!g_sdrActive && !start()) return false;
    if (!g_s3ApertureOwned) {
      int16_t st = WiFi.scanComplete();
      if (st >= 0) {
        for (int i = 0; i < rf::SPEC_BINS; ++i) g_s3WifiBins[i] = int8_t(-113 + int(esp_random() & 3u));
        for (int n = 0; n < st; ++n) {
          int ch = WiFi.channel(n);
          int32_t rssi = WiFi.RSSI(n);
          if (ch < 1 || ch > 14) continue;
          float cf = (ch == 14) ? 2484.0f : (2407.0f + float(ch) * 5.0f);
          for (int b = 0; b < rf::SPEC_BINS; ++b) {
            float bf = 2400.0f + (85.0f * (float(b) + 0.5f) / float(rf::SPEC_BINS));
            float df = fabsf(bf - cf);
            if (df <= 11.0f) {
              float drop = (df <= 7.5f) ? (df * 0.3f) : (2.25f + (df - 7.5f) * 4.5f);
              int v = int(lroundf(float(rssi) - drop));
              if (v > -25) v = -25;
              if (v > g_s3WifiBins[b]) g_s3WifiBins[b] = int8_t(v);
            }
          }
        }
        WiFi.scanDelete();
        WiFi.scanNetworks(true, true, true, 90);
        memcpy(outBins, g_s3WifiBins, rf::SPEC_BINS);
        if (outStats) {
          outStats->bleDetected = false;
          rf::classifySdrSpectrum(2442, outBins, *outStats);
        }
        return true;
      } else if (st == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true, true, true, 90);
      }
      return false;
    }

    static uint32_t s_localWords[rf::IQ_BURST_N];
    uint16_t nWords = 0;
    if (!captureRawIqBurst(centerMhz, s_localWords, &nWords)) return false;
    if (nWords == rf::IQ_BURST_N) {
      rf::SdrSignalStats tmpStats{};
      rf::SdrSignalStats& dst = outStats ? *outStats : tmpStats;
      rf::iq1024ToSpectrum76AndClassify(s_localWords, centerMhz, outBins, dst, true);
    } else {
      rf::iqWordsToSpectrum76(s_localWords, outBins, true);
      if (outStats) {
        outStats->bleDetected = false;
        rf::classifySdrSpectrum(centerMhz, outBins, *outStats);
      }
    }
    return true;
  }

#else
  // Non-S3 boards (e.g. CrowPanel 5" ESP32-P4 with ESP32-C6 SDIO Wi-Fi 6 companion):
  // Provides an async 2.4 GHz (2402-2484 MHz) Wi-Fi 6 channel occupancy & RSSI waterfall.
  static bool g_sdrActive = false;
  static bool g_scanRunning = false;
  static int8_t g_lastWifiBins[rf::SPEC_BINS] = {0};

  static inline bool claimBootAperture() { return false; }
  static inline bool hasRawIqSdr() { return false; }
  static inline uint16_t minTuneMhz() { return 2400; }
  static inline uint16_t maxTuneMhz() { return 2485; }
  static inline uint32_t rxOnlyAudits() { return 0; }

  static inline bool start() {
    if (g_sdrActive) return true;
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    for (int i = 0; i < rf::SPEC_BINS; ++i) g_lastWifiBins[i] = -112;
    WiFi.scanNetworks(true, true, true, 90);
    g_scanRunning = true;
    g_sdrActive = true;
    return true;
  }

  static inline void stop() {
    if (!g_sdrActive) return;
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
    g_scanRunning = false;
    g_sdrActive = false;
  }

  static inline bool streamIqSnapshotUsb(uint16_t /*centerMhz*/, int8_t* /*outBins*/ = nullptr,
                                         rf::SdrSignalStats* /*outStats*/ = nullptr) { return false; }

  static inline bool captureSpectrum16MHz(uint16_t /*centerMhz*/, int8_t outBins[rf::SPEC_BINS],
                                          rf::SdrSignalStats* outStats = nullptr) {
    if (!g_sdrActive && !start()) return false;
    int16_t st = WiFi.scanComplete();
    if (st >= 0) {
      for (int i = 0; i < rf::SPEC_BINS; ++i) {
        // Gentle decay + synthetic thermal dither (-113..-110 dBm)
        g_lastWifiBins[i] = int8_t(-113 + int(esp_random() & 3u));
      }
      // Spread each heard 2.4 GHz AP's 20 MHz OFDM envelope across 2400..2485 MHz
      for (int n = 0; n < st; ++n) {
        int ch = WiFi.channel(n);
        int32_t rssi = WiFi.RSSI(n);
        if (ch < 1 || ch > 14) continue;
        float cf = (ch == 14) ? 2484.0f : (2407.0f + float(ch) * 5.0f);
        for (int b = 0; b < rf::SPEC_BINS; ++b) {
          float bf = 2400.0f + (85.0f * (float(b) + 0.5f) / float(rf::SPEC_BINS));
          float df = fabsf(bf - cf);
          if (df <= 11.0f) {
            // Flat-top 20 MHz OFDM shoulder shape
            float drop = (df <= 7.5f) ? (df * 0.3f) : (2.25f + (df - 7.5f) * 4.5f);
            int v = int(lroundf(float(rssi) - drop));
            if (v > -25) v = -25;
            if (v > g_lastWifiBins[b]) g_lastWifiBins[b] = int8_t(v);
          }
        }
      }
      WiFi.scanDelete();
      WiFi.scanNetworks(true, true, true, 90);
      g_scanRunning = true;
      memcpy(outBins, g_lastWifiBins, rf::SPEC_BINS);
      if (outStats) {
        outStats->bleDetected = false;
        rf::classifySdrSpectrum(2442, outBins, *outStats);
      }
      return true;
    } else if (st == WIFI_SCAN_FAILED) {
      WiFi.scanNetworks(true, true, true, 90);
      g_scanRunning = true;
    }
    return false;
  }
#endif

} // namespace nexus::espsdr
