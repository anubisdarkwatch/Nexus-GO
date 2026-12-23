// Nexus GO T-Deck Plus Communicator v0.8.1-comm
// Anubis Darkwatch UI: Double-Buffered Smooth Fonts, Full-Color Jackal Emblem,
// GT911 Touch + Trackball + QWERTY Compose, EDF CAD Scheduler, MT+MC TX/RX + Echo Verify

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Preferences.h>
#include <RadioLib.h>

#include "tdeck_pins.h"
#include "nexus_logo.h"
#include "mesh_codec.h"
#include "lora_phy.h"
#include "rx_scheduler.h"

using namespace nexus;
using namespace nexus::codec;

static constexpr const char* FW_VER = "0.8.1-comm";

// ---------- Rich Anubis Darkwatch Palette (RGB565) ----------
static constexpr uint16_t C_BG      = 0x0000; // pure pitch black
static constexpr uint16_t C_CARD    = 0x0842; // #080810 deep obsidian
static constexpr uint16_t C_CARD2   = 0x10A3; // #12121a elevated obsidian
static constexpr uint16_t C_LINE    = 0x3105; // #302028 subtle crimson-slate divider
static constexpr uint16_t C_RED     = 0xF927; // #ff243c neon crimson
static constexpr uint16_t C_RED_HI  = 0xFB4B; // #ff685c highlight coral-red
static constexpr uint16_t C_RED_DK  = 0x4842; // #480a10 deep crimson fill
static constexpr uint16_t C_MAGENTA = 0xB891; // #ba128a darkwatch active tab magenta
static constexpr uint16_t C_GOLD    = 0xFE4D; // #ffc868 warm gold
static constexpr uint16_t C_MT      = 0x2FB3; // #2ef598 electric emerald mint
static constexpr uint16_t C_MT_DK   = 0x01C3; // #043818 deep emerald glow
static constexpr uint16_t C_MC      = 0x4C5F; // #4a8aff electric cobalt-cyan
static constexpr uint16_t C_MC_VIO  = 0xB4BF; // #b496ff violet accent
static constexpr uint16_t C_MC_DK   = 0x08C6; // #081834 deep cobalt glow
static constexpr uint16_t C_CYAN    = 0x3EDF; // #3cd8ff bright cyan GO accent
static constexpr uint16_t C_TEXT    = 0xFFFF; // crisp pure white
static constexpr uint16_t C_SOFT    = 0xCE7A; // #cccccc soft silver
static constexpr uint16_t C_MUTED   = 0x8432; // #848692 muted steel

// ---------- Hardware Objects ----------
static LGFX_TDeck tft;
static LGFX_Sprite spr(&tft);
static bool g_hasSprite = false;

static Module loraMod(TDECK_LORA_CS, TDECK_LORA_DIO1, TDECK_LORA_RST, TDECK_LORA_BUSY, SPI);
static SX1262 radio(&loraMod);
static Preferences prefs;

static volatile bool g_dio1Irq = false;
static void IRAM_ATTR onDio1() { g_dio1Irq = true; }

// GT911 Capacitive Touch
static uint8_t g_gt911Addr = 0;
static uint32_t g_lastTouchMs = 0;

// ---------- Profiles (0 = MT LongFast, 1 = MC US) ----------
struct RadioProfile {
  const char* label;
  const char* shortLabel;
  float freqMhz;
  float bwKhz;
  uint8_t sf;
  uint8_t cr;
  uint8_t sync;
  uint16_t preamble;
  phy::LoraProfile phy;
};

static constexpr RadioProfile PROFILES[2] = {
  {
    "MT LongFast", "MT",
    906.875f, 250.0f, 11, 5, 0x2B, 16,
    {"MT LongFast", 906.875f, 250.0f, 11, 5, 0x2B, 16, 0, true, false}
  },
  {
    "MC US", "MC",
    910.525f, 62.5f, 7, 5, 0x12, 32,
    {"MC US", 910.525f, 62.5f, 7, 5, 0x12, 32, 0, true, false}
  }
};

enum RxMode : uint8_t { MODE_EDF_CAD = 0, MODE_MT_FIXED = 1, MODE_MC_FIXED = 2 };
enum TxTarget : uint8_t { TGT_MT = 0, TGT_MC = 1, TGT_BOTH = 2 };
enum Screen : uint8_t { SCR_HOME = 0, SCR_COMPOSE = 1, SCR_INBOX = 2, SCR_LOG = 3, SCR_SETTINGS = 4 };

// ---------- Ring Buffers for Log & Inbox ----------
struct LogEntry {
  uint8_t net;
  bool isTx;
  bool isDup;
  char type[8];
  uint32_t upSec;
  uint16_t len;
  float rssi;
  float snr;
};

struct InboxEntry {
  uint8_t net;
  bool isTx;
  bool echoed;
  uint32_t pktId;
  uint32_t upSec;
  float rssi;
  float snr;
  char sender[28];
  char text[124];
};

static constexpr int MAX_LOG = 48;
static constexpr int MAX_INBOX = 32;
static LogEntry g_log[MAX_LOG];
static int g_logHead = 0, g_logCount = 0;

static InboxEntry g_inbox[MAX_INBOX];
static int g_inboxHead = 0, g_inboxCount = 0;

struct DedupSlot { uint8_t net; uint32_t key; uint32_t ms; };
static DedupSlot g_dedup[24];
static int g_dedupIdx = 0;

// ---------- Global State ----------
static EdfCadScheduler g_edf;
static RxMode g_mode = MODE_EDF_CAD;
static TxTarget g_target = TGT_MT;
static Screen g_screen = SCR_HOME;

static bool g_radioReady = false;
static int8_t g_tunedProfile = -1;
static uint32_t g_cadStartUs = 0;
static uint32_t g_retuneUs = 0;

static uint32_t g_rxCount[2] = {0, 0};
static uint32_t g_txCount[2] = {0, 0};
static float g_lastRssi[2] = {0, 0};
static float g_lastSnr[2] = {0, 0};
static bool g_hasRf[2] = {false, false};
static uint32_t g_radioErrors = 0;

static uint32_t g_nodeId = 0x54440001u;
static char g_callsign[20] = "TDECK";
static int8_t g_txPower = 17;
static uint8_t g_brightIdx = 3;
static bool g_relayEnabled = false;
static uint32_t g_lastRelayMs = 0;
static bool g_jsonSerial = true;

// Compose & Callsign Edit State
static char g_draft[121] = {0};
static int g_draftLen = 0;
static bool g_editCallsign = false;
static char g_statusToast[64] = {0};
static uint32_t g_toastUntilMs = 0;

// UI State
static int g_inboxScroll = 0;
static int g_logScroll = 0;
static bool g_dirty = true;
static uint32_t g_lastUiMs = 0;
static uint8_t g_pulseStep = 0;

// Trackball Edge State
static uint8_t g_tbUp = 1, g_tbDn = 1, g_tbLt = 1, g_tbRt = 1, g_tbCk = 1;
static uint32_t g_lastTbMs = 0;
static String g_serialLine;

// ---------- Helpers ----------
static uint32_t fnv1a(const uint8_t* d, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) { h ^= d[i]; h *= 16777619u; }
  return h;
}

