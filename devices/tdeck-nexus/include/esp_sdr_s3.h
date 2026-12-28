#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Handheld 1.85-2.55 GHz SDR Snapshot Receiver for Nexus GO (ESP32-S3)
// Adapted from ESPARGOS/esp-sdr (GPL-3.0-or-later, https://github.com/ESPARGOS/esp-sdr)
// with boot-time physical 0x3fcd0000 SRAM aperture pinning for Arduino-ESP32 heap safety,
// plus an automatic 2.4 GHz Wi-Fi Ch 1-14 RSSI spectrum fallback on ESP32-P4 (via C6 Wi-Fi 6).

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
  static constexpr size_t    S3_IQ_APERTURE_LEN  = 2048u; // 256 words = 1024B (+1024B guard)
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
  static bool g_sdrActive = false;
  static bool g_s3FallbackScan = false;
  static uint16_t g_lastTunedMhz = 0;
  static int8_t g_s3WifiBins[rf::SPEC_BINS] = {0};

  // Call once at the very start of setup() before heap fragments:
  // Claims and permanently pins ONLY the ~2-4 KB internal DRAM block(s) overlapping
  // [0x3fcd0000, 0x3fcd0800), immediately freeing all other temporary probe blocks.
  static inline bool claimBootAperture() {
    if (g_s3ApertureOwned) return true;
    static constexpr int MAX_PROBES = 112;
    static constexpr size_t CHUNK = 2048;
    void* held[MAX_PROBES] = {nullptr};
    bool keep[MAX_PROBES] = {false};
    int count = 0;

    const uintptr_t needStart = S3_IQ_APERTURE_ADDR;
    const uintptr_t needEnd   = S3_IQ_APERTURE_ADDR + S3_IQ_APERTURE_LEN;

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

    // Verify every 4-byte word in [needStart, needStart + 1024) is covered by kept blocks
    bool allCovered = true;
    for (uintptr_t addr = needStart; addr < needStart + 1024u; addr += 4u) {
      bool hit = false;
      for (int i = 0; i < count; ++i) {
        if (!keep[i]) continue;
        uintptr_t a = reinterpret_cast<uintptr_t>(held[i]);
        if (addr >= a && (addr + 4u) <= (a + CHUNK)) { hit = true; break; }
      }
      if (!hit) { allCovered = false; break; }
    }

    for (int i = 0; i < count; ++i) {
      if (!allCovered || !keep[i]) {
        heap_caps_free(held[i]);
        held[i] = nullptr;
      }
    }
    g_s3ApertureOwned = allCovered;
    return g_s3ApertureOwned;
  }

  static inline bool hasRawIqSdr() { return g_s3ApertureOwned; }

  // ESP-SDR 6/5 LO divider selector for 1842..2209 MHz tuning on ESP32-S3
  static inline void s3SelectAltLo(bool alternate) {
    unsigned old = rom_chip_i2c_readReg(0x65u, 1u, 0u);
    unsigned val = (old & ~0x10u) | (alternate ? 0x10u : 0u);
    if (val != old) rom_chip_i2c_writeReg(0x65u, 1u, 0u, val);
  }

  static inline void s3TuneMhz(uint16_t mhz) {
    if (mhz < 1850u) mhz = 1850u;
    if (mhz > 2550u) mhz = 2550u;
    bool alt = (mhz >= 1842u && mhz < 2210u);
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
    stop_tx_tone(1);
    rom_pbus_workmode();
    rom_pbus_xpd_tx_off();
    rom_pbus_xpd_rx_on(1);
    rom_set_rxclk_en(1);
    s3SelectAltLo(alt);
    esp_rom_delay_us(1500);
    g_lastTunedMhz = mhz;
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

  // Captures 256 complex I/Q samples @ 16 MS/s (16 MHz instantaneous span centered on centerMhz)
  // and computes 76 FFT-shifted spectrum bins (with automatic async Wi-Fi scan fallback).
  static inline bool captureSpectrum16MHz(uint16_t centerMhz, int8_t outBins[rf::SPEC_BINS]) {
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
        return true;
      } else if (st == WIFI_SCAN_FAILED) {
        WiFi.scanNetworks(true, true, true, 90);
      }
      return false;
    }

    if (g_lastTunedMhz != centerMhz) {
      s3TuneMhz(centerMhz);
    }

    volatile uint32_t* iqBuf = reinterpret_cast<volatile uint32_t*>(S3_IQ_APERTURE_ADDR);
    static constexpr uint32_t SENTINEL = 0xa5a0055au;
    for (unsigned j = 0; j < rf::FFT_N; ++j) iqBuf[j] = SENTINEL;

    uint32_t owner = REG_READ(S3_SRAM_OWNER_REG);
    uint32_t rate16Msps = (1u << 16); // divider=6 -> 16 MS/s native hardware path
    uint32_t ctrl = 0x80000000u | rate16Msps | uint32_t(rf::FFT_N);
    uint32_t lanes = 0u | (1u << 6) | (2u << 12) | (3u << 18);

    int64_t t0 = s3DumpTrigger(lanes, (owner & ~15u) | 4u, ctrl);
    while (!(REG_READ(0x60033d5c) & (1u << 18)) && (esp_timer_get_time() - t0) < 4000) {}
    bool done = (REG_READ(0x60033d5c) & (1u << 18)) != 0;
    REG_WRITE(0x60033d5c, 0);
    REG_WRITE(S3_SRAM_OWNER_REG, owner);

    if (!done) return false;
    uint32_t localWords[rf::FFT_N];
    for (unsigned j = 0; j < rf::FFT_N; ++j) {
      uint32_t w = iqBuf[j];
      if (w == SENTINEL) return false;
      localWords[j] = w;
    }
    rf::iqWordsToSpectrum76(localWords, outBins);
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

  static inline bool captureSpectrum16MHz(uint16_t /*centerMhz*/, int8_t outBins[rf::SPEC_BINS]) {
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
      return true;
    } else if (st == WIFI_SCAN_FAILED) {
      WiFi.scanNetworks(true, true, true, 90);
      g_scanRunning = true;
    }
    return false;
  }
#endif

} // namespace nexus::espsdr