static bool seenBefore(uint8_t net, uint32_t key, uint32_t nowMs) {
  for (auto& s : g_dedup) {
    if (s.net == net && s.key == key && (nowMs - s.ms) < 60000u) return true;
  }
  g_dedup[g_dedupIdx] = {net, key, nowMs};
  g_dedupIdx = (g_dedupIdx + 1) % 24;
  return false;
}

static void showToast(const char* msg, uint32_t durMs = 2600) {
  strncpy(g_statusToast, msg, sizeof(g_statusToast) - 1);
  g_statusToast[sizeof(g_statusToast) - 1] = '\0';
  g_toastUntilMs = millis() + durMs;
  g_dirty = true;
}

static float readBatteryVolts() {
  uint32_t mv = analogReadMilliVolts(TDECK_BAT_ADC);
  return (mv * 2.0f) / 1000.0f;
}

static void applyBrightness() {
  static constexpr uint8_t LEVELS[4] = {45, 110, 185, 255};
  uint8_t b = LEVELS[g_brightIdx & 3];
  tft.setBrightness(b);
  Wire.beginTransmission(TDECK_KB_ADDR);
  Wire.write(uint8_t(0x01));
  Wire.write(uint8_t(b > 120 ? 140 : 60));
  Wire.endTransmission();
}

static char pollKeyboard() {
  Wire.requestFrom(uint8_t(TDECK_KB_ADDR), uint8_t(1));
  if (Wire.available()) {
    char c = char(Wire.read());
    if (c != 0 && c != char(0xFF)) return c;
  }
  return 0;
}

static void initTouchGT911() {
  for (uint8_t addr : {(uint8_t)0x5D, (uint8_t)0x14}) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      g_gt911Addr = addr;
      return;
    }
  }
}

static bool pollTouch(int& tx, int& ty) {
  if (!g_gt911Addr) return false;
  uint32_t now = millis();
  if (now - g_lastTouchMs < 180) return false;
  Wire.beginTransmission(g_gt911Addr);
  Wire.write(0x81); Wire.write(0x4E);
  if (Wire.endTransmission() != 0) return false;
  Wire.requestFrom(g_gt911Addr, uint8_t(1));
  if (!Wire.available()) return false;
  uint8_t status = Wire.read();
  if ((status & 0x80) == 0) return false;
  uint8_t pts = status & 0x0F;
  bool hit = false;
  if (pts > 0) {
    Wire.beginTransmission(g_gt911Addr);
    Wire.write(0x81); Wire.write(0x50);
    if (Wire.endTransmission() == 0 && Wire.requestFrom(g_gt911Addr, uint8_t(4)) == 4) {
      uint16_t rawX = Wire.read() | (uint16_t(Wire.read()) << 8);
      uint16_t rawY = Wire.read() | (uint16_t(Wire.read()) << 8);
      // T-Deck Plus GT911 portrait (240x320) -> landscape rotation(1) (320x240)
      tx = constrain(int(rawY), 0, 319);
      ty = constrain(239 - int(rawX), 0, 239);
      hit = true;
      g_lastTouchMs = now;
    }
  }
  Wire.beginTransmission(g_gt911Addr);
  Wire.write(0x81); Wire.write(0x4E); Wire.write(0x00);
  Wire.endTransmission();
  return hit;
}

static void pushLog(uint8_t net, bool isTx, bool isDup, const char* type, uint16_t len, float rssi, float snr) {
  LogEntry& e = g_log[g_logHead];
  e.net = net;
  e.isTx = isTx;
  e.isDup = isDup;
  strncpy(e.type, type, sizeof(e.type) - 1);
  e.type[sizeof(e.type) - 1] = '\0';
  e.upSec = millis() / 1000u;
  e.len = len;
  e.rssi = rssi;
  e.snr = snr;
  g_logHead = (g_logHead + 1) % MAX_LOG;
  if (g_logCount < MAX_LOG) g_logCount++;
}

static int pushInbox(uint8_t net, bool isTx, uint32_t pktId, const char* sender, const char* text, float rssi, float snr) {
  int idx = g_inboxHead;
  InboxEntry& e = g_inbox[idx];
  e.net = net;
  e.isTx = isTx;
  e.echoed = false;
  e.pktId = pktId;
  e.upSec = millis() / 1000u;
  e.rssi = rssi;
  e.snr = snr;
  strncpy(e.sender, sender ? sender : "", sizeof(e.sender) - 1);
  e.sender[sizeof(e.sender) - 1] = '\0';
  strncpy(e.text, text ? text : "", sizeof(e.text) - 1);
  e.text[sizeof(e.text) - 1] = '\0';
  g_inboxHead = (g_inboxHead + 1) % MAX_INBOX;
  if (g_inboxCount < MAX_INBOX) g_inboxCount++;
  return idx;
}

static bool markTxEcho(uint8_t net, uint32_t pktId, const char* text, float rssi, float snr) {
  for (int i = 0; i < g_inboxCount; ++i) {
    int idx = (g_inboxHead - 1 - i + MAX_INBOX) % MAX_INBOX;
    InboxEntry& e = g_inbox[idx];
    if (!e.isTx || e.net != net) continue;
    bool hit = (net == 0 && pktId != 0 && e.pktId == pktId) ||
               (net == 1 && text && *text && strcmp(e.text, text) == 0);
    if (hit) {
      e.echoed = true;
      e.rssi = rssi;
      e.snr = snr;
      return true;
    }
  }
  return false;
}

static void emitJsonRx(uint8_t prof, const uint8_t* buf, size_t len, float rssi, float snr) {
  if (!g_jsonSerial) return;
  Serial.printf("{\"event\":\"rx\",\"proto\":\"anubis-serial-v1\",\"board\":\"T-Deck Plus\",\"profile\":\"%s\",\"bytes\":%u,\"rssi\":%.1f,\"snr\":%.1f,\"hex\":\"",
                PROFILES[prof].label, unsigned(len), rssi, snr);
  for (size_t i = 0; i < len; ++i) Serial.printf("%02x", buf[i]);
  Serial.println("\"}");
}

// ---------- SX1262 Profile Tuning & EDF CAD ----------
static bool tuneProfile(uint8_t idx) {
  if (idx > 1) return false;
  if (g_tunedProfile == int8_t(idx)) return true;
  uint32_t t0 = micros();
  const auto& p = PROFILES[idx];
  int16_t st = radio.standby();
  if (st == RADIOLIB_ERR_NONE) st = radio.setFrequency(p.freqMhz);
  if (st == RADIOLIB_ERR_NONE) st = radio.setBandwidth(p.bwKhz);
  if (st == RADIOLIB_ERR_NONE) st = radio.setSpreadingFactor(p.sf);
  if (st == RADIOLIB_ERR_NONE) st = radio.setCodingRate(p.cr);
  if (st == RADIOLIB_ERR_NONE) st = radio.setSyncWord(p.sync);
  if (st == RADIOLIB_ERR_NONE) st = radio.setPreambleLength(p.preamble);
  if (st == RADIOLIB_ERR_NONE) st = radio.setCRC(true);
  if (st == RADIOLIB_ERR_NONE) st = radio.setOutputPower(g_txPower);
  g_retuneUs = micros() - t0;
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    g_tunedProfile = -1;
    return false;
  }
  g_tunedProfile = int8_t(idx);
  return true;
}

static uint8_t cadSymCode(uint8_t syms) {
  if (syms <= 1) return RADIOLIB_SX126X_CAD_ON_1_SYMB;
  if (syms <= 2) return RADIOLIB_SX126X_CAD_ON_2_SYMB;
  if (syms <= 4) return RADIOLIB_SX126X_CAD_ON_4_SYMB;
  return RADIOLIB_SX126X_CAD_ON_8_SYMB;
}

static bool startEdfCad(uint8_t prof, const phy::CadParams& cad) {
  if (!tuneProfile(prof)) return false;
  if (g_retuneUs > 0) g_edf.recordRetuneUs(g_retuneUs);
  g_dio1Irq = false;
  ChannelScanConfig_t cfg = {
    .cad = {
      .symNum   = cadSymCode(cad.symbols),
      .detPeak  = cad.det_peak,
      .detMin   = cad.det_min,
      .exitMode = RADIOLIB_SX126X_CAD_GOTO_STDBY,
      .timeout  = 0,
      .irqFlags = RADIOLIB_IRQ_CAD_DEFAULT_FLAGS,
      .irqMask  = RADIOLIB_IRQ_CAD_DEFAULT_MASK,
    }
  };
  g_cadStartUs = micros();
  int16_t st = radio.startChannelScan(cfg);
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    return false;
  }
  return true;
}

static bool startFixedRx(uint8_t prof) {
  if (!tuneProfile(prof)) return false;
  g_dio1Irq = false;
  int16_t st = radio.startReceive();
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    return false;
  }
  return true;
}

static void initScheduler() {
  g_edf.clear();
  g_edf.addProfile(PROFILES[0].phy);
  g_edf.addProfile(PROFILES[1].phy);
}

static void executeEdfAction(const EdfAction& act) {
  if (act.kind == EdfActionKind::StartCad || act.kind == EdfActionKind::AbortToCad) {
    if (!startEdfCad(act.profile, act.cad)) {
      g_edf.clear();
      initScheduler();
    }
  }
}

static void enterListenMode() {
  if (!g_radioReady) return;
  if (g_mode == MODE_EDF_CAD) {
    initScheduler();
    executeEdfAction(g_edf.start(micros()));
  } else {
    startFixedRx(g_mode == MODE_MC_FIXED ? 1 : 0);
  }
}

// ---------- Transmit Path ----------
static bool transmitOn(uint8_t net, const char* text) {
  if (!g_radioReady || !text || !*text) return false;
  uint8_t frame[256];
  size_t len = 0;
  uint32_t pktId = 0;

  if (net == 0) {
    pktId = (esp_random() & 0x7FFFFFFFu) | 1u;
    len = mtEncodeText(frame, sizeof(frame), g_nodeId, pktId, text, MT_DEFAULT_PSK, "LongFast", 3);
  } else {
    uint32_t ts = 1735689600u + (millis() / 1000u);
    len = mcEncodeGrpTxt(frame, sizeof(frame), g_callsign, text, ts, MC_PUBLIC_PSK);
  }
  if (len == 0) return false;

  if (!tuneProfile(net)) return false;
  g_dio1Irq = false;
  int16_t st = radio.transmit(frame, len);
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    enterListenMode();
    return false;
  }

  g_txCount[net]++;
  pushLog(net, true, false, "TX", uint16_t(len), float(g_txPower), 0.0f);
  pushInbox(net, true, pktId, g_callsign, text, float(g_txPower), 0.0f);
  seenBefore(net, net == 0 ? pktId : fnv1a(frame, len), millis());
  Serial.printf("TX %s len=%u id=%08lx text=%s\n",
                PROFILES[net].shortLabel, unsigned(len), (unsigned long)pktId, text);
  enterListenMode();
  return true;
}

static void sendCompose(TxTarget tgt, const char* text) {
  if (!text || !*text) return;
  bool okMt = true, okMc = true;
  if (tgt == TGT_MT || tgt == TGT_BOTH) okMt = transmitOn(0, text);
  if (tgt == TGT_MC || tgt == TGT_BOTH) {
    if (tgt == TGT_BOTH) delay(60);
    okMc = transmitOn(1, text);
  }
  if (okMt && okMc) {
    showToast(tgt == TGT_BOTH ? "Sent to MT + MC!" : (tgt == TGT_MT ? "Sent to Meshtastic!" : "Sent to MeshCore!"));
  } else {
    showToast("TX error (check antenna/radio)");
  }
  g_dirty = true;
}

// ---------- RX Packet Processing & Optional Bridge Relay ----------
static void handleReceivedPacket(uint8_t prof) {
  uint8_t buf[256];
  size_t len = radio.getPacketLength();
  if (len == 0 || len > sizeof(buf)) len = sizeof(buf);
  int16_t st = radio.readData(buf, len);
  if (st != RADIOLIB_ERR_NONE || len < 3) {
    if (st != RADIOLIB_ERR_CRC_MISMATCH) g_radioErrors++;
    return;
  }
  float rssi = radio.getRSSI();
  float snr  = radio.getSNR();
  uint32_t nowMs = millis();

  g_rxCount[prof]++;
  g_lastRssi[prof] = rssi;
  g_lastSnr[prof] = snr;
  g_hasRf[prof] = true;

  emitJsonRx(prof, buf, len, rssi, snr);

  if (prof == 0) {
    MtDecoded mt;
    if (mtDecodeFrame(buf, len, mt)) {
      bool isEcho = (mt.src == g_nodeId) && markTxEcho(0, mt.pktId, nullptr, rssi, snr);
      bool dup = isEcho || seenBefore(0, mt.pktId, nowMs);
      const char* kind = mt.decrypted
        ? (mt.portnum == 1 ? "TEXT" : (mt.portnum == 3 ? "POS" : (mt.portnum == 4 ? "NODE" : "DATA")))
        : "ENC";
      pushLog(0, false, dup, isEcho ? "ECHO" : kind, uint16_t(len), rssi, snr);

      if (isEcho) {
        showToast("MT echo confirmed!");
      } else if (mt.decrypted && mt.portnum == 1 && mt.text[0] && !dup) {
        char sender[20];
        snprintf(sender, sizeof(sender), "!%08lx", (unsigned long)mt.src);
        pushInbox(0, false, mt.pktId, sender, mt.text, rssi, snr);
        if (g_relayEnabled && strstr(mt.text, "[NEXUS ") == nullptr && (nowMs - g_lastRelayMs) >= 5000u) {
          char fwd[124];
          snprintf(fwd, sizeof(fwd), "[NEXUS MT] %s: %s", sender, mt.text);
          g_lastRelayMs = nowMs;
          transmitOn(1, fwd);
        }
      }
    } else {
      pushLog(0, false, false, "RAW", uint16_t(len), rssi, snr);
    }
  } else {
    McDecoded mc;
    if (mcDecodeFrame(buf, len, mc)) {
      bool isEcho = (mc.decrypted && mc.hops >= 1 && strcmp(mc.sender, g_callsign) == 0) &&
                    markTxEcho(1, 0, mc.text, rssi, snr);
      uint32_t dk = fnv1a(buf + 2, len > 2 ? len - 2 : len);
      bool dup = isEcho || seenBefore(1, dk, nowMs);
      const char* kind = mc.payloadType == 5 ? "GRP" :
                         (mc.payloadType == 4 ? "ADV" :
                         (mc.payloadType == 2 ? "DM" :
                         (mc.payloadType == 3 ? "ACK" : "PKT")));
      pushLog(1, false, dup, isEcho ? "ECHO" : kind, uint16_t(len), rssi, snr);

      if (isEcho) {
        showToast("MC repeater echo confirmed!");
      } else if (mc.decrypted && mc.text[0] && !dup && strcmp(mc.sender, g_callsign) != 0) {
        const char* who = mc.sender[0] ? mc.sender : "MeshCore";
        pushInbox(1, false, 0, who, mc.text, rssi, snr);
        if (g_relayEnabled && strstr(mc.text, "[NEXUS ") == nullptr && (nowMs - g_lastRelayMs) >= 5000u) {
          char fwd[124];
          snprintf(fwd, sizeof(fwd), "[NEXUS MC] %s: %s", who, mc.text);
          g_lastRelayMs = nowMs;
          transmitOn(0, fwd);
        }
      }
    } else {
      pushLog(1, false, false, "RAW", uint16_t(len), rssi, snr);
    }
  }
  g_dirty = true;
}

// ---------- Cooperative Radio Loop ----------
static void serviceRadio() {
  if (!g_radioReady) return;
  uint32_t nowUs = micros();

  if (g_mode != MODE_EDF_CAD) {
    if (g_dio1Irq) {
      g_dio1Irq = false;
      uint8_t prof = (g_mode == MODE_MC_FIXED) ? 1 : 0;
      handleReceivedPacket(prof);
      startFixedRx(prof);
    }
    return;
  }

  if (g_edf.state() == EdfState::Cad) {
    if (g_dio1Irq) {
      g_dio1Irq = false;
      uint32_t cadElapsed = nowUs - g_cadStartUs;
      g_edf.recordCadUs(g_edf.activeProfile(), cadElapsed);
      int16_t res = radio.getChannelScanResult();
      bool detected = (res == RADIOLIB_LORA_DETECTED);
      EdfAction act = g_edf.onCadDone(detected, nowUs);
      if (detected) {
        g_dio1Irq = false;
        int16_t st = radio.startReceive();
        if (st != RADIOLIB_ERR_NONE) {
          g_radioErrors++;
          executeEdfAction(g_edf.onRxDone(false, micros()));
        }
      } else {
        executeEdfAction(act);
      }
      return;
    }
  } else if (g_edf.state() == EdfState::Lock) {
    if (g_dio1Irq) {
      g_dio1Irq = false;
      uint32_t irq = radio.getIrqFlags();
      if (irq & RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED) g_edf.onPreamble(nowUs);
      if (irq & RADIOLIB_SX126X_IRQ_HEADER_VALID)      g_edf.onHeader(nowUs);
      if (irq & (RADIOLIB_SX126X_IRQ_RX_DONE | RADIOLIB_SX126X_IRQ_CRC_ERR)) {
        uint8_t prof = g_edf.activeProfile();
        bool ok = !(irq & RADIOLIB_SX126X_IRQ_CRC_ERR);
        if (ok) handleReceivedPacket(prof);
        executeEdfAction(g_edf.onRxDone(ok, micros()));
        return;
      }
    }
  }

  executeEdfAction(g_edf.tick(micros()));
}

// ---------- Rich Darkwatch Drawing Primitives ----------
template <typename GFX>
static void drawSignalBars(GFX& g, int x, int y, uint16_t col, bool active) {
  uint16_t c1 = col;
  uint16_t c2 = active ? col : C_LINE;
  g.fillRect(x,     y + 6, 3, 4, c1);
  g.fillRect(x + 5, y + 3, 3, 7, c2);
  g.fillRect(x + 10, y,    3, 10, c2);
}

template <typename GFX>
static void drawBatteryIcon(GFX& g, int x, int y, float volts) {
  int pct = constrain(int((volts - 3.30f) / 0.90f * 100.0f), 0, 100);
  uint16_t col = volts > 3.70f ? C_MT : (volts > 3.45f ? C_GOLD : C_RED);
  g.drawRoundRect(x, y, 22, 11, 2, col);
  g.fillRect(x + 22, y + 3, 2, 5, col);
  int bars = (pct + 24) / 25;
  for (int i = 0; i < 4; ++i) {
    if (i < bars) g.fillRect(x + 2 + i * 5, y + 2, 3, 7, col);
  }
}

template <typename GFX>
static void drawGradRect(GFX& g, int x, int y, int w, int h, uint8_t r0, uint8_t g0, uint8_t b0,
                         uint8_t r1, uint8_t g1, uint8_t b1) {
  for (int row = 0; row < h; ++row) {
    int r = r0 + ((r1 - r0) * row) / max(1, h - 1);
    int gg = g0 + ((g1 - g0) * row) / max(1, h - 1);
    int b = b0 + ((b1 - b0) * row) / max(1, h - 1);
    g.drawFastHLine(x, y + row, w, g.color565(r, gg, b));
  }
}

template <typename GFX>
static void drawTopBar(GFX& g) {
  // Deep crimson-obsidian header gradient
  drawGradRect(g, 0, 0, 320, 44, 34, 8, 16, 4, 3, 7);

  // Anubis Darkwatch micro-kicker
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_SOFT);
  g.drawString("A N U B I S   D A R K W A T C H", 8, 3);

  // Battery icon + voltage
  float v = readBatteryVolts();
  drawBatteryIcon(g, 198, 3, v);
  char bat[12];
  snprintf(bat, sizeof(bat), "%.2fV", v);
  g.setTextColor(v > 3.70f ? C_CYAN : C_GOLD);
  g.drawString(bat, 226, 4);

  // Full-color 38x38 Anubis Darkwatch Jackal Logo (top right)
  g.pushImage(277, 3, NEXUS_LOGO_W, NEXUS_LOGO_H, NEXUS_LOGO_RGB565);
  g.drawRoundRect(276, 2, NEXUS_LOGO_W + 2, NEXUS_LOGO_H + 2, 6, C_RED);

  // Bold stylized NEXUS GO brand mark
  g.setFont(&fonts::Orbitron_Light_24);
  g.setTextColor(C_RED);
  g.drawString("NEXUS", 7, 16);
  g.setTextColor(C_CYAN);
  g.drawString("GO", 123, 16);

  // Relay status pill beside NEXUS GO
  uint16_t rBg = g_relayEnabled ? C_MT_DK : C_RED_DK;
  uint16_t rBr = g_relayEnabled ? C_MT : C_RED;
  g.fillRoundRect(184, 21, 86, 17, 5, rBg);
  g.drawRoundRect(184, 21, 86, 17, 5, rBr);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(g_relayEnabled ? C_MT : C_GOLD);
  g.drawCenterString(g_relayEnabled ? "RELAY LIVE" : "RELAY OFF", 227, 25);

  // Glowing crimson divider + sub-status strip
  g.drawFastHLine(0, 44, 320, C_RED);
  g.fillRect(0, 45, 320, 17, 0x0821);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_RED_HI);
  g.drawString("LORA TX/RX", 8, 49);
  g.setTextColor(C_TEXT);
  const char* mLabel = g_mode == MODE_EDF_CAD ? "EDF CAD"
                     : (g_mode == MODE_MT_FIXED ? "MT LONGFAST" : "MC US FIXED");
  g.drawString(mLabel, 82, 49);
  g.setTextColor(C_GOLD);
  g.drawString(g_callsign, 162, 49);
  g.setTextColor(g_radioReady ? C_MT : C_RED);
  g.drawRightString(g_radioReady ? "READY" : "NO RADIO", 312, 49);
  g.drawFastHLine(0, 62, 320, C_LINE);
}

template <typename GFX>
static void drawBottomTabs(GFX& g) {
  g.fillRect(0, 214, 320, 26, 0x0821);
  g.drawFastHLine(0, 214, 320, C_LINE);
  static constexpr const char* TABS[5] = {"H HOME", "W SEND", "I MSG", "L LOG", "S SET"};
  g.setFont(&fonts::DejaVu9);
  for (int i = 0; i < 5; ++i) {
    int x = i * 64;
    bool act = (int(g_screen) == i);
    if (act) {
      g.fillRoundRect(x + 2, 216, 60, 22, 4, C_MAGENTA);
      g.drawRoundRect(x + 2, 216, 60, 22, 4, C_RED_HI);
      g.setTextColor(C_TEXT);
    } else {
      g.setTextColor(C_CYAN);
    }
    g.drawCenterString(TABS[i], x + 32, 223);
  }
}

template <typename GFX>
static void drawToast(GFX& g) {
  if (g_statusToast[0] && millis() < g_toastUntilMs) {
    g.fillRoundRect(16, 188, 288, 22, 6, C_RED_DK);
    g.drawRoundRect(16, 188, 288, 22, 6, C_RED);
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_TEXT);
    g.drawCenterString(g_statusToast, 160, 193);
  }
}

template <typename GFX>
static void drawHome(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);

  // Two Darkwatch gradient cards (Meshtastic emerald left, MeshCore cobalt right)
  for (int i = 0; i < 2; ++i) {
    int x = (i == 0) ? 7 : 163;
    int w = 150, y = 67, h = 100;
    uint16_t border = (i == 0) ? C_MT : C_MC;
    if (i == 0) drawGradRect(g, x + 1, y + 1, w - 2, h - 2, 8, 30, 22, 4, 10, 10);
    else        drawGradRect(g, x + 1, y + 1, w - 2, h - 2, 10, 22, 48, 5, 8, 16);
    g.drawRoundRect(x, y, w, h, 8, border);
    g.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 7, i == 0 ? C_MT_DK : C_MC_DK);

    drawSignalBars(g, x + 9, y + 8, border, g_hasRf[i]);
    g.setFont(&fonts::FreeSansBold9pt7b);
    g.setTextColor(border);
    g.drawString(i == 0 ? "Meshtastic" : "MeshCore", x + 28, y + 7);

    // Big crisp RX counter
    char num[16];
    snprintf(num, sizeof(num), "%lu", (unsigned long)g_rxCount[i]);
    g.setFont(&fonts::Font4);
    g.setTextColor(i == 0 ? C_MT : C_CYAN);
    g.drawString(num, x + 10, y + 29);

    g.setFont(&fonts::DejaVu9);
    g.setTextColor(C_SOFT);
    g.drawRightString("RAW RX", x + w - 9, y + 34);
    char txStr[20];
    snprintf(txStr, sizeof(txStr), "TX %lu", (unsigned long)g_txCount[i]);
    g.setTextColor(C_GOLD);
    g.drawRightString(txStr, x + w - 9, y + 46);

    g.drawFastHLine(x + 8, y + 60, w - 16, i == 0 ? 0x1385 : 0x19C9);
    g.setTextColor(C_MUTED);
    g.drawString("RSSI dBm", x + 10, y + 65);
    g.drawString("SNR dB",   x + 86, y + 65);

    char rStr[14], sStr[14];
    if (g_hasRf[i]) {
      snprintf(rStr, sizeof(rStr), "%.1f", g_lastRssi[i]);
      snprintf(sStr, sizeof(sStr), "%+.1f", g_lastSnr[i]);
    } else {
      strcpy(rStr, "--");
      strcpy(sStr, "--");
    }
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_TEXT);
    g.drawString(rStr, x + 10, y + 79);
    g.drawString(sStr, x + 86, y + 79);
  }

  // Bottom 4-column telemetry strip (matches original T-Deck footer style)
  uint32_t scans = 0, hits = 0, falses = 0;
  for (uint8_t i = 0; i < g_edf.profileCount(); ++i) {
    scans  += g_edf.slot(i).cadCount;
    hits   += g_edf.slot(i).hitCount;
    falses += g_edf.slot(i).falseAlarmCount;
  }
  int sy = 171;
  g.fillRect(0, sy, 320, 42, C_BG);
  for (int i = 1; i < 4; ++i) g.drawFastVLine(i * 80, sy + 4, 30, C_LINE);

  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_SOFT);
  g.drawCenterString("EDF SCANS", 40,  sy + 4);
  g.drawCenterString("HITS",      120, sy + 4);
  g.drawCenterString("FALSE",     200, sy + 4);
  g.drawCenterString("ERRORS",    280, sy + 4);

  char b1[16], b2[16], b3[16], b4[16];
  snprintf(b1, sizeof(b1), "%lu", (unsigned long)scans);
  snprintf(b2, sizeof(b2), "%lu", (unsigned long)hits);
  snprintf(b3, sizeof(b3), "%lu", (unsigned long)falses);
  snprintf(b4, sizeof(b4), "%lu", (unsigned long)g_radioErrors);

  g.setFont(&fonts::DejaVu12);
  g.setTextColor(C_CYAN); g.drawCenterString(b1, 40,  sy + 18);
  g.setTextColor(C_TEXT); g.drawCenterString(b2, 120, sy + 18);
  g.setTextColor(C_GOLD); g.drawCenterString(b3, 200, sy + 18);
  g.setTextColor(g_radioErrors ? C_RED : C_MT); g.drawCenterString(b4, 280, sy + 18);

  // Animated crimson scanner pips along bottom-left
  for (int i = 0; i < 6; ++i) {
    uint16_t pc = (i == (g_pulseStep % 6)) ? C_RED : C_RED_DK;
    g.fillRect(10 + i * 7, 207, 5, 3, pc);
  }
  drawToast(g);
}

template <typename GFX>
static void drawCompose(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_GOLD);
  g.drawString(g_editCallsign ? "EDIT CALLSIGN  (ENTER TO SAVE)" : "COMPOSE MESSAGE  (TAP OR L/R FOR TARGET)", 8, 67);

  if (!g_editCallsign) {
    static constexpr const char* NAMES[3] = {"MESHTASTIC", "MESHCORE", "BOTH (MT+MC)"};
    static constexpr uint16_t COLS[3] = {C_MT, C_MC, C_RED};
    g.setFont(&fonts::DejaVu9);
    for (int i = 0; i < 3; ++i) {
      int x = 8 + i * 102;
      bool sel = (int(g_target) == i);
      uint16_t bg = sel ? COLS[i] : C_CARD;
      uint16_t fg = sel ? C_BG : COLS[i];
      g.fillRoundRect(x, 82, 98, 22, 6, bg);
      g.drawRoundRect(x, 82, 98, 22, 6, COLS[i]);
      g.setTextColor(fg);
      g.drawCenterString(NAMES[i], x + 49, 89);
    }
  }

  g.fillRoundRect(8, 110, 304, 72, 7, C_CARD2);
  g.drawRoundRect(8, 110, 304, 72, 7, g_editCallsign ? C_GOLD : C_RED);
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(C_TEXT);
  const char* src = g_draft;
  int len = g_draftLen;
  for (int row = 0; row < 3; ++row) {
    int off = row * 36;
    if (off > len) break;
    char line[40];
    int n = min(36, len - off);
    memcpy(line, src + off, n);
    if (off + n == len && n < 37) line[n++] = '_';
    line[n] = '\0';
    g.drawString(line, 16, 118 + row * 19);
  }

  char meta[64];
  snprintf(meta, sizeof(meta), "%d / %d chars  ·  Enter = %s  ·  Click = Cancel",
           g_draftLen, g_editCallsign ? 16 : 120, g_editCallsign ? "Save" : "SEND");
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_MUTED);
  g.drawString(meta, 10, 190);
  drawToast(g);
}

template <typename GFX>
static void drawInbox(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_GOLD);
  char hdr[52];
  snprintf(hdr, sizeof(hdr), "INBOX & SENT (%d)  ·  UP/DN SCROLL  ·  W COMPOSE", g_inboxCount);
  g.drawString(hdr, 8, 67);

  if (g_inboxCount == 0) {
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_MUTED);
    g.drawCenterString("No decoded messages yet.", 160, 122);
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(C_CYAN);
    g.drawCenterString("Press W or tap SEND to transmit!", 160, 144);
    drawToast(g);
    return;
  }

  int maxScroll = max(0, g_inboxCount - 4);
  if (g_inboxScroll > maxScroll) g_inboxScroll = maxScroll;
  for (int row = 0; row < 4 && (g_inboxScroll + row) < g_inboxCount; ++row) {
    int idx = (g_inboxHead - 1 - (g_inboxScroll + row) + MAX_INBOX) % MAX_INBOX;
    const InboxEntry& e = g_inbox[idx];
    int y = 80 + row * 33;
    uint16_t border = e.isTx ? (e.echoed ? C_CYAN : C_RED) : (e.net == 0 ? C_MT : C_MC);
    g.fillRoundRect(6, y, 308, 30, 6, C_CARD);
    g.drawRoundRect(6, y, 308, 30, 6, border);

    g.setFont(&fonts::DejaVu9);
    g.setTextColor(border);
    char meta[48];
    if (e.isTx) {
      snprintf(meta, sizeof(meta), "%s TX  ·  %s", PROFILES[e.net].shortLabel,
               e.echoed ? "ECHO CONFIRMED" : "SENT");
    } else {
      snprintf(meta, sizeof(meta), "%s  ·  %s  (%.0fdBm)", PROFILES[e.net].shortLabel, e.sender, e.rssi);
    }
    g.drawString(meta, 12, y + 3);

    char snippet[44];
    strncpy(snippet, e.text, 42);
    snippet[42] = '\0';
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_TEXT);
    g.drawString(snippet, 12, y + 15);
  }
  drawToast(g);
}

template <typename GFX>
static void drawLog(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_RED_HI);
  g.drawString("NET", 10, 67);
  g.setTextColor(C_GOLD);
  g.drawString("TYPE",   66, 67);
  g.drawString("UPTIME", 118, 67);
  g.drawString("LEN",    176, 67);
  g.drawString("RSSI",   216, 67);
  g.drawString("SNR",    270, 67);
  g.drawFastHLine(6, 79, 308, C_LINE);

  int maxScroll = max(0, g_logCount - 6);
  if (g_logScroll > maxScroll) g_logScroll = maxScroll;
  for (int row = 0; row < 6 && (g_logScroll + row) < g_logCount; ++row) {
    int idx = (g_logHead - 1 - (g_logScroll + row) + MAX_LOG) % MAX_LOG;
    const LogEntry& e = g_log[idx];
    int y = 83 + row * 21;
    uint16_t barCol = e.isTx ? C_RED : (e.net == 0 ? C_MT : C_MC);
    g.fillRect(6, y, 308, 19, (row % 2 == 0) ? 0x0843 : 0x0021);
    g.fillRect(6, y, 3, 19, barCol);

    g.setFont(&fonts::DejaVu9);
    g.setTextColor(barCol);
    g.drawString(PROFILES[e.net].shortLabel, 13, y + 5);
    if (e.isTx || e.isDup) {
      g.setTextColor(C_RED_HI);
      g.drawString(e.isTx ? "TX" : "DUP", 34, y + 5);
    }

    g.setTextColor(C_CYAN);  g.drawString(e.type, 66, y + 5);
    char tbuf[12], lbuf[8], rbuf[10], sbuf[10];
    snprintf(tbuf, sizeof(tbuf), "%02lu:%02lu", (unsigned long)(e.upSec / 60), (unsigned long)(e.upSec % 60));
    snprintf(lbuf, sizeof(lbuf), "%u", unsigned(e.len));
    snprintf(rbuf, sizeof(rbuf), "%.0f", e.rssi);
    snprintf(sbuf, sizeof(sbuf), "%+.1f", e.snr);
    g.setTextColor(C_TEXT);  g.drawString(tbuf, 118, y + 5);
    g.setTextColor(C_SOFT);  g.drawString(lbuf, 178, y + 5);
    g.setTextColor(C_TEXT);  g.drawString(rbuf, 218, y + 5);
    g.setTextColor(e.snr >= 0 ? C_MT : C_GOLD); g.drawString(sbuf, 268, y + 5);
  }
  drawToast(g);
}

template <typename GFX>
static void drawSettings(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_GOLD);
  g.drawString("CONTROLS & RADIO SETTINGS", 8, 67);

  g.fillRoundRect(8, 81, 304, 126, 7, C_CARD);
  g.drawRoundRect(8, 81, 304, 126, 7, C_LINE);
  g.setFont(&fonts::DejaVu12);

  char l1[56], l2[56], l3[56], l4[56], l5[56], l6[56];
  snprintf(l1, sizeof(l1), "[N] Callsign : %s (!%08lx)", g_callsign, (unsigned long)g_nodeId);
  snprintf(l2, sizeof(l2), "[D/M/C] Mode : %s", g_mode == MODE_EDF_CAD ? "EDF CAD" : (g_mode == MODE_MT_FIXED ? "MT Fixed" : "MC Fixed"));
  snprintf(l3, sizeof(l3), "[B] AutoRelay: %s (MT <-> MC)", g_relayEnabled ? "LIVE" : "PAUSED");
  snprintf(l4, sizeof(l4), "[P] TX Power : %d dBm (10/17/22)", int(g_txPower));
  snprintf(l5, sizeof(l5), "[1-4] Bright : Level %u / 4", unsigned(g_brightIdx + 1));
  snprintf(l6, sizeof(l6), "FW %s  ·  US915  ·  Touch + USB JSON", FW_VER);

  g.setTextColor(C_TEXT); g.drawString(l1, 16, 88);
  g.setTextColor(C_CYAN); g.drawString(l2, 16, 107);
  g.setTextColor(g_relayEnabled ? C_MT : C_GOLD); g.drawString(l3, 16, 126);
  g.setTextColor(C_TEXT); g.drawString(l4, 16, 145);
  g.setTextColor(C_SOFT); g.drawString(l5, 16, 164);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_MUTED); g.drawString(l6, 16, 186);
  drawToast(g);
}

template <typename GFX>
static void renderScene(GFX& g) {
  drawTopBar(g);
  switch (g_screen) {
    case SCR_HOME:     drawHome(g); break;
    case SCR_COMPOSE:  drawCompose(g); break;
    case SCR_INBOX:    drawInbox(g); break;
    case SCR_LOG:      drawLog(g); break;
    case SCR_SETTINGS: drawSettings(g); break;
  }
  drawBottomTabs(g);
}

static void renderUi() {
  if (g_hasSprite) {
    renderScene(spr);
    spr.pushSprite(0, 0);
  } else {
    renderScene(tft);
  }
  g_dirty = false;
  g_lastUiMs = millis();
}

// ---------- Input Handling (QWERTY + Trackball + GT911 Touch + USB JSON) ----------
static void openCompose(bool editName = false) {
  g_editCallsign = editName;
  if (editName) {
    strncpy(g_draft, g_callsign, sizeof(g_draft) - 1);
    g_draft[sizeof(g_draft) - 1] = '\0';
    g_draftLen = int(strlen(g_draft));
  } else {
    g_draft[0] = '\0';
    g_draftLen = 0;
  }
  g_screen = SCR_COMPOSE;
  g_dirty = true;
}

static void handleTouchAt(int x, int y) {
  // Bottom tab bar
  if (y >= 210) {
    int tab = constrain(x / 64, 0, 4);
    if (tab == 1) openCompose(false);
    else { g_screen = Screen(tab); g_dirty = true; }
    return;
  }
  // Top-right relay pill
  if (y >= 18 && y <= 42 && x >= 180 && x <= 272) {
    g_relayEnabled = !g_relayEnabled;
    showToast(g_relayEnabled ? "Auto-Relay LIVE (MT <-> MC)" : "Auto-Relay PAUSED");
    return;
  }
  if (g_screen == SCR_HOME && y >= 66 && y <= 168) {
    g_target = (x < 160) ? TGT_MT : TGT_MC;
    openCompose(false);
    return;
  }
  if (g_screen == SCR_COMPOSE && !g_editCallsign && y >= 78 && y <= 108) {
    g_target = TxTarget(constrain((x - 8) / 102, 0, 2));
    g_dirty = true;
    return;
  }
}

static void handleKey(char c) {
  if (g_screen == SCR_COMPOSE) {
    if (c == 0x1B) { g_screen = SCR_HOME; g_dirty = true; return; }
    if (c == '\t') {
      if (!g_editCallsign) { g_target = TxTarget((int(g_target) + 1) % 3); g_dirty = true; }
      return;
    }
    if (c == '\b' || c == 0x7F) {
      if (g_draftLen > 0) { g_draft[--g_draftLen] = '\0'; g_dirty = true; }
      return;
    }
    if (c == '\r' || c == '\n') {
      if (g_draftLen > 0) {
        if (g_editCallsign) {
          strncpy(g_callsign, g_draft, sizeof(g_callsign) - 1);
          g_callsign[sizeof(g_callsign) - 1] = '\0';
          prefs.putString("callsign", g_callsign);
          showToast("Callsign saved!");
          g_screen = SCR_SETTINGS;
        } else {
          sendCompose(g_target, g_draft);
          g_draft[0] = '\0';
          g_draftLen = 0;
          g_screen = SCR_INBOX;
          g_inboxScroll = 0;
        }
        g_dirty = true;
      }
      return;
    }
    int maxLen = g_editCallsign ? 16 : 120;
    if (c >= 32 && c <= 126 && g_draftLen < maxLen) {
      g_draft[g_draftLen++] = c;
      g_draft[g_draftLen] = '\0';
      g_dirty = true;
    }
    return;
  }

  char lc = (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
  switch (lc) {
    case 'h': g_screen = SCR_HOME; g_dirty = true; break;
    case 'w':
    case '\r':
    case '\n': openCompose(false); break;
    case 'i': g_screen = SCR_INBOX; g_inboxScroll = 0; g_dirty = true; break;
    case 'l': g_screen = SCR_LOG;   g_logScroll = 0;   g_dirty = true; break;
    case 's': g_screen = SCR_SETTINGS; g_dirty = true; break;
    case 'n': openCompose(true); break;
    case 'd':
      g_mode = MODE_EDF_CAD;
      prefs.putUChar("mode", uint8_t(g_mode));
      enterListenMode();
      showToast("Mode: EDF CAD (MT + MC)");
      break;
    case 'm':
      g_mode = MODE_MT_FIXED;
      prefs.putUChar("mode", uint8_t(g_mode));
      enterListenMode();
      showToast("Mode: MT LongFast Fixed");
      break;
    case 'c':
      g_mode = MODE_MC_FIXED;
      prefs.putUChar("mode", uint8_t(g_mode));
      enterListenMode();
      showToast("Mode: MC US Fixed");
      break;
    case 'b':
      g_relayEnabled = !g_relayEnabled;
      showToast(g_relayEnabled ? "Auto-Relay LIVE (MT <-> MC)" : "Auto-Relay PAUSED");
      break;
    case 'p':
      g_txPower = (g_txPower == 10) ? 17 : ((g_txPower == 17) ? 22 : 10);
      prefs.putChar("txpwr", g_txPower);
      g_tunedProfile = -1;
      enterListenMode();
      showToast(g_txPower == 22 ? "TX Power: 22 dBm" : (g_txPower == 17 ? "TX Power: 17 dBm" : "TX Power: 10 dBm"));
      break;
    case '1': case '2': case '3': case '4':
      g_brightIdx = uint8_t(lc - '1');
      prefs.putUChar("bright", g_brightIdx);
      applyBrightness();
      g_dirty = true;
      break;
    default: break;
  }
}

static void pollTrackball() {
  uint32_t now = millis();
  uint8_t u = digitalRead(TDECK_TB_UP), d = digitalRead(TDECK_TB_DOWN);
  uint8_t l = digitalRead(TDECK_TB_LEFT), r = digitalRead(TDECK_TB_RIGHT);
  uint8_t ck = digitalRead(TDECK_TB_CLICK);
  bool ready = (now - g_lastTbMs) > 130;

  if (ready && u != g_tbUp) {
    g_lastTbMs = now;
    if (g_screen == SCR_INBOX && g_inboxScroll > 0) { g_inboxScroll--; g_dirty = true; }
    else if (g_screen == SCR_LOG && g_logScroll > 0) { g_logScroll--; g_dirty = true; }
  } else if (ready && d != g_tbDn) {
    g_lastTbMs = now;
    if (g_screen == SCR_INBOX) { g_inboxScroll++; g_dirty = true; }
    else if (g_screen == SCR_LOG) { g_logScroll++; g_dirty = true; }
  } else if (ready && l != g_tbLt) {
    g_lastTbMs = now;
    if (g_screen == SCR_COMPOSE && !g_editCallsign) {
      g_target = TxTarget((int(g_target) + 2) % 3); g_dirty = true;
    } else if (g_screen != SCR_COMPOSE) {
      g_screen = Screen((int(g_screen) + 4) % 5); g_dirty = true;
    }
  } else if (ready && r != g_tbRt) {
    g_lastTbMs = now;
    if (g_screen == SCR_COMPOSE && !g_editCallsign) {
      g_target = TxTarget((int(g_target) + 1) % 3); g_dirty = true;
    } else if (g_screen != SCR_COMPOSE) {
      g_screen = Screen((int(g_screen) + 1) % 5); g_dirty = true;
    }
  } else if (ready && ck == LOW && g_tbCk == HIGH) {
    g_lastTbMs = now;
    if (g_screen == SCR_COMPOSE) { g_screen = SCR_HOME; g_dirty = true; }
    else openCompose(false);
  }
  g_tbUp = u; g_tbDn = d; g_tbLt = l; g_tbRt = r; g_tbCk = ck;
}

static void handleSerialLine(const String& line) {
  if (line.indexOf("\"cmd\":\"state\"") >= 0 || line.indexOf("\"cmd\": \"state\"") >= 0) {
    Serial.printf("{\"ok\":true,\"type\":\"state\",\"board\":\"T-Deck Plus\",\"fw\":\"%s\",\"profile\":\"%s\",\"rx_ready\":%s,\"mt_rx\":%lu,\"mc_rx\":%lu}\n",
                  FW_VER, g_mode == MODE_EDF_CAD ? "EDF CAD" : (g_mode == MODE_MT_FIXED ? "MT LongFast" : "MC US"),
                  g_radioReady ? "true" : "false", (unsigned long)g_rxCount[0], (unsigned long)g_rxCount[1]);
  } else if (line.indexOf("\"cmd\":\"json\"") >= 0) {
    g_jsonSerial = (line.indexOf("false") < 0);
    Serial.printf("{\"ok\":true,\"json_stream\":%s}\n", g_jsonSerial ? "true" : "false");
  } else if (line.indexOf("\"cmd\":\"ping\"") >= 0) {
    Serial.println("{\"ok\":true,\"pong\":true}");
  }
}

static void pollSerial() {
  while (Serial.available()) {
    char c = char(Serial.read());
    if (c == '\r' || c == '\n') {
      if (g_serialLine.length() > 0) {
        if (g_serialLine.startsWith("{")) handleSerialLine(g_serialLine);
        else if (g_serialLine.length() == 1) handleKey(g_serialLine[0]);
        g_serialLine = "";
      }
    } else if (g_serialLine.length() < 220) {
      g_serialLine += c;
    }
  }
}

// ---------- Setup & Main Loop ----------
void setup() {
  pinMode(TDECK_POWERON, OUTPUT);
  digitalWrite(TDECK_POWERON, HIGH);
  delay(200);

  pinMode(TDECK_TFT_CS, OUTPUT);  digitalWrite(TDECK_TFT_CS, HIGH);
  pinMode(TDECK_SD_CS, OUTPUT);   digitalWrite(TDECK_SD_CS, HIGH);
  pinMode(TDECK_LORA_CS, OUTPUT); digitalWrite(TDECK_LORA_CS, HIGH);

  pinMode(TDECK_TB_UP, INPUT_PULLUP);
  pinMode(TDECK_TB_DOWN, INPUT_PULLUP);
  pinMode(TDECK_TB_LEFT, INPUT_PULLUP);
  pinMode(TDECK_TB_RIGHT, INPUT_PULLUP);
  pinMode(TDECK_TB_CLICK, INPUT_PULLUP);

  Serial.begin(115200);
  delay(200);

  uint64_t mac = ESP.getEfuseMac();
  g_nodeId = uint32_t((mac >> 16) ^ (mac & 0xFFFFFFFFu));
  if (g_nodeId == 0 || g_nodeId == 0xFFFFFFFFu) g_nodeId = 0x54440001u;
  snprintf(g_callsign, sizeof(g_callsign), "TDECK-%04X", unsigned(g_nodeId & 0xFFFFu));

  prefs.begin("nxdeck", false);
  String savedName = prefs.getString("callsign", "");
  if (savedName.length() > 0 && savedName.length() < sizeof(g_callsign)) {
    strncpy(g_callsign, savedName.c_str(), sizeof(g_callsign) - 1);
    g_callsign[sizeof(g_callsign) - 1] = '\0';
  }
  g_mode = RxMode(min<uint8_t>(prefs.getUChar("mode", 0), 2));
  g_txPower = prefs.getChar("txpwr", 17);
  if (g_txPower != 10 && g_txPower != 17 && g_txPower != 22) g_txPower = 17;
  g_brightIdx = prefs.getUChar("bright", 3) & 3;

  Wire.begin(TDECK_I2C_SDA, TDECK_I2C_SCL, 100000);
  initTouchGT911();
  SPI.begin(TDECK_SPI_SCK, TDECK_SPI_MISO, TDECK_SPI_MOSI);

  tft.init();
  tft.setRotation(1);
  applyBrightness();
  tft.fillScreen(C_BG);

  // Full-screen 320x240 zero-flicker sprite buffer
  spr.setColorDepth(16);
  g_hasSprite = (spr.createSprite(320, 240) != nullptr);

  int16_t st = radio.begin(
      PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
      PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, TDECK_LORA_TCXO);
  if (st == RADIOLIB_ERR_NONE) {
    radio.setDio2AsRfSwitch(true);
    radio.setDio1Action(onDio1);
    g_radioReady = true;
    g_tunedProfile = 0;
    enterListenMode();
  } else {
    g_radioReady = false;
    Serial.printf("SX1262 init failed: %d\n", st);
  }

  Serial.printf("NEXUS GO T-DECK COMMUNICATOR %s | Node !%08lx (%s) | Radio=%s | Sprite=%d\n",
                FW_VER, (unsigned long)g_nodeId, g_callsign, g_radioReady ? "OK" : "ERR", int(g_hasSprite));
  renderUi();
}

void loop() {
  serviceRadio();
  pollSerial();
  pollTrackball();

  int tx = 0, ty = 0;
  if (pollTouch(tx, ty)) handleTouchAt(tx, ty);

  char k = pollKeyboard();
  if (k) handleKey(k);

  uint32_t now = millis();
  if (g_toastUntilMs && now >= g_toastUntilMs) {
    g_toastUntilMs = 0;
    g_statusToast[0] = '\0';
    g_dirty = true;
  }
  if (g_dirty || (g_screen == SCR_HOME && (now - g_lastUiMs) >= 650u)) {
    g_pulseStep++;
    renderUi();
  }
  delay(2);
}
