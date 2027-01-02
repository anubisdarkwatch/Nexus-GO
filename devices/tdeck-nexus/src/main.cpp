// Nexus GO All-in-One Dual-Mesh Communicator v0.8.46
// Supports: LILYGO T-Deck Plus, Elecrow ThinkNode M9 (LR1110), Seeed Wio Tracker L2 Pro,
//           Seeed SenseCAP MeshPager X2 (LR2021), Elecrow CrowPanel 5" ESP32-P4 v1.2
// Anubis Darkwatch UI: Simultaneous MT 2.8 LongTurbo + 2.7 LongFast + MeshCore EDF CAD,
// Encrypted MT PKI & MC Ed25519 DMs, Polar Node Radar, Phone Web Companion, Sky-Spy, 2.4G SDR, OTA

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <Preferences.h>
#include <RadioLib.h>

#if defined(NEXUS_BOARD_M9)
  #include "board_m9.h"
  static constexpr const char* FW_VER        = "0.8.48-aio";
  static constexpr const char* BOARD_OTA_KEY = "M9aio";
  static constexpr const char* BOARD_NAME    = "ThinkNode M9";
  static constexpr const char* BOARD_SIG     = "THINKNODE M9";
  static constexpr const char* BOARD_PREFIX  = "M9";
  static constexpr const char* RADIO_LABEL   = "LR1110";
#elif defined(NEXUS_BOARD_L2)
  #define NEXUS_HAS_TOUCH_VK 1
  #include "board_l2.h"
  static constexpr const char* FW_VER        = "0.8.48-aio";
  static constexpr const char* BOARD_OTA_KEY = "L2aio";
  static constexpr const char* BOARD_NAME    = "Wio Tracker L2 Pro";
  static constexpr const char* BOARD_SIG     = "L2 PRO";
  static constexpr const char* BOARD_PREFIX  = "L2PRO";
  static constexpr const char* RADIO_LABEL   = "SX1262";
#elif defined(NEXUS_BOARD_X2)
  #define NEXUS_HAS_DPAD_VK 1
  #include "board_x2.h"
  static constexpr const char* FW_VER        = "0.8.48-aio";
  static constexpr const char* BOARD_OTA_KEY = "X2aio";
  static constexpr const char* BOARD_NAME    = "MeshPager X2";
  static constexpr const char* BOARD_SIG     = "MESHPAGER X2";
  static constexpr const char* BOARD_PREFIX  = "X2";
  static constexpr const char* RADIO_LABEL   = "LR2021";
#elif defined(NEXUS_BOARD_P45)
  #define NEXUS_HAS_TOUCH_VK 1
  #include "board_crowpanel_p4.h"
  static constexpr const char* FW_VER        = "0.8.48-aio";
  static constexpr const char* BOARD_OTA_KEY = "P45aio";
  static constexpr const char* BOARD_NAME    = "CrowPanel 5 P4";
  static constexpr const char* BOARD_SIG     = "CROWPANEL P4 5";
  static constexpr const char* BOARD_PREFIX  = "P45";
  static constexpr const char* RADIO_LABEL   = "SX1262";
#else
  #ifndef NEXUS_BOARD_TDECK
    #define NEXUS_BOARD_TDECK 1
  #endif
  #include "tdeck_pins.h"
  using LGFX_Board = LGFX_TDeck;
  static constexpr const char* FW_VER        = "0.8.48-comm";
  static constexpr const char* BOARD_OTA_KEY = "DeckAio";
  static constexpr const char* BOARD_NAME    = "T-Deck Plus";
  static constexpr const char* BOARD_SIG     = "T-Deck Plus";
  static constexpr const char* BOARD_PREFIX  = "TDECK";
  static constexpr const char* RADIO_LABEL   = "SX1262";
#endif

#include "nexus_logo.h"
#include "mesh_codec.h"
#include "node_db.h"
#include "nexus_dm.h"
#include "phone_companion.h"
#include "lora_phy.h"
#include "rx_scheduler.h"
#include "radio_regions.h"
#include "rf_tools.h"
#include "sky_spy.h"
#include "esp_sdr_s3.h"
#include "ota_server.h"

using namespace nexus;
using namespace nexus::codec;
using namespace nexus::nodedb;
using namespace nexus::regions;
using namespace nexus::ota;

// TLS handshakes (mbedtls) + 256-pt FFT run on the Arduino loop task.
// 24 KB stack prevents overflow across ESP32-S3 Xtensa and ESP32-P4 RISC-V.
SET_LOOP_TASK_STACK_SIZE(24 * 1024);

// ---------- Rich Anubis Darkwatch Palette (RGB565, tuned for T-Deck ST7789V) ----------
static constexpr uint16_t C_BG      = 0x0000; // pure pitch black
static constexpr uint16_t C_CARD    = 0x0842; // #080810 deep obsidian
static constexpr uint16_t C_CARD2   = 0x1083; // #101018 elevated obsidian
static constexpr uint16_t C_LINE    = 0x2946; // #282830 subtle obsidian divider
static constexpr uint16_t C_RED     = 0xF906; // #ff2030 neon crimson
static constexpr uint16_t C_RED_HI  = 0xFAAB; // #ff5458 highlight coral-red
static constexpr uint16_t C_RED_DK  = 0x3801; // #380008 deep crimson fill
static constexpr uint16_t C_MAGENTA = 0xA88A; // #aa1054 darkwatch active tab crimson-magenta
static constexpr uint16_t C_GOLD    = 0xFD84; // #ffb020 rich warm gold
static constexpr uint16_t C_MT      = 0x1F52; // #1ee890 electric emerald mint
static constexpr uint16_t C_MT_DK   = 0x0182; // #003010 deep emerald glow
static constexpr uint16_t C_MC      = 0x3BDF; // #3878ff electric cobalt
static constexpr uint16_t C_MC_VIO  = 0x9C3F; // #9c84ff violet accent
static constexpr uint16_t C_MC_DK   = 0x0885; // #081028 deep cobalt glow
static constexpr uint16_t C_CYAN    = 0x365F; // #30c8ff bright cyan GO accent
static constexpr uint16_t C_TEXT    = 0xFFFF; // crisp pure white
static constexpr uint16_t C_SOFT    = 0xC638; // #c4c6c4 soft silver
static constexpr uint16_t C_MUTED   = 0x7BEF; // #787c78 muted steel

// ---------- Hardware Objects ----------
static LGFX_Board tft;
static LGFX_Sprite spr(&tft);
static bool g_hasSprite = false;
#if defined(NEXUS_BOARD_P45)
static LGFX_Sprite g_p45SideSpr(&tft);
static bool g_hasSideSprite = false;
#endif

#if defined(NEXUS_BOARD_M9)
static Module loraMod(M9_LORA_CS, M9_LORA_DIO1, M9_LORA_RST, M9_LORA_BUSY, SPI);
static LR1110 radio(&loraMod);
#elif defined(NEXUS_BOARD_L2)
static Module loraMod(L2_LORA_CS, L2_LORA_DIO1, L2_LORA_RST, L2_LORA_BUSY, SPI);
static SX1262 radio(&loraMod);
#elif defined(NEXUS_BOARD_X2)
static SPIClass x2LoraSpi(HSPI); // Dedicated SPI3_HOST (Display ST7789P3 owns SPI2_HOST)
static Module loraMod(X2_LORA_CS, X2_LORA_DIO1, RADIOLIB_NC, X2_LORA_BUSY, x2LoraSpi);
static LR2021 radio(&loraMod);
#elif defined(NEXUS_BOARD_P45)
static P45RadioHal g_p45Hal;
static Module loraMod(&g_p45Hal, P45_LORA_CS, P45_LORA_DIO1, P45_LORA_RST, P45_LORA_BUSY);
static SX1262 radio(&loraMod);
#else
static Module loraMod(TDECK_LORA_CS, TDECK_LORA_DIO1, TDECK_LORA_RST, TDECK_LORA_BUSY, SPI);
static SX1262 radio(&loraMod);
#endif
static Preferences prefs;

// Anchor board identification strings in flash for Web Flasher auto-detection
static const char* const g_flasherSignature __attribute__((used)) =
#if defined(NEXUS_BOARD_M9)
  "THINKNODE M9 NEXUS AIO [NEXUS MT] [NEXUS MC] MeshCore v%u BLE pairing";
#elif defined(NEXUS_BOARD_L2)
  "L2 PRO NEXUS AIO [NEXUS MT] [NEXUS MC] MeshCore v%u BLE pairing";
#elif defined(NEXUS_BOARD_X2)
  "MESHPAGER X2 NEXUS AIO LR2021 320X240";
#elif defined(NEXUS_BOARD_P45)
  "CROWPANEL P4 5 NEXUS AIO 800X480 SX1262";
#else
  "T-Deck Plus ADAPTIVE CAD RX ONLY NEXUS COMM";
#endif

static volatile bool g_dio1Irq = false;
static void IRAM_ATTR onDio1() { g_dio1Irq = true; }

// Touch / On-screen keyboard state
static uint8_t g_gt911Addr = 0;
static uint32_t g_lastTouchMs = 0;
static uint32_t g_touchUpMs = 0;
static bool g_touchDown = false;
static bool g_vkSymbols = false;
static uint8_t g_vkCase = 0; // 0=abc (lowercase), 1=SHFT (one-shot upper), 2=CAPS (locked upper)

// ---------- Dynamic Regional Profiles (0 = MT Primary, 1 = MC, 2 = MT Companion 2.7/2.8) ----------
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

static char g_mtProfLabel[28]  = "MT LongFast";
static char g_mcProfLabel[28]  = "MC US/CA Narrow";
static char g_mt2ProfLabel[28] = "MT LongTurbo";

static RadioProfile PROFILES[3] = {
  {
    g_mtProfLabel, "MT",
    906.875f, 250.0f, 11, 5, 0x2B, 16,
    {g_mtProfLabel, 906.875f, 250.0f, 11, 5, 0x2B, 16, 0, true, false}
  },
  {
    g_mcProfLabel, "MC",
    910.525f, 62.5f, 7, 5, 0x12, 32,
    {g_mcProfLabel, 910.525f, 62.5f, 7, 5, 0x12, 32, 0, true, false}
  },
  {
    g_mt2ProfLabel, "MT",
    908.750f, 500.0f, 11, 8, 0x2B, 16,
    {g_mt2ProfLabel, 908.750f, 500.0f, 11, 8, 0x2B, 16, 0, true, false}
  }
};

enum RxMode : uint8_t { MODE_EDF_CAD = 0, MODE_MT_FIXED = 1, MODE_MC_FIXED = 2 };
enum TxTarget : uint8_t { TGT_MT = 0, TGT_MC = 1, TGT_BOTH = 2 };
enum Screen : uint8_t { SCR_HOME = 0, SCR_COMPOSE = 1, SCR_INBOX = 2, SCR_LOG = 3, SCR_SETTINGS = 4, SCR_CHANNELS = 5, SCR_OTA = 6, SCR_REGION = 7, SCR_CUSTOM_RF = 8, SCR_MSG = 9, SCR_RF = 10 };
enum EditMode : uint8_t { EDIT_MSG = 0, EDIT_CALLSIGN = 1, EDIT_MT_CH = 2, EDIT_MC_CH = 3, EDIT_FREQ = 4, EDIT_MT_KEY = 5, EDIT_DM = 6 };
enum DeliveryStatus : uint8_t { DLV_NONE = 0, DLV_WAIT = 1, DLV_ECHO = 2, DLV_ACKED = 3, DLV_NAK = 4, DLV_TIMEOUT = 5 };

// ---------- RF Suite & Dual-Mesh NodeDB State ----------
static NodeTable<64> g_nodeDb;
static uint8_t g_pktPermKey[16] = {0};
static uint32_t g_pktPermCtr = 0;
static bool g_sentBootNodeInfo = false;
static uint32_t g_autoAckSent = 0;
static bool g_hasFoxRefPos = false;
static int32_t g_foxRefLatE7 = 0;
static int32_t g_foxRefLonE7 = 0;

static rf::RfToolTab g_rfTab = rf::RF_TAB_SUBGHZ;
static rf::SpectrumWaterfall g_rfWf;
static rf::FoxhuntTracker g_foxhunt;
static rf::SdrSignalStats g_sdrStats;
static uint8_t g_subSpanIdx = 0;      // 0=Full Region, 1=Mesh Dual Zoom, 2=MT Narrow Zoom
static uint8_t g_sdrPresetIdx = 0;    // 2402 MHz BLE Ch37 default
static uint16_t g_sdrCenterMhz = 2402;
static bool g_rfPaused = false;
static bool g_sdrUsedWifi = false;
static bool g_sdrUsbStream = false;
static uint32_t g_sdrUsbFrames = 0;
static char g_sdrSerialBuf[48] = {0};
static uint8_t g_sdrSerialLen = 0;
static uint8_t g_subSweepCursor = 0;
static int8_t g_subSweepBuf[rf::SPEC_BINS] = {0};
static bool g_subRadioPrepped = false;
static uint32_t g_lastSdrCaptureMs = 0;

// Sky-Spy Passive Drone Remote ID (ASTM F3411) + UAV OUI Recon State
static skyspy::SkyTrackTable<16> g_skyTable;
static uint8_t  g_skySelIdx = 0;
static bool     g_skyActive = false;
static bool     g_skyAudioAlerts = true;
static uint8_t  g_skyHopIdx = 0;
static uint8_t  g_skyCurCh  = 6;
static uint32_t g_lastSkyHopMs = 0;
static uint8_t  g_skyChirpRem = 0;
static uint32_t g_nextSkyChirpMs = 0;
static constexpr uint8_t SKY_HOP_SEQ[18] = {6, 1, 6, 11, 6, 2, 3, 4, 6, 5, 7, 8, 6, 9, 10, 11, 12, 13};
#if !defined(NEXUS_BOARD_P45)
static portMUX_TYPE g_skyMux = portMUX_INITIALIZER_UNLOCKED;
static skyspy::SkyParsedFrame g_skyQueue[8];
static uint8_t g_skyQHead = 0;
static uint8_t g_skyQCount = 0;
#else
static bool g_skyP4ScanRunning = false;
#endif

static constexpr uint8_t SDR24_PRESET_COUNT = 10;
static constexpr uint16_t SDR24_PRESET_MHZ[SDR24_PRESET_COUNT] = {
  2402, // BLE Adv Ch 37
  2412, // Wi-Fi Ch 1
  2426, // BLE Adv Ch 38
  2437, // Wi-Fi Ch 6 / ISM Mid
  2462, // Wi-Fi Ch 11
  2480, // BLE Adv Ch 39
  1993, // 1.99 GHz PCS / Starlink D2C Downlink (6/5 LO)
  2140, // 2.14 GHz AWS / Band 1 LTE/5G Downlink (6/5 LO)
  2332, // 2.33 GHz SDARS Satellite / Band 40
  2655, // 2.65 GHz 5G NR / LTE Band 41 & Band 7 BRS
};
static constexpr const char* SDR24_PRESET_LBL[SDR24_PRESET_COUNT] = {
  "BLE37", "WiFi1", "BLE38", "WiFi6", "WiFi11", "BLE39", "D2C/PCS", "AWS2.1", "SAT2.3", "5G 2.6"
};

// Region & Modem Preset State (persisted to NVS)
static uint8_t g_regionIdx = 0;       // 0=US, 1=EU_868, 2=UK_868, 3=ANZ, 4=NZ_865, 5=EU_433, 6=EU_866, 7=EU_N_868
static uint8_t g_mtPresetIdx = 0;     // 0=LongFast .. 8=LongTurbo .. 13=NarrowSlow
static uint16_t g_mtCustomSlot = 0;   // 0=AUTO (djb2), else 1..numSlots
static uint16_t g_mtEffSlot = 20;
static uint16_t g_mtNumSlots = 104;
static uint8_t g_mtHopLimit = 3;      // 1..7
static uint8_t g_mcPresetIdx = 0;     // 0=US/CA Narrow .. 6=US/CA SF8
static uint8_t g_regRow = 0;
static bool g_dualMtEnabled = true;   // Simultaneous MT 2.7 LongFast + 2.8 LongTurbo RX in EDF CAD
static bool g_dualMtActive = false;   // True when PROFILES[2] is scheduled alongside MT[0] + MC[1]
static uint8_t g_mt2PresetIdx = MT_PRESET_LONG_TURBO;
static uint16_t g_mt2EffSlot = 14;
static uint16_t g_mt2NumSlots = 52;

// Per-network Custom RF Overrides (0=MT, 1=MC, persisted to NVS)
static CustomRfOverride g_customRf[2];
static uint8_t g_crfNet = 1;          // 0=MT, 1=MC (default MC since SF/CR varies often)
static uint8_t g_crfRow = 0;

// ---------- Multi-Channel Storage (4 MT + 4 MC Slots, Saved to NVS) ----------
static constexpr int MAX_CH = 4;

struct MtChannelSlot {
  char name[20];
  uint8_t pskId;        // 1..10 (AQ==..Cg==), 0 = custom 16B or 32B key
  uint8_t customPsk[32];
  uint8_t customPskLen; // 16 (AES-128) or 32 (AES-256)
};

struct McChannelSlot {
  char name[48];        // "Public", "#hashtag", 32-hex, or 16B Base64 key
  uint8_t psk[16];
};

static MtChannelSlot g_mtCh[MAX_CH] = {
  {"LongFast",  1, {0}, 16},
  {"Darkwatch", 1, {0}, 16},
  {"Private",   2, {0}, 16},
  {"Ops",       1, {0}, 16},
};

static McChannelSlot g_mcCh[MAX_CH] = {
  {"Public",     {0}},
  {"#darkwatch", {0}},
  {"#test",      {0}},
  {"#local",     {0}},
};

static uint8_t g_mtChIdx = 0;
static uint8_t g_mcChIdx = 0;
static uint8_t g_mcPathBytes = 1; // 1, 2, or 3 bytes per hop (MeshCore v1.14+)
static uint8_t g_chEditNet = 0; // 0 = MT, 1 = MC in SCR_CHANNELS
static uint8_t g_chEditSlot = 0;

static uint8_t mtSlotPsk(uint8_t slot, uint8_t out[32]) {
  const auto& s = g_mtCh[slot % MAX_CH];
  if (s.pskId == 0) {
    uint8_t n = (s.customPskLen == 32) ? 32 : 16;
    memcpy(out, s.customPsk, n);
    return n;
  }
  mtExpandSimplePsk(s.pskId, out);
  return 16;
}

static void mcRefreshSlot(uint8_t slot) {
  auto& s = g_mcCh[slot % MAX_CH];
  mcDeriveChannelPsk(s.name, s.psk);
}

static void loadChannelsFromPrefs() {
  g_mtChIdx = prefs.getUChar("mt_idx", 0) % MAX_CH;
  g_mcChIdx = prefs.getUChar("mc_idx", 0) % MAX_CH;
  g_mcPathBytes = prefs.getUChar("mc_path", 1);
  if (g_mcPathBytes < 1 || g_mcPathBytes > 3) g_mcPathBytes = 1;
  for (uint8_t i = 0; i < MAX_CH; ++i) {
    char kn[8], kk[8], kc[8], kl[8], mn[8];
    snprintf(kn, sizeof(kn), "mt_n%u", i);
    snprintf(kk, sizeof(kk), "mt_k%u", i);
    snprintf(kc, sizeof(kc), "mt_c%u", i);
    snprintf(kl, sizeof(kl), "mt_l%u", i);
    snprintf(mn, sizeof(mn), "mc_n%u", i);
    String sn = prefs.getString(kn, "");
    if (sn.length() > 0 && sn.length() < sizeof(g_mtCh[i].name)) {
      strncpy(g_mtCh[i].name, sn.c_str(), sizeof(g_mtCh[i].name) - 1);
      g_mtCh[i].name[sizeof(g_mtCh[i].name) - 1] = '\0';
    }
    uint8_t kid = prefs.getUChar(kk, g_mtCh[i].pskId);
    if (kid <= 10) g_mtCh[i].pskId = kid;
    if (g_mtCh[i].pskId == 0) {
      uint8_t reqLen = prefs.getUChar(kl, 16);
      if (reqLen != 16 && reqLen != 32) reqLen = 16;
      size_t got = prefs.getBytes(kc, g_mtCh[i].customPsk, reqLen);
      if (got == 16 || got == 32) g_mtCh[i].customPskLen = uint8_t(got);
      else { g_mtCh[i].pskId = 1; g_mtCh[i].customPskLen = 16; }
    }
    String mcSn = prefs.getString(mn, "");
    if (mcSn.length() > 0 && mcSn.length() < sizeof(g_mcCh[i].name)) {
      strncpy(g_mcCh[i].name, mcSn.c_str(), sizeof(g_mcCh[i].name) - 1);
      g_mcCh[i].name[sizeof(g_mcCh[i].name) - 1] = '\0';
    }
    mcRefreshSlot(i);
  }
}

static void saveMtChannel(uint8_t i) {
  i %= MAX_CH;
  char kn[8], kk[8], kc[8], kl[8];
  snprintf(kn, sizeof(kn), "mt_n%u", i);
  snprintf(kk, sizeof(kk), "mt_k%u", i);
  snprintf(kc, sizeof(kc), "mt_c%u", i);
  snprintf(kl, sizeof(kl), "mt_l%u", i);
  prefs.putString(kn, g_mtCh[i].name);
  prefs.putUChar(kk, g_mtCh[i].pskId);
  if (g_mtCh[i].pskId == 0) {
    uint8_t n = (g_mtCh[i].customPskLen == 32) ? 32 : 16;
    prefs.putUChar(kl, n);
    prefs.putBytes(kc, g_mtCh[i].customPsk, n);
  }
}

static void saveMcChannel(uint8_t i) {
  i %= MAX_CH;
  mcRefreshSlot(i);
  char mn[8];
  snprintf(mn, sizeof(mn), "mc_n%u", i);
  prefs.putString(mn, g_mcCh[i].name);
}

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
  DeliveryStatus status;
  uint8_t repeats;
  uint8_t lastHops;
  uint8_t chSlot;
  uint8_t rxPreset; // MT preset index message arrived on (e.g. LongTurbo 8 vs LongFast 0)
  uint8_t rxHops;   // hops taken by received packet (0 = Direct)
  uint32_t senderNodeId; // Meshtastic 32-bit node ID of sender (for 1-tap Traceroute)
  uint32_t pktId;
  uint32_t txTs;
  uint32_t txMs;
  int32_t nakErr;
  uint32_t upSec;
  float rssi;
  float snr;
  char chName[16];
  char sender[28];
  char routeInfo[24]; // e.g. "Direct" or "via 0x7E" or "EE->4A"
  char text[164];
  bool prior; // restored from before a reboot
};

static constexpr int MAX_LOG = 48;
static constexpr int MAX_INBOX = 32;
static LogEntry g_log[MAX_LOG];
static int g_logHead = 0, g_logCount = 0;

// Inbox lives in .noinit RAM so messages survive soft restarts (OTA exit, update reboot, crash).
static constexpr uint32_t INBOX_MAGIC = 0x1B0C5EEDu;
static __NOINIT_ATTR InboxEntry g_inbox[MAX_INBOX];
static __NOINIT_ATTR int g_inboxHead;
static __NOINIT_ATTR int g_inboxCount;
static __NOINIT_ATTR uint32_t g_inboxMagic;
static __NOINIT_ATTR uint32_t g_inboxFwHash;

static void restoreInbox() {
  esp_reset_reason_t rr = esp_reset_reason();
  bool warm = (rr == ESP_RST_SW || rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT ||
               rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT);
  uint32_t fwHash = djb2(FW_VER) ^ uint32_t(sizeof(InboxEntry));
  bool valid = warm && g_inboxMagic == INBOX_MAGIC && g_inboxFwHash == fwHash &&
               g_inboxHead >= 0 && g_inboxHead < MAX_INBOX &&
               g_inboxCount >= 0 && g_inboxCount <= MAX_INBOX;
  if (!valid) {
    memset(g_inbox, 0, sizeof(g_inbox));
    g_inboxHead = 0;
    g_inboxCount = 0;
    g_inboxMagic = INBOX_MAGIC;
    g_inboxFwHash = fwHash;
    return;
  }
  for (auto& e : g_inbox) {
    e.net &= 1;
    e.chName[sizeof(e.chName) - 1] = '\0';
    e.sender[sizeof(e.sender) - 1] = '\0';
    e.text[sizeof(e.text) - 1] = '\0';
    if (e.status == DLV_WAIT || e.status > DLV_TIMEOUT) e.status = e.isTx ? DLV_TIMEOUT : DLV_NONE;
    e.prior = true;
    e.upSec = 0;
    e.txMs = 0;
  }
  Serial.printf("Inbox restored: %d messages\n", g_inboxCount);
}

struct DedupSlot { uint8_t net; uint32_t key; uint32_t ms; };
static DedupSlot g_dedup[24];
static int g_dedupIdx = 0;

// ---------- Global State ----------
static EdfCadScheduler::Config makeEdfConfig() {
  EdfCadScheduler::Config c;
  c.lockMarginSyms = 4;
  c.verifySyms = 12; // catches PREAMBLE_DETECTED or HEADER_VALID even on late CAD handoff
  c.earlyAbort = true;
  return c;
}
static EdfCadScheduler g_edf(makeEdfConfig());
static RxMode g_mode = MODE_EDF_CAD;
static TxTarget g_target = TGT_MT;
static Screen g_screen = SCR_HOME;

static bool g_radioReady = false;
static int8_t g_tunedProfile = -1;
static uint32_t g_cadStartUs = 0;
static uint32_t g_retuneUs = 0;

static uint32_t g_rxCount[2] = {0, 0};
static uint32_t g_txCount[2] = {0, 0};
static uint32_t g_okCount[2] = {0, 0};
static float g_lastRssi[2] = {0, 0};
static float g_lastSnr[2] = {0, 0};
static bool g_hasRf[2] = {false, false};
static uint32_t g_radioErrors = 0;
static int16_t  g_lastRadioErr = 0;
static char     g_lastRadioOp = ' ';
#if defined(NEXUS_BOARD_X2)
static bool     g_x2CadFallback = false;
#endif

// Post-TX confirmation listen window (temporarily holds single radio on TX net)
static int8_t g_ackWaitNet = -1;
static uint32_t g_ackWaitUntilMs = 0;

static uint32_t g_nodeId = 0x54440001u;
static char g_callsign[20] = "TDECK";
static char g_wifiSsid[36] = {0};
static char g_wifiPass[64] = {0};
static int8_t g_txPower = 17;
static uint8_t g_brightIdx = 3;
static uint8_t g_scrTimeoutIdx = 0;   // 0=Always On, 1=30s, 2=60s, 3=90s (NVS "scr_to")
static constexpr uint32_t SCR_TIMEOUT_MS[4] = {0, 30000u, 60000u, 90000u};
static constexpr const char* SCR_TIMEOUT_LBL[4] = {"ON", "30s", "60s", "90s"};
static uint8_t g_updCheckIdx = 0;     // 0=OFF, 1=BOOT, 2=6H, 3=24H (NVS "upd_chk")
static constexpr const char* UPD_CHK_LBL[4] = {"OFF", "BOOT", "6H", "24H"};
static constexpr uint32_t UPD_CHK_MS[4] = {0, 0, 6u * 3600000u, 24u * 3600000u};
static char g_availVer[24] = {0};     // latest available GitHub version if newer than FW_VER
static uint32_t g_lastUpdCheckMs = 0;
RTC_NOINIT_ATTR static uint32_t g_skipBootUpdMagic;
static constexpr uint32_t SKIP_BOOT_UPD_MAGIC = 0x55AA8341u;
static uint32_t g_lastActivityMs = 0;
static bool g_screenOff = false;
static bool g_relayEnabled = false;
static uint32_t g_lastRelayMs = 0;
static uint32_t g_lastTraceId = 0;
static uint32_t g_lastTraceMs = 0;
static uint32_t g_lastRxActivityMs = 0;
static bool g_jsonSerial = true;

// Compose & Editor State
static char g_draft[121] = {0};
static int g_draftLen = 0;
static EditMode g_editMode = EDIT_MSG;
static char g_statusToast[64] = {0};
static uint32_t g_toastUntilMs = 0;

// UI State
static InboxFilter g_inboxFilter = INBOX_ALL;
static Screen g_msgCancelScreen = SCR_HOME;
static int g_inboxScroll = 0;
static int g_inboxSel = 0;     // selected inbox row within active filter (0 = newest)
static int g_msgIdx = -1;      // ring index of message open in SCR_MSG
static int g_msgScroll = 0;    // first visible wrapped line in SCR_MSG
static int g_msgLines = 0;     // total wrapped lines (computed while drawing)
static constexpr int MSG_VIS_LINES = 5;
static int g_logScroll = 0;
static int g_setRow = 0;
static uint8_t g_setPage = 0;  // 0 = Mesh & Radio, 1 = Display & OTA, 2 = Tools & Power
static bool g_chActFocus = false; // SCR_CHANNELS: D-pad focus on bottom action buttons
static uint8_t g_chActIdx = 0;    // 0=RENAME, 1=KEY/PATH, 2=SET PSK/USE
static nexus::dm::Identity g_dmId;
static uint8_t  g_dmPeerNet = 0;
static uint32_t g_dmPeerId  = 0;
static uint8_t  g_dmPeerPub[32] = {0};
static char     g_dmPeerName[28] = {0};
static uint8_t  g_radarSelIdx = 0;
static bool     g_radarRepeatersOnly = false;
#if defined(NEXUS_HAS_DPAD_VK)
static bool g_vkActive = false;   // true when D-pad is typing on the on-screen keyboard
static int8_t g_vkRow = 1;        // 0=top bar (EDIT_MSG), 1..4=keyboard rows
static int8_t g_vkCol = 0;
#endif
static bool g_dirty = true;
static uint32_t g_lastUiMs = 0;
static uint8_t g_pulseStep = 0;

// Trackball Edge State
static uint8_t g_tbUp = 1, g_tbDn = 1, g_tbLt = 1, g_tbRt = 1, g_tbCk = 1;
static uint32_t g_lastTbMs = 0;
static uint32_t g_bootGraceUntilMs = 0;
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
#if defined(NEXUS_BOARD_M9)
  uint32_t mv = analogReadMilliVolts(M9_BAT_ADC);
  return (mv * 2.0f) / 1000.0f;
#elif defined(NEXUS_BOARD_L2)
  return l2ReadBatteryVolts();
#elif defined(NEXUS_BOARD_X2)
  return x2ReadBatteryVolts();
#elif defined(NEXUS_BOARD_P45)
  return p45ReadBatteryVolts();
#else
  uint32_t mv = analogReadMilliVolts(TDECK_BAT_ADC);
  return (mv * 2.0f) / 1000.0f;
#endif
}

static void applyBrightness() {
#if defined(NEXUS_BOARD_TDECK)
  static constexpr uint8_t KB_LEVELS[4] = {40, 100, 180, 255};
  tdeckSetBacklightLevel(g_brightIdx & 3);
  Wire.beginTransmission(TDECK_KB_ADDR);
  Wire.write(uint8_t(0x01));
  Wire.write(KB_LEVELS[g_brightIdx & 3]);
  Wire.endTransmission();
#else
  static constexpr uint8_t LEVELS[4] = {60, 125, 195, 255};
  tft.setBrightness(LEVELS[g_brightIdx & 3]);
#endif
}

// ---------- Screen Timeout (Always On / 30s / 60s / 90s) ----------
static void screenSleep() {
  if (g_screenOff) return;
  g_screenOff = true;
#if defined(NEXUS_BOARD_TDECK)
  pinMode(TDECK_TFT_BL, OUTPUT);
  digitalWrite(TDECK_TFT_BL, LOW); // held LOW > 2.5 ms = backlight controller off
  Wire.beginTransmission(TDECK_KB_ADDR);
  Wire.write(uint8_t(0x01));
  Wire.write(uint8_t(0));
  Wire.endTransmission();
#else
  tft.setBrightness(0);
#endif
#if defined(NEXUS_BOARD_M9)
  digitalWrite(M9_KB_LED, LOW);
#endif
}

static void screenWake() {
  g_lastActivityMs = millis();
  if (!g_screenOff) return;
  g_screenOff = false;
  applyBrightness();
  g_dirty = true;
}

// Call at the top of every input handler. Returns true if this input only woke the
// screen (and should be swallowed so a blind tap/keypress doesn't trigger an action).
static bool wakeGate() {
  if (g_screenOff) { screenWake(); return true; }
  g_lastActivityMs = millis();
  return false;
}

static void cycleScreenTimeout() {
  g_scrTimeoutIdx = uint8_t((g_scrTimeoutIdx + 1) & 3);
  prefs.putUChar("scr_to", g_scrTimeoutIdx);
  g_lastActivityMs = millis();
  showToast(g_scrTimeoutIdx == 0 ? "Screen: Always On"
          : (g_scrTimeoutIdx == 1 ? "Screen off after 30s"
          : (g_scrTimeoutIdx == 2 ? "Screen off after 60s" : "Screen off after 90s")));
}

static bool hasUpdateAvailable() {
  return g_availVer[0] != '\0' && isNewerVersion(g_availVer, FW_VER);
}

static void cycleUpdCheck() {
  g_updCheckIdx = uint8_t((g_updCheckIdx + 1) & 3);
  prefs.putUChar("upd_chk", g_updCheckIdx);
  g_lastUpdCheckMs = millis();
  if (g_updCheckIdx != 0 && !g_wifiSsid[0]) {
    showToast("Save Home Wi-Fi in OTA to auto-check!");
    return;
  }
  showToast(g_updCheckIdx == 0 ? "Auto-Check: OFF"
          : (g_updCheckIdx == 1 ? "Auto-Check: On Boot"
          : (g_updCheckIdx == 2 ? "Auto-Check: Every 6h" : "Auto-Check: Daily (24h)")));
}

static void runQuietUpdateCheck() {
  if (!g_wifiSsid[0]) return;
  char latest[24] = {0};
  if (otaCheckQuiet(BOARD_OTA_KEY, g_wifiSsid, g_wifiPass, latest, sizeof(latest), 6000u)) {
    if (isNewerVersion(latest, FW_VER)) {
      strncpy(g_availVer, latest, sizeof(g_availVer) - 1);
      g_availVer[sizeof(g_availVer) - 1] = '\0';
      prefs.putString("upd_ver", g_availVer);
      Serial.printf("[AUTO-CHK] Update available: v%s (current v%s)\n", g_availVer, FW_VER);
    } else {
      g_availVer[0] = '\0';
      prefs.putString("upd_ver", "");
      Serial.printf("[AUTO-CHK] Up to date (v%s)\n", FW_VER);
    }
  }
  g_lastUpdCheckMs = millis();
}

static uint8_t pollKeyboardRaw() {
#if defined(NEXUS_BOARD_M9)
  return m9PollRawKey();
#elif defined(NEXUS_BOARD_TDECK)
  Wire.requestFrom(uint8_t(TDECK_KB_ADDR), uint8_t(1));
  if (Wire.available()) {
    uint8_t c = Wire.read();
    if (c != 0 && c != 0xFF) return c;
  }
  return 0;
#else
  return 0;
#endif
}

static char pollKeyboard() {
  uint8_t c = pollKeyboardRaw();
  return (c > 0 && c < 0x80) ? char(c) : 0;
}

static void clearTouchStatus() {
#if defined(NEXUS_BOARD_TDECK)
  if (!g_gt911Addr) return;
  Wire.beginTransmission(g_gt911Addr);
  Wire.write(0x81); Wire.write(0x4E); Wire.write(0x00);
  Wire.endTransmission();
#endif
}

static void initTouchGT911() {
#if defined(NEXUS_BOARD_TDECK)
  for (uint8_t addr : {(uint8_t)0x5D, (uint8_t)0x14}) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      g_gt911Addr = addr;
      clearTouchStatus();
      return;
    }
  }
#endif
}

static bool pollTouch(int& tx, int& ty) {
  uint32_t now = millis();
  if (now < g_bootGraceUntilMs) return false;
#if defined(NEXUS_BOARD_P45)
  int rx = 0, ry = 0;
  bool pressed = p45PollTouchRaw(rx, ry);
  if (!pressed) {
    if (g_touchDown && (now - g_touchUpMs) >= 60u) g_touchDown = false;
    return false;
  }
  g_touchUpMs = now;
  if (g_touchDown || (now - g_lastTouchMs) < 140u) return false;
  g_touchDown = true;
  g_lastTouchMs = now;
  tx = rx;
  ty = ry;
  return true;
#elif defined(NEXUS_BOARD_L2)
  uint16_t lx = 0, ly = 0;
  bool pressed = tft.getTouch(&lx, &ly);
  if (!pressed) {
    if (g_touchDown && (now - g_touchUpMs) >= 50u) g_touchDown = false;
    return false;
  }
  g_touchUpMs = now;
  if (g_touchDown || (now - g_lastTouchMs) < 140u) return false;
  g_touchDown = true;
  g_lastTouchMs = now;
  tx = constrain(int(lx), 0, 319);
  ty = constrain(int(ly), 0, 239);
  return true;
#elif defined(NEXUS_BOARD_TDECK)
  if (!g_gt911Addr) return false;
  Wire.beginTransmission(g_gt911Addr);
  Wire.write(0x81); Wire.write(0x4E);
  if (Wire.endTransmission() != 0) return false;
  Wire.requestFrom(g_gt911Addr, uint8_t(1));
  if (!Wire.available()) return false;
  uint8_t status = Wire.read();
  if ((status & 0x80) == 0) {
    // No fresh report: release latch once finger has been quiet for >80ms
    if (g_touchDown && (now - g_touchUpMs) >= 80u) g_touchDown = false;
    return false;
  }
  uint8_t pts = status & 0x0F;
  bool hit = false;
  if (pts > 0) {
    g_touchUpMs = now;
    if (!g_touchDown && (now - g_lastTouchMs) >= 140u) {
      Wire.beginTransmission(g_gt911Addr);
      Wire.write(0x81); Wire.write(0x50);
      if (Wire.endTransmission() == 0 && Wire.requestFrom(g_gt911Addr, uint8_t(4)) == 4) {
        uint16_t rawX = Wire.read() | (uint16_t(Wire.read()) << 8);
        uint16_t rawY = Wire.read() | (uint16_t(Wire.read()) << 8);
        // T-Deck Plus GT911 portrait (240x320) -> landscape rotation(1) (320x240)
        tx = constrain(int(rawY), 0, 319);
        ty = constrain(239 - int(rawX), 0, 239);
        hit = true;
        g_touchDown = true;
        g_lastTouchMs = now;
      }
    }
  } else {
    g_touchDown = false;
  }
  Wire.beginTransmission(g_gt911Addr);
  Wire.write(0x81); Wire.write(0x4E); Wire.write(0x00);
  Wire.endTransmission();
  return hit;
#else
  (void)tx; (void)ty;
  return false;
#endif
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

static int pushInbox(uint8_t net, bool isTx, uint32_t pktId, uint32_t txTs, uint8_t chSlot,
                     const char* chName, const char* sender, const char* text, float rssi, float snr,
                     uint8_t rxPreset = 0xFF, uint8_t rxHops = 0, uint32_t senderNodeId = 0,
                     const char* routeInfo = nullptr) {
  int idx = g_inboxHead;
  InboxEntry& e = g_inbox[idx];
  e.net = net;
  e.isTx = isTx;
  e.status = isTx ? DLV_WAIT : DLV_NONE;
  e.repeats = 0;
  e.lastHops = 0;
  e.chSlot = chSlot;
  e.rxPreset = (rxPreset == 0xFF) ? g_mtPresetIdx : rxPreset;
  e.rxHops = rxHops;
  e.senderNodeId = senderNodeId;
  e.pktId = pktId;
  e.txTs = txTs;
  e.txMs = millis();
  e.nakErr = 0;
  e.upSec = millis() / 1000u;
  e.rssi = rssi;
  e.snr = snr;
  strncpy(e.chName, chName ? chName : "", sizeof(e.chName) - 1);
  e.chName[sizeof(e.chName) - 1] = '\0';
  strncpy(e.sender, sender ? sender : "", sizeof(e.sender) - 1);
  e.sender[sizeof(e.sender) - 1] = '\0';
  strncpy(e.routeInfo, routeInfo ? routeInfo : "", sizeof(e.routeInfo) - 1);
  e.routeInfo[sizeof(e.routeInfo) - 1] = '\0';
  strncpy(e.text, text ? text : "", sizeof(e.text) - 1);
  e.text[sizeof(e.text) - 1] = '\0';
  e.prior = false;
  g_inboxHead = (g_inboxHead + 1) % MAX_INBOX;
  if (g_inboxCount < MAX_INBOX) g_inboxCount++;
  // Keep the same message selected as the active filtered list shifts down by one
  if (inboxEntryMatches(e, g_inboxFilter)) {
    int visTotal = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, g_inboxFilter);
    if (visTotal > 1 && g_inboxSel > 0 && g_inboxSel < visTotal - 1) g_inboxSel++;
  }
  // If the ring overwrote the message being viewed, drop back to the list
  if (idx == g_msgIdx) {
    g_msgIdx = -1;
    if (g_screen == SCR_MSG) g_screen = SCR_INBOX;
  }
  if (!isTx) screenWake(); // incoming message lights the screen back up
  return idx;
}

static bool recordTxDelivery(uint8_t net, uint32_t pktId, uint32_t txTs, const char* text,
                             DeliveryStatus newStatus, uint8_t hops, int32_t nakErr,
                             float rssi, float snr, uint8_t& outRepeats) {
  outRepeats = 0;
  for (int i = 0; i < g_inboxCount; ++i) {
    int idx = (g_inboxHead - 1 - i + MAX_INBOX) % MAX_INBOX;
    InboxEntry& e = g_inbox[idx];
    if (!e.isTx || e.net != net) continue;
    bool hit = false;
    if (net == 0) {
      hit = (pktId != 0 && e.pktId == pktId);
    } else {
      hit = (txTs != 0 && e.txTs == txTs) || (text && *text && strcmp(e.text, text) == 0);
    }
    if (!hit) continue;

    bool wasConfirmed = (e.status == DLV_ECHO || e.status == DLV_ACKED);
    if (newStatus == DLV_ACKED) {
      e.status = DLV_ACKED;
      if (e.repeats == 0) e.repeats = 1;
      if (!wasConfirmed) g_okCount[net]++;
    } else if (newStatus == DLV_NAK) {
      if (!wasConfirmed) {
        e.status = DLV_NAK;
        e.nakErr = nakErr;
      }
    } else if (newStatus == DLV_ECHO) {
      if (e.repeats < 99) e.repeats++;
      if (e.status != DLV_ACKED) e.status = DLV_ECHO;
      if (!wasConfirmed) g_okCount[net]++;
    }
    if (hops > 0) e.lastHops = hops;
    e.rssi = rssi;
    e.snr = snr;
    outRepeats = e.repeats;
    return true;
  }
  return false;
}

static void emitJsonRx(uint8_t prof, const uint8_t* buf, size_t len, float rssi, float snr) {
  if (!g_jsonSerial) return;
  Serial.printf("{\"event\":\"rx\",\"proto\":\"anubis-serial-v1\",\"board\":\"%s\",\"profile\":\"%s\",\"bytes\":%u,\"rssi\":%.1f,\"snr\":%.1f,\"hex\":\"",
                BOARD_NAME, PROFILES[prof].label, unsigned(len), rssi, snr);
  for (size_t i = 0; i < len; ++i) Serial.printf("%02x", buf[i]);
  Serial.println("\"}");
}

// ---------- SX1262 / LR1110 Profile Tuning & Zero-Drop CAD_GOTO_RX EDF CAD ----------
static void applyRadioRxPatches() {
#if defined(NEXUS_BOARD_X2)
  radio.setRxBoostedGainMode(7); // LR2021 max RX gain boost (0..7)
#else
  radio.setRxBoostedGainMode(true);
#endif
#if !defined(NEXUS_BOARD_M9) && !defined(NEXUS_BOARD_X2)
  // Semtech/Meshtastic 2.8 SX1262 register 0x08B5 bit 0 patch for improved RX sensitivity
  loraMod.SPIsetRegValue(0x08B5, 0x01, 0, 0);
#endif
}

static bool tuneProfile(uint8_t idx) {
  if (idx >= 3) return false;
  if (g_tunedProfile == int8_t(idx)) return true;
  uint32_t t0 = micros();
  const auto& p = PROFILES[idx];
  int16_t st = radio.standby();
  if (st == RADIOLIB_ERR_NONE) st = radio.setFrequency(p.freqMhz);
  if (st == RADIOLIB_ERR_NONE) st = radio.setBandwidth(p.bwKhz);
#if !defined(NEXUS_BOARD_M9) && !defined(NEXUS_BOARD_X2)
  // Semtech SX1262 Datasheet §15.1: RadioLib's setBandwidth() & startChannelScan() do NOT
  // run fixSensitivity(). Bit 2 of 0x0889 MUST be 0 for 500 kHz LoRa (LongTurbo) and 1 otherwise.
  if (st == RADIOLIB_ERR_NONE) {
    uint8_t sensBit = (fabsf(p.bwKhz - 500.0f) < 0.5f) ? 0x00 : 0x04;
    loraMod.SPIsetRegValue(RADIOLIB_SX126X_REG_SENSITIVITY_CONFIG, sensBit, 2, 2);
  }
#endif
  if (st == RADIOLIB_ERR_NONE) st = radio.setSpreadingFactor(p.sf);
  if (st == RADIOLIB_ERR_NONE) st = radio.setCodingRate(p.cr);
  if (st == RADIOLIB_ERR_NONE) st = radio.setSyncWord(p.sync);
  if (st == RADIOLIB_ERR_NONE) st = radio.setPreambleLength(p.preamble);
#if defined(NEXUS_BOARD_X2)
  if (st == RADIOLIB_ERR_NONE) st = radio.setCRC(2);
#else
  if (st == RADIOLIB_ERR_NONE) st = radio.setCRC(true);
#endif
  g_retuneUs = micros() - t0;
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    g_lastRadioErr = st;
    g_lastRadioOp = 'T';
    g_tunedProfile = -1;
    return false;
  }
  g_tunedProfile = int8_t(idx);
  return true;
}

static constexpr RadioLibIrqFlags_t LOCK_RX_IRQ =
  (1UL << RADIOLIB_IRQ_RX_DONE) |
  (1UL << RADIOLIB_IRQ_PREAMBLE_DETECTED) |
  (1UL << RADIOLIB_IRQ_HEADER_VALID) |
  (1UL << RADIOLIB_IRQ_HEADER_ERR) |
  (1UL << RADIOLIB_IRQ_CRC_ERR) |
  (1UL << RADIOLIB_IRQ_TIMEOUT);

// Status-enable mask during CAD_GOTO_RX: CAD verdict + full RX status (PREAMBLE/HEADER_VALID for EDF lock)
static constexpr RadioLibIrqFlags_t CAD_GOTO_RX_FLAGS =
  RADIOLIB_IRQ_CAD_DEFAULT_FLAGS | LOCK_RX_IRQ;

// DIO1 trigger mask during CAD_GOTO_RX: CAD verdict + terminal RX events only
static constexpr RadioLibIrqFlags_t CAD_GOTO_RX_DIO_MASK =
  RADIOLIB_IRQ_CAD_DEFAULT_MASK |
  (1UL << RADIOLIB_IRQ_RX_DONE) |
  (1UL << RADIOLIB_IRQ_HEADER_ERR) |
  (1UL << RADIOLIB_IRQ_CRC_ERR) |
  (1UL << RADIOLIB_IRQ_TIMEOUT);

static uint8_t cadSymCode(uint8_t syms) {
#if defined(NEXUS_BOARD_M9) || defined(NEXUS_BOARD_X2)
  if (syms <= 1) return 1;
  if (syms <= 2) return 2;
  if (syms <= 4) return 4;
  return 8;
#else
  if (syms <= 1) return RADIOLIB_SX126X_CAD_ON_1_SYMB;
  if (syms <= 2) return RADIOLIB_SX126X_CAD_ON_2_SYMB;
  if (syms <= 4) return RADIOLIB_SX126X_CAD_ON_4_SYMB;
  return RADIOLIB_SX126X_CAD_ON_8_SYMB;
#endif
}

static bool startEdfCad(uint8_t prof, const phy::CadParams& cad) {
  if (!tuneProfile(prof)) return false;
  if (g_retuneUs > 0) g_edf.recordRetuneUs(g_retuneUs);
  g_dio1Irq = false;
  // Hardware CAD -> RX auto-transition (GOTO_RX) prevents dropping into Standby RC on short
  // 65.5 ms Meshtastic 2.8 LongTurbo preambles and uses each chip's native Semtech detPeak table.
  const RadioLibTime_t rxTimeoutUs =
      RadioLibTime_t(phy::airtimeUs(PROFILES[prof].phy, 255) + 120000u);
  ChannelScanConfig_t cfg = {
    .cad = {
      .symNum   = cadSymCode(cad.symbols),
#if defined(NEXUS_BOARD_M9)
      .detPeak  = RADIOLIB_LR11X0_CAD_PARAM_DEFAULT,
      .detMin   = RADIOLIB_LR11X0_CAD_PARAM_DEFAULT,
      .exitMode = RADIOLIB_LR11X0_CAD_EXIT_MODE_RX,
#elif defined(NEXUS_BOARD_X2)
      .detPeak  = RADIOLIB_LR2021_CAD_PARAM_DEFAULT,
      .detMin   = RADIOLIB_LR2021_CAD_PARAM_DEFAULT,
      .exitMode = RADIOLIB_LR2021_CAD_EXIT_MODE_RX,
#else
      .detPeak  = RADIOLIB_SX126X_CAD_PARAM_DEFAULT,
      .detMin   = RADIOLIB_SX126X_CAD_PARAM_DEFAULT,
      .exitMode = RADIOLIB_SX126X_CAD_GOTO_RX,
#endif
      .timeout  = rxTimeoutUs,
      .irqFlags = CAD_GOTO_RX_FLAGS,
      .irqMask  = CAD_GOTO_RX_DIO_MASK,
    }
  };
  g_cadStartUs = micros();
#if defined(NEXUS_BOARD_X2)
  int16_t st = RADIOLIB_ERR_NONE;
  if (!g_x2CadFallback) {
    st = radio.startChannelScan(cfg);
    if (st != RADIOLIB_ERR_NONE) {
      g_x2CadFallback = true;
    }
  }
  if (g_x2CadFallback) {
    ChannelScanConfig_t fb = {
      .cad = {
        .symNum   = RADIOLIB_LR2021_CAD_PARAM_DEFAULT,
        .detPeak  = RADIOLIB_LR2021_CAD_PARAM_DEFAULT,
        .detMin   = RADIOLIB_LR2021_CAD_PARAM_DEFAULT,
        .exitMode = RADIOLIB_LR2021_CAD_EXIT_MODE_FALLBACK,
        .timeout  = 0,
        .irqFlags = RADIOLIB_IRQ_CAD_DEFAULT_FLAGS,
        .irqMask  = RADIOLIB_IRQ_CAD_DEFAULT_MASK,
      }
    };
    st = radio.startChannelScan(fb);
  }
#else
  int16_t st = radio.startChannelScan(cfg);
#endif
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    g_lastRadioErr = st;
    g_lastRadioOp = 'C';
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
    g_lastRadioErr = st;
    g_lastRadioOp = 'R';
    return false;
  }
  return true;
}

static void initScheduler() {
  g_edf.clear();
  g_edf.addProfile(PROFILES[0].phy);
  g_edf.addProfile(PROFILES[1].phy);
  if (g_dualMtActive) {
    g_edf.addProfile(PROFILES[2].phy);
  }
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
  g_ackWaitNet = -1;
  g_ackWaitUntilMs = 0;
  if (!g_radioReady) return;
  if (g_mode == MODE_EDF_CAD) {
    initScheduler();
    executeEdfAction(g_edf.start(micros()));
  } else {
    startFixedRx(g_mode == MODE_MC_FIXED ? 1 : 0);
  }
}

static void rebuildRadioProfiles(bool applyNow) {
  g_regionIdx %= REGION_COUNT;
  g_mtPresetIdx %= MT_PRESET_COUNT;
  g_mcPresetIdx %= MC_PRESET_COUNT;
  if (g_mtHopLimit < 1 || g_mtHopLimit > 7) g_mtHopLimit = 3;

  const auto& reg = REGIONS[g_regionIdx];
  const auto& mtp = MT_PRESETS[g_mtPresetIdx];
  const auto& mcp = MC_PRESETS[g_mcPresetIdx];

  // In Meshtastic, a default primary channel ("") resolves its name & 1-byte channelHash
  // to the active modem preset (e.g. "LongFast" -> "LongTurbo" in 2.8). Auto-sync CH0 whenever
  // CH0 is blank or holds a standard preset name, while leaving custom CH0 names untouched.
  if (!g_customRf[0].enabled && isMtPresetChannelName(g_mtCh[0].name) &&
      strcmp(g_mtCh[0].name, mtp.name) != 0) {
    strncpy(g_mtCh[0].name, mtp.name, sizeof(g_mtCh[0].name) - 1);
    g_mtCh[0].name[sizeof(g_mtCh[0].name) - 1] = '\0';
    if (applyNow) saveMtChannel(0);
  }

  // When CH0 has a custom non-preset name (e.g. "Darkwatch"), Meshtastic hashes that custom name for slot
  const char* slotChName = (!isMtPresetChannelName(g_mtCh[0].name)) ? g_mtCh[0].name : mtp.name;
  float mtFreq = mtCalcFreqMhz(g_regionIdx, g_mtPresetIdx, g_mtCustomSlot, g_mtEffSlot, g_mtNumSlots, slotChName);
  if (g_mtCustomSlot > g_mtNumSlots) g_mtCustomSlot = 0;

  snprintf(g_mtProfLabel, sizeof(g_mtProfLabel), "MT %s %s", reg.code, mtp.name);
  snprintf(g_mcProfLabel, sizeof(g_mcProfLabel), "MC %s", mcp.name);

  PROFILES[0].label = g_mtProfLabel;
  if (g_customRf[0].enabled) {
    snprintf(g_mtProfLabel, sizeof(g_mtProfLabel), "MT CUSTOM SF%u", unsigned(g_customRf[0].sf));
    PROFILES[0].freqMhz  = clampRfFreq(g_customRf[0].freqMhz);
    PROFILES[0].bwKhz    = g_customRf[0].bwKhz;
    PROFILES[0].sf       = constrain(g_customRf[0].sf, uint8_t(7), uint8_t(12));
    PROFILES[0].cr       = constrain(g_customRf[0].cr, uint8_t(5), uint8_t(8));
    PROFILES[0].sync     = 0x2B;
    PROFILES[0].preamble = g_customRf[0].preamble;
  } else {
    PROFILES[0].freqMhz  = mtFreq;
    PROFILES[0].bwKhz    = mtp.bwKhz;
    PROFILES[0].sf       = mtp.sf;
    PROFILES[0].cr       = mtp.cr;
    PROFILES[0].sync     = 0x2B;
    PROFILES[0].preamble = 16;
  }
  PROFILES[0].phy = {g_mtProfLabel, PROFILES[0].freqMhz, PROFILES[0].bwKhz,
                     PROFILES[0].sf, PROFILES[0].cr, 0x2B, PROFILES[0].preamble, 0, true, false};

  PROFILES[1].label = g_mcProfLabel;
  if (g_customRf[1].enabled) {
    snprintf(g_mcProfLabel, sizeof(g_mcProfLabel), "MC CUSTOM SF%u", unsigned(g_customRf[1].sf));
    PROFILES[1].freqMhz  = clampRfFreq(g_customRf[1].freqMhz);
    PROFILES[1].bwKhz    = g_customRf[1].bwKhz;
    PROFILES[1].sf       = constrain(g_customRf[1].sf, uint8_t(7), uint8_t(12));
    PROFILES[1].cr       = constrain(g_customRf[1].cr, uint8_t(5), uint8_t(8));
    PROFILES[1].sync     = 0x12;
    PROFILES[1].preamble = g_customRf[1].preamble;
  } else {
    PROFILES[1].freqMhz  = mcp.freqMhz;
    PROFILES[1].bwKhz    = mcp.bwKhz;
    PROFILES[1].sf       = mcp.sf;
    PROFILES[1].cr       = mcp.cr;
    PROFILES[1].sync     = 0x12;
    PROFILES[1].preamble = mcp.preamble;
  }
  PROFILES[1].phy = {g_mcProfLabel, PROFILES[1].freqMhz, PROFILES[1].bwKhz,
                     PROFILES[1].sf, PROFILES[1].cr, 0x12, PROFILES[1].preamble, 0, true, false};

  // Optional 3rd EDF CAD profile: simultaneous Meshtastic 2.7 LongFast + 2.8 LongTurbo reception
  int8_t compPreset = (!g_customRf[0].enabled && g_mtCustomSlot == 0 && g_dualMtEnabled)
      ? mtCompanion28Preset(g_regionIdx, g_mtPresetIdx)
      : -1;
  if (compPreset >= 0) {
    g_dualMtActive = true;
    g_mt2PresetIdx = uint8_t(compPreset);
    const auto& mt2 = MT_PRESETS[g_mt2PresetIdx];
    const char* compSlotCh = (!isMtPresetChannelName(g_mtCh[0].name)) ? g_mtCh[0].name : mt2.name;
    float mt2Freq = mtCalcFreqMhz(g_regionIdx, g_mt2PresetIdx, 0, g_mt2EffSlot, g_mt2NumSlots, compSlotCh);
    snprintf(g_mt2ProfLabel, sizeof(g_mt2ProfLabel), "MT %s %s", reg.code, mt2.name);
    PROFILES[2].label      = g_mt2ProfLabel;
    PROFILES[2].shortLabel = "MT";
    PROFILES[2].freqMhz    = mt2Freq;
    PROFILES[2].bwKhz      = mt2.bwKhz;
    PROFILES[2].sf         = mt2.sf;
    PROFILES[2].cr         = mt2.cr;
    PROFILES[2].sync       = 0x2B;
    PROFILES[2].preamble   = 16;
    PROFILES[2].phy        = {g_mt2ProfLabel, mt2Freq, mt2.bwKhz, mt2.sf, mt2.cr, 0x2B, 16, 0, true, false};
  } else {
    g_dualMtActive = false;
  }

  if (g_txPower > reg.maxTxDbm) g_txPower = reg.maxTxDbm;
  if (applyNow && g_radioReady) {
    g_tunedProfile = -1;
    enterListenMode();
  }
}

static void saveCustomRf(uint8_t net) {
  net &= 1;
  char k[12];
  snprintf(k, sizeof(k), "crf_en%u", unsigned(net)); prefs.putBool(k, g_customRf[net].enabled);
  snprintf(k, sizeof(k), "crf_f%u",  unsigned(net)); prefs.putFloat(k, g_customRf[net].freqMhz);
  snprintf(k, sizeof(k), "crf_bw%u", unsigned(net)); prefs.putFloat(k, g_customRf[net].bwKhz);
  snprintf(k, sizeof(k), "crf_sf%u", unsigned(net)); prefs.putUChar(k, g_customRf[net].sf);
  snprintf(k, sizeof(k), "crf_cr%u", unsigned(net)); prefs.putUChar(k, g_customRf[net].cr);
  snprintf(k, sizeof(k), "crf_pr%u", unsigned(net)); prefs.putUShort(k, g_customRf[net].preamble);
}

static void seedCustomRfFromActive(uint8_t net) {
  net &= 1;
  g_customRf[net].freqMhz  = PROFILES[net].freqMhz;
  g_customRf[net].bwKhz    = PROFILES[net].bwKhz;
  g_customRf[net].sf       = PROFILES[net].sf;
  g_customRf[net].cr       = PROFILES[net].cr;
  g_customRf[net].preamble = PROFILES[net].preamble;
}

static void saveRegionToPrefs() {
  prefs.putUChar("reg", g_regionIdx);
  prefs.putUChar("mt_pre", g_mtPresetIdx);
  prefs.putUShort("mt_slot", g_mtCustomSlot);
  prefs.putUChar("mt_hops", g_mtHopLimit);
  prefs.putUChar("mc_pre", g_mcPresetIdx);
  prefs.putBool("mt_dual", g_dualMtEnabled);
}

static void toggleMt28Preset() {
  g_customRf[0].enabled = false;
  saveCustomRf(0);
  g_mtCustomSlot = 0;
  g_mtPresetIdx = (g_mtPresetIdx == MT_PRESET_LONG_TURBO) ? MT_PRESET_LONG_FAST : MT_PRESET_LONG_TURBO;
  rebuildRadioProfiles(true);
  saveRegionToPrefs();
  char msg[56];
  if (g_dualMtActive && g_mode == MODE_EDF_CAD) {
    snprintf(msg, sizeof(msg), "MT TX: %s %.3f (2.7+2.8 RX ON)",
             MT_PRESETS[g_mtPresetIdx].name, PROFILES[0].freqMhz);
  } else {
    snprintf(msg, sizeof(msg), "MT -> %s (%.3f MHz)",
             MT_PRESETS[g_mtPresetIdx].name, PROFILES[0].freqMhz);
  }
  showToast(msg);
  g_dirty = true;
}

static void loadRegionFromPrefs() {
  g_regionIdx = prefs.getUChar("reg", 0) % REGION_COUNT;
  g_mtPresetIdx = prefs.getUChar("mt_pre", 0) % MT_PRESET_COUNT;
  g_mtCustomSlot = prefs.getUShort("mt_slot", 0);
  g_mtHopLimit = prefs.getUChar("mt_hops", 3);
  if (g_mtHopLimit < 1 || g_mtHopLimit > 7) g_mtHopLimit = 3;
  g_mcPresetIdx = prefs.getUChar("mc_pre", REGIONS[g_regionIdx].defaultMcPreset) % MC_PRESET_COUNT;
  g_dualMtEnabled = prefs.getBool("mt_dual", true);
  for (uint8_t n = 0; n < 2; ++n) {
    char k[12];
    snprintf(k, sizeof(k), "crf_en%u", unsigned(n)); g_customRf[n].enabled = prefs.getBool(k, false);
    if (g_customRf[n].enabled) {
      snprintf(k, sizeof(k), "crf_f%u",  unsigned(n)); g_customRf[n].freqMhz  = clampRfFreq(prefs.getFloat(k, n == 0 ? 906.875f : 910.525f));
      snprintf(k, sizeof(k), "crf_bw%u", unsigned(n)); g_customRf[n].bwKhz    = prefs.getFloat(k, n == 0 ? 250.0f : 62.5f);
      snprintf(k, sizeof(k), "crf_sf%u", unsigned(n)); g_customRf[n].sf       = constrain(prefs.getUChar(k, n == 0 ? 11 : 7), uint8_t(7), uint8_t(12));
      snprintf(k, sizeof(k), "crf_cr%u", unsigned(n)); g_customRf[n].cr       = constrain(prefs.getUChar(k, 5), uint8_t(5), uint8_t(8));
      snprintf(k, sizeof(k), "crf_pr%u", unsigned(n)); g_customRf[n].preamble = prefs.getUShort(k, n == 0 ? 16 : 32);
    }
  }
  rebuildRadioProfiles(false);
}

// Forward declaration for TGT_BOTH short ACK wait pump
static void serviceRadio();

// ---------- Non-Repeating Feistel Packet ID + Auto-ACK + NodeInfo Announce ----------
static uint32_t nextMtPacketId() {
  return detail::permutePacketId(g_pktPermKey, ++g_pktPermCtr);
}

static bool transmitRawOnProfile(uint8_t prof, const uint8_t* frame, size_t len) {
  if (!g_radioReady || !frame || len == 0 || prof >= 3) return false;
  if (!tuneProfile(prof)) return false;
  radio.setOutputPower(g_txPower);
  g_dio1Irq = false;
  int16_t st = radio.transmit(const_cast<uint8_t*>(frame), len);
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    enterListenMode();
    return false;
  }
  return true;
}

static void sendMtAutoAck(uint8_t prof, const MtDecoded& req, const uint8_t* psk,
                          size_t pskLen, const char* chName) {
  uint8_t ackFrame[96];
  uint32_t ackId = nextMtPacketId();
  size_t n = mtEncodeRoutingAck(ackFrame, sizeof(ackFrame), g_nodeId, req.src, ackId, req.pktId,
                                psk, chName, g_mtHopLimit, pskLen, req.aead);
  if (n > 0 && transmitRawOnProfile(prof, ackFrame, n)) {
    g_autoAckSent++;
    g_txCount[0]++;
    seenBefore(0, ackId, millis());
    pushLog(0, true, false, "ACK", uint16_t(n), float(g_txPower), 0.0f);
  }
}

static bool broadcastMtNodeInfo(uint8_t prof = 0, uint32_t destNode = 0xFFFFFFFFu, bool quiet = false) {
  if (!g_radioReady) return false;
  uint8_t psk[32];
  uint8_t pskLen = mtSlotPsk(g_mtChIdx, psk);
  const char* chName = (prof == 2) ? MT_PRESETS[g_mt2PresetIdx].name : g_mtCh[g_mtChIdx].name;
  const uint8_t* effPsk = (prof == 2) ? MT_DEFAULT_PSK : psk;
  const size_t effLen   = (prof == 2) ? 16 : pskLen;
  uint8_t frame[160];
  uint32_t pid = nextMtPacketId();
  size_t n = mtEncodeNodeInfo(frame, sizeof(frame), g_nodeId, pid, g_callsign, nullptr,
                              destNode, effPsk, chName, g_mtHopLimit, effLen);
  if (n == 0 || !transmitRawOnProfile(prof, frame, n)) return false;
  g_txCount[0]++;
  seenBefore(0, pid, millis());
  pushLog(0, true, false, "INFO", uint16_t(n), float(g_txPower), 0.0f);
  enterListenMode();
  if (!quiet) {
    char msg[48];
    snprintf(msg, sizeof(msg), "Broadcast NODEINFO: %s", g_callsign);
    showToast(msg);
  }
  return true;
}

// ---------- Transmit Path ----------
static bool transmitOn(uint8_t net, const char* text, uint32_t holdWindowMs = 2800) {
  if (!g_radioReady || !text || !*text) return false;
  if (net == 0 && !g_sentBootNodeInfo) {
    g_sentBootNodeInfo = true;
    broadcastMtNodeInfo(0, 0xFFFFFFFFu, true);
  }
  uint8_t frame[256];
  size_t len = 0;
  uint32_t pktId = 0;
  uint32_t txTs = 0;

  uint8_t activeSlot = (net == 0) ? g_mtChIdx : g_mcChIdx;
  const char* activeCh = (net == 0) ? g_mtCh[g_mtChIdx].name : g_mcCh[g_mcChIdx].name;
  if (net == 0) {
    pktId = nextMtPacketId();
    uint8_t psk[32];
    uint8_t pskLen = mtSlotPsk(g_mtChIdx, psk);
    len = mtEncodeText(frame, sizeof(frame), g_nodeId, pktId, text, psk, g_mtCh[g_mtChIdx].name, g_mtHopLimit, true, pskLen);
  } else {
    txTs = 1735689600u + (millis() / 1000u);
    len = mcEncodeGrpTxt(frame, sizeof(frame), g_callsign, text, txTs, g_mcCh[g_mcChIdx].psk, g_mcPathBytes);
  }
  if (len == 0) return false;

  if (!tuneProfile(net)) return false;
  radio.setOutputPower(g_txPower);
  g_dio1Irq = false;
  int16_t st = radio.transmit(frame, len);
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    enterListenMode();
    return false;
  }

  g_txCount[net]++;
  pushLog(net, true, false, "TX", uint16_t(len), float(g_txPower), 0.0f);
  pushInbox(net, true, pktId, txTs, activeSlot, activeCh, g_callsign, text, float(g_txPower), 0.0f);
  seenBefore(net, net == 0 ? pktId : fnv1a(frame, len), millis());
  Serial.printf("TX %s[%s] len=%u id=%08lx path=%uB text=%s\n",
                PROFILES[net].shortLabel, activeCh, unsigned(len), (unsigned long)pktId,
                unsigned(net == 1 ? g_mcPathBytes : 0), text);
  if (holdWindowMs > 0) {
    g_ackWaitNet = int8_t(net);
    g_ackWaitUntilMs = millis() + holdWindowMs;
    if (!startFixedRx(net)) enterListenMode();
  } else {
    enterListenMode();
  }
  return true;
}

static void initDmIdentities() {
  uint8_t mtPriv[32] = {0};
  uint8_t mcSeed[32] = {0};
  prefs.getBytes("mt_priv", mtPriv, 32);
  prefs.getBytes("mc_seed", mcSeed, 32);
  auto rndFill = [](uint8_t* out, size_t n) { esp_fill_random(out, n); };
  if (nexus::dm::initMtIdentity(g_dmId, mtPriv, rndFill)) {
    prefs.putBytes("mt_priv", g_dmId.mtPriv, 32);
  }
  if (nexus::dm::initMcIdentity(g_dmId, mcSeed, rndFill)) {
    prefs.putBytes("mc_seed", g_dmId.mcSeed, 32);
  }
}

static bool transmitRawOn(uint8_t net, const uint8_t* frame, size_t len, uint32_t holdWindowMs = 0) {
  if (!g_radioReady || !frame || len == 0 || len > 255) return false;
  if (!tuneProfile(net)) return false;
  radio.setOutputPower(g_txPower);
  g_dio1Irq = false;
  int16_t st = radio.transmit(const_cast<uint8_t*>(frame), len);
  if (st != RADIOLIB_ERR_NONE) {
    g_radioErrors++;
    enterListenMode();
    return false;
  }
  g_txCount[net]++;
  if (holdWindowMs > 0) {
    g_ackWaitNet = int8_t(net);
    g_ackWaitUntilMs = millis() + holdWindowMs;
    if (!startFixedRx(net)) enterListenMode();
  } else {
    enterListenMode();
  }
  return true;
}

static void broadcastDualAnnounce() {
  if (!g_radioReady) { showToast("Radio not ready"); return; }
  uint8_t frame[256];
  uint32_t pktId = nextMtPacketId();
  uint8_t psk[32];
  uint8_t pskLen = mtSlotPsk(g_mtChIdx, psk);
  uint8_t chHash = mtChannelHash(g_mtCh[g_mtChIdx].name, psk, pskLen);
  size_t mlen = nexus::dm::mtEncodeNodeInfoWithKey(
      g_dmId, g_nodeId, g_callsign, g_callsign, pktId, g_mtHopLimit,
      chHash, psk, pskLen, frame, sizeof(frame));
  bool okMt = (mlen > 0) && transmitRawOn(0, frame, mlen, 0);
  if (okMt) pushLog(0, true, false, "NODE", uint16_t(mlen), float(g_txPower), 0.0f);

  uint32_t stamp = 1735689600u + (millis() / 1000u);
  size_t clen = nexus::dm::mcEncodeAdvert(g_dmId, stamp, g_callsign, frame, sizeof(frame));
  bool okMc = (clen > 0) && transmitRawOn(1, frame, clen, 0);
  if (okMc) pushLog(1, true, false, "ADV", uint16_t(clen), float(g_txPower), 0.0f);

  showToast((okMt || okMc) ? "Announced MT+MC PKI keys!" : "Announce TX failed");
  g_dirty = true;
}

static bool sendEncryptedDm(uint8_t net, uint32_t peerId, const uint8_t peerPub[32], const char* peerName, const char* text) {
  if (!g_radioReady || !text || !*text || !peerPub) return false;
  uint8_t frame[256];
  size_t len = 0;
  uint32_t pktId = 0;
  uint32_t stamp = 1735689600u + (millis() / 1000u);
  if (net == 0) {
    pktId = nextMtPacketId();
    uint32_t extra = esp_random();
    len = nexus::dm::mtEncodePkiDm(g_dmId, peerPub, g_nodeId, peerId, pktId, g_mtHopLimit, extra, text, frame, sizeof(frame));
  } else {
    uint8_t ack4[4];
    len = nexus::dm::mcEncodeDirectText(g_dmId, peerPub, stamp, 0, text, frame, sizeof(frame), ack4);
  }
  if (len == 0) { showToast("DM key error"); return false; }
  bool ok = transmitRawOn(net, frame, len, 2600);
  if (!ok) { showToast("DM TX failed"); return false; }
  pushLog(net, true, false, "DM", uint16_t(len), float(g_txPower), 0.0f);
  char dmLbl[32];
  snprintf(dmLbl, sizeof(dmLbl), "DM->%.18s", (peerName && *peerName) ? peerName : "Peer");
  pushInbox(net, true, pktId, stamp, 0, "DM", dmLbl, text, float(g_txPower), 0.0f);
  seenBefore(net, net == 0 ? pktId : fnv1a(frame, len), millis());
  showToast(net == 0 ? "MT PKI DM sent!" : "MC E2E DM sent!");
  g_dirty = true;
  return true;
}

static size_t collectRadarNodes(const NodeEntry** outList, size_t cap) {
  size_t n = 0;
  for (size_t i = 0; i < g_nodeDb.capacity() && n < cap; ++i) {
    const NodeEntry* e = g_nodeDb.at(i);
    if (!e) continue;
    if (g_radarRepeatersOnly && !NodeTable<64>::isRepeater(*e)) continue;
    outList[n++] = e;
  }
  return n;
}

static void sendCompose(TxTarget tgt, const char* text) {
  if (!text || !*text) return;
  bool okMt = true, okMc = true;
  if (tgt == TGT_MT) {
    okMt = transmitOn(0, text, 3200);
  } else if (tgt == TGT_MC) {
    okMc = transmitOn(1, text, 3200);
  } else {
    okMt = transmitOn(0, text, 1800);
    if (okMt) {
      uint32_t tEnd = millis() + 1800u;
      while (g_ackWaitNet == 0 && int32_t(millis() - tEnd) < 0) {
        serviceRadio();
        delay(2);
      }
    }
    okMc = transmitOn(1, text, 2800);
  }
  if (okMt && okMc) {
    showToast(tgt == TGT_BOTH ? "Sent MT+MC · listening..." : (tgt == TGT_MT ? "Sent MT · awaiting ACK..." : "Sent MC · awaiting echo..."));
  } else {
    showToast("TX error (check antenna/radio)");
  }
  g_dirty = true;
}

static void retryInboxEntry(int idx) {
  if (idx < 0 || idx >= MAX_INBOX) return;
  const InboxEntry& src = g_inbox[idx];
  if (!src.isTx || !src.text[0]) return;
  uint8_t net = src.net;
  char msgCopy[124];
  strncpy(msgCopy, src.text, sizeof(msgCopy) - 1);
  msgCopy[sizeof(msgCopy) - 1] = '\0';
  uint8_t prevSlot = (net == 0) ? g_mtChIdx : g_mcChIdx;
  if (net == 0) g_mtChIdx = src.chSlot % MAX_CH;
  else g_mcChIdx = src.chSlot % MAX_CH;
  bool ok = transmitOn(net, msgCopy, 2800);
  if (net == 0) g_mtChIdx = prevSlot;
  else g_mcChIdx = prevSlot;
  showToast(ok ? "Retrying · listening..." : "Retry TX error");
  g_inboxScroll = 0;
  g_dirty = true;
}

static void retryLatestUnconfirmed() {
  for (int i = 0; i < g_inboxCount; ++i) {
    int idx = (g_inboxHead - 1 - i + MAX_INBOX) % MAX_INBOX;
    const InboxEntry& e = g_inbox[idx];
    if (!inboxEntryMatches(e, g_inboxFilter)) continue;
    if (e.isTx && (e.status == DLV_TIMEOUT || e.status == DLV_NAK)) {
      retryInboxEntry(idx);
      return;
    }
  }
  showToast("No unconfirmed TX to retry");
}

// ---------- RF Suite Lifecycle & Non-Blocking Sweep Engine ----------
static void calcSubGhzSpan(float& outStart, float& outEnd) {
  const auto& r = REGIONS[g_regionIdx % REGION_COUNT];
  if (g_subSpanIdx == 0) {
    float span = r.freqEndMhz - r.freqStartMhz;
    if (span < 1.2f) {
      float mid = 0.5f * (r.freqStartMhz + r.freqEndMhz);
      outStart = clampRfFreq(mid - 1.0f);
      outEnd   = clampRfFreq(mid + 1.0f);
    } else {
      outStart = r.freqStartMhz;
      outEnd   = r.freqEndMhz;
    }
  } else if (g_subSpanIdx == 1) {
    float lo = min(PROFILES[0].freqMhz, PROFILES[1].freqMhz);
    float hi = max(PROFILES[0].freqMhz, PROFILES[1].freqMhz);
    float pad = max(1.0f, (hi - lo) * 0.35f);
    if ((hi - lo) > 20.0f) {
      outStart = clampRfFreq(PROFILES[0].freqMhz - 3.0f);
      outEnd   = clampRfFreq(PROFILES[0].freqMhz + 3.0f);
    } else {
      outStart = clampRfFreq(lo - pad);
      outEnd   = clampRfFreq(hi + pad);
    }
  } else {
    outStart = clampRfFreq(PROFILES[0].freqMhz - 1.2f);
    outEnd   = clampRfFreq(PROFILES[0].freqMhz + 1.2f);
  }
  if (outEnd <= outStart + 0.2f) outEnd = outStart + 1.0f;
}

// ---------- Sky-Spy Passive 2.4 GHz Promiscuous / Wi-Fi Recon & Geiger Foxhunt ----------
#if !defined(NEXUS_BOARD_P45)
static void skyWifiPromiscCb(void* buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT || !buf) return;
  const wifi_promiscuous_pkt_t* pkt = static_cast<const wifi_promiscuous_pkt_t*>(buf);
  int sigLen = pkt->rx_ctrl.sig_len;
  if (sigLen < 24) return;
  // Strip trailing 4-byte 802.11 FCS appended by ESP32 MAC hardware
  size_t frameLen = (sigLen > 28) ? size_t(sigLen - 4) : size_t(sigLen);
  skyspy::SkyParsedFrame parsed;
  if (!skyspy::parse80211MgmtFrame(pkt->payload, frameLen, int8_t(pkt->rx_ctrl.rssi),
                                   uint8_t(pkt->rx_ctrl.channel), parsed)) {
    return;
  }
  portENTER_CRITICAL(&g_skyMux);
  uint8_t slot = uint8_t((g_skyQHead + g_skyQCount) & 7u);
  g_skyQueue[slot] = parsed;
  if (g_skyQCount < 8u) g_skyQCount++;
  else g_skyQHead = uint8_t((g_skyQHead + 1u) & 7u);
  portEXIT_CRITICAL(&g_skyMux);
}
#endif

static void startSkySpyHardware() {
  if (g_skyActive) return;
#if !defined(NEXUS_BOARD_P45)
  if (g_hasSprite && ESP.getFreeHeap() < 76000u) {
    spr.deleteSprite();
    g_hasSprite = false;
    tft.fillScreen(C_BG);
  }
  g_sdrUsedWifi = true;
  portENTER_CRITICAL(&g_skyMux);
  g_skyQHead = 0;
  g_skyQCount = 0;
  portEXIT_CRITICAL(&g_skyMux);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_ps(WIFI_PS_NONE);
  wifi_promiscuous_filter_t filt{};
  filt.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
  esp_wifi_set_promiscuous_filter(&filt);
  esp_wifi_set_promiscuous_rx_cb(&skyWifiPromiscCb);
  esp_wifi_set_promiscuous(true);
  g_skyHopIdx = 0;
  g_skyCurCh = SKY_HOP_SEQ[0];
  esp_wifi_set_channel(g_skyCurCh, WIFI_SECOND_CHAN_NONE);
  g_lastSkyHopMs = millis();
#else
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.scanNetworks(true, true, true, 105);
  g_skyP4ScanRunning = true;
  g_skyCurCh = 6;
#endif
  g_skyActive = true;
}

static void stopSkySpyHardware() {
  if (!g_skyActive) return;
#if !defined(NEXUS_BOARD_P45)
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
#else
  WiFi.scanDelete();
  g_skyP4ScanRunning = false;
#endif
  WiFi.mode(WIFI_OFF);
  g_skyActive = false;
  g_skyChirpRem = 0;
#if defined(NEXUS_BOARD_L2)
  l2PcaWrite(L2_EXP_LED_USER, false);
#endif
}

static void emitSkySpyJson(const skyspy::SkyTrack& t) {
  if (!g_jsonSerial) return;
  char macStr[18];
  snprintf(macStr, sizeof(macStr), "%02x:%02x:%02x:%02x:%02x:%02x",
           unsigned(t.mac[0]), unsigned(t.mac[1]), unsigned(t.mac[2]),
           unsigned(t.mac[3]), unsigned(t.mac[4]), unsigned(t.mac[5]));
  int alt = (t.heightAglM > -900) ? int(t.heightAglM) : (t.altGeoM > -900 ? int(t.altGeoM) : 0);
  // Includes colonelpanichacks/Sky-Spy + Scout camera signature JSON keys for USB logging
  if (t.isCamera) {
    Serial.printf("{\"type\":\"cam_sig\",\"vendor\":\"%s\",\"conf\":\"%s\",\"reason\":\"%s\","
                  "\"mac\":\"%s\",\"rssi\":%d,\"ch\":%u,\"ssid\":\"%s\"}\n",
                  t.vendor, t.camConf >= skyspy::CAM_HIGH ? "high" : "med",
                  t.camReason, macStr, int(t.rssi), unsigned(t.channel), t.ssid);
    return;
  }
  Serial.printf("{\"type\":\"sky_spy\",\"rid\":%s,\"vendor\":\"%s\",\"mac\":\"%s\",\"rssi\":%d,"
                "\"drone_lat\":%.6f,\"drone_long\":%.6f,\"drone_altitude\":%d,"
                "\"pilot_lat\":%.6f,\"pilot_long\":%.6f,\"basic_id\":\"%s\"}\n",
                t.isRemoteId ? "true" : "false",
                t.vendor, macStr, int(t.rssi),
                t.hasPos ? (double(t.latE7) * 1e-7) : 0.0,
                t.hasPos ? (double(t.lonE7) * 1e-7) : 0.0,
                alt,
                t.hasPilotPos ? (double(t.pilotLatE7) * 1e-7) : 0.0,
                t.hasPilotPos ? (double(t.pilotLonE7) * 1e-7) : 0.0,
                t.uasId[0] ? t.uasId : t.ssid);
}

static void transmitSkySpyAlert() {
  size_t cnt = g_skyTable.count();
  if (cnt == 0) {
    showToast("No UAV / Remote ID track to report");
    return;
  }
  if (g_skySelIdx >= cnt) g_skySelIdx = 0;
  const skyspy::SkyTrack* sel = g_skyTable.byRecency(g_skySelIdx);
  if (!sel) return;
  char alertMsg[120];
  skyspy::formatSkyMeshAlert(*sel, alertMsg, sizeof(alertMsg));
  TxTarget alertTgt = (g_target == TGT_MC) ? TGT_MC : ((g_target == TGT_BOTH) ? TGT_BOTH : TGT_MT);
  sendCompose(alertTgt, alertMsg);
}

static void serviceFoxhuntGeiger() {
  uint32_t now = millis();
  g_foxhunt.tickTimeout(now);
  bool wasOn = g_foxhunt.geigerPulseOn;
  uint16_t hz = 0;
  if (g_foxhunt.pollGeigerTick(now, hz)) {
#if defined(NEXUS_BOARD_M9)
    m9Beep(hz, 18);
#elif defined(NEXUS_BOARD_L2)
    l2PcaWrite(L2_EXP_LED_USER, true);
#endif
    g_dirty = true;
  } else if (wasOn != g_foxhunt.geigerPulseOn) {
#if defined(NEXUS_BOARD_L2)
    l2PcaWrite(L2_EXP_LED_USER, false);
#endif
    g_dirty = true;
  }
}

static void stopRfSweepHardware(bool resumeMeshRx = true) {
  espsdr::stop();
  stopSkySpyHardware();
#if defined(NEXUS_BOARD_L2)
  l2PcaWrite(L2_EXP_LED_USER, false);
#endif
  g_foxhunt.geigerPulseOn = false;
  g_subRadioPrepped = false;
  g_subSweepCursor = 0;
  if (resumeMeshRx && g_radioReady) {
    g_tunedProfile = -1;
    enterListenMode();
  }
}

static void configureRfTab(rf::RfToolTab tab) {
  const bool keepMeshLoRaLive = (tab == rf::RF_TAB_FOXHUNT || tab == rf::RF_TAB_SKYSPY || tab == rf::RF_TAB_RADAR);
  stopRfSweepHardware(keepMeshLoRaLive);
  g_rfTab = tab;
  g_rfPaused = false;
  g_sdrUsbStream = false;
  g_sdrUsbFrames = 0;
  g_sdrSerialLen = 0;
  if (tab == rf::RF_TAB_SUBGHZ) {
    float f0 = 902.0f, f1 = 928.0f;
    calcSubGhzSpan(f0, f1);
    g_rfWf.reset(f0, f1, -124.0f, -44.0f);
  } else if (tab == rf::RF_TAB_SDR24) {
    if (nexus::phone::g_phone.active) nexus::phone::stopPhoneCompanion();
#if !defined(NEXUS_BOARD_P45)
    // On ESP32-S3 without PSRAM enabled, free the 150 KB full-screen sprite before
    // starting Wi-Fi / ESP-SDR so internal DRAM keeps >180 KB free and never starves.
    if (g_hasSprite && ESP.getFreeHeap() < 76000u) {
      spr.deleteSprite();
      g_hasSprite = false;
      tft.fillScreen(C_BG);
    }
#endif
    if (g_radioReady) radio.standby();
    g_sdrUsedWifi = true;
    if (espsdr::hasRawIqSdr()) {
      g_sdrStats = rf::SdrSignalStats{};
      g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
    } else {
      g_sdrStats = rf::SdrSignalStats{};
      g_rfWf.reset(2400.0f, 2485.0f, -114.0f, -28.0f);
    }
    espsdr::start();
  } else if (tab == rf::RF_TAB_SKYSPY) {
    if (nexus::phone::g_phone.active) nexus::phone::stopPhoneCompanion();
    startSkySpyHardware();
  }
  g_dirty = true;
}

static void openRfSuite(rf::RfToolTab tab = rf::RF_TAB_SUBGHZ) {
  g_screen = SCR_RF;
  configureRfTab(tab);
}

static void leaveRfSuite(Screen nextScr) {
  stopRfSweepHardware(false);
#if !defined(NEXUS_BOARD_P45)
  if (g_sdrUsedWifi && !g_hasSprite) {
    g_sdrUsedWifi = false;
    g_hasSprite = (spr.createSprite(320, 240) != nullptr);
    if (!g_hasSprite) {
      // Heap fragmented by ESP32-S3 Wi-Fi buffers: clean warm restart preserves .noinit Inbox
      tft.fillScreen(C_BG);
      tft.setFont(&fonts::DejaVu12);
      tft.setTextColor(C_SOFT);
      tft.drawCenterString("Resuming Dual-Mesh LoRa...", 160, 114);
      delay(120);
      ESP.restart();
    }
  }
#endif
  g_sdrUsedWifi = false;
  g_sdrUsbStream = false;
  g_screen = nextScr;
  if (g_radioReady && nextScr != SCR_OTA) {
    g_tunedProfile = -1;
    enterListenMode();
  }
  g_dirty = true;
}

static void startFoxhuntFromInbox(int inboxIdx) {
  if (inboxIdx < 0 || inboxIdx >= MAX_INBOX) return;
  const InboxEntry& e = g_inbox[inboxIdx];
  const char* who = (!e.isTx && e.sender[0]) ? e.sender : nullptr;
  g_foxhunt.reset(e.net, who);
  if (!e.isTx && e.rssi < 0.0f) {
    g_foxhunt.onPacket(e.net, who ? who : "NODE", 0, e.rssi, e.snr, millis());
  }
  openRfSuite(rf::RF_TAB_FOXHUNT);
  char msg[48];
  snprintf(msg, sizeof(msg), "Tracking %s", who ? who : (e.net == 0 ? "Meshtastic" : "MeshCore"));
  showToast(msg);
}

static void pingFoxhuntTarget() {
  uint8_t net = (g_foxhunt.targetNet == 1) ? 1 : 0;
  bool ok = transmitOn(net, "PING", 2600);
  showToast(ok ? "Foxhunt PING sent · listening..." : "PING TX failed");
  g_dirty = true;
}

static void serviceRfSuite() {
  if (g_rfPaused) return;
  if (g_rfTab == rf::RF_TAB_SUBGHZ) {
    if (!g_radioReady) return;
    if (!g_subRadioPrepped) {
      g_ackWaitNet = -1;
      g_dio1Irq = false;
      radio.standby();
      radio.setBandwidth(250.0f);
      radio.setSpreadingFactor(7);
      radio.setCodingRate(5);
      g_tunedProfile = -1;
      g_subRadioPrepped = true;
      g_subSweepCursor = 0;
    }
    // Sweep 19 bins per loop() slice (~4 ms) -> full 76-bin row every 4 passes with zero input lag
    static constexpr uint8_t SLICE_BINS = 19;
    for (uint8_t s = 0; s < SLICE_BINS && g_subSweepCursor < rf::SPEC_BINS; ++s, ++g_subSweepCursor) {
      float f = g_rfWf.binFreqMhz(g_subSweepCursor);
#if defined(NEXUS_BOARD_M9)
      radio.setFrequency(f, true);
      float r = radio.getRSSI(false, false);
#else
      radio.setFrequency(f);
      radio.startReceive();
      delayMicroseconds(210);
      float r = radio.getRSSI(false);
      radio.standby();
#endif
      if (r > -20.0f || r < -138.0f) r = -124.0f;
      g_subSweepBuf[g_subSweepCursor] = int8_t(constrain(int(lroundf(r)), -126, -25));
    }
    if (g_subSweepCursor >= rf::SPEC_BINS) {
      g_subSweepCursor = 0;
      g_rfWf.pushSweep(g_subSweepBuf);
      g_dirty = true;
    }
  } else if (g_rfTab == rf::RF_TAB_SDR24) {
    // Non-blocking USB serial control channel for nexus_iq_bridge.py / Space Observatory host
    while (Serial.available() > 0) {
      int ch = Serial.read();
      if (ch == '\r' || ch == '\n') {
        if (g_sdrSerialLen > 0) {
          g_sdrSerialBuf[g_sdrSerialLen] = '\0';
          if (strncmp(g_sdrSerialBuf, "TUNE ", 5) == 0 && espsdr::hasRawIqSdr()) {
            int f = atoi(g_sdrSerialBuf + 5);
            g_sdrCenterMhz = uint16_t(constrain(f, int(rf::SDR_S3_MIN_MHZ), int(rf::SDR_S3_MAX_MHZ)));
            g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
            g_dirty = true;
          } else if (strcmp(g_sdrSerialBuf, "START") == 0 && espsdr::hasRawIqSdr()) {
            g_sdrUsbStream = true;
            g_sdrUsbFrames = 0;
            g_dirty = true;
          } else if (strcmp(g_sdrSerialBuf, "STOP") == 0) {
            g_sdrUsbStream = false;
            g_dirty = true;
          } else if (strcmp(g_sdrSerialBuf, "INFO") == 0) {
            Serial.printf("{\"board\":\"%s\",\"fw\":\"%s\",\"raw_iq\":%s,\"min_mhz\":%u,\"max_mhz\":%u,"
                          "\"center_mhz\":%u,\"rate_ksps\":16000,\"iq_invert\":1,\"rx_only\":true,\"audits\":%lu}\n",
                          BOARD_NAME, FW_VER, espsdr::hasRawIqSdr() ? "true" : "false",
                          unsigned(espsdr::minTuneMhz()), unsigned(espsdr::maxTuneMhz()),
                          unsigned(g_sdrCenterMhz), (unsigned long)espsdr::rxOnlyAudits());
          }
          g_sdrSerialLen = 0;
        }
      } else if (ch >= 32 && ch < 127 && g_sdrSerialLen < sizeof(g_sdrSerialBuf) - 1) {
        g_sdrSerialBuf[g_sdrSerialLen++] = char(ch);
      }
    }
    uint32_t now = millis();
    uint32_t intervalMs = g_sdrUsbStream ? 35u : (espsdr::hasRawIqSdr() ? 65u : 120u);
    if ((now - g_lastSdrCaptureMs) >= intervalMs) {
      g_lastSdrCaptureMs = now;
      int8_t bins[rf::SPEC_BINS];
      if (g_sdrUsbStream && espsdr::hasRawIqSdr()) {
        bool doWf = ((g_sdrUsbFrames & 3u) == 0u);
        if (espsdr::streamIqSnapshotUsb(g_sdrCenterMhz, doWf ? bins : nullptr, doWf ? &g_sdrStats : nullptr)) {
          g_sdrUsbFrames++;
          if (doWf) {
            g_rfWf.pushSweep(bins);
            g_dirty = true;
          }
        }
      } else if (espsdr::captureSpectrum16MHz(g_sdrCenterMhz, bins, &g_sdrStats)) {
        g_rfWf.pushSweep(bins);
        g_dirty = true;
      }
    }
  } else if (g_rfTab == rf::RF_TAB_SKYSPY) {
    uint32_t now = millis();
    // Non-blocking 3-chirp Sky-Spy new-drone alert cadence
    if (g_skyChirpRem > 0 && now >= g_nextSkyChirpMs) {
      g_skyChirpRem--;
      g_nextSkyChirpMs = now + 135u;
#if defined(NEXUS_BOARD_M9)
      if (g_skyAudioAlerts) m9Beep(1180 + (2 - g_skyChirpRem) * 260, 55);
#elif defined(NEXUS_BOARD_L2)
      if (g_skyAudioAlerts) l2PcaWrite(L2_EXP_LED_USER, (g_skyChirpRem & 1) == 0);
#endif
    }
#if !defined(NEXUS_BOARD_P45)
    // Drain lock-protected promiscuous 802.11 OpenDroneID / UAV-OUI detection queue
    for (int drain = 0; drain < 8; ++drain) {
      skyspy::SkyParsedFrame ev;
      bool hasEv = false;
      portENTER_CRITICAL(&g_skyMux);
      if (g_skyQCount > 0) {
        ev = g_skyQueue[g_skyQHead];
        g_skyQHead = uint8_t((g_skyQHead + 1u) & 7u);
        g_skyQCount--;
        hasEv = true;
      }
      portEXIT_CRITICAL(&g_skyMux);
      if (!hasEv) break;
      bool isNew = g_skyTable.upsert(ev, now);
      const skyspy::SkyTrack* newest = g_skyTable.byRecency(0);
      if (newest) emitSkySpyJson(*newest);
      // Audible/LED alert on new UAV/RID or HIGH-confidence camera (medium camera OUIs log silently)
      bool alertWorthy = (!ev.isCamera) || (ev.camConf >= skyspy::CAM_HIGH);
      if (isNew && g_skyAudioAlerts && alertWorthy) {
        g_skyChirpRem = 3;
        g_nextSkyChirpMs = now;
      }
      g_dirty = true;
    }
    // Weighted 2.4 GHz channel hop (biases NAN/Beacon Ch 6 + Ch 1/11 while covering Ch 1..13)
    if ((now - g_lastSkyHopMs) >= 140u) {
      g_lastSkyHopMs = now;
      g_skyHopIdx = uint8_t((g_skyHopIdx + 1u) % sizeof(SKY_HOP_SEQ));
      g_skyCurCh = SKY_HOP_SEQ[g_skyHopIdx];
      esp_wifi_set_channel(g_skyCurCh, WIFI_SECOND_CHAN_NONE);
      if ((g_skyHopIdx & 3u) == 0u) g_dirty = true;
    }
#else
    int16_t st = WiFi.scanComplete();
    if (st >= 0) {
      for (int n = 0; n < st; ++n) {
        const uint8_t* bssid = WiFi.BSSID(n);
        String ssid = WiFi.SSID(n);
        const char* vOui  = skyspy::lookupUavOui(bssid);
        const char* vSsid = skyspy::lookupUavSsid(ssid.c_str());
        const char* vend  = vOui ? vOui : vSsid;
        skyspy::CamMatch cm = (!vend && bssid) ? skyspy::classifyCamera(ssid.c_str(), nullptr, bssid)
                                               : skyspy::CamMatch{};
        if ((vend || cm.conf != skyspy::CAM_NONE) && bssid) {
          skyspy::SkyParsedFrame f{};
          if (vend) {
            f.isOuiMatch = true;
            f.isRemoteId = (strcmp(vend, "RemoteID") == 0 || strcmp(vend, "ASTM-RID") == 0);
            strncpy(f.vendor, vend, sizeof(f.vendor) - 1);
          } else {
            f.isCamera = true;
            f.camConf  = uint8_t(cm.conf);
            if (cm.vendor) strncpy(f.vendor, cm.vendor, sizeof(f.vendor) - 1);
            if (cm.reason) strncpy(f.camReason, cm.reason, sizeof(f.camReason) - 1);
          }
          memcpy(f.mac, bssid, 6);
          f.rssi    = int8_t(constrain(int(WiFi.RSSI(n)), -127, -10));
          f.channel = uint8_t(constrain(int(WiFi.channel(n)), 1, 14));
          strncpy(f.ssid, ssid.c_str(), sizeof(f.ssid) - 1);
          bool isNew = g_skyTable.upsert(f, now);
          const skyspy::SkyTrack* newest = g_skyTable.byRecency(0);
          if (newest && isNew) emitSkySpyJson(*newest);
        }
      }
      WiFi.scanDelete();
      WiFi.scanNetworks(true, true, true, 105);
      g_dirty = true;
    } else if (st == WIFI_SCAN_FAILED) {
      WiFi.scanNetworks(true, true, true, 105);
    }
#endif
  }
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
  g_lastRxActivityMs = nowMs;

  const uint8_t net = (prof == 1) ? 1 : 0;
  const uint8_t rxMtPreset = (prof == 2) ? g_mt2PresetIdx : g_mtPresetIdx;
  g_rxCount[net]++;
  g_lastRssi[net] = rssi;
  g_lastSnr[net] = snr;
  g_hasRf[net] = true;

  emitJsonRx(prof, buf, len, rssi, snr);

  if (net == 0) {
    // Try active MT channel first, then remaining 3 saved MT slots, then official
    // Meshtastic 2.8 setDefaultPresetCryptoForHash fallback (LongTurbo / LongFast default PSK)
    MtDecoded mt;
    bool parsed = false;
    uint8_t matchedSlot = g_mtChIdx;
    const char* matchedCh = g_mtCh[g_mtChIdx].name;
    uint8_t matchedPsk[32] = {0};
    uint8_t matchedPskLen = 16;
    memcpy(matchedPsk, MT_DEFAULT_PSK, 16);
    for (int step = 0; step < MAX_CH; ++step) {
      uint8_t slot = uint8_t((g_mtChIdx + step) % MAX_CH);
      uint8_t psk[32];
      uint8_t pskLen = mtSlotPsk(slot, psk);
      MtDecoded cand;
      if (mtDecodeFrame(buf, len, cand, psk, g_mtCh[slot].name, pskLen)) {
        if (!parsed) { mt = cand; parsed = true; }
        if (cand.decrypted) {
          mt = cand;
          matchedSlot = slot;
          matchedCh = g_mtCh[slot].name;
          memcpy(matchedPsk, psk, pskLen);
          matchedPskLen = pskLen;
          break;
        }
      }
    }
    if (!mt.decrypted) {
      const char* presetFallback[3] = {
        MT_PRESETS[rxMtPreset % MT_PRESET_COUNT].name,
        "LongTurbo",
        "LongFast"
      };
      for (int k = 0; k < 3; ++k) {
        MtDecoded cand;
        if (mtDecodeFrame(buf, len, cand, MT_DEFAULT_PSK, presetFallback[k], 16)) {
          if (!parsed) { mt = cand; parsed = true; }
          if (cand.decrypted) {
            mt = cand;
            matchedSlot = 0;
            matchedCh = presetFallback[k];
            memcpy(matchedPsk, MT_DEFAULT_PSK, 16);
            matchedPskLen = 16;
            break;
          }
        }
      }
    }
    if (parsed) {
      const uint32_t nowSec = nowMs / 1000u;
      // Learn NODEINFO_APP (portnum=4) callsigns/keys & POSITION_APP (portnum=3) GPS into NodeDB
      if (mt.decrypted && mt.src != g_nodeId) {
        if (mt.portnum == 4 && (mt.userLong[0] || mt.userShort[0] || mt.hasPubKey)) {
          g_nodeDb.upsertMtUser(mt.src, mt.userShort, mt.userLong, mt.userRole,
                                mt.hasPubKey, mt.pubKey, rssi, snr, mt.hops, nowSec);
        } else if (mt.portnum == 3 && mt.hasPos) {
          g_nodeDb.upsertMtPosition(mt.src, mt.latE7, mt.lonE7, mt.altM, rssi, snr, mt.hops, nowSec);
        }
      }

      // Auto-ACK unicast frames addressed to our NodeId (meshy [AUD-05]/[SEC-08] rules)
      // Note: duplicates ARE re-ACKed on purpose if sender missed our first ACK!
      bool needAutoAck = mtShouldAutoAck(mt, g_nodeId);
      bool needNodeInfoReply = (mt.decrypted && mt.portnum == 4 && mt.wantResponse &&
                                mt.dest == g_nodeId && mt.src != g_nodeId);

      // Explicit Meshtastic ROUTING_APP ACK/NAK (portnum 5)
      if (mt.decrypted && mt.portnum == 5 && mt.requestId != 0) {
        uint8_t reps = 0;
        bool isAck = (mt.routingErr == 0);
        if (recordTxDelivery(0, mt.requestId, 0, nullptr, isAck ? DLV_ACKED : DLV_NAK, mt.hops, mt.routingErr, rssi, snr, reps)) {
          pushLog(0, false, false, isAck ? "ACK" : "NAK", uint16_t(len), rssi, snr);
          char tmsg[48];
          if (isAck) snprintf(tmsg, sizeof(tmsg), "MT ACK confirmed! (%.0fdBm)", rssi);
          else snprintf(tmsg, sizeof(tmsg), "MT NAK error %ld", (long)mt.routingErr);
          showToast(tmsg);
#if defined(NEXUS_BOARD_M9)
          if (isAck) { m9Beep(1318, 35); delay(15); m9Beep(1760, 45); }
#endif
          if (isAck && g_ackWaitNet == 0) { g_ackWaitNet = -1; enterListenMode(); }
          g_dirty = true;
          return;
        }
      }

      uint8_t reps = 0;
      bool isEcho = (mt.src == g_nodeId) &&
                    recordTxDelivery(0, mt.pktId, 0, nullptr, DLV_ECHO, mt.hops, 0, rssi, snr, reps);
      if (!isEcho) {
        char mtWho[28];
        g_nodeDb.formatMtSender(mt.src, mtWho, sizeof(mtWho));
        char rawHexId[16];
        snprintf(rawHexId, sizeof(rawHexId), "!%08lx", (unsigned long)mt.src);
        // Match Foxhunt whether locked to "Callsign (!d9f7)" or raw "!1d77d9f7"
        bool hit = g_foxhunt.onPacket(0, mtWho, mt.hops, rssi, snr, nowMs);
        if (!hit && strcmp(mtWho, rawHexId) != 0 && g_foxhunt.targetSender[0] != '\0' &&
            strstr(g_foxhunt.targetSender, rawHexId + 5) != nullptr) {
          hit = g_foxhunt.onPacket(0, g_foxhunt.targetSender, mt.hops, rssi, snr, nowMs);
        }
        if (hit) {
          g_foxhunt.lastGeigerMs = 0; // trigger immediate Geiger cadence update on fresh packet
        }
      }
      bool dup = isEcho || seenBefore(0, mt.pktId, nowMs);
      const char* kind = mt.decrypted
        ? (mt.portnum == 1 ? (prof == 2 ? "TXT28" : "TEXT")
                           : (mt.portnum == 3 ? "POS" : (mt.portnum == 4 ? "NODE" : (mt.portnum == 5 ? "ACK" : (mt.portnum == 70 ? "TRACE" : "DATA")))))
        : "ENC";
      pushLog(0, false, dup, isEcho ? "ECHO" : kind, uint16_t(len), rssi, snr);

      if (isEcho) {
        char tmsg[48];
        snprintf(tmsg, sizeof(tmsg), "MT echo x%u confirmed! (%.0fdBm)", unsigned(reps), rssi);
        showToast(tmsg);
#if defined(NEXUS_BOARD_M9)
        if (reps == 1) { m9Beep(1318, 30); delay(15); m9Beep(1760, 40); }
#endif
      } else if (mt.decrypted && mt.portnum == 70 && !dup &&
                 (mt.dest == g_nodeId || (g_lastTraceId && mt.requestId == g_lastTraceId))) {
        char sender[28];
        g_nodeDb.formatMtSender(mt.src, sender, sizeof(sender));
        char traceTxt[160];
        size_t pos = 0;
        pos += snprintf(traceTxt + pos, sizeof(traceTxt) - pos, "[TRACE] %s: ", sender);
        if (mt.traceFwdCount == 0 && mt.hops == 0) {
          pos += snprintf(traceTxt + pos, sizeof(traceTxt) - pos, "Direct (0h) SNR %+.1fdB", snr);
        } else {
          pos += snprintf(traceTxt + pos, sizeof(traceTxt) - pos, "%uh ", unsigned(mt.hops));
          for (uint8_t i = 0; i < mt.traceFwdCount && pos + 14 < sizeof(traceTxt); ++i) {
            pos += snprintf(traceTxt + pos, sizeof(traceTxt) - pos, "%s!%04lx",
                            i ? "->" : "via ", (unsigned long)(mt.traceFwd[i] & 0xFFFFu));
          }
          if (mt.traceBackCount > 0 && pos + 16 < sizeof(traceTxt)) {
            pos += snprintf(traceTxt + pos, sizeof(traceTxt) - pos, " | ret:");
            for (uint8_t i = 0; i < mt.traceBackCount && pos + 10 < sizeof(traceTxt); ++i) {
              pos += snprintf(traceTxt + pos, sizeof(traceTxt) - pos, "%s!%04lx",
                              i ? "->" : " ", (unsigned long)(mt.traceBack[i] & 0xFFFFu));
            }
          }
        }
        if (g_lastTraceId && mt.requestId == g_lastTraceId) {
          uint32_t rtt = nowMs - g_lastTraceMs;
          if (pos + 16 < sizeof(traceTxt)) snprintf(traceTxt + pos, sizeof(traceTxt) - pos, " (RTT %lums)", (unsigned long)rtt);
          g_lastTraceId = 0;
          if (g_ackWaitNet == 0) { g_ackWaitNet = -1; enterListenMode(); }
        }
        char rInfo[24];
        if (mt.hops == 0) snprintf(rInfo, sizeof(rInfo), "Direct");
        else if (mt.relayNode) snprintf(rInfo, sizeof(rInfo), "via 0x%02X", unsigned(mt.relayNode));
        else snprintf(rInfo, sizeof(rInfo), "%u hops", unsigned(mt.hops));
        pushInbox(0, false, mt.pktId, 0, matchedSlot, matchedCh, sender, traceTxt, rssi, snr, rxMtPreset, mt.hops, mt.src, rInfo);
        showToast("Traceroute reply received!");
#if defined(NEXUS_BOARD_M9)
        m9Beep(1568, 35); delay(15); m9Beep(2093, 45);
#endif
      } else if (mt.decrypted && mt.portnum == 1 && mt.text[0] && !dup) {
        char sender[28];
        g_nodeDb.formatMtSender(mt.src, sender, sizeof(sender));
        char rInfo[24];
        if (mt.hops == 0) snprintf(rInfo, sizeof(rInfo), "Direct");
        else if (mt.relayNode) snprintf(rInfo, sizeof(rInfo), "via 0x%02X", unsigned(mt.relayNode));
        else snprintf(rInfo, sizeof(rInfo), "%u hops", unsigned(mt.hops));
        pushInbox(0, false, mt.pktId, 0, matchedSlot, matchedCh, sender, mt.text, rssi, snr, rxMtPreset, mt.hops, mt.src, rInfo);
        // Strict channel & DM isolation + loop-prefix guard + SNR-weighted backoff
        bool isLoopSafe = (strstr(mt.text, "[NEXUS ") == nullptr &&
                           strstr(mt.text, "[SKY]") == nullptr &&
                           strstr(mt.text, "[CAM-") == nullptr &&
                           strstr(mt.text, "[TRACE]") == nullptr);
        if (g_relayEnabled && mt.isBroadcast && matchedSlot == g_mtChIdx &&
            isLoopSafe && (nowMs - g_lastRelayMs) >= 5000u) {
          uint32_t snrJitter = uint32_t(constrain(int(180 + int(snr * 12.0f)), 100, 360));
          delay(snrJitter);
          char fwd[124];
          snprintf(fwd, sizeof(fwd), "[NEXUS MT] %s: %s", sender, mt.text);
          g_lastRelayMs = millis();
          transmitOn(1, fwd, 1800);
        }
      }
      if (needAutoAck) {
        sendMtAutoAck(prof, mt, matchedPsk, matchedPskLen, matchedCh);
      }
      if (needNodeInfoReply && !dup) {
        broadcastMtNodeInfo(prof, mt.src, true);
      }
    } else {
      pushLog(0, false, false, "RAW", uint16_t(len), rssi, snr);
    }
    // Check for Meshtastic 2.5+/2.8 PKI Direct Message (channel byte 0x00, addressed to g_nodeId)
    if (g_dmId.mtReady && len > 16 + nexus::dm::MT_PKI_OVERHEAD && buf[13] == 0x00) {
      uint32_t toId = LoraCrypto::rd32le(buf + 0);
      uint32_t fromId = LoraCrypto::rd32le(buf + 4);
      uint32_t dmPktId = LoraCrypto::rd32le(buf + 8);
      if (toId == g_nodeId && fromId != g_nodeId && !seenBefore(0, dmPktId ^ 0x504B4900u, nowMs)) {
        const NodeEntry* peer = g_nodeDb.findMt(fromId);
        if (peer && peer->hasPubKey) {
          char dmTxt[164];
          uint32_t dmPort = 0;
          if (nexus::dm::mtDecodePkiDm(g_dmId, peer->pubKey, buf, len, dmTxt, sizeof(dmTxt), dmPort)) {
            char sender[28];
            g_nodeDb.formatMtSender(fromId, sender, sizeof(sender));
            pushLog(0, false, false, "DM", uint16_t(len), rssi, snr);
            pushInbox(0, false, dmPktId, 0, 0, "DM", sender, dmTxt, rssi, snr, rxMtPreset, 0, fromId, "PKI DM");
            showToast("Encrypted MT DM received!");
            // Send Meshtastic Routing ACK on active primary channel
            uint8_t ackBuf[64], psk[32];
            uint8_t pskLen = mtSlotPsk(g_mtChIdx, psk);
            uint8_t chHash = mtChannelHash(g_mtCh[g_mtChIdx].name, psk, pskLen);
            size_t alen = nexus::dm::mtEncodeRoutingAck(g_nodeId, fromId, dmPktId, nextMtPacketId(),
                                                        g_mtHopLimit, chHash, psk, pskLen, ackBuf, sizeof(ackBuf));
            if (alen > 0) transmitRawOn(0, ackBuf, alen, 0);
          }
        }
      }
    }
  } else {
    // Try active MC channel first, then remaining 3 saved MC slots
    McDecoded mc;
    bool parsed = false;
    uint8_t matchedSlot = g_mcChIdx;
    const char* matchedCh = g_mcCh[g_mcChIdx].name;
    for (int step = 0; step < MAX_CH; ++step) {
      uint8_t slot = uint8_t((g_mcChIdx + step) % MAX_CH);
      McDecoded cand;
      if (mcDecodeFrame(buf, len, cand, g_mcCh[slot].psk)) {
        if (!parsed) { mc = cand; parsed = true; }
        if (cand.decrypted) { mc = cand; matchedSlot = slot; matchedCh = g_mcCh[slot].name; break; }
      }
    }
    if (parsed) {
      // Compute MeshCore payload offset after 2-byte header + path bytes
      uint8_t mcPathLenByte = (len >= 2) ? buf[1] : 0;
      uint8_t mcHopSize = uint8_t((mcPathLenByte >> 6) + 1);
      uint8_t mcHopCnt  = uint8_t(mcPathLenByte & 0x3F);
      size_t  mcPayOff  = 2u + size_t(mcHopSize) * size_t(mcHopCnt);
      if (mc.payloadType == 4 && mc.decrypted && (mc.sender[0] || mc.hasPos || mc.pubkeyPrefix != 0)) {
        const uint8_t* pub32 = (mcPayOff + 32 <= len) ? (buf + mcPayOff) : nullptr;
        g_nodeDb.upsertMcAdvert(mc.sender[0] ? mc.sender : "MC-ADV", mc.advertType, mc.pubkeyPrefix,
                                mc.hasPos, mc.latE7, mc.lonE7, rssi, snr, mc.hops, nowMs / 1000u, pub32);
      } else if (mc.payloadType == 2 && g_dmId.mcReady && mcPayOff + 20 <= len) {
        // Incoming MeshCore Encrypted Direct Message (PAYLOAD_TYPE_TXT_MSG = 0x02)
        const uint8_t* pay = buf + mcPayOff;
        size_t payLen = len - mcPayOff;
        if (pay[0] == g_dmId.mcPub[0]) {
          uint32_t dk = fnv1a(pay, payLen);
          if (!seenBefore(1, dk ^ 0x4D43444Du, nowMs)) {
            for (size_t i = 0; i < g_nodeDb.capacity(); ++i) {
              const NodeEntry* peer = g_nodeDb.at(i);
              if (!peer || peer->net != 1 || !peer->hasPubKey || peer->pubKey[0] != pay[1]) continue;
              char dmTxt[164];
              uint8_t ack4[4];
              if (nexus::dm::mcDecodeDirectText(g_dmId, peer->pubKey, pay, payLen, dmTxt, sizeof(dmTxt), ack4)) {
                const char* who = peer->longName[0] ? peer->longName : "MC-Peer";
                pushLog(1, false, false, "DM", uint16_t(len), rssi, snr);
                pushInbox(1, false, 0, millis() / 1000u, 0, "DM", who, dmTxt, rssi, snr, 0xFF, mc.hops, peer->id, "E2E DM");
                showToast("Encrypted MC DM received!");
                uint8_t ackBuf[12];
                size_t alen = nexus::dm::mcEncodeAck(ack4, ackBuf, sizeof(ackBuf));
                if (alen > 0) transmitRawOn(1, ackBuf, alen, 0);
                break;
              }
            }
          }
        }
      }
      uint8_t reps = 0;
      bool isEcho = (mc.decrypted && mc.hops >= 1 && strcmp(mc.sender, g_callsign) == 0) &&
                    recordTxDelivery(1, 0, mc.timestamp, mc.text, DLV_ECHO, mc.hops, 0, rssi, snr, reps);
      if (!isEcho && (!mc.decrypted || strcmp(mc.sender, g_callsign) != 0)) {
        const char* mcWho = (mc.decrypted && mc.sender[0]) ? mc.sender : "MC-RAW";
        if (g_foxhunt.onPacket(1, mcWho, mc.hops, rssi, snr, nowMs)) {
#if defined(NEXUS_BOARD_M9)
          if (g_screen == SCR_RF && g_rfTab == rf::RF_TAB_FOXHUNT && g_foxhunt.soundClicks) {
            int pct = rf::loraRssiToPct(g_foxhunt.fastRssi);
            m9Beep(uint16_t(650 + pct * 15), 22);
          }
#endif
        }
      }
      uint32_t dk = fnv1a(buf + 2, len > 2 ? len - 2 : len);
      bool dup = isEcho || seenBefore(1, dk, nowMs);
      const char* kind = mc.payloadType == 5 ? "GRP" :
                         (mc.payloadType == 4 ? "ADV" :
                         (mc.payloadType == 2 ? "DM" :
                         (mc.payloadType == 3 ? "ACK" : "PKT")));
      pushLog(1, false, dup, isEcho ? "ECHO" : kind, uint16_t(len), rssi, snr);

      if (isEcho) {
        char tmsg[52];
        snprintf(tmsg, sizeof(tmsg), "MC heard x%u (%uh %.0fdBm)!", unsigned(reps), unsigned(mc.hops), rssi);
        showToast(tmsg);
#if defined(NEXUS_BOARD_M9)
        if (reps == 1) { m9Beep(1568, 30); delay(15); m9Beep(2093, 40); }
#endif
      } else if (mc.decrypted && mc.text[0] && !dup && strcmp(mc.sender, g_callsign) != 0) {
        const char* who = mc.sender[0] ? mc.sender : "MeshCore";
        char rInfo[24];
        if (mc.hops == 0) {
          snprintf(rInfo, sizeof(rInfo), "Direct");
        } else if (mc.hopPathCount > 0) {
          size_t rp = 0;
          for (uint8_t h = 0; h < mc.hopPathCount && rp + 5 < sizeof(rInfo); ++h) {
            rp += snprintf(rInfo + rp, sizeof(rInfo) - rp, "%s%02X", h ? "->" : "", unsigned(mc.hopPath[h]));
          }
        } else {
          snprintf(rInfo, sizeof(rInfo), "%u hops", unsigned(mc.hops));
        }
        pushInbox(1, false, 0, mc.timestamp, matchedSlot, matchedCh, who, mc.text, rssi, snr, 0xFF, mc.hops, 0, rInfo);
        // Strict channel isolation + loop-prefix guard + SNR-weighted backoff
        bool isLoopSafe = (strstr(mc.text, "[NEXUS ") == nullptr &&
                           strstr(mc.text, "[SKY]") == nullptr &&
                           strstr(mc.text, "[CAM-") == nullptr &&
                           strstr(mc.text, "[TRACE]") == nullptr);
        if (g_relayEnabled && mc.payloadType == 5 && matchedSlot == g_mcChIdx &&
            isLoopSafe && (nowMs - g_lastRelayMs) >= 5000u) {
          uint32_t snrJitter = uint32_t(constrain(int(180 + int(snr * 12.0f)), 100, 360));
          delay(snrJitter);
          char fwd[124];
          snprintf(fwd, sizeof(fwd), "[NEXUS MC] %s: %s", who, mc.text);
          g_lastRelayMs = millis();
          transmitOn(0, fwd, 1800);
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

#if !defined(NEXUS_BOARD_M9) && !defined(NEXUS_BOARD_X2)
  // SX1262 Periodic AGC / RX Watchdog (adapted from marcho78/offgrid-os):
  // If idle in listen mode with zero RX activity for 90s, refresh standby + RX patches to prevent AGC wedge.
  uint32_t nowMs = millis();
  if (g_lastRxActivityMs == 0) g_lastRxActivityMs = nowMs;
  if (g_ackWaitNet < 0 && !g_dio1Irq && g_edf.state() != EdfState::Lock &&
      (nowMs - g_lastRxActivityMs) >= 90000u) {
    g_lastRxActivityMs = nowMs;
    radio.standby();
    applyRadioRxPatches();
    g_tunedProfile = -1;
    enterListenMode();
  }
#endif

  // Post-TX confirmation listen window: hold single radio on TX net to catch immediate ACKs/echoes
  if (g_ackWaitNet >= 0) {
    if (int32_t(millis() - g_ackWaitUntilMs) >= 0) {
      g_ackWaitNet = -1;
      enterListenMode();
      g_dirty = true;
      return;
    }
    if (g_dio1Irq) {
      g_dio1Irq = false;
      uint8_t prof = uint8_t(g_ackWaitNet);
      handleReceivedPacket(prof);
      if (g_ackWaitNet >= 0) startFixedRx(prof);
    }
    return;
  }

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
      uint32_t irq = radio.getIrqFlags();
#if defined(NEXUS_BOARD_M9)
      bool detected = (irq & RADIOLIB_LR11X0_IRQ_CAD_DETECTED) != 0;
#elif defined(NEXUS_BOARD_X2)
      bool detected = (irq & RADIOLIB_LR2021_IRQ_CAD_DETECTED) != 0;
#else
      bool detected = (irq & RADIOLIB_SX126X_IRQ_CAD_DETECTED) != 0;
#endif
      EdfAction act = g_edf.onCadDone(detected, nowUs);
      if (!detected) {
        executeEdfAction(act);
        return;
      }
      // Chip already auto-transitioned from CAD -> RX in silicon (CAD_GOTO_RX / CAD_EXIT_MODE_RX).
      // Clear ONLY the latched CAD bits so DIO1 releases cleanly without touching PREAMBLE/HEADER/RX_DONE.
#if defined(NEXUS_BOARD_M9)
      radio.clearIrqFlags(RADIOLIB_LR11X0_IRQ_CAD_DONE | RADIOLIB_LR11X0_IRQ_CAD_DETECTED);
#elif defined(NEXUS_BOARD_X2)
      radio.clearIrqFlags(RADIOLIB_LR2021_IRQ_CAD_DONE | RADIOLIB_LR2021_IRQ_CAD_DETECTED);
      if (g_x2CadFallback) {
        radio.startReceive();
      }
#else
      radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_CAD_DONE | RADIOLIB_SX126X_IRQ_CAD_DETECTED);
#endif
      // Fall straight through into EdfState::Lock to service any already-latched PREAMBLE/HEADER/RX_DONE
    }
  }
  if (g_edf.state() == EdfState::Lock) {
    // Poll hardware IRQ flags directly while locked so PREAMBLE_DETECTED and
    // HEADER_VALID are never missed and are cleared immediately for DIO1 edges.
    g_dio1Irq = false;
    uint32_t irq = radio.getIrqFlags();
#if defined(NEXUS_BOARD_M9)
    if (irq & RADIOLIB_LR11X0_IRQ_PREAMBLE_DETECTED) {
      g_edf.onPreamble(nowUs);
      radio.clearIrqFlags(RADIOLIB_LR11X0_IRQ_PREAMBLE_DETECTED);
    }
    if (irq & RADIOLIB_LR11X0_IRQ_SYNC_WORD_HEADER_VALID) {
      g_edf.onHeader(nowUs);
      radio.clearIrqFlags(RADIOLIB_LR11X0_IRQ_SYNC_WORD_HEADER_VALID);
    }
    if (irq & (RADIOLIB_LR11X0_IRQ_RX_DONE | RADIOLIB_LR11X0_IRQ_CRC_ERR)) {
      uint8_t prof = g_edf.activeProfile();
      bool ok = (irq & RADIOLIB_LR11X0_IRQ_RX_DONE) && !(irq & RADIOLIB_LR11X0_IRQ_CRC_ERR);
      if (ok) { handleReceivedPacket(prof); m9Beep(prof == 1 ? 1568 : 1046, 35); }
      else { radio.clearIrqFlags(RADIOLIB_LR11X0_IRQ_RX_DONE | RADIOLIB_LR11X0_IRQ_CRC_ERR); }
      EdfAction nextAct = g_edf.onRxDone(ok, micros());
      if (g_ackWaitNet < 0) executeEdfAction(nextAct);
      return;
    }
    if (irq & (RADIOLIB_LR11X0_IRQ_HEADER_ERR | RADIOLIB_LR11X0_IRQ_TIMEOUT)) {
      radio.clearIrqFlags(RADIOLIB_LR11X0_IRQ_HEADER_ERR | RADIOLIB_LR11X0_IRQ_TIMEOUT);
      executeEdfAction(g_edf.onRxDone(false, micros()));
      return;
    }
#elif defined(NEXUS_BOARD_X2)
    if (irq & RADIOLIB_LR2021_IRQ_PREAMBLE_DETECTED) {
      g_edf.onPreamble(nowUs);
      radio.clearIrqFlags(RADIOLIB_LR2021_IRQ_PREAMBLE_DETECTED);
    }
    if (irq & RADIOLIB_LR2021_IRQ_LORA_HEADER_VALID) {
      g_edf.onHeader(nowUs);
      // Do NOT clear LORA_HEADER_VALID here: LR2021::readData() checks that this bit is still
      // set on RX_DONE (otherwise it returns RADIOLIB_ERR_LORA_HEADER_DAMAGED) and clears it itself.
    }
    if (irq & (RADIOLIB_LR2021_IRQ_RX_DONE | RADIOLIB_LR2021_IRQ_CRC_ERROR)) {
      uint8_t prof = g_edf.activeProfile();
      bool ok = (irq & RADIOLIB_LR2021_IRQ_RX_DONE) && !(irq & RADIOLIB_LR2021_IRQ_CRC_ERROR);
      if (ok) { handleReceivedPacket(prof); }
      else { radio.clearIrqFlags(RADIOLIB_LR2021_IRQ_RX_DONE | RADIOLIB_LR2021_IRQ_CRC_ERROR); }
      EdfAction nextAct = g_edf.onRxDone(ok, micros());
      if (g_ackWaitNet < 0) executeEdfAction(nextAct);
      return;
    }
    if (irq & (RADIOLIB_LR2021_IRQ_LORA_HDR_CRC_ERROR | RADIOLIB_LR2021_IRQ_TIMEOUT)) {
      radio.clearIrqFlags(RADIOLIB_LR2021_IRQ_LORA_HDR_CRC_ERROR | RADIOLIB_LR2021_IRQ_TIMEOUT);
      executeEdfAction(g_edf.onRxDone(false, micros()));
      return;
    }
#else
    if (irq & RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED) {
      g_edf.onPreamble(nowUs);
      radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED);
    }
    if (irq & RADIOLIB_SX126X_IRQ_HEADER_VALID) {
      g_edf.onHeader(nowUs);
      radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_HEADER_VALID);
    }
    if (irq & (RADIOLIB_SX126X_IRQ_RX_DONE | RADIOLIB_SX126X_IRQ_CRC_ERR)) {
      uint8_t prof = g_edf.activeProfile();
      bool ok = (irq & RADIOLIB_SX126X_IRQ_RX_DONE) && !(irq & RADIOLIB_SX126X_IRQ_CRC_ERR);
      if (ok) handleReceivedPacket(prof);
      else radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_RX_DONE | RADIOLIB_SX126X_IRQ_CRC_ERR);
      EdfAction nextAct = g_edf.onRxDone(ok, micros());
      if (g_ackWaitNet < 0) executeEdfAction(nextAct);
      return;
    }
    if (irq & (RADIOLIB_SX126X_IRQ_HEADER_ERR | RADIOLIB_SX126X_IRQ_TIMEOUT)) {
      radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_HEADER_ERR | RADIOLIB_SX126X_IRQ_TIMEOUT);
      executeEdfAction(g_edf.onRxDone(false, micros()));
      return;
    }
#endif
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

// Exact port of the Web UI Anubis Darkwatch intro splash (#nxIntro):
// Radial crimson glow, 5-branch symmetric circuit traces + traveling pulses,
// dual counter-rotating radar rings, laser-scanned Jackal emblem, MESH NEXUS wordmark,
// ANUBIS DARKWATCH flanked by crimson rules, and segmented crimson progress track.
template <typename GFX>
static void drawSplashFrame(GFX& g, float t, const char* statusText) {
  // 1. Radial obsidian-to-crimson background glow centered behind the seal (160, 88)
  g.fillScreen(0x0000);
  const int cx = 160, cy = 88;
  for (int r = 138; r >= 22; r -= 10) {
    float k = 1.0f - (float(r - 22) / 116.0f);
    k = k * k;
    uint8_t cr = uint8_t(4 + 49 * k);
    uint8_t cg = uint8_t(3 + 4 * k);
    uint8_t cb = uint8_t(6 + 11 * k);
    g.fillEllipse(cx, cy, r + 32, r, g.color565(cr, cg, cb));
  }

  // 2. Top-left / top-right .edge chrome (#ff3049 bar + #d88891 rose-silver)
  uint16_t edgeCol = g.color565(216, 136, 145);
  uint16_t hotRed  = g.color565(255, 52, 70);
  uint16_t wireCol = g.color565(146, 16, 41);
  uint16_t pulseCol= g.color565(255, 68, 89);
  g.fillRect(10, 7, 3, 11, hotRed);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(edgeCol);
  g.drawString("NEXUS GO", 18, 8);
  g.drawRightString("V0.8.46", 310, 8);

  // 3. 5-branch symmetric circuit traces (#921029) + traveling crimson pulse (#ff4459)
  struct Seg { int x0, y0, x1, y1; };
  // Left-side 5 traces (mirrored on right across x = 160)
  static constexpr Seg WIRES[5][3] = {
    { {0, 38, 42, 38}, {42, 38, 60, 56}, {60, 56, 116, 56} },
    { {0, 56, 26, 56}, {26, 56, 48, 76}, {48, 76, 112, 76} },
    { {0, 88, 56, 88}, {56, 88, 88, 88}, {88, 88, 112, 88} },
    { {0, 120, 26, 120}, {26, 120, 48, 100}, {48, 100, 112, 100} },
    { {0, 138, 42, 138}, {42, 138, 60, 120}, {60, 120, 116, 120} },
  };
  float phase = fmodf(t * 1.15f, 1.0f);
  for (int w = 0; w < 5; ++w) {
    for (int s = 0; s < 3; ++s) {
      const auto& sg = WIRES[w][s];
      g.drawLine(sg.x0, sg.y0, sg.x1, sg.y1, wireCol);
      g.drawLine(319 - sg.x0, sg.y0, 319 - sg.x1, sg.y1, wireCol);
    }
    // Traveling pulse dot along this trace (left & right mirrored)
    float p = fmodf(phase + w * 0.17f, 1.0f) * 3.0f;
    int si = min(2, int(p));
    float sf = p - float(si);
    const auto& ps = WIRES[w][si];
    int px = ps.x0 + int((ps.x1 - ps.x0) * sf);
    int py = ps.y0 + int((ps.y1 - ps.y0) * sf);
    g.fillCircle(px, py, 2, pulseCol);
    g.fillCircle(319 - px, py, 2, pulseCol);
  }

  // 4. Dual concentric spinning rings around the seal (.seal:before & .seal:after)
  // Outer dotted tick ring (r = 58, slow clockwise)
  uint16_t ringDim = g.color565(180, 32, 52);
  g.drawCircle(cx, cy, 58, g.color565(92, 16, 28));
  float aOut = t * 0.55f;
  for (int i = 0; i < 36; ++i) {
    float a = aOut + i * (6.283185f / 36.0f);
    int x0 = cx + int(cosf(a) * 55.0f);
    int y0 = cy + int(sinf(a) * 55.0f);
    int x1 = cx + int(cosf(a) * 58.0f);
    int y1 = cy + int(sinf(a) * 58.0f);
    g.drawLine(x0, y0, x1, y1, ringDim);
  }
  // Inner counter-rotating glowing crimson arcs (r = 52)
  float aIn = -t * 1.9f;
  for (int arc = 0; arc < 2; ++arc) {
    float base = aIn + arc * 3.14159f;
    for (int k = 0; k < 18; ++k) {
      float a0 = base + k * 0.048f;
      float a1 = a0 + 0.052f;
      g.drawLine(cx + int(cosf(a0) * 52.0f), cy + int(sinf(a0) * 52.0f),
                 cx + int(cosf(a1) * 52.0f), cy + int(sinf(a1) * 52.0f), hotRed);
    }
  }

  // 5. Laser-scanned 92x92 Jackal Emblem (.insignia + nxScan + nxLine)
  int ex = cx - NEXUS_SPLASH_W / 2;
  int ey = cy - NEXUS_SPLASH_H / 2;
  float scanP = min(1.0f, t / 0.85f);
  // Ease-out cubic matching cubic-bezier(.23,.66,.38,1)
  float scanEase = 1.0f - powf(1.0f - scanP, 2.2f);
  int visH = max(1, int(NEXUS_SPLASH_H * scanEase));
  g.pushImage(ex, ey, NEXUS_SPLASH_W, visH,
              reinterpret_cast<const lgfx::rgb565_t*>(NEXUS_SPLASH_RGB565));
  if (scanP < 0.99f) {
    int ly = ey + visH;
    g.drawFastHLine(ex - 6, ly - 1, NEXUS_SPLASH_W + 12, hotRed);
    g.drawFastHLine(ex - 8, ly,     NEXUS_SPLASH_W + 16, g.color565(255, 229, 206));
    g.drawFastHLine(ex - 6, ly + 1, NEXUS_SPLASH_W + 12, hotRed);
  }

  // 6. Bold Orbitron "MESH NEXUS" wordmark (.word: #ff3446 + #fff4ed)
  if (t >= 0.30f) {
    float appear = min(1.0f, (t - 0.30f) / 0.40f);
    int yOff = int((1.0f - appear) * 8.0f);
    g.setFont(&fonts::Orbitron_Light_24);
    g.setTextColor(hotRed);
    g.drawString("MESH", 52, 152 + yOff);
    g.setTextColor(g.color565(255, 244, 237));
    g.drawString("NEXUS", 150, 152 + yOff);
  }

  // 7. Signature "ANUBIS DARKWATCH" flanked by crimson rules (.signature)
  if (t >= 0.55f) {
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(g.color565(243, 200, 201));
    g.drawCenterString("A N U B I S   D A R K W A T C H", cx, 184);
    g.drawFastHLine(16, 188, 36, hotRed);
    g.drawFastHLine(268, 188, 36, hotRed);
  }

  // 8. Segmented crimson progress track (.track: #46131c base, #ff3545 active segments)
  int bx = 56, by = 204, segW = 8, gap = 3, count = 19;
  int filled = int(constrain(t / 2.0f, 0.0f, 1.0f) * count + 0.5f);
  uint16_t trkDim = g.color565(70, 19, 28);
  uint16_t trkHot = g.color565(255, 53, 69);
  for (int i = 0; i < count; ++i) {
    g.fillRect(bx + i * (segW + gap), by, segW, 4, (i < filled) ? trkHot : trkDim);
  }

  if (statusText && *statusText) {
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(edgeCol);
    g.drawCenterString(statusText, cx, 217);
  }
}

static void showSplash(float t, const char* statusText) {
  if (g_hasSprite) {
    drawSplashFrame(spr, t, statusText);
#if defined(NEXUS_BOARD_P45)
    p45PresentSplash(spr);
#else
    spr.pushSprite(0, 0);
#endif
  } else {
    drawSplashFrame(tft, t, statusText);
  }
}

static void runSplashPhase(uint32_t startMs, uint32_t targetElapsedMs, const char* statusText) {
  if (!g_hasSprite) {
    // Never run a 30-FPS direct-TFT fillScreen loop without a sprite buffer (prevents flashing/tearing)
    float t = float(targetElapsedMs) / 1000.0f;
    showSplash(t, statusText);
    while (millis() - startMs < targetElapsedMs) {
      if (pollKeyboard()) break;
      delay(28);
    }
    return;
  }
  while (millis() - startMs < targetElapsedMs) {
    float t = float(millis() - startMs) / 1000.0f;
    showSplash(t, statusText);
    if (pollKeyboard()) break;
    delay(28);
  }
}

template <typename GFX>
static void drawTopBar(GFX& g) {
  // Deep crimson-obsidian header gradient
  drawGradRect(g, 0, 0, 320, 44, 20, 4, 8, 2, 2, 4);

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

  // Full-color 38x38 Anubis Darkwatch Jackal Logo (explicit native LE rgb565_t)
  g.pushImage(277, 3, NEXUS_LOGO_W, NEXUS_LOGO_H,
              reinterpret_cast<const lgfx::rgb565_t*>(NEXUS_LOGO_RGB565));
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
  g.drawString(REGIONS[g_regionIdx].code, 8, 49);
  g.setTextColor(C_TEXT);
  const char* mLabel = g_mode == MODE_EDF_CAD ? "EDF CAD"
                     : (g_mode == MODE_MT_FIXED ? "MT FIXED" : "MC FIXED");
  g.drawString(mLabel, 64, 49);
  g.setTextColor(C_GOLD);
  g.drawString(g_callsign, 146, 49);
  if (g_screen == SCR_OTA) {
    g.setTextColor(C_CYAN);
    g.drawRightString("OTA MODE", 312, 49);
  } else if (g_ackWaitNet >= 0) {
    g.setTextColor(C_GOLD);
    g.drawRightString("ACK WAIT", 312, 49);
  } else if (hasUpdateAvailable()) {
    char shortV[12], badge[20];
    shortVersionDigits(g_availVer, shortV, sizeof(shortV));
    snprintf(badge, sizeof(badge), "UPD %.7s", shortV);
    bool glow = ((g_pulseStep & 1u) != 0);
    g.fillRoundRect(238, 46, 76, 14, 4, glow ? C_GOLD : C_RED_DK);
    g.drawRoundRect(238, 46, 76, 14, 4, glow ? C_RED_HI : C_GOLD);
    g.setTextColor(glow ? C_BG : C_GOLD);
    g.drawCenterString(badge, 276, 49);
  } else {
    g.setTextColor(g_radioReady ? C_MT : C_RED);
    g.drawRightString(g_radioReady ? "READY" : "NO RADIO", 312, 49);
  }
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
    bool act = (int(g_screen) == i) || ((g_screen == SCR_CHANNELS || g_screen == SCR_OTA || g_screen == SCR_REGION || g_screen == SCR_CUSTOM_RF) && i == 4) || (g_screen == SCR_MSG && i == 2);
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
    if (i == 0) drawGradRect(g, x + 1, y + 1, w - 2, h - 2, 4, 18, 13, 1, 5, 5);
    else        drawGradRect(g, x + 1, y + 1, w - 2, h - 2, 5, 11, 26, 2, 4, 9);
    g.drawRoundRect(x, y, w, h, 8, border);
    g.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 7, i == 0 ? C_MT_DK : C_MC_DK);

    drawSignalBars(g, x + 9, y + 8, border, g_hasRf[i]);
    g.setFont(&fonts::FreeSansBold9pt7b);
    g.setTextColor(border);
    g.drawString(i == 0 ? "Meshtastic" : "MeshCore", x + 28, y + 7);

    // Big crisp MESSAGE counter (matches the MT / MC Inbox feed opened when tapping this card)
    const int msgN = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount,
                                                               i == 0 ? INBOX_MT : INBOX_MC);
    const unsigned nodeN = unsigned(g_nodeDb.countNet(uint8_t(i)));
    char num[16];
    snprintf(num, sizeof(num), "%d", msgN);
    g.setFont(&fonts::Font4);
    g.setTextColor(i == 0 ? C_MT : C_CYAN);
    g.drawString(num, x + 10, y + 29);

    g.setFont(&fonts::DejaVu9);
    char msgLbl[20];
    if (nodeN > 0) snprintf(msgLbl, sizeof(msgLbl), "MSG / %uN", nodeN);
    else           snprintf(msgLbl, sizeof(msgLbl), "MESSAGES");
    g.setTextColor(C_SOFT);
    g.drawRightString(msgLbl, x + w - 9, y + 29);
    char txStr[28];
    snprintf(txStr, sizeof(txStr), "R%lu T%lu OK%lu", (unsigned long)g_rxCount[i],
             (unsigned long)g_txCount[i], (unsigned long)g_okCount[i]);
    g.setTextColor(g_okCount[i] > 0 ? C_MT : C_MUTED);
    g.drawRightString(txStr, x + w - 9, y + 40);

    // Active channel + live regional frequency inside card (sized cleanly to avoid overlap)
    char chTag[20], freqTag[18];
    if (i == 0) {
      if (g_dualMtActive && g_mode == MODE_EDF_CAD) {
        snprintf(chTag, sizeof(chTag), "C%u %.5s", unsigned(g_mtChIdx), g_mtCh[g_mtChIdx].name);
        snprintf(freqTag, sizeof(freqTag), "%.1f+%.1f", PROFILES[0].freqMhz, PROFILES[2].freqMhz);
      } else {
        snprintf(chTag, sizeof(chTag), "C%u %.8s", unsigned(g_mtChIdx), g_mtCh[g_mtChIdx].name);
        snprintf(freqTag, sizeof(freqTag), "%.3f", PROFILES[0].freqMhz);
      }
    } else {
      snprintf(chTag, sizeof(chTag), "C%u %.6s %uB", unsigned(g_mcChIdx), g_mcCh[g_mcChIdx].name, unsigned(g_mcPathBytes));
      snprintf(freqTag, sizeof(freqTag), "%.3f", PROFILES[1].freqMhz);
    }
    g.setTextColor(i == 0 ? C_MT : C_CYAN);
    g.drawString(chTag, x + 9, y + 51);
    g.setTextColor(C_MUTED);
    g.drawRightString(freqTag, x + w - 9, y + 51);

    g.drawFastHLine(x + 8, y + 63, w - 16, i == 0 ? 0x1385 : 0x19C9);
    g.setTextColor(C_MUTED);
    g.drawString("RSSI dBm", x + 10, y + 67);
    g.drawString("SNR dB",   x + 86, y + 67);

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
    g.drawString(rStr, x + 10, y + 80);
    g.drawString(sStr, x + 86, y + 80);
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
  if (g_radioErrors > 0 && g_lastRadioErr != 0) {
    snprintf(b4, sizeof(b4), "%c%d", g_lastRadioOp, int(g_lastRadioErr));
  } else {
    snprintf(b4, sizeof(b4), "%lu", (unsigned long)g_radioErrors);
  }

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
  bool isMsg = (g_editMode == EDIT_MSG);
  char dmHdr[48];
  if (g_editMode == EDIT_DM) {
    snprintf(dmHdr, sizeof(dmHdr), "DM -> %.16s (%s)", g_dmPeerName[0] ? g_dmPeerName : "Peer",
             g_dmPeerNet == 0 ? "MT PKI" : "MC E2E");
  }
  const char* editHdr = (g_editMode == EDIT_CALLSIGN) ? "EDIT DEVICE NAME  (ENTER / SAVE)"
                      : (g_editMode == EDIT_MT_CH)    ? "RENAME MT CHANNEL  (ENTER / SAVE)"
                      : (g_editMode == EDIT_MT_KEY)   ? "MT PSK KEY (Base64 / 32 or 64 Hex)"
                      : (g_editMode == EDIT_FREQ)     ? "ENTER FREQ MHz  (e.g. 910.525)"
                      : (g_editMode == EDIT_DM)       ? dmHdr
                      :                                 "MC #CHANNEL or 16B KEY (Hex/Base64)";
#if defined(NEXUS_HAS_TOUCH_VK) || defined(NEXUS_HAS_DPAD_VK)
  // On-Screen QWERTY Keyboard (Touch on L2/P45, D-Pad cursor on MeshPager X2)
  auto vkHi = [&](int r, int c) -> bool {
#if defined(NEXUS_HAS_DPAD_VK)
    return g_vkActive && g_vkRow == r && g_vkCol == c;
#else
    (void)r; (void)c; return false;
#endif
  };
  if (isMsg) {
    char t0[16], t1[16];
    snprintf(t0, sizeof(t0), "MT:%u", unsigned(g_mtChIdx));
    snprintf(t1, sizeof(t1), "MC:%u", unsigned(g_mcChIdx));
    const char* NAMES[3] = {t0, t1, "BOTH"};
    static constexpr uint16_t COLS[3] = {C_MT, C_MC, C_RED};
    g.setFont(&fonts::DejaVu9);
    for (int i = 0; i < 3; ++i) {
      int x = 6 + i * 58;
      bool sel = (int(g_target) == i);
      bool hi  = vkHi(0, i);
      g.fillRoundRect(x, 65, 54, 17, 4, hi ? C_CYAN : (sel ? COLS[i] : C_CARD));
      g.drawRoundRect(x, 65, 54, 17, 4, hi ? C_GOLD : COLS[i]);
      g.setTextColor((hi || sel) ? C_BG : COLS[i]);
      g.drawCenterString(NAMES[i], x + 27, 69);
    }
    // Channel picker + quick PING button
    bool hiCh = vkHi(0, 3);
    g.fillRoundRect(184, 65, 76, 17, 4, hiCh ? C_CYAN : C_CARD2);
    g.drawRoundRect(184, 65, 76, 17, 4, hiCh ? C_GOLD : C_CYAN);
    g.setTextColor(hiCh ? C_BG : C_CYAN);
    char shortCh[14];
    if (g_target == TGT_BOTH) {
      snprintf(shortCh, sizeof(shortCh), "%.4s/%.4s", g_mtCh[g_mtChIdx].name, g_mcCh[g_mcChIdx].name);
    } else {
      const char* chLbl = (g_target == TGT_MC) ? g_mcCh[g_mcChIdx].name : g_mtCh[g_mtChIdx].name;
      strncpy(shortCh, chLbl, 10); shortCh[10] = '\0';
    }
    g.drawCenterString(shortCh, 222, 69);

    bool hiPg = vkHi(0, 4);
    g.fillRoundRect(264, 65, 50, 17, 4, hiPg ? C_GOLD : C_CARD2);
    g.drawRoundRect(264, 65, 50, 17, 4, hiPg ? C_TEXT : C_GOLD);
    g.setTextColor(hiPg ? C_BG : C_GOLD);
    g.drawCenterString("PING", 289, 69);
  } else {
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(C_GOLD);
    g.drawString(editHdr, 8, 69);
  }

  // Single-line scrolling draft box
  g.fillRoundRect(6, 85, 308, 22, 4, C_CARD2);
  g.drawRoundRect(6, 85, 308, 22, 4, !isMsg ? C_GOLD : C_RED);
#if defined(NEXUS_HAS_DPAD_VK)
  if (isMsg && !g_vkActive && g_draftLen == 0) {
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(C_GOLD);
    g.drawCenterString("PRESS OK TO TYPE  |  < > SWITCH TABS", 160, 92);
  } else
#endif
  {
    char shown[38];
    int start = max(0, g_draftLen - 33);
    int n = min(33, g_draftLen - start);
    memcpy(shown, g_draft + start, n);
    shown[n++] = '_';
    shown[n] = '\0';
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_TEXT);
    g.drawString(shown, 12, 89);
  }

  // 4-row On-Screen QWERTY Keyboard (y = 110..211) with lowercase, Shift & Caps Lock
  static constexpr const char* R0_LOW = "qwertyuiop";
  static constexpr const char* R1_LOW = "asdfghjkl";
  static constexpr const char* R2_LOW = "zxcvbnm";
  static constexpr const char* R0_UP  = "QWERTYUIOP";
  static constexpr const char* R1_UP  = "ASDFGHJKL";
  static constexpr const char* R2_UP  = "ZXCVBNM";
  static constexpr const char* R0_SYM = "1234567890";
  static constexpr const char* R1_SYM = "#-/:!?.,@";
  static constexpr const char* R2_SYM = "+=_$%&*";
  bool upper = (g_vkCase != 0);
  const char* r0 = g_vkSymbols ? R0_SYM : (upper ? R0_UP : R0_LOW);
  const char* r1 = g_vkSymbols ? R1_SYM : (upper ? R1_UP : R1_LOW);
  const char* r2 = g_vkSymbols ? R2_SYM : (upper ? R2_UP : R2_LOW);

  g.setFont(&fonts::DejaVu9);
  for (int i = 0; i < 10; ++i) {
    int x = 5 + i * 31;
    bool hi = vkHi(1, i);
    g.fillRoundRect(x, 110, 29, 23, 4, hi ? C_CYAN : C_CARD2);
    g.drawRoundRect(x, 110, 29, 23, 4, hi ? C_GOLD : C_LINE);
    char k[2] = {r0[i], 0};
    g.setTextColor(hi ? C_BG : C_TEXT);
    g.drawCenterString(k, x + 14, 117);
  }
  for (int i = 0; i < 9; ++i) {
    int x = 20 + i * 31;
    bool hi = vkHi(2, i);
    g.fillRoundRect(x, 136, 29, 23, 4, hi ? C_CYAN : C_CARD2);
    g.drawRoundRect(x, 136, 29, 23, 4, hi ? C_GOLD : C_LINE);
    char k[2] = {r1[i], 0};
    g.setTextColor(hi ? C_BG : C_TEXT);
    g.drawCenterString(k, x + 14, 143);
  }
  // Row 2 Left: Shift / Caps Lock key (or ABC when in symbols)
  bool hiSh = vkHi(3, 0);
  uint16_t shFill = hiSh ? C_CYAN : (g_vkSymbols ? C_CARD : (g_vkCase == 2 ? C_CYAN : (g_vkCase == 1 ? C_GOLD : C_CARD)));
  uint16_t shBrd  = hiSh ? C_GOLD : (g_vkSymbols ? C_CYAN : (g_vkCase == 2 ? C_CYAN : (g_vkCase == 1 ? C_GOLD : C_SOFT)));
  uint16_t shTxt  = hiSh ? C_BG   : (g_vkSymbols ? C_CYAN : (g_vkCase != 0 ? C_BG : C_SOFT));
  const char* shLbl = g_vkSymbols ? "abc" : (g_vkCase == 2 ? "CAPS" : (g_vkCase == 1 ? "SHFT" : "abc"));
  g.fillRoundRect(5, 162, 42, 23, 4, shFill);
  g.drawRoundRect(5, 162, 42, 23, 4, shBrd);
  g.setTextColor(shTxt);
  g.drawCenterString(shLbl, 26, 169);
  for (int i = 0; i < 7; ++i) {
    int x = 51 + i * 31;
    bool hi = vkHi(3, i + 1);
    g.fillRoundRect(x, 162, 29, 23, 4, hi ? C_CYAN : C_CARD2);
    g.drawRoundRect(x, 162, 29, 23, 4, hi ? C_GOLD : C_LINE);
    char k[2] = {r2[i], 0};
    g.setTextColor(hi ? C_BG : C_TEXT);
    g.drawCenterString(k, x + 14, 169);
  }
  bool hiDel = vkHi(3, 8);
  g.fillRoundRect(270, 162, 45, 23, 4, hiDel ? C_RED : C_RED_DK);
  g.drawRoundRect(270, 162, 45, 23, 4, hiDel ? C_GOLD : C_RED);
  g.setTextColor(C_TEXT);
  g.drawCenterString("DEL", 292, 169);

  // Row 3: ESC | #123/ABC | SPACE | SEND/SAVE
  bool hiEsc = vkHi(4, 0);
  g.fillRoundRect(5, 188, 44, 23, 4, hiEsc ? C_CYAN : C_CARD);
  g.drawRoundRect(5, 188, 44, 23, 4, hiEsc ? C_GOLD : C_LINE);
  g.setTextColor(hiEsc ? C_BG : C_SOFT);
  g.drawCenterString("ESC", 27, 195);

  bool hiSym = vkHi(4, 1);
  g.fillRoundRect(53, 188, 46, 23, 4, (hiSym || g_vkSymbols) ? C_CYAN : C_CARD);
  g.drawRoundRect(53, 188, 46, 23, 4, hiSym ? C_GOLD : C_CYAN);
  g.setTextColor((hiSym || g_vkSymbols) ? C_BG : C_CYAN);
  g.drawCenterString(g_vkSymbols ? "ABC" : "#123", 76, 195);

  bool hiSp = vkHi(4, 2);
  g.fillRoundRect(103, 188, 126, 23, 4, hiSp ? C_CYAN : C_CARD2);
  g.drawRoundRect(103, 188, 126, 23, 4, hiSp ? C_GOLD : C_LINE);
  g.setTextColor(hiSp ? C_BG : C_MUTED);
  g.drawCenterString("SPACE", 166, 195);

  bool hiSend = vkHi(4, 3);
  uint16_t actCol = !isMsg ? C_GOLD : C_MT;
  g.fillRoundRect(233, 188, 82, 23, 4, (hiSend || g_draftLen > 0) ? actCol : C_CARD);
  g.drawRoundRect(233, 188, 82, 23, 4, hiSend ? C_TEXT : actCol);
  g.setTextColor((hiSend || g_draftLen > 0) ? C_BG : C_MUTED);
  g.drawCenterString(!isMsg ? "SAVE" : "SEND", 274, 195);
  drawToast(g);
#else
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_GOLD);
  if (isMsg) {
    char chHdr[56];
    snprintf(chHdr, sizeof(chHdr), "MT:%s  |  MC:%s", g_mtCh[g_mtChIdx].name, g_mcCh[g_mcChIdx].name);
    g.drawString(chHdr, 8, 67);
    g.setTextColor(C_CYAN);
    g.drawRightString("[CH]", 312, 67);
  } else {
    g.drawString(editHdr, 8, 67);
  }

  if (isMsg) {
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

  g.fillRoundRect(8, 108, 304, 72, 7, C_CARD2);
  g.drawRoundRect(8, 108, 304, 72, 7, !isMsg ? C_GOLD : C_RED);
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
    g.drawString(line, 16, 116 + row * 19);
  }

  // Bottom action row: char count + CH switch + CANCEL + SAVE/SEND
  char meta[20];
  snprintf(meta, sizeof(meta), "%d/%d", g_draftLen, isMsg ? 120 : 18);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_MUTED);
  g.drawString(meta, 10, 193);

  if (isMsg) {
    g.fillRoundRect(60, 185, 76, 23, 5, C_CARD2);
    g.drawRoundRect(60, 185, 76, 23, 5, C_CYAN);
    g.setTextColor(C_CYAN);
    g.drawCenterString("CHANNELS", 98, 192);
  }

  g.fillRoundRect(142, 185, 78, 23, 5, C_CARD2);
  g.drawRoundRect(142, 185, 78, 23, 5, C_LINE);
  g.setTextColor(C_SOFT);
  g.drawCenterString("CANCEL", 181, 192);

  uint16_t actCol = !isMsg ? C_GOLD : C_MT;
  g.fillRoundRect(228, 185, 84, 23, 5, g_draftLen > 0 ? actCol : C_CARD);
  g.drawRoundRect(228, 185, 84, 23, 5, actCol);
  g.setTextColor(g_draftLen > 0 ? C_BG : C_MUTED);
  g.drawCenterString(!isMsg ? "SAVE (ENT)" : "SEND (ENT)", 270, 192);
  drawToast(g);
#endif
}

template <typename GFX>
static void drawTruncatedText(GFX& g, const char* text, int x, int y, int maxPx) {
  if (!text || !*text || maxPx <= 0) return;
  if (g.textWidth(text) <= maxPx) {
    g.drawString(text, x, y);
    return;
  }
  char buf[72];
  size_t n = strlen(text);
  if (n >= sizeof(buf) - 4) n = sizeof(buf) - 4;
  memcpy(buf, text, n);
  buf[n] = '\0';
  while (n > 0) {
    buf[n] = '.'; buf[n + 1] = '.'; buf[n + 2] = '.'; buf[n + 3] = '\0';
    if (g.textWidth(buf) <= maxPx) break;
    --n;
  }
  if (n == 0) { buf[0] = '.'; buf[1] = '.'; buf[2] = '.'; buf[3] = '\0'; }
  g.drawString(buf, x, y);
}

template <typename GFX>
static void drawInbox(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);

  const int allN = g_inboxCount;
  const int mtN  = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, INBOX_MT);
  const int mcN  = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, INBOX_MC);
  const int visCount = (g_inboxFilter == INBOX_MT) ? mtN : ((g_inboxFilter == INBOX_MC) ? mcN : allN);

  // Top network filter pills: [ALL (n)] [MT (n)] [MC (n)] [+SEND / +MT TX / +MC TX] [▲] [▼]
  char pAll[16], pMt[16], pMc[16];
  snprintf(pAll, sizeof(pAll), "ALL (%d)", allN);
  snprintf(pMt,  sizeof(pMt),  "MT (%d)",  mtN);
  snprintf(pMc,  sizeof(pMc),  "MC (%d)",  mcN);

  const bool fAll = (g_inboxFilter == INBOX_ALL);
  const bool fMt  = (g_inboxFilter == INBOX_MT);
  const bool fMc  = (g_inboxFilter == INBOX_MC);

  g.fillRoundRect(6, 64, 62, 14, 3, fAll ? C_GOLD : C_CARD);
  g.drawRoundRect(6, 64, 62, 14, 3, fAll ? C_GOLD : C_LINE);
  g.setTextColor(fAll ? C_BG : C_SOFT);
  g.drawCenterString(pAll, 37, 67);

  g.fillRoundRect(71, 64, 60, 14, 3, fMt ? C_MT : C_CARD);
  g.drawRoundRect(71, 64, 60, 14, 3, C_MT);
  g.setTextColor(fMt ? C_BG : C_MT);
  g.drawCenterString(pMt, 101, 67);

  g.fillRoundRect(134, 64, 60, 14, 3, fMc ? C_MC : C_CARD);
  g.drawRoundRect(134, 64, 60, 14, 3, C_MC);
  g.setTextColor(fMc ? C_BG : C_CYAN);
  g.drawCenterString(pMc, 164, 67);

  uint16_t txBg = fMt ? C_MT_DK : (fMc ? C_MC_DK : C_RED_DK);
  uint16_t txBr = fMt ? C_MT    : (fMc ? C_CYAN  : C_RED_HI);
  uint16_t txFg = fMt ? C_MT    : (fMc ? C_CYAN  : C_TEXT);
  const char* txLbl = fMt ? "+MT TX" : (fMc ? "+MC TX" : "+SEND");
  g.fillRoundRect(198, 64, 60, 14, 3, txBg);
  g.drawRoundRect(198, 64, 60, 14, 3, txBr);
  g.setTextColor(txFg);
  g.drawCenterString(txLbl, 228, 67);

  // Touch scroll buttons
  g.fillRoundRect(262, 64, 24, 14, 3, C_CARD2);
  g.drawRoundRect(262, 64, 24, 14, 3, C_CYAN);
  g.fillRoundRect(290, 64, 24, 14, 3, C_CARD2);
  g.drawRoundRect(290, 64, 24, 14, 3, C_CYAN);
  g.fillTriangle(274, 67, 268, 75, 280, 75, C_CYAN);
  g.fillTriangle(296, 67, 308, 67, 302, 75, C_CYAN);

  if (visCount == 0) {
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(fMt ? C_MT : (fMc ? C_CYAN : C_MUTED));
    g.drawCenterString(fMt ? "No Meshtastic messages yet."
                     : (fMc ? "No MeshCore messages yet." : "No decoded messages yet."), 160, 122);
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(C_SOFT);
    g.drawCenterString(fMt ? "Tap +MT TX or press W to send on Meshtastic"
                     : (fMc ? "Tap +MC TX or press W to send on MeshCore"
                            : "Press W or tap +SEND to transmit!"), 160, 144);
    drawToast(g);
    return;
  }

  int maxScroll = max(0, visCount - 4);
  if (g_inboxSel >= visCount) g_inboxSel = visCount - 1;
  if (g_inboxSel < 0) g_inboxSel = 0;
  if (g_inboxScroll > maxScroll) g_inboxScroll = maxScroll;
  for (int row = 0; row < 4 && (g_inboxScroll + row) < visCount; ++row) {
    int idx = inboxFilteredToRaw<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount,
                                                        g_inboxScroll + row, g_inboxFilter);
    if (idx < 0) break;
    const InboxEntry& e = g_inbox[idx];
    int y = 80 + row * 33;
    bool selRow = ((g_inboxScroll + row) == g_inboxSel);
    uint16_t border = e.net == 0 ? C_MT : C_MC;
    if (e.isTx) {
      if (e.status == DLV_ACKED) border = C_MT;
      else if (e.status == DLV_ECHO) border = C_CYAN;
      else if (e.status == DLV_WAIT) border = C_GOLD;
      else if (e.status == DLV_NAK) border = C_RED;
      else border = C_MUTED;
    }
    g.fillRoundRect(6, y, 308, 30, 6, selRow ? C_CARD2 : C_CARD);
    g.drawRoundRect(6, y, 308, 30, 6, border);
    if (selRow) {
      g.drawRoundRect(5, y - 1, 310, 32, 7, C_RED_HI);
      g.fillRect(6, y + 6, 3, 18, C_RED_HI);
    }

    g.setFont(&fonts::DejaVu9);
    g.setTextColor(border);
    char meta[64];
    const char* ch = e.chName[0] ? e.chName : (e.net == 0 ? "LongFast" : "Public");
    bool canRetry = e.isTx && (e.status == DLV_TIMEOUT || e.status == DLV_NAK);
    if (e.isTx) {
      if (e.status == DLV_WAIT) {
        snprintf(meta, sizeof(meta), "%s:%s TX | WAIT...", PROFILES[e.net].shortLabel, ch);
      } else if (e.status == DLV_ACKED) {
        snprintf(meta, sizeof(meta), "%s:%s TX | ACKED (%.0fdBm)", PROFILES[e.net].shortLabel, ch, e.rssi);
      } else if (e.status == DLV_ECHO) {
        if (e.net == 1) {
          snprintf(meta, sizeof(meta), "%s:%s TX | HEARD x%u (%uh %.0fdBm)",
                   PROFILES[e.net].shortLabel, ch, unsigned(e.repeats), unsigned(e.lastHops), e.rssi);
        } else {
          snprintf(meta, sizeof(meta), "%s:%s TX | ECHO x%u (%.0fdBm)",
                   PROFILES[e.net].shortLabel, ch, unsigned(e.repeats), e.rssi);
        }
      } else if (e.status == DLV_NAK) {
        snprintf(meta, sizeof(meta), "%s:%s TX | NAK ERR %ld", PROFILES[e.net].shortLabel, ch, (long)e.nakErr);
      } else {
        snprintf(meta, sizeof(meta), "%s:%s TX | NO ECHO", PROFILES[e.net].shortLabel, ch);
      }
    } else {
      snprintf(meta, sizeof(meta), "%s:%s | %s (%.0fdBm %uh)",
               PROFILES[e.net].shortLabel, ch, e.sender, e.rssi, unsigned(e.rxHops));
    }
    drawTruncatedText(g, meta, 12, y + 3, canRetry ? 240 : 296);

    if (canRetry) {
      g.fillRoundRect(256, y + 3, 52, 13, 3, C_RED_DK);
      g.drawRoundRect(256, y + 3, 52, 13, 3, C_RED);
      g.setTextColor(C_TEXT);
      g.drawCenterString("RETRY", 282, y + 5);
    }

    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_TEXT);
    drawTruncatedText(g, e.text, 12, y + 15, 296);
  }
  drawToast(g);
}

// Greedy pixel-width word wrap. Draws lines [skip, skip+maxLines) and returns total line count.
template <typename GFX>
static int wrapText(GFX& g, const char* s, int x, int y, int w, int lineH, int skip, int maxLines) {
  int total = 0;
  const char* p = s;
  char line[180];
  while (p && *p) {
    while (*p == ' ') p++;
    if (!*p) break;
    int len = 0, lastSpace = -1;
    const char* q = p;
    while (*q && *q != '\n' && len < int(sizeof(line)) - 2) {
      line[len] = *q;
      line[len + 1] = '\0';
      if (g.textWidth(line) > w) break;
      if (*q == ' ') lastSpace = len;
      len++;
      q++;
    }
    int take = len;
    if (*q && *q != '\n' && lastSpace > 0) take = lastSpace;
    if (take <= 0) take = 1;
    line[take] = '\0';
    if (total >= skip && total < skip + maxLines) g.drawString(line, x, y + (total - skip) * lineH);
    total++;
    p += take;
    if (*p == '\n') p++;
  }
  return total;
}

// Full message view: complete word-wrapped text, sender, channel, signal, age, delivery status
template <typename GFX>
static void drawMessage(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  if (g_msgIdx < 0 || g_msgIdx >= MAX_INBOX) {
    g.setFont(&fonts::DejaVu12);
    g.setTextColor(C_MUTED);
    g.drawCenterString("Message no longer available", 160, 122);
    drawToast(g);
    return;
  }
  const InboxEntry& e = g_inbox[g_msgIdx];
  uint16_t netCol = e.net == 0 ? C_MT : C_MC;
  const char* ch = e.chName[0] ? e.chName : (e.net == 0 ? "LongFast" : "Public");

  // Line 1: network : channel | hop/route           age
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(netCol);
  char hdr[72];
  if (e.isTx) {
    snprintf(hdr, sizeof(hdr), "%s : %.14s | SENT", e.net == 0 ? "MT" : "MC", ch);
  } else if (e.routeInfo[0] && e.rxHops > 0) {
    snprintf(hdr, sizeof(hdr), "%s:%.12s | %uh %s", e.net == 0 ? "MT" : "MC", ch, unsigned(e.rxHops), e.routeInfo);
  } else {
    snprintf(hdr, sizeof(hdr), "%s:%.12s | Direct (0h)", e.net == 0 ? "MT" : "MC", ch);
  }
  drawTruncatedText(g, hdr, 8, 66, 240);
  uint32_t age = millis() / 1000u - e.upSec;
  char ageS[16];
  if (e.prior) snprintf(ageS, sizeof(ageS), "before reboot");
  else if (age < 60u) snprintf(ageS, sizeof(ageS), "%lus ago", (unsigned long)age);
  else if (age < 3600u) snprintf(ageS, sizeof(ageS), "%lum ago", (unsigned long)(age / 60u));
  else snprintf(ageS, sizeof(ageS), "%luh ago", (unsigned long)(age / 3600u));
  g.setTextColor(C_MUTED);
  g.drawRightString(ageS, 312, 66);

  // Line 2: sender (bold) + signal / delivery status
  g.setFont(&fonts::FreeSansBold9pt7b);
  g.setTextColor(C_TEXT);
  char who[30];
  snprintf(who, sizeof(who), "%.22s", e.isTx ? "You" : (e.sender[0] ? e.sender : "Unknown"));
  g.drawString(who, 8, 80);
  g.setFont(&fonts::DejaVu9);
  char rf[48];
  uint16_t rfCol = C_SOFT;
  if (!e.isTx) {
    snprintf(rf, sizeof(rf), "RSSI %.0f dBm  SNR %+.1f", e.rssi, e.snr);
  } else if (e.status == DLV_WAIT) {
    snprintf(rf, sizeof(rf), "Waiting for echo..."); rfCol = C_GOLD;
  } else if (e.status == DLV_ACKED) {
    snprintf(rf, sizeof(rf), "ACKED (%.0f dBm)", e.rssi); rfCol = C_MT;
  } else if (e.status == DLV_ECHO) {
    snprintf(rf, sizeof(rf), "%s x%u (%.0f dBm)", e.net == 1 ? "HEARD" : "ECHO", unsigned(e.repeats), e.rssi); rfCol = C_CYAN;
  } else if (e.status == DLV_NAK) {
    snprintf(rf, sizeof(rf), "NAK error %ld", (long)e.nakErr); rfCol = C_RED;
  } else {
    snprintf(rf, sizeof(rf), "No echo heard"); rfCol = C_MUTED;
  }
  g.setTextColor(rfCol);
  g.drawRightString(rf, 312, 84);
  g.drawFastHLine(8, 99, 304, C_LINE);

  // Body: full word-wrapped text with scroll
  g.setFont(&fonts::DejaVu12);
  g.setTextColor(C_TEXT);
  g_msgLines = wrapText(g, e.text, 10, 105, 298, 16, g_msgScroll, MSG_VIS_LINES);
  if (g_msgLines > MSG_VIS_LINES) {
    int trackH = MSG_VIS_LINES * 16;
    int barH = max(8, trackH * MSG_VIS_LINES / g_msgLines);
    int barY = 105 + (trackH - barH) * g_msgScroll / max(1, g_msgLines - MSG_VIS_LINES);
    g.fillRect(313, 105, 3, trackH, C_LINE);
    g.fillRect(313, barY, 3, barH, C_RED_HI);
  }

  // Buttons: [< BACK] [W REPLY] ([T TRACE] for MT RX) [F TRACK / R RETRY]
  bool canRetry = e.isTx && (e.status == DLV_TIMEOUT || e.status == DLV_NAK);
  bool canTrace = (!e.isTx && e.net == 0 && e.senderNodeId != 0 && e.senderNodeId != g_nodeId);
  g.setFont(&fonts::DejaVu9);
  if (canTrace) {
    // 4 compact buttons: [< BACK] [W REPLY] [T TRACE] [F TRACK]
    g.fillRoundRect(8,   189, 72, 22, 4, C_CARD2);
    g.drawRoundRect(8,   189, 72, 22, 4, C_LINE);
    g.setTextColor(C_SOFT);  g.drawCenterString("< BACK",  44, 196);

    g.fillRoundRect(85,  189, 72, 22, 4, C_CARD2);
    g.drawRoundRect(85,  189, 72, 22, 4, netCol);
    g.setTextColor(netCol);  g.drawCenterString("W REPLY", 121, 196);

    g.fillRoundRect(162, 189, 72, 22, 4, C_MC_DK);
    g.drawRoundRect(162, 189, 72, 22, 4, C_CYAN);
    g.setTextColor(C_CYAN);  g.drawCenterString("T TRACE", 198, 196);

    g.fillRoundRect(239, 189, 73, 22, 4, C_MC_DK);
    g.drawRoundRect(239, 189, 73, 22, 4, C_GOLD);
    g.setTextColor(C_GOLD);  g.drawCenterString("F TRACK", 275, 196);
  } else {
    g.fillRoundRect(8, 189, 96, 22, 4, C_CARD2);
    g.drawRoundRect(8, 189, 96, 22, 4, C_LINE);
    g.setTextColor(C_SOFT);
    g.drawCenterString("< BACK", 56, 196);
    g.fillRoundRect(112, 189, 96, 22, 4, C_CARD2);
    g.drawRoundRect(112, 189, 96, 22, 4, netCol);
    g.setTextColor(netCol);
    g.drawCenterString("W REPLY", 160, 196);
    if (canRetry) {
      g.fillRoundRect(216, 189, 96, 22, 4, C_RED_DK);
      g.drawRoundRect(216, 189, 96, 22, 4, C_RED);
      g.setTextColor(C_TEXT);
      g.drawCenterString("R RETRY", 264, 196);
    } else if (!e.isTx) {
      g.fillRoundRect(216, 189, 96, 22, 4, C_MC_DK);
      g.drawRoundRect(216, 189, 96, 22, 4, C_GOLD);
      g.setTextColor(C_GOLD);
      g.drawCenterString("F TRACK", 264, 196);
    }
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
  g.drawString(g_setPage == 0 ? "SET 1/3" : (g_setPage == 1 ? "SET 2/3" : "SET 3/3"), 8, 65);

  // Tappable [F] RF SUITE pill in header
  g.fillRoundRect(68, 63, 60, 12, 3, C_MC_DK);
  g.drawRoundRect(68, 63, 60, 12, 3, C_CYAN);
  g.setTextColor(C_CYAN);
  g.drawCenterString("[F] RF", 98, 65);

  // Tappable [G] REGION pill in header
  char regBtn[20];
  snprintf(regBtn, sizeof(regBtn), "[G] %s", REGIONS[g_regionIdx].code);
  g.fillRoundRect(132, 63, 84, 12, 3, C_MT_DK);
  g.drawRoundRect(132, 63, 84, 12, 3, C_MT);
  g.setTextColor(C_MT);
  g.drawCenterString(regBtn, 174, 65);

  // Tappable [O] WI-FI OTA button in header (glows gold when update available)
  bool updReady = hasUpdateAvailable();
  bool updGlow  = updReady && ((g_pulseStep & 1u) != 0);
  g.fillRoundRect(220, 63, 92, 12, 3, updReady ? (updGlow ? C_GOLD : C_MT_DK) : C_RED_DK);
  g.drawRoundRect(220, 63, 92, 12, 3, updReady ? C_GOLD : C_RED);
  g.setTextColor(updReady ? (updGlow ? C_BG : C_GOLD) : C_TEXT);
  if (updReady) {
    char shortV[12], otaLbl[20];
    shortVersionDigits(g_availVer, shortV, sizeof(shortV));
    snprintf(otaLbl, sizeof(otaLbl), "[O] UPD %.6s", shortV);
    g.drawCenterString(otaLbl, 266, 65);
  } else {
    g.drawCenterString("[O] WI-FI OTA", 266, 65);
  }

  char v0[32], v1[32], v2[36], v3[28], v4[28], v5[36];
  const char* labels[6];
  uint16_t vCols[6];

  if (g_setPage == 0) {
    snprintf(v0, sizeof(v0), "%s  EDIT >", g_callsign);
    if (g_mtCh[g_mtChIdx].pskId == 0)
      snprintf(v1, sizeof(v1), "CH%u %s (HEX) >", unsigned(g_mtChIdx), g_mtCh[g_mtChIdx].name);
    else
      snprintf(v1, sizeof(v1), "CH%u %s (K%u) >", unsigned(g_mtChIdx), g_mtCh[g_mtChIdx].name, unsigned(g_mtCh[g_mtChIdx].pskId));
    snprintf(v2, sizeof(v2), "CH%u %s (%uB) >", unsigned(g_mcChIdx), g_mcCh[g_mcChIdx].name, unsigned(g_mcPathBytes));
    snprintf(v3, sizeof(v3), "%s >", g_mode == MODE_EDF_CAD ? "EDF CAD" : (g_mode == MODE_MT_FIXED ? "MT Fixed" : "MC Fixed"));
    snprintf(v4, sizeof(v4), "%s >", g_relayEnabled ? "LIVE (MT<->MC)" : "PAUSED");
    snprintf(v5, sizeof(v5), "%ddB | %s | %s >",
             int(g_txPower), SCR_TIMEOUT_LBL[g_scrTimeoutIdx & 3], UPD_CHK_LBL[g_updCheckIdx & 3]);

    labels[0] = "[N] Device Name";
    labels[1] = "[K] MT Channel";
    labels[2] = "[J] MC Channel";
    labels[3] = "[D] Radio Mode";
    labels[4] = "[B] Auto-Relay";
    labels[5] = "Device & Display";

    vCols[0] = C_GOLD;
    vCols[1] = C_MT;
    vCols[2] = C_CYAN;
    vCols[3] = C_TEXT;
    vCols[4] = g_relayEnabled ? C_MT : C_RED_HI;
    vCols[5] = C_CYAN;
  } else if (g_setPage == 1) {
    static constexpr uint8_t BRT_PCT[4] = {25, 50, 75, 100};
    static constexpr const char* SCR_LONG[4] = {"Always On", "30 sec", "60 sec", "90 sec"};
    static constexpr const char* UPD_LONG[4] = {"Off", "On Boot", "Every 6h", "Every 24h"};
    snprintf(v0, sizeof(v0), "%d dBm >", int(g_txPower));
    snprintf(v1, sizeof(v1), "%u%% (Level %u) >", unsigned(BRT_PCT[g_brightIdx & 3]), unsigned((g_brightIdx & 3) + 1));
    snprintf(v2, sizeof(v2), "%s >", SCR_LONG[g_scrTimeoutIdx & 3]);
    snprintf(v3, sizeof(v3), "%s >", UPD_LONG[g_updCheckIdx & 3]);
    if (updReady) {
      char shortV[12];
      shortVersionDigits(g_availVer, shortV, sizeof(shortV));
      snprintf(v4, sizeof(v4), "UPD v%.6s >", shortV);
    } else {
      snprintf(v4, sizeof(v4), "OPEN >");
    }
    snprintf(v5, sizeof(v5), "RF / PWR >");

    labels[0] = "[P] TX Power";
    labels[1] = "[1-4] Brightness";
    labels[2] = "[T] Screen Timeout";
    labels[3] = "[U] Auto-Update";
    labels[4] = "[O] Wi-Fi / Cloud OTA";
    labels[5] = "Tools & Power";

    vCols[0] = C_GOLD;
    vCols[1] = C_CYAN;
    vCols[2] = (g_scrTimeoutIdx == 0) ? C_SOFT : C_MT;
    vCols[3] = (g_updCheckIdx == 0) ? C_SOFT : C_MT;
    vCols[4] = updReady ? C_GOLD : C_TEXT;
    vCols[5] = C_RED_HI;
  } else {
    snprintf(v0, sizeof(v0), "OPEN >");
    snprintf(v1, sizeof(v1), "%s >", REGIONS[g_regionIdx].code);
    snprintf(v2, sizeof(v2), "RESTART >");
    snprintf(v3, sizeof(v3), "SHUTDOWN >");
    if (nexus::phone::g_phone.active)
      snprintf(v4, sizeof(v4), "ON · %s", nexus::phone::g_phone.ip);
    else
      snprintf(v4, sizeof(v4), "OFF >");
    snprintf(v5, sizeof(v5), "PAGE 3/3");

    labels[0] = "[F] RF Suite";
    labels[1] = "[G] LoRa Region";
    labels[2] = "Reboot Device";
    labels[3] = "Power Off Device";
    labels[4] = "Phone Companion";
    labels[5] = "< Back to Mesh Settings";

    vCols[0] = C_CYAN;
    vCols[1] = C_MT;
    vCols[2] = C_GOLD;
    vCols[3] = C_RED_HI;
    vCols[4] = nexus::phone::g_phone.active ? C_MT : C_CYAN;
    vCols[5] = C_GOLD;
  }

  const char* vals[6] = { v0, v1, v2, v3, v4, v5 };

  for (int i = 0; i < 6; ++i) {
    int y = 76 + i * 22;
    bool sel = (g_setRow == i);
    g.fillRoundRect(8, y, 304, 20, 4, sel ? C_CARD2 : C_CARD);
    g.drawRoundRect(8, y, 304, 20, 4, sel ? C_RED : C_LINE);
    if (sel) g.fillRect(8, y + 3, 3, 14, C_RED);

    g.setFont(&fonts::DejaVu9);
    g.setTextColor(sel ? C_TEXT : C_SOFT);
    g.drawString(labels[i], 15, y + 5);
    g.setTextColor(vCols[i]);
    g.drawRightString(vals[i], 304, y + 5);
  }
  drawToast(g);
}

template <typename GFX>
static void drawChannels(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  // Top network tabs: [MT CHANNELS] [MC CHANNELS] [BACK]
  g.setFont(&fonts::DejaVu9);
  bool isMt = (g_chEditNet == 0);
  g.fillRoundRect(8, 65, 118, 19, 4, isMt ? C_MT : C_CARD);
  g.drawRoundRect(8, 65, 118, 19, 4, C_MT);
  g.setTextColor(isMt ? C_BG : C_MT);
  g.drawCenterString("MT CHANNELS", 67, 70);

  g.fillRoundRect(130, 65, 118, 19, 4, !isMt ? C_MC : C_CARD);
  g.drawRoundRect(130, 65, 118, 19, 4, C_MC);
  g.setTextColor(!isMt ? C_BG : C_MC);
  g.drawCenterString("MC CHANNELS", 189, 70);

  g.fillRoundRect(254, 65, 58, 19, 4, C_CARD2);
  g.drawRoundRect(254, 65, 58, 19, 4, C_LINE);
  g.setTextColor(C_SOFT);
  g.drawCenterString("DONE", 283, 70);

  // 4 Channel slot rows (y = 88..184)
  uint8_t activeIdx = isMt ? g_mtChIdx : g_mcChIdx;
  for (int i = 0; i < MAX_CH; ++i) {
    int y = 88 + i * 24;
    bool sel = (g_chEditSlot == i);
    bool act = (activeIdx == i);
    uint16_t border = sel ? C_RED : (act ? (isMt ? C_MT : C_MC) : C_LINE);
    g.fillRoundRect(8, y, 304, 21, 4, sel ? C_CARD2 : C_CARD);
    g.drawRoundRect(8, y, 304, 21, 4, border);
    if (act) g.fillRect(8, y + 3, 4, 15, isMt ? C_MT : C_MC);

    char left[32], right[28];
    if (isMt) {
      snprintf(left, sizeof(left), "CH%d  %s", i, g_mtCh[i].name);
      if (g_mtCh[i].pskId == 0) snprintf(right, sizeof(right), "%sAES%u", act ? "ACTIVE · " : "", g_mtCh[i].customPskLen == 32 ? 256 : 128);
      else snprintf(right, sizeof(right), "%sK%u", act ? "ACTIVE · " : "", unsigned(g_mtCh[i].pskId));
    } else {
      snprintf(left, sizeof(left), "CH%d  %.16s", i, g_mcCh[i].name);
      snprintf(right, sizeof(right), "%s#%02X", act ? "ACTIVE · " : "", unsigned(mcChannelHash(g_mcCh[i].psk)));
    }
    g.setTextColor(sel ? C_TEXT : C_SOFT);
    g.drawString(left, 18, y + 6);
    g.setTextColor(act ? (isMt ? C_MT : C_CYAN) : C_MUTED);
    g.drawRightString(right, 304, y + 6);
  }

  // Bottom action buttons: [RENAME] [KEY / PATH] [SET PSK / USE CH]
  bool a0 = g_chActFocus && g_chActIdx == 0;
  bool a1 = g_chActFocus && g_chActIdx == 1;
  bool a2 = g_chActFocus && g_chActIdx == 2;
  g.fillRoundRect(8, 188, 98, 22, 4, a0 ? C_GOLD : C_CARD2);
  g.drawRoundRect(8, 188, 98, 22, 4, a0 ? C_TEXT : C_GOLD);
  g.setTextColor(a0 ? C_BG : C_GOLD);
  g.drawCenterString("[E] RENAME", 57, 194);

  g.fillRoundRect(111, 188, 102, 22, 4, a1 ? C_CYAN : C_CARD2);
  g.drawRoundRect(111, 188, 102, 22, 4, a1 ? C_TEXT : C_CYAN);
  g.setTextColor(a1 ? C_BG : C_CYAN);
  if (isMt) {
    char kLbl[18];
    if (g_mtCh[g_chEditSlot].pskId == 0) snprintf(kLbl, sizeof(kLbl), "[K] AES%u", g_mtCh[g_chEditSlot].customPskLen == 32 ? 256 : 128);
    else snprintf(kLbl, sizeof(kLbl), "[K] KEY: K%u", unsigned(g_mtCh[g_chEditSlot].pskId));
    g.drawCenterString(kLbl, 162, 194);
  } else {
    char pLbl[20];
    snprintf(pLbl, sizeof(pLbl), "[K] PATH: %uB", unsigned(g_mcPathBytes));
    g.drawCenterString(pLbl, 162, 194);
  }

  g.fillRoundRect(218, 188, 94, 22, 4, a2 ? C_GOLD : (isMt ? C_MT : C_MC));
  g.drawRoundRect(218, 188, 94, 22, 4, a2 ? C_RED : C_TEXT);
  g.setTextColor(C_BG);
  g.drawCenterString(isMt ? "[P] SET PSK" : "USE CH", 265, 194);
  drawToast(g);
}

template <typename GFX>
static void drawOta(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_RED_HI);
  g.drawString("WI-FI & CLOUD OTA UPDATE", 8, 66);
  g.setTextColor(C_MUTED);
  g.drawRightString(FW_VER, 312, 66);

  g.fillRoundRect(8, 80, 304, 70, 6, C_CARD2);
  g.drawRoundRect(8, 80, 304, 70, 6, C_RED);

  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_SOFT);  g.drawString("Local AP :", 16, 87);
  g.setTextColor(C_CYAN);  g.drawString(g_ota.ssid, 84, 87);
  g.setTextColor(C_GOLD);  g.drawRightString(g_ota.pass, 304, 87);

  g.setTextColor(C_SOFT);  g.drawString("Portal   :", 16, 102);
  char url[36];
  snprintf(url, sizeof(url), "http://%s", g_ota.ip);
  g.setTextColor(C_MT);    g.drawString(url, 84, 102);

  g.setTextColor(C_SOFT);  g.drawString("Home WiFi:", 16, 117);
  if (g_wifiSsid[0]) {
    g.setTextColor(C_TEXT);
    g.drawString(g_wifiSsid, 84, 117);
  } else {
    g.setTextColor(C_MUTED);
    g.drawString("Not set (use portal above)", 84, 117);
  }

  g.setTextColor(C_MUTED);
  g.drawString("GitHub HTTPS + SHA-256 verified · LoRa paused", 16, 134);

  // Live progress bar + status
  g.fillRoundRect(8, 155, 304, 12, 4, C_CARD);
  g.drawRoundRect(8, 155, 304, 12, 4, C_LINE);
  int pw = constrain((g_ota.pct * 300) / 100, 0, 300);
  if (pw > 0) g.fillRoundRect(10, 157, pw, 8, 3, g_ota.doneOk ? C_MT : C_RED);

  g.setFont(&fonts::DejaVu9);
  g.setTextColor(g_ota.doneOk ? C_MT : C_TEXT);
  g.drawCenterString(g_ota.status, 160, 172);

  // Bottom buttons: [C] CLOUD UPDATE + EXIT OTA (ESC)
  if (!g_ota.uploading && !g_ota.cloudBusy) {
    bool hasWifi = (g_wifiSsid[0] != 0);
    g.fillRoundRect(8, 187, 174, 22, 5, hasWifi ? C_MT_DK : C_CARD);
    g.drawRoundRect(8, 187, 174, 22, 5, hasWifi ? C_MT : C_LINE);
    g.setTextColor(hasWifi ? C_MT : C_MUTED);
    g.drawCenterString(hasWifi ? "[C] CLOUD UPDATE" : "SET WIFI @ PORTAL", 95, 193);

    g.fillRoundRect(188, 187, 124, 22, 5, C_RED_DK);
    g.drawRoundRect(188, 187, 124, 22, 5, C_RED);
    g.setTextColor(C_TEXT);
    g.drawCenterString("EXIT (ESC)", 250, 193);
  }
  drawToast(g);
}

template <typename GFX>
static void drawRegion(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);
  g.setTextColor(C_MT);
  g.drawString("REGION & RF", 8, 66);

  // 1-tap [V] MT 2.8 LongTurbo <-> 2.7 LongFast toggle pill
  bool isLt = (g_mtPresetIdx == MT_PRESET_LONG_TURBO);
  g.fillRoundRect(92, 63, 80, 15, 4, isLt ? C_MT : C_MT_DK);
  g.drawRoundRect(92, 63, 80, 15, 4, C_MT);
  g.setTextColor(isLt ? C_BG : C_MT);
  g.drawCenterString(isLt ? "[V] 2.8 LT" : "[V] -> 2.8", 132, 66);

  // [X] CUSTOM RF pill next to DONE
  bool anyCrf = g_customRf[0].enabled || g_customRf[1].enabled;
  g.fillRoundRect(176, 63, 74, 15, 4, anyCrf ? C_RED_DK : C_CARD2);
  g.drawRoundRect(176, 63, 74, 15, 4, anyCrf ? C_GOLD : C_CYAN);
  g.setTextColor(anyCrf ? C_GOLD : C_CYAN);
  g.drawCenterString("[X] CUSTOM", 213, 66);

  g.fillRoundRect(254, 63, 58, 15, 4, C_CARD2);
  g.drawRoundRect(254, 63, 58, 15, 4, C_LINE);
  g.setTextColor(C_SOFT);
  g.drawCenterString("DONE", 283, 66);

  const auto& reg = REGIONS[g_regionIdx];
  const auto& mtp = MT_PRESETS[g_mtPresetIdx];
  const auto& mcp = MC_PRESETS[g_mcPresetIdx];

  char v0[32], v1[32], v2[36], v3[24], v4[36];
  snprintf(v0, sizeof(v0), "%s >", reg.label);
  if (mtp.bwKhz != float(int(mtp.bwKhz)))
    snprintf(v1, sizeof(v1), "%s (SF%u/%.1fk) >", mtp.name, unsigned(mtp.sf), mtp.bwKhz);
  else
    snprintf(v1, sizeof(v1), "%s (SF%u/%.0fk) >", mtp.name, unsigned(mtp.sf), mtp.bwKhz);
  if (g_mtCustomSlot == 0)
    snprintf(v2, sizeof(v2), "AUTO (S%u · %.3f) >", unsigned(g_mtEffSlot), PROFILES[0].freqMhz);
  else
    snprintf(v2, sizeof(v2), "S%u/%u (%.3f) >", unsigned(g_mtEffSlot), unsigned(g_mtNumSlots), PROFILES[0].freqMhz);
  snprintf(v3, sizeof(v3), "%u hops (1-7) >", unsigned(g_mtHopLimit));
  snprintf(v4, sizeof(v4), "%s (%.3f) >", mcp.name, mcp.freqMhz);

  const char* labels[5] = {
    "[1] Region",
    "[2] MT Preset",
    "[3] MT Slot",
    "[4] MT Hops",
    "[5] MC Preset"
  };
  const char* vals[5] = { v0, v1, v2, v3, v4 };
  uint16_t vCols[5] = { C_GOLD, C_MT, C_TEXT, C_SOFT, C_CYAN };

  for (int i = 0; i < 5; ++i) {
    int y = 81 + i * 21;
    bool sel = (g_regRow == i);
    g.fillRoundRect(8, y, 304, 19, 4, sel ? C_CARD2 : C_CARD);
    g.drawRoundRect(8, y, 304, 19, 4, sel ? C_RED : C_LINE);
    if (sel) g.fillRect(8, y + 3, 3, 13, C_RED);
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(sel ? C_TEXT : C_SOFT);
    g.drawString(labels[i], 15, y + 5);
    g.setTextColor(vCols[i]);
    g.drawRightString(vals[i], 304, y + 5);
  }

  // Live RF summary strip (shows Dual-MT 2.7+2.8 companion RX when active)
  char sum[64];
  if (g_dualMtActive && g_mode == MODE_EDF_CAD) {
    snprintf(sum, sizeof(sum), "MT %.3f + %s %.3f | MC %.3f",
             PROFILES[0].freqMhz, MT_PRESETS[g_mt2PresetIdx].shortName,
             PROFILES[2].freqMhz, PROFILES[1].freqMhz);
  } else {
    snprintf(sum, sizeof(sum), "MT %.3f SF%u  |  MC %.3f SF%u CR4/%u",
             PROFILES[0].freqMhz, unsigned(PROFILES[0].sf),
             PROFILES[1].freqMhz, unsigned(PROFILES[1].sf), unsigned(PROFILES[1].cr));
  }
  g.fillRoundRect(8, 189, 304, 19, 4, C_CARD2);
  g.drawRoundRect(8, 189, 304, 19, 4, C_LINE);
  g.setTextColor(C_CYAN);
  g.drawCenterString(sum, 160, 194);
  drawToast(g);
}

template <typename GFX>
static void drawCustomRf(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  bool isMt = (g_crfNet == 0);
  const auto& c = g_customRf[g_crfNet];
  const auto& p = PROFILES[g_crfNet];

  // Header tabs: [MT RF] [MC RF] [RESET] [DONE]
  g.setFont(&fonts::DejaVu9);
  g.fillRoundRect(8, 64, 96, 15, 4, isMt ? C_MT : C_CARD);
  g.drawRoundRect(8, 64, 96, 15, 4, C_MT);
  g.setTextColor(isMt ? C_BG : C_MT);
  g.drawCenterString("MT CUSTOM", 56, 67);

  g.fillRoundRect(108, 64, 96, 15, 4, !isMt ? C_MC : C_CARD);
  g.drawRoundRect(108, 64, 96, 15, 4, C_MC);
  g.setTextColor(!isMt ? C_BG : C_MC);
  g.drawCenterString("MC CUSTOM", 156, 67);

  g.fillRoundRect(210, 64, 50, 15, 4, C_CARD2);
  g.drawRoundRect(210, 64, 50, 15, 4, C_GOLD);
  g.setTextColor(C_GOLD);
  g.drawCenterString("RST", 235, 67);

  g.fillRoundRect(264, 64, 48, 15, 4, C_CARD2);
  g.drawRoundRect(264, 64, 48, 15, 4, C_LINE);
  g.setTextColor(C_SOFT);
  g.drawCenterString("DONE", 288, 67);

  char v0[24], v1[30], v2[24], v3[24], v4[32];
  snprintf(v0, sizeof(v0), "%s >", c.enabled ? "CUSTOM ON" : "PRESET (AUTO)");
  snprintf(v1, sizeof(v1), "%.3f MHz  [E] >", p.freqMhz);
  snprintf(v2, sizeof(v2), "SF%u (7-12) >", unsigned(p.sf));
  snprintf(v3, sizeof(v3), "%.1f kHz >", p.bwKhz);
  snprintf(v4, sizeof(v4), "CR 4/%u  |  Pre %u >", unsigned(p.cr), unsigned(p.preamble));

  const char* labels[5] = {
    "[1] Override",
    "[2] Freq MHz",
    "[3] Spread SF",
    "[4] Bandwidth",
    "[5/6] CR / Pre"
  };
  const char* vals[5] = { v0, v1, v2, v3, v4 };
  uint16_t vCols[5] = { c.enabled ? C_GOLD : C_MUTED, C_CYAN, C_MT, C_TEXT, C_SOFT };

  for (int i = 0; i < 5; ++i) {
    int y = 82 + i * 21;
    bool sel = (g_crfRow == i);
    g.fillRoundRect(8, y, 304, 19, 4, sel ? C_CARD2 : C_CARD);
    g.drawRoundRect(8, y, 304, 19, 4, sel ? C_RED : C_LINE);
    if (sel) g.fillRect(8, y + 3, 3, 13, C_RED);
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(sel ? C_TEXT : C_SOFT);
    g.drawString(labels[i], 15, y + 5);
    g.setTextColor(vCols[i]);
    g.drawRightString(vals[i], 304, y + 5);
  }

  // Bottom live RF bar
  char sum[64];
  snprintf(sum, sizeof(sum), "%s %.3f · SF%u · %.1fk · CR4/%u · P%u",
           isMt ? "MT" : "MC", p.freqMhz, unsigned(p.sf), p.bwKhz, unsigned(p.cr), unsigned(p.preamble));
  g.fillRoundRect(8, 189, 304, 19, 4, C_CARD2);
  g.drawRoundRect(8, 189, 304, 19, 4, c.enabled ? C_GOLD : C_LINE);
  g.setTextColor(c.enabled ? C_GOLD : C_CYAN);
  g.drawCenterString(sum, 160, 194);
  drawToast(g);
}

template <typename GFX>
static void drawRfSuite(GFX& g) {
  g.fillRect(0, 63, 320, 151, C_BG);
  g.setFont(&fonts::DejaVu9);

  // Top 5-mode bar: [SUB-G] [FOX] [2.4G] [SKY] [RADAR] [X]
  const bool t0 = (g_rfTab == rf::RF_TAB_SUBGHZ);
  const bool t1 = (g_rfTab == rf::RF_TAB_FOXHUNT);
  const bool t2 = (g_rfTab == rf::RF_TAB_SDR24);
  const bool t3 = (g_rfTab == rf::RF_TAB_SKYSPY);
  const bool t4 = (g_rfTab == rf::RF_TAB_RADAR);
  const uint16_t skyCol = (g_skyTable.count() > 0) ? C_RED_HI : C_MC_VIO;

  g.fillRoundRect(5, 64, 52, 15, 4, t0 ? C_MT : C_CARD);
  g.drawRoundRect(5, 64, 52, 15, 4, C_MT);
  g.setTextColor(t0 ? C_BG : C_MT);
  g.drawCenterString("SUB-G", 31, 67);

  g.fillRoundRect(60, 64, 48, 15, 4, t1 ? C_GOLD : C_CARD);
  g.drawRoundRect(60, 64, 48, 15, 4, C_GOLD);
  g.setTextColor(t1 ? C_BG : C_GOLD);
  g.drawCenterString("FOX", 84, 67);

  g.fillRoundRect(111, 64, 50, 15, 4, t2 ? C_CYAN : C_CARD);
  g.drawRoundRect(111, 64, 50, 15, 4, C_CYAN);
  g.setTextColor(t2 ? C_BG : C_CYAN);
  g.drawCenterString("2.4G", 136, 67);

  g.fillRoundRect(164, 64, 50, 15, 4, t3 ? skyCol : C_CARD);
  g.drawRoundRect(164, 64, 50, 15, 4, skyCol);
  g.setTextColor(t3 ? C_BG : skyCol);
  g.drawCenterString("SKY", 189, 67);

  g.fillRoundRect(217, 64, 60, 15, 4, t4 ? C_MT : C_CARD);
  g.drawRoundRect(217, 64, 60, 15, 4, C_MT);
  g.setTextColor(t4 ? C_BG : C_MT);
  g.drawCenterString("RADAR", 247, 67);

  g.fillRoundRect(280, 64, 35, 15, 4, C_CARD2);
  g.drawRoundRect(280, 64, 35, 15, 4, C_LINE);
  g.setTextColor(C_SOFT);
  g.drawCenterString("EXIT", 297, 67);

  if (g_rfTab == rf::RF_TAB_SUBGHZ || g_rfTab == rf::RF_TAB_SDR24) {
    // Live 76-bin spectrum + peak-hold graph (y = 81..134, h = 54)
    const int gx = 8, gy = 81, gw = 304, gh = 54;
    g.fillRect(gx, gy, gw, gh, C_CARD);
    g.drawRect(gx, gy, gw, gh, C_LINE);
    g.drawFastHLine(gx + 1, gy + 18, gw - 2, 0x1083);
    g.drawFastHLine(gx + 1, gy + 36, gw - 2, 0x1083);

    // Reference channel markers (MT & MC on Sub-GHz, Wi-Fi Ch1/6/11 on 2.4G Wi-Fi fallback)
    if (t0) {
      int mtB = g_rfWf.freqToBin(PROFILES[0].freqMhz);
      int mcB = g_rfWf.freqToBin(PROFILES[1].freqMhz);
      int mt2B = g_dualMtActive ? g_rfWf.freqToBin(PROFILES[2].freqMhz) : -1;
      if (mtB >= 0) {
        int mx = gx + mtB * 4 + 1;
        for (int yy = gy + 2; yy < gy + gh - 2; yy += 4) g.drawFastVLine(mx, yy, 2, C_MT);
        g.setTextColor(C_MT);
        g.drawString("MT", constrain(mx - 6, gx + 2, gx + gw - 18), gy + 2);
      }
      if (mt2B >= 0) {
        int m2x = gx + mt2B * 4 + 1;
        for (int yy = gy + 2; yy < gy + gh - 2; yy += 4) g.drawFastVLine(m2x, yy, 2, C_GOLD);
        g.setTextColor(C_GOLD);
        g.drawString(MT_PRESETS[g_mt2PresetIdx].shortName, constrain(m2x - 6, gx + 2, gx + gw - 18), gy + 20);
      }
      if (mcB >= 0) {
        int cx = gx + mcB * 4 + 1;
        for (int yy = gy + 2; yy < gy + gh - 2; yy += 4) g.drawFastVLine(cx, yy, 2, C_CYAN);
        g.setTextColor(C_CYAN);
        g.drawString("MC", constrain(cx - 6, gx + 2, gx + gw - 18), gy + 11);
      }
    } else if (!espsdr::hasRawIqSdr()) {
      const float chF[3] = {2412.0f, 2437.0f, 2462.0f};
      const char* chL[3] = {"1", "6", "11"};
      g.setTextColor(C_MUTED);
      for (int k = 0; k < 3; ++k) {
        int b = g_rfWf.freqToBin(chF[k]);
        if (b >= 0) g.drawCenterString(chL[k], gx + b * 4 + 2, gy + 2);
      }
    } else {
      // Center LO marker for 16 MHz raw I/Q span
      int cx = gx + gw / 2;
      for (int yy = gy + 2; yy < gy + gh - 2; yy += 4) g.drawFastVLine(cx, yy, 2, C_RED_HI);
    }

    for (int b = 0; b < rf::SPEC_BINS; ++b) {
      uint8_t curN = rf::dbmToNorm(float(g_rfWf.curDbm[b]), g_rfWf.minDbm, g_rfWf.maxDbm);
      uint8_t pkN  = rf::dbmToNorm(float(g_rfWf.peakDbm[b]), g_rfWf.minDbm, g_rfWf.maxDbm);
      int bh = (int(curN) * (gh - 4)) / 255;
      int ph = (int(pkN)  * (gh - 4)) / 255;
      int bx = gx + b * 4;
      if (bh > 0) {
        g.fillRect(bx, gy + gh - 2 - bh, 3, bh, rf::heatColor565(curN));
      }
      if (ph > 0) {
        g.drawFastHLine(bx, gy + gh - 2 - ph, 3, C_GOLD);
      }
    }

    // 40-row scrolling color waterfall (y = 137..176, h = 40)
    const int wy = 137;
    for (int r = 0; r < rf::WF_ROWS; ++r) {
      const uint8_t* row = g_rfWf.rowByAge(r);
      for (int b = 0; b < rf::SPEC_BINS; ++b) {
        g.drawFastHLine(gx + b * 4, wy + r, 4, rf::heatColor565(row[b]));
      }
    }
    g.drawRect(gx, wy - 1, gw, rf::WF_ROWS + 2, C_LINE);

    // Interactive footer bar (y = 180..209)
    float pkFreq = g_rfWf.binFreqMhz(g_rfWf.peakBin);
    int8_t pkDbm = g_rfWf.peakDbm[g_rfWf.peakBin];
    char info[56];
    if (t0) {
      const char* spLbl = (g_subSpanIdx == 0) ? "BAND" : ((g_subSpanIdx == 1) ? "DUAL" : "ZOOM");
      snprintf(info, sizeof(info), "[Z] %s %.1f-%.1f | PK %.2f %ddB",
               spLbl, g_rfWf.startMhz, g_rfWf.endMhz, pkFreq, int(pkDbm));
    } else if (espsdr::hasRawIqSdr()) {
      if (g_sdrUsbStream) {
        snprintf(info, sizeof(info), "%uM USB-IQ #%lu · %s %ddB",
                 unsigned(g_sdrCenterMhz), (unsigned long)g_sdrUsbFrames, g_sdrStats.tag, int(pkDbm));
      } else if (g_sdrStats.bleTotal > 0 && g_sdrCenterMhz >= 2396 && g_sdrCenterMhz <= 2486) {
        snprintf(info, sizeof(info), "%uM [%s] %s #%lu (%ddB)",
                 unsigned(g_sdrCenterMhz), SDR24_PRESET_LBL[g_sdrPresetIdx % SDR24_PRESET_COUNT],
                 g_sdrStats.tag, (unsigned long)g_sdrStats.bleTotal, int(pkDbm));
      } else {
        snprintf(info, sizeof(info), "%uM [%s] %s %ddB",
                 unsigned(g_sdrCenterMhz), SDR24_PRESET_LBL[g_sdrPresetIdx % SDR24_PRESET_COUNT],
                 g_sdrStats.tag, int(pkDbm));
      }
    } else {
      snprintf(info, sizeof(info), "2.4G CH1-14 | %s | PK %.0f %ddB",
               g_sdrStats.tag, pkFreq, int(pkDbm));
    }
    g.fillRoundRect(8, 181, 244, 18, 4, C_CARD2);
    g.drawRoundRect(8, 181, 244, 18, 4, t0 ? C_MT : (g_sdrUsbStream ? C_MT : (g_sdrStats.bleDetected ? C_GOLD : C_CYAN)));
    g.setTextColor(C_TEXT);
    g.drawString(info, 13, 186);

    const bool showUsbBtn = (!t0 && espsdr::hasRawIqSdr());
    g.fillRoundRect(256, 181, 56, 18, 4, showUsbBtn ? (g_sdrUsbStream ? C_MT_DK : C_CARD2) : (g_rfPaused ? C_RED_DK : C_CARD2));
    g.drawRoundRect(256, 181, 56, 18, 4, showUsbBtn ? (g_sdrUsbStream ? C_MT : C_CYAN) : (g_rfPaused ? C_RED : C_GOLD));
    g.setTextColor(showUsbBtn ? (g_sdrUsbStream ? C_MT : C_CYAN) : (g_rfPaused ? C_TEXT : C_GOLD));
    g.drawCenterString(showUsbBtn ? (g_sdrUsbStream ? "USB ON" : "[U] USB") : (g_rfPaused ? "PAUSED" : "[C] CLR"), 284, 186);

    g.setTextColor(C_MUTED);
    g.drawCenterString(t0 ? "Tap bar: Span · <-/->: Mode · Space: Pause"
                          : (espsdr::hasRawIqSdr() ? "RX-ONLY 1830-2799 MHz · [Z] Band · [U] USB IQ"
                                                   : "Live 2.4 GHz Wi-Fi spectrum · [C]: Clear Peaks"),
                       160, 202);
  } else if (g_rfTab == rf::RF_TAB_FOXHUNT) {
    // Tab 1: LoRa Foxhunt Signal Tracker (WhereFiCYD-2 Bell Curve + ouispy-foxhunter Geiger Cadence)
    const char* netLbl = (g_foxhunt.targetNet == 0) ? "MT" : ((g_foxhunt.targetNet == 1) ? "MC" : "MT+MC");
    char tgtStr[44];
    if (g_foxhunt.targetSender[0])
      snprintf(tgtStr, sizeof(tgtStr), "LOCK: %.16s (%s)", g_foxhunt.targetSender, netLbl);
    else if (g_foxhunt.lastSender[0])
      snprintf(tgtStr, sizeof(tgtStr), "ANY %s · Last: %.13s", netLbl, g_foxhunt.lastSender);
    else
      snprintf(tgtStr, sizeof(tgtStr), "HUNT: ANY %s NODE", netLbl);

    g.fillRoundRect(8, 81, 224, 16, 4, C_CARD2);
    g.drawRoundRect(8, 81, 224, 16, 4, C_LINE);
    g.setTextColor(C_GOLD);
    g.drawString(tgtStr, 13, 85);

    g.fillRoundRect(236, 81, 76, 16, 4, g_foxhunt.directOnly ? C_MT_DK : C_CARD2);
    g.drawRoundRect(236, 81, 76, 16, 4, g_foxhunt.directOnly ? C_MT : C_MUTED);
    g.setTextColor(g_foxhunt.directOnly ? C_MT : C_SOFT);
    g.drawCenterString(g_foxhunt.directOnly ? "[0] 0-HOP" : "[0] ALL HOP", 274, 85);

    // Gaussian Bell-Curve Arena (y = 99..168, h = 70)
    const int gx = 8, gy = 99, gw = 304, gh = 70;
    const int baseY = gy + gh - 3;
    g.fillRoundRect(gx, gy, gw, gh, 5, C_CARD);
    g.drawRoundRect(gx, gy, gw, gh, 5, C_LINE);

    if (g_foxhunt.hasSignal) {
      int pct  = rf::loraRssiToPct(g_foxhunt.fastRssi);
      int pPct = rf::loraRssiToPct(g_foxhunt.prevRssi);
      int bPct = rf::loraRssiToPct(g_foxhunt.bestRssi);
      float hNow  = 6.0f + (float(pct)  / 100.0f) * float(gh - 12);
      float hPrev = 6.0f + (float(pPct) / 100.0f) * float(gh - 12);
      const float cx = float(gx + gw / 2);
      const float sig = 56.0f;

      // Filled heat-ramp Gaussian = signal right now
      for (int x = gx + 2; x < gx + gw - 2; ++x) {
        float dx = float(x) - cx;
        float gxVal = expf(-(dx * dx) / (2.0f * sig * sig));
        int h = int(gxVal * hNow);
        if (h > 0) {
          uint8_t colV = uint8_t(constrain(int((0.20f + 0.80f * (float(pct) / 100.0f)) * (0.35f + 0.65f * gxVal) * 255.0f), 0, 255));
          g.drawFastVLine(x, baseY - h, h, rf::heatColor565(colV));
        }
      }
      // Crisp silver trailing outline = signal before last move (grow past it = WARMER)
      int prevY = -1;
      for (int x = gx + 2; x < gx + gw - 2; ++x) {
        float dx = float(x) - cx;
        int y = baseY - int(expf(-(dx * dx) / (2.0f * sig * sig)) * hPrev);
        if (prevY >= 0) {
          int yTop = min(y, prevY);
          g.drawFastVLine(x, yTop, abs(y - prevY) + 1, C_TEXT);
        }
        prevY = y;
      }
      // Dashed gold watermark = session BEST peak
      int bestY = baseY - int(6.0f + (float(bPct) / 100.0f) * float(gh - 12));
      for (int x = gx + 6; x < gx + gw - 42; x += 9) {
        g.drawFastHLine(x, bestY, 5, C_GOLD);
      }
      g.setTextColor(C_GOLD);
      g.drawString("BEST", gx + gw - 36, constrain(bestY - 4, gy + 3, baseY - 10));

      // Top-left live dBm + SNR LOS verdict + top-right continuous Geiger strobe indicator
      char rfStat[48];
      snprintf(rfStat, sizeof(rfStat), "%.0f dBm (%+.0fdB) · %s",
               g_foxhunt.fastRssi, g_foxhunt.diffDb(), rf::loraSnrVerdict(g_foxhunt.lastSnr));
      g.setTextColor(C_SOFT);
      g.drawString(rfStat, gx + 7, gy + 4);

      uint16_t geigBg = !g_foxhunt.soundClicks ? C_CARD2 : (g_foxhunt.geigerPulseOn ? C_GOLD : C_MT_DK);
      uint16_t geigBr = !g_foxhunt.soundClicks ? C_MUTED : (g_foxhunt.geigerPulseOn ? C_GOLD : C_MT);
      uint16_t geigFg = !g_foxhunt.soundClicks ? C_MUTED : (g_foxhunt.geigerPulseOn ? C_BG   : C_MT);
      g.fillRoundRect(gx + gw - 62, gy + 3, 58, 12, 3, geigBg);
      g.drawRoundRect(gx + gw - 62, gy + 3, 58, 12, 3, geigBr);
      g.setTextColor(geigFg);
      g.drawCenterString(g_foxhunt.soundClicks ? "[M] GEIG" : "[M] MUTE", gx + gw - 33, gy + 5);

      const char* lookupWho = g_foxhunt.targetSender[0] ? g_foxhunt.targetSender : g_foxhunt.lastSender;
      const NodeEntry* gpsNode = g_nodeDb.findBySenderLabel(g_foxhunt.targetNet, lookupWho);
      if (gpsNode && gpsNode->hasPos) {
        char gpsLine[48];
        if (g_hasFoxRefPos) {
          char rb[32];
          formatRangeBearing(g_foxRefLatE7, g_foxRefLonE7, gpsNode->latE7, gpsNode->lonE7, rb, sizeof(rb));
          snprintf(gpsLine, sizeof(gpsLine), "GPS: %s [G:ORIGIN]", rb);
        } else {
          snprintf(gpsLine, sizeof(gpsLine), "GPS %.4f,%.4f [G:REF]",
                   double(gpsNode->latE7) * 1e-7, double(gpsNode->lonE7) * 1e-7);
        }
        g.setTextColor(C_CYAN);
        g.drawString(gpsLine, gx + 7, gy + 15);
      }
    } else {
      g.setTextColor(C_SOFT);
      g.drawCenterString("Waiting for 0-hop LoRa packet...", 160, gy + 24);
      g.setTextColor(C_MUTED);
      g.drawCenterString("Tap [PING] to elicit echo or open msg -> [F TRACK]", 160, gy + 42);
    }

    // Bottom status + Warmer/Colder pill + [P] PING + [R] RESET (y = 172..209)
    uint16_t pillBg = C_CARD2, pillFg = C_SOFT;
    if (g_foxhunt.trend == rf::FOX_WARMER)      { pillBg = C_GOLD;   pillFg = C_BG; }
    else if (g_foxhunt.trend == rf::FOX_COLDER) { pillBg = C_MC;     pillFg = C_TEXT; }
    else if (g_foxhunt.trend == rf::FOX_STEADY) { pillBg = C_MT_DK;  pillFg = C_MT; }
    else if (g_foxhunt.trend == rf::FOX_LOST)   { pillBg = C_RED_DK; pillFg = C_RED_HI; }

    g.fillRoundRect(8, 173, 76, 20, 5, pillBg);
    g.drawRoundRect(8, 173, 76, 20, 5, pillFg == C_BG ? C_GOLD : pillFg);
    g.setTextColor(pillFg);
    g.drawCenterString(rf::foxTrendWord(g_foxhunt.trend), 46, 179);

    char scoreBuf[32];
    if (g_foxhunt.hasSignal) {
      int pct = rf::loraRssiToPct(g_foxhunt.fastRssi);
      snprintf(scoreBuf, sizeof(scoreBuf), "%d%% %s", pct, rf::foxProximityWord(pct));
    } else {
      snprintf(scoreBuf, sizeof(scoreBuf), "--%% (%lu rel)", (unsigned long)g_foxhunt.relayIgnored);
    }
    g.setTextColor(C_TEXT);
    g.drawString(scoreBuf, 90, 179);

    g.fillRoundRect(204, 173, 54, 20, 4, C_MT_DK);
    g.drawRoundRect(204, 173, 54, 20, 4, C_MT);
    g.setTextColor(C_MT);
    g.drawCenterString("P PING", 231, 179);

    g.fillRoundRect(262, 173, 50, 20, 4, C_CARD2);
    g.drawRoundRect(262, 173, 50, 20, 4, C_LINE);
    g.setTextColor(C_SOFT);
    g.drawCenterString("R RST", 287, 179);

    char sub[56];
    uint32_t gIv = g_foxhunt.hasSignal ? rf::geigerIntervalMs(rf::loraRssiToPct(g_foxhunt.fastRssi)) : 0u;
    if (g_foxhunt.soundClicks && gIv > 0) {
      snprintf(sub, sizeof(sub), "Geiger %lums | 0-hop:%lu | Peers:%u | [M] Mute",
               (unsigned long)gIv, (unsigned long)g_foxhunt.directHits, unsigned(g_nodeDb.count()));
    } else {
      snprintf(sub, sizeof(sub), "0-hop:%lu | Skip:%lu | Peers:%u | [M] Geiger",
               (unsigned long)g_foxhunt.directHits, (unsigned long)g_foxhunt.relayIgnored,
               unsigned(g_nodeDb.count()));
    }
    g.setTextColor(C_MUTED);
    g.drawCenterString(sub, 160, 199);
  } else if (g_rfTab == rf::RF_TAB_SKYSPY) {
    // Tab 3: SKY-SPY Passive Drone Remote ID (ASTM F3411) + UAV OUI + Camera Signature Recon
    const size_t nTracks = g_skyTable.count();
    const size_t nRid    = g_skyTable.remoteIdCount();
    const size_t nUav    = g_skyTable.uavCount();
    const size_t nCam    = g_skyTable.cameraCount();
    if (nTracks > 0 && g_skySelIdx >= nTracks) g_skySelIdx = 0;

    char stHdr[48];
#if !defined(NEXUS_BOARD_P45)
    snprintf(stHdr, sizeof(stHdr), "CH%u | UAV:%u CAM:%u | PKT:%lu",
             unsigned(g_skyCurCh), unsigned(nUav), unsigned(nCam),
             (unsigned long)g_skyTable.totalFrames());
#else
    snprintf(stHdr, sizeof(stHdr), "2.4G | UAV:%u CAM:%u | PKT:%lu",
             unsigned(nUav), unsigned(nCam), (unsigned long)g_skyTable.totalFrames());
#endif
    g.fillRoundRect(8, 81, 224, 16, 4, nTracks > 0 ? C_RED_DK : C_CARD2);
    g.drawRoundRect(8, 81, 224, 16, 4, nTracks > 0 ? C_RED_HI : C_LINE);
    g.setTextColor(nTracks > 0 ? C_GOLD : C_CYAN);
    g.drawString(stHdr, 13, 85);

    g.fillRoundRect(236, 81, 76, 16, 4, g_skyAudioAlerts ? C_MT_DK : C_CARD2);
    g.drawRoundRect(236, 81, 76, 16, 4, g_skyAudioAlerts ? C_MT : C_MUTED);
    g.setTextColor(g_skyAudioAlerts ? C_MT : C_MUTED);
    g.drawCenterString(g_skyAudioAlerts ? "[M] ALERT" : "[M] MUTED", 274, 85);

    // Main Sky-Spy Aircraft / Camera Telemetry Card (y = 99..169, h = 70)
    const int gx = 8, gy = 99, gw = 304, gh = 70;
    g.fillRoundRect(gx, gy, gw, gh, 5, C_CARD);
    const skyspy::SkyTrack* sel = (nTracks > 0) ? g_skyTable.byRecency(g_skySelIdx) : nullptr;
    uint16_t cardBorder = C_LINE;
    if (sel) {
      if (sel->isRemoteId) cardBorder = C_GOLD;
      else if (sel->isCamera) cardBorder = (sel->camConf >= skyspy::CAM_HIGH) ? C_RED_HI : C_GOLD;
      else cardBorder = C_MC_VIO;
    } else if (nRid > 0) {
      cardBorder = C_GOLD;
    }
    g.drawRoundRect(gx, gy, gw, gh, 5, cardBorder);

    if (!sel) {
      g.setTextColor(C_TEXT);
      g.drawCenterString("Passive Drone Remote ID + Camera Recon", 160, gy + 14);
      g.setTextColor(C_CYAN);
      g.drawCenterString("ASTM RID, UAVs, Flock / Axon / WatchGuard / Genetec", 160, gy + 31);
      g.setTextColor(C_MT);
      g.drawCenterString("Dual-Mesh LoRa (MT + MC) stays LIVE in background", 160, gy + 49);
    } else {
      char macTail[12];
      snprintf(macTail, sizeof(macTail), "%02X:%02X:%02X",
               unsigned(sel->mac[3]), unsigned(sel->mac[4]), unsigned(sel->mac[5]));
      const char* mainId = sel->uasId[0] ? sel->uasId : (sel->ssid[0] ? sel->ssid : macTail);
      const char* tag = sel->isRemoteId ? "RID"
                      : (sel->isCamera ? (sel->camConf >= skyspy::CAM_HIGH ? "CAM-HI" : "CAM-MD") : "UAV");

      char line1L[52], line1R[24];
      snprintf(line1L, sizeof(line1L), "[%s %u/%u] %s | %s",
               tag, unsigned(g_skySelIdx + 1), unsigned(nTracks),
               sel->vendor[0] ? sel->vendor : (sel->isCamera ? "Cam" : "UAV"),
               sel->isCamera && sel->camReason[0] ? sel->camReason : mainId);
      snprintf(line1R, sizeof(line1R), "%ddBm C%u", int(sel->rssi), unsigned(sel->channel));
      g.setTextColor(sel->isCamera ? (sel->camConf >= skyspy::CAM_HIGH ? C_RED_HI : C_GOLD)
                                   : (sel->isRemoteId ? C_GOLD : C_MC_VIO));
      drawTruncatedText(g, line1L, gx + 7, gy + 5, 224);
      g.setTextColor(C_MT);
      g.drawRightString(line1R, gx + gw - 7, gy + 5);

      char line2[56];
      if (sel->hasPos) {
        int alt = (sel->heightAglM > -900) ? int(sel->heightAglM) : int(sel->altGeoM);
        snprintf(line2, sizeof(line2), "UAV: %.5f, %.5f | ALT %dm",
                 double(sel->latE7) * 1e-7, double(sel->lonE7) * 1e-7, alt);
        g.setTextColor(C_TEXT);
      } else {
        snprintf(line2, sizeof(line2), "MAC %02X:%02X:%02X:%s | Peak %ddBm (%lu pkts)",
                 unsigned(sel->mac[0]), unsigned(sel->mac[1]), unsigned(sel->mac[2]),
                 macTail, int(sel->peakRssi), (unsigned long)sel->packets);
        g.setTextColor(C_SOFT);
      }
      drawTruncatedText(g, line2, gx + 7, gy + 19, gw - 14);

      char line3[56];
      if (sel->isRemoteId) {
        int spd = (sel->speedMps >= 0.0f) ? int(lroundf(sel->speedMps)) : 0;
        if (sel->headingDeg < 360u) {
          snprintf(line3, sizeof(line3), "SPD %d m/s | HDG %u deg (%s) | %s",
                   spd, unsigned(sel->headingDeg), cardinal8(int(sel->headingDeg)),
                   skyspy::uaTypeShort(sel->uaType));
        } else {
          snprintf(line3, sizeof(line3), "SPD %d m/s | TYPE %s | PKTS %lu",
                   spd, skyspy::uaTypeShort(sel->uaType), (unsigned long)sel->packets);
        }
        g.setTextColor(C_CYAN);
      } else if (sel->isCamera) {
        snprintf(line3, sizeof(line3), "SIG: %s | SSID: %s",
                 sel->camConf >= skyspy::CAM_HIGH ? "HIGH" : "MED (heuristic)",
                 sel->ssid[0] ? sel->ssid : "(OUI / probe)");
        g.setTextColor(C_CYAN);
      } else {
        snprintf(line3, sizeof(line3), "SSID: %s", sel->ssid[0] ? sel->ssid : "(hidden / probe frame)");
        g.setTextColor(C_CYAN);
      }
      drawTruncatedText(g, line3, gx + 7, gy + 33, gw - 14);

      char line4[54];
      if (sel->hasPilotPos && sel->hasPos) {
        char rb[28];
        formatRangeBearing(sel->pilotLatE7, sel->pilotLonE7, sel->latE7, sel->lonE7, rb, sizeof(rb));
        snprintf(line4, sizeof(line4), "PILOT %.4f,%.4f -> %s",
                 double(sel->pilotLatE7) * 1e-7, double(sel->pilotLonE7) * 1e-7, rb);
        g.setTextColor(C_GOLD);
      } else if (sel->hasPilotPos) {
        snprintf(line4, sizeof(line4), "PILOT: %.5f, %.5f",
                 double(sel->pilotLatE7) * 1e-7, double(sel->pilotLonE7) * 1e-7);
        g.setTextColor(C_GOLD);
      } else {
        uint32_t ageS = (millis() - sel->lastSeenMs) / 1000u;
        snprintf(line4, sizeof(line4), "Seen %lus ago · Tap card / Up/Dn to cycle UAVs", (unsigned long)ageS);
        g.setTextColor(C_MUTED);
      }
      g.drawString(line4, gx + 7, gy + 47);

      // Live RSSI proximity heat bar along bottom of card
      uint8_t norm = rf::dbmToNorm(float(sel->rssi), -102.0f, -34.0f);
      int barW = (int(norm) * (gw - 14)) / 255;
      g.fillRect(gx + 7, gy + 61, gw - 14, 4, C_CARD2);
      if (barW > 0) g.fillRect(gx + 7, gy + 61, barW, 4, rf::heatColor565(norm));
    }

    // Bottom action row: [T] ALERT MESH | [N] TGT | [C] CLEAR
    const char* tgtName = (g_target == TGT_MC) ? "MC" : ((g_target == TGT_BOTH) ? "MT+MC" : "MT");
    uint16_t tgtCol = (g_target == TGT_MC) ? C_MC : ((g_target == TGT_BOTH) ? C_RED_HI : C_MT);
    char alertLbl[24];
    snprintf(alertLbl, sizeof(alertLbl), "[T] SEND -> %s", tgtName);
    g.fillRoundRect(8, 173, 134, 20, 4, nTracks > 0 ? (g_target == TGT_MC ? C_MC_DK : C_MT_DK) : C_CARD2);
    g.drawRoundRect(8, 173, 134, 20, 4, nTracks > 0 ? tgtCol : C_LINE);
    g.setTextColor(nTracks > 0 ? tgtCol : C_MUTED);
    g.drawCenterString(alertLbl, 75, 179);

    char netBtn[20];
    snprintf(netBtn, sizeof(netBtn), "[N] %s", tgtName);
    g.fillRoundRect(146, 173, 86, 20, 4, C_CARD2);
    g.drawRoundRect(146, 173, 86, 20, 4, tgtCol);
    g.setTextColor(tgtCol);
    g.drawCenterString(netBtn, 189, 179);

    g.fillRoundRect(236, 173, 76, 20, 4, C_CARD2);
    g.drawRoundRect(236, 173, 76, 20, 4, C_GOLD);
    g.setTextColor(C_GOLD);
    g.drawCenterString("[C] CLEAR", 274, 179);

    g.setTextColor(C_MUTED);
    g.drawCenterString("ASTM F3411 + DJI/Autel/Parrot/Skydio OUI · USB JSON live", 160, 199);
  } else if (g_rfTab == rf::RF_TAB_RADAR) {
    // Polar Node Radar (left 150x128) + Selected Node & Encrypted DM Controls (right 154x128)
    const NodeEntry* nodes[64];
    size_t nNodes = collectRadarNodes(nodes, 64);
    if (g_radarSelIdx >= nNodes) g_radarSelIdx = 0;

    // Origin: pinned GPS origin if set, otherwise centroid of positioned nodes
    int32_t origLat = 0, origLon = 0;
    bool hasOrigin = g_hasFoxRefPos;
    if (hasOrigin) {
      origLat = g_foxRefLatE7; origLon = g_foxRefLonE7;
    } else {
      int64_t sLat = 0, sLon = 0;
      int cnt = 0;
      for (size_t i = 0; i < nNodes; ++i) {
        if (nodes[i]->hasPos) { sLat += nodes[i]->latE7; sLon += nodes[i]->lonE7; ++cnt; }
      }
      if (cnt > 0) { origLat = int32_t(sLat / cnt); origLon = int32_t(sLon / cnt); hasOrigin = true; }
    }

    // Compute auto-scale radius (min 500 m)
    float maxDist = 500.0f;
    if (hasOrigin) {
      for (size_t i = 0; i < nNodes; ++i) {
        if (!nodes[i]->hasPos) continue;
        float d = haversineMeters(origLat, origLon, nodes[i]->latE7, nodes[i]->lonE7);
        if (d > maxDist) maxDist = d;
      }
    }
    maxDist *= 1.15f;

    // Radar scope box (x=6..156, y=82..210)
    const int cx = 81, cy = 146, rad = 56;
    g.fillRoundRect(6, 82, 150, 128, 5, C_CARD);
    g.drawRoundRect(6, 82, 150, 128, 5, C_LINE);
    g.drawCircle(cx, cy, rad, 0x1244);
    g.drawCircle(cx, cy, (rad * 2) / 3, 0x1183);
    g.drawCircle(cx, cy, rad / 3, 0x1183);
    g.drawFastHLine(cx - rad, cy, rad * 2, 0x1142);
    g.drawFastVLine(cx, cy - rad, rad * 2, 0x1142);
    g.fillCircle(cx, cy, 2, C_GOLD);
    g.setFont(&fonts::DejaVu9);
    g.setTextColor(C_MUTED);
    g.drawCenterString("N", cx, cy - rad - 9);
    g.drawString("E", cx + rad + 2, cy - 4);
    g.drawString("W", cx - rad - 10, cy - 4);
    char rngLbl[16];
    if (maxDist >= 1000.0f) snprintf(rngLbl, sizeof(rngLbl), "%.1fkm", maxDist / 1000.0f);
    else snprintf(rngLbl, sizeof(rngLbl), "%.0fm", maxDist);
    g.drawString(rngLbl, 10, 198);
    if (g_radarRepeatersOnly) {
      g.setTextColor(C_GOLD);
      g.drawRightString("RPT", 152, 85);
    }

    // Plot each node (true GPS bearing/range if hasPos, else RSSI ring + deterministic angle)
    for (size_t i = 0; i < nNodes; ++i) {
      const NodeEntry* e = nodes[i];
      float frac = 0.5f, angRad = 0.0f;
      if (hasOrigin && e->hasPos) {
        float d = haversineMeters(origLat, origLon, e->latE7, e->lonE7);
        int brg = initialBearingDeg(origLat, origLon, e->latE7, e->lonE7);
        frac = min(1.0f, d / maxDist);
        angRad = (float(brg) - 90.0f) * (3.14159265f / 180.0f);
      } else {
        // Fallback: RSSI distance ring (-40 dBm = inner, -120 dBm = outer)
        frac = constrain((-e->lastRssi - 40.0f) / 80.0f, 0.18f, 0.92f);
        angRad = float((e->id * 137u) % 360u) * (3.14159265f / 180.0f);
      }
      int px = cx + int(lroundf(cosf(angRad) * frac * float(rad - 4)));
      int py = cy + int(lroundf(sinf(angRad) * frac * float(rad - 4)));
      bool isRpt = NodeTable<64>::isRepeater(*e);
      uint16_t col = isRpt ? C_GOLD : (e->net == 0 ? C_MT : C_CYAN);
      if (isRpt) g.fillTriangle(px, py - 4, px - 4, py + 3, px + 4, py + 3, col);
      else       g.fillCircle(px, py, 3, col);
      if (i == g_radarSelIdx) g.drawCircle(px, py, 6, C_TEXT);
    }

    // Right panel: Node details + [OK] DM + [A] ANNOUNCE + [R] RPT
    g.fillRoundRect(160, 82, 154, 128, 5, C_CARD);
    g.drawRoundRect(160, 82, 154, 128, 5, C_LINE);
    if (nNodes == 0) {
      g.setTextColor(C_GOLD);
      g.drawCenterString("NO NODES HEARD", 237, 102);
      g.setTextColor(C_SOFT);
      g.drawCenterString("Listening MT+MC...", 237, 118);
      g.setTextColor(C_CYAN);
      g.drawCenterString("Press OK to Announce", 237, 134);
    } else {
      const NodeEntry* s = nodes[g_radarSelIdx];
      char hdr[24];
      snprintf(hdr, sizeof(hdr), "%s %u/%u", s->net == 0 ? "MT" : "MC",
               unsigned(g_radarSelIdx + 1), unsigned(nNodes));
      g.setTextColor(s->net == 0 ? C_MT : C_CYAN);
      g.drawString(hdr, 166, 87);
      if (s->hasPubKey) {
        g.setTextColor(C_GOLD);
        g.drawRightString("PKI OK", 308, 87);
      }
      const char* nm = s->longName[0] ? s->longName : (s->shortName[0] ? s->shortName : "Unknown");
      g.setTextColor(C_TEXT);
      drawTruncatedText(g, nm, 166, 101, 142);

      char rfL[32];
      snprintf(rfL, sizeof(rfL), "%.0fdBm SNR%+.1f %uh", s->lastRssi, s->lastSnr, unsigned(s->lastHops));
      g.setTextColor(C_SOFT);
      drawTruncatedText(g, rfL, 166, 115, 142);

      char posL[32];
      if (hasOrigin && s->hasPos) {
        formatRangeBearing(origLat, origLon, s->latE7, s->lonE7, posL, sizeof(posL));
        g.setTextColor(C_CYAN);
      } else {
        snprintf(posL, sizeof(posL), s->hasPubKey ? "E2E DM Ready" : "No PKI key yet");
        g.setTextColor(s->hasPubKey ? C_MT : C_MUTED);
      }
      drawTruncatedText(g, posL, 166, 129, 142);

      // Action buttons inside right card
      g.fillRoundRect(166, 146, 142, 18, 4, s->hasPubKey ? C_MT_DK : C_CARD2);
      g.drawRoundRect(166, 146, 142, 18, 4, s->hasPubKey ? C_MT : C_LINE);
      g.setTextColor(s->hasPubKey ? C_MT : C_MUTED);
      g.drawCenterString(s->hasPubKey ? "[OK] ENCRYPTED DM" : "WAIT FOR KEY", 237, 151);
    }
    // Bottom two mini buttons: [A] ANN | [R] RPT
    g.fillRoundRect(166, 168, 69, 18, 4, C_MC_DK);
    g.drawRoundRect(166, 168, 69, 18, 4, C_CYAN);
    g.setTextColor(C_CYAN);
    g.drawCenterString("[A] ANN", 200, 173);

    g.fillRoundRect(239, 168, 69, 18, 4, g_radarRepeatersOnly ? C_GOLD : C_CARD2);
    g.drawRoundRect(239, 168, 69, 18, 4, C_GOLD);
    g.setTextColor(g_radarRepeatersOnly ? C_BG : C_GOLD);
    g.drawCenterString("[R] RPT", 273, 173);

    g.setTextColor(C_MUTED);
    g.drawCenterString("UP/DN Node · OK DM", 237, 193);
  }
  drawToast(g);
}

template <typename GFX>
static void renderScene(GFX& g) {
  drawTopBar(g);
  switch (g_screen) {
    case SCR_HOME:      drawHome(g); break;
    case SCR_COMPOSE:   drawCompose(g); break;
    case SCR_INBOX:     drawInbox(g); break;
    case SCR_LOG:       drawLog(g); break;
    case SCR_SETTINGS:  drawSettings(g); break;
    case SCR_CHANNELS:  drawChannels(g); break;
    case SCR_OTA:       drawOta(g); break;
    case SCR_REGION:    drawRegion(g); break;
    case SCR_CUSTOM_RF: drawCustomRf(g); break;
    case SCR_MSG:       drawMessage(g); break;
    case SCR_RF:        drawRfSuite(g); break;
  }
  drawBottomTabs(g);
}

#if defined(NEXUS_BOARD_P45)
static void drawP45Sidebar(LGFX_Sprite& s) {
  s.fillScreen(0x0410);
  drawGradRect(s, 0, 0, P45_SIDE_W, 88, 22, 4, 10, 3, 2, 5);
  s.drawFastVLine(0, 0, P45_LCD_H, C_RED);
  s.drawFastVLine(1, 0, P45_LCD_H, C_RED_DK);

  s.setFont(&fonts::DejaVu9);
  s.setTextColor(C_SOFT);
  s.drawCenterString("P4 COMMAND DECK", 80, 7);
  s.setFont(&fonts::DejaVu12);
  s.setTextColor(C_CYAN);
  s.drawCenterString("5\" IPS 800x480", 80, 22);

  // Rear Wireless DIP switch + Battery status pill
  bool swOk = p45IsWirelessSwitchOn();
  uint16_t swBg = swOk ? (g_radioReady ? C_MT_DK : C_CARD2) : C_RED_DK;
  uint16_t swBr = swOk ? (g_radioReady ? C_MT : C_GOLD) : C_RED;
  s.fillRoundRect(8, 44, 144, 18, 5, swBg);
  s.drawRoundRect(8, 44, 144, 18, 5, swBr);
  s.setFont(&fonts::DejaVu9);
  s.setTextColor(swOk ? (g_radioReady ? C_MT : C_GOLD) : C_TEXT);
  s.drawCenterString(swOk ? (g_radioReady ? "DIP: SX1262 LIVE" : "DIP OK · NO RADIO")
                          : "FLIP DIP -> LORA!", 80, 49);

  P45BatStatus bs = p45ReadBatteryStatus();
  char pwr[28];
  if (bs.usbOnly) snprintf(pwr, sizeof(pwr), "USB-C POWER · 32M PSRAM");
  else snprintf(pwr, sizeof(pwr), "BAT %.2fV (%u%%)%s", bs.volts, unsigned(bs.pct), bs.state == 1 ? " +" : "");
  s.setTextColor(C_GOLD);
  s.drawCenterString(pwr, 80, 69);
  s.drawFastHLine(2, 88, P45_SIDE_W - 2, C_RED);

  // Live Dual-Mesh Mini Monitor (always visible across all screens)
  for (int i = 0; i < 2; ++i) {
    int y = 94 + i * 44;
    uint16_t col = (i == 0) ? C_MT : C_MC;
    s.fillRoundRect(8, y, 144, 40, 6, i == 0 ? C_MT_DK : C_MC_DK);
    s.drawRoundRect(8, y, 144, 40, 6, col);
    s.setFont(&fonts::DejaVu9);
    s.setTextColor(col);
    s.drawString(i == 0 ? "MESHTASTIC" : "MESHCORE", 15, y + 5);
    char fr[16];
    if (i == 0 && g_dualMtActive && g_mode == MODE_EDF_CAD)
      snprintf(fr, sizeof(fr), "%.1f+%.1f", PROFILES[0].freqMhz, PROFILES[2].freqMhz);
    else
      snprintf(fr, sizeof(fr), "%.3f", PROFILES[i].freqMhz);
    s.setTextColor(C_SOFT);
    s.drawRightString(fr, 145, y + 5);
    char cnt[40];
    snprintf(cnt, sizeof(cnt), "MSG %d  RAW %lu  TX %lu",
             inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, i == 0 ? INBOX_MT : INBOX_MC),
             (unsigned long)g_rxCount[i], (unsigned long)g_txCount[i]);
    s.setTextColor(C_TEXT);
    s.drawString(cnt, 15, y + 22);
  }

  // Thumb Touch D-Pad & Action Deck (y = 186..474)
  struct SideBtn { int x, y, w, h; const char* lbl; uint16_t bg; uint16_t br; uint16_t fg; };
  const bool inCompose = (g_screen == SCR_COMPOSE);
  const SideBtn btns[8] = {
    {  8, 188,  70, 52, "UP",                      C_CARD2, C_CYAN, C_TEXT },
    { 82, 188,  70, 52, "DOWN",                    C_CARD2, C_CYAN, C_TEXT },
    {  8, 246,  70, 52, "LEFT",                    C_CARD2, C_SOFT, C_SOFT },
    { 82, 246,  70, 52, "RIGHT",                   C_CARD2, C_SOFT, C_SOFT },
    {  8, 304,  70, 52, inCompose ? "SEND" : "ENTER", C_MT_DK, C_MT, C_MT },
    { 82, 304,  70, 52, "BACK",                    C_RED_DK, C_RED, C_TEXT },
    {  8, 362, 144, 50, g_relayEnabled ? "AUTO-RELAY: ON" : "AUTO-RELAY: OFF",
                        g_relayEnabled ? C_MT_DK : C_CARD, g_relayEnabled ? C_MT : C_GOLD,
                        g_relayEnabled ? C_MT : C_GOLD },
    {  8, 418, 144, 52, "QUICK COMPOSE",           C_MAGENTA, C_RED_HI, C_TEXT },
  };
  s.setFont(&fonts::DejaVu12);
  for (int i = 0; i < 8; ++i) {
    const auto& b = btns[i];
    s.fillRoundRect(b.x, b.y, b.w, b.h, 7, b.bg);
    s.drawRoundRect(b.x, b.y, b.w, b.h, 7, b.br);
    s.setTextColor(b.fg);
    s.drawCenterString(b.lbl, b.x + b.w / 2, b.y + (b.h - 12) / 2);
  }
}
#endif

static void renderUi() {
  if (g_hasSprite) {
    renderScene(spr);
#if defined(NEXUS_BOARD_P45)
    if (g_hasSideSprite) drawP45Sidebar(g_p45SideSpr);
    p45PresentFrame(spr, g_hasSideSprite ? &g_p45SideSpr : nullptr);
#else
    spr.pushSprite(0, 0);
#endif
  } else {
    renderScene(tft);
  }
  g_dirty = false;
  g_lastUiMs = millis();
}

// ---------- Input Handling (QWERTY + Trackball + GT911 Touch + USB JSON) ----------
static void openEditor(EditMode mode) {
  if (g_screen == SCR_RF) leaveRfSuite(SCR_HOME);
  g_editMode = mode;
  g_vkSymbols = false;
  g_vkCase = (mode == EDIT_CALLSIGN) ? 2 : 0; // CAPS for callsigns, lowercase abc for messages/channels
  if (mode == EDIT_CALLSIGN) {
    strncpy(g_draft, g_callsign, sizeof(g_draft) - 1);
    g_draft[sizeof(g_draft) - 1] = '\0';
    g_draftLen = int(strlen(g_draft));
  } else if (mode == EDIT_MT_CH) {
    strncpy(g_draft, g_mtCh[g_chEditSlot].name, sizeof(g_draft) - 1);
    g_draft[sizeof(g_draft) - 1] = '\0';
    g_draftLen = int(strlen(g_draft));
  } else if (mode == EDIT_MT_KEY) {
    g_draft[0] = '\0';
    g_draftLen = 0;
  } else if (mode == EDIT_MC_CH) {
    strncpy(g_draft, g_mcCh[g_chEditSlot].name, sizeof(g_draft) - 1);
    g_draft[sizeof(g_draft) - 1] = '\0';
    g_draftLen = int(strlen(g_draft));
  } else if (mode == EDIT_FREQ) {
    snprintf(g_draft, sizeof(g_draft), "%.3f", PROFILES[g_crfNet].freqMhz);
    g_draftLen = int(strlen(g_draft));
    g_vkSymbols = true; // L2 Pro opens directly on numeric row for frequency entry!
  } else {
    g_draft[0] = '\0';
    g_draftLen = 0;
  }
  g_screen = SCR_COMPOSE;
#if defined(NEXUS_HAS_DPAD_VK)
  g_vkActive = true;
  g_vkRow = 1;
  g_vkCol = 0;
#endif
  g_dirty = true;
}

static Screen cancelEditorScreen() {
  if (g_editMode == EDIT_DM) return SCR_RF;
  if (g_editMode == EDIT_FREQ) return SCR_CUSTOM_RF;
  if (g_editMode == EDIT_MT_CH || g_editMode == EDIT_MC_CH || g_editMode == EDIT_MT_KEY) return SCR_CHANNELS;
  if (g_editMode == EDIT_CALLSIGN) return SCR_SETTINGS;
  return g_msgCancelScreen;
}

static void openDmComposer(const NodeEntry& peer) {
  g_dmPeerNet = peer.net;
  g_dmPeerId  = peer.id;
  memcpy(g_dmPeerPub, peer.pubKey, 32);
  const char* nm = peer.longName[0] ? peer.longName : (peer.shortName[0] ? peer.shortName : "Peer");
  strncpy(g_dmPeerName, nm, sizeof(g_dmPeerName) - 1);
  g_dmPeerName[sizeof(g_dmPeerName) - 1] = '\0';
  openEditor(EDIT_DM);
}

static void setInboxFilter(InboxFilter f, bool syncTarget = true) {
  g_inboxFilter = f;
  g_inboxScroll = 0;
  g_inboxSel = 0;
  if (syncTarget) {
    if (f == INBOX_MT) g_target = TGT_MT;
    else if (f == INBOX_MC) g_target = TGT_MC;
  }
  g_dirty = true;
}

static void openInbox(InboxFilter f, bool syncTarget = true) {
  if (g_screen == SCR_RF) leaveRfSuite(SCR_INBOX);
  else g_screen = SCR_INBOX;
  setInboxFilter(f, syncTarget);
}

static void openCompose(bool editName = false) {
  if (!editName) {
    g_msgCancelScreen = (g_screen == SCR_INBOX || g_screen == SCR_MSG) ? g_screen : SCR_HOME;
    if (g_screen == SCR_INBOX) {
      if (g_inboxFilter == INBOX_MT) g_target = TGT_MT;
      else if (g_inboxFilter == INBOX_MC) g_target = TGT_MC;
    }
  }
  openEditor(editName ? EDIT_CALLSIGN : EDIT_MSG);
}

static void openChannels(uint8_t net) {
  if (g_screen == SCR_RF) leaveRfSuite(SCR_CHANNELS);
  g_chEditNet = (net == 1) ? 1 : 0;
  g_chEditSlot = (g_chEditNet == 0) ? g_mtChIdx : g_mcChIdx;
  g_chActFocus = false;
  g_chActIdx = 0;
  g_screen = SCR_CHANNELS;
  g_dirty = true;
}

static void selectChannelSlot(uint8_t net, uint8_t slot) {
  slot %= MAX_CH;
  if (net == 0) {
    g_mtChIdx = slot;
    prefs.putUChar("mt_idx", g_mtChIdx);
    char msg[44];
    snprintf(msg, sizeof(msg), "MT -> CH%u %s", unsigned(slot), g_mtCh[slot].name);
    showToast(msg);
  } else {
    g_mcChIdx = slot;
    prefs.putUChar("mc_idx", g_mcChIdx);
    char msg[44];
    snprintf(msg, sizeof(msg), "MC -> CH%u %s", unsigned(slot), g_mcCh[slot].name);
    showToast(msg);
  }
  g_dirty = true;
}

static void saveWifiCreds(const char* ssid, const char* pass) {
  strncpy(g_wifiSsid, ssid ? ssid : "", sizeof(g_wifiSsid) - 1);
  g_wifiSsid[sizeof(g_wifiSsid) - 1] = '\0';
  strncpy(g_wifiPass, pass ? pass : "", sizeof(g_wifiPass) - 1);
  g_wifiPass[sizeof(g_wifiPass) - 1] = '\0';
  prefs.putString("wifi_ssid", g_wifiSsid);
  prefs.putString("wifi_pass", g_wifiPass);
}

static void phoneJsonEsc(String& out, const char* s) {
  out += '"';
  if (s) {
    for (const char* p = s; *p; ++p) {
      if (*p == '"' || *p == '\\') { out += '\\'; out += *p; }
      else if (uint8_t(*p) >= 0x20) out += *p;
    }
  }
  out += '"';
}

static void performDeviceReboot();
static void performDevicePowerOff();
static uint8_t  g_phonePendingPwr = 0; // 1=reboot, 2=poweroff
static uint32_t g_phonePendingPwrMs = 0;

static void buildPhoneStateJson(String& out) {
  uint32_t scans = 0, hits = 0, falseCad = 0;
  for (int i = 0; i < g_edf.profileCount(); ++i) {
    scans    += g_edf.slot(i).cadCount;
    hits     += g_edf.slot(i).hitCount;
    falseCad += g_edf.slot(i).falseAlarmCount;
  }
  int mtMsgs = 0, mcMsgs = 0;
  for (int i = 0; i < g_inboxCount; ++i) {
    int idx = (g_inboxHead - 1 - i + MAX_INBOX) % MAX_INBOX;
    if (!g_inbox[idx].text[0]) continue;
    if (g_inbox[idx].net == 0) mtMsgs++; else mcMsgs++;
  }
  out += "{\"board\":"; phoneJsonEsc(out, BOARD_NAME);
  out += ",\"fw\":"; phoneJsonEsc(out, FW_VER);
  out += ",\"callsign\":"; phoneJsonEsc(out, g_callsign);
  out += ",\"region\":"; phoneJsonEsc(out, REGIONS[g_regionIdx].code);
  out += ",\"regionIdx\":"; out += String(g_regionIdx);
  out += ",\"regions\":[";
  for (size_t i = 0; i < REGION_COUNT; ++i) {
    if (i) out += ',';
    phoneJsonEsc(out, REGIONS[i].code);
  }
  out += "],\"mode\":"; out += String(int(g_mode));
  out += ",\"relay\":"; out += g_relayEnabled ? "true" : "false";
  out += ",\"radio\":"; out += g_radioReady ? "true" : "false";
  out += ",\"bat\":"; out += String(readBatteryVolts(), 2);
  out += ",\"txPwr\":"; out += String(int(g_txPower));
  out += ",\"bright\":"; out += String(int(g_brightIdx & 3));
  out += ",\"scrTo\":"; out += String(int(g_scrTimeoutIdx & 3));
  out += ",\"updChk\":"; out += String(int(g_updCheckIdx & 3));
  out += ",\"wifiSsid\":"; phoneJsonEsc(out, g_wifiSsid);
  out += ",\"mtPreset\":"; phoneJsonEsc(out, MT_PRESETS[g_mtPresetIdx].name);
  out += ",\"mtPresetIdx\":"; out += String(g_mtPresetIdx);
  out += ",\"mtFreq\":"; out += String(PROFILES[0].freqMhz, 2);
  out += ",\"mcFreq\":"; out += String(PROFILES[1].freqMhz, 3);
  out += ",\"mtChIdx\":"; out += String(g_mtChIdx);
  out += ",\"mcChIdx\":"; out += String(g_mcChIdx);
  out += ",\"mtCh\":"; phoneJsonEsc(out, g_mtCh[g_mtChIdx].name);
  out += ",\"mcCh\":"; phoneJsonEsc(out, g_mcCh[g_mcChIdx].name);
  out += ",\"mcPath\":"; out += String(g_mcPathBytes);
  out += ",\"mtChs\":[";
  for (int i = 0; i < MAX_CH; ++i) {
    if (i) out += ',';
    out += "{\"n\":"; phoneJsonEsc(out, g_mtCh[i].name);
    out += ",\"k\":"; out += String(g_mtCh[i].pskId);
    out += ",\"b\":"; out += String(g_mtCh[i].customPskLen == 32 ? 256 : 128);
    out += '}';
  }
  out += "],\"mcChs\":[";
  for (int i = 0; i < MAX_CH; ++i) {
    if (i) out += ',';
    out += "{\"n\":"; phoneJsonEsc(out, g_mcCh[i].name);
    out += '}';
  }
  out += "],\"mtMsgs\":"; out += String(mtMsgs);
  out += ",\"mcMsgs\":"; out += String(mcMsgs);
  out += ",\"mtRx\":"; out += String(g_rxCount[0]);
  out += ",\"mtTx\":"; out += String(g_txCount[0]);
  out += ",\"mtOk\":"; out += String(g_okCount[0]);
  out += ",\"mcRx\":"; out += String(g_rxCount[1]);
  out += ",\"mcTx\":"; out += String(g_txCount[1]);
  out += ",\"mcOk\":"; out += String(g_okCount[1]);
  out += ",\"mtHasRf\":"; out += g_hasRf[0] ? "true" : "false";
  out += ",\"mcHasRf\":"; out += g_hasRf[1] ? "true" : "false";
  out += ",\"mtRssi\":"; out += String(g_lastRssi[0], 1);
  out += ",\"mtSnr\":"; out += String(g_lastSnr[0], 1);
  out += ",\"mcRssi\":"; out += String(g_lastRssi[1], 1);
  out += ",\"mcSnr\":"; out += String(g_lastSnr[1], 1);
  out += ",\"scans\":"; out += String(scans);
  out += ",\"hits\":"; out += String(hits);
  out += ",\"falseCad\":"; out += String(falseCad);
  out += ",\"errors\":"; out += String(g_radioErrors);
  out += ",\"msgs\":[";
  int shown = 0;
  for (int i = 0; i < g_inboxCount && shown < 24; ++i) {
    int idx = (g_inboxHead - 1 - i + MAX_INBOX) % MAX_INBOX;
    const InboxEntry& e = g_inbox[idx];
    if (!e.text[0]) continue;
    if (shown++) out += ',';
    out += "{\"net\":"; out += String(e.net);
    out += ",\"tx\":"; out += e.isTx ? "true" : "false";
    out += ",\"ch\":"; phoneJsonEsc(out, e.chName);
    out += ",\"from\":"; phoneJsonEsc(out, e.sender);
    out += ",\"text\":"; phoneJsonEsc(out, e.text);
    out += ",\"rssi\":"; out += String(int(lroundf(e.rssi)));
    out += ",\"route\":"; phoneJsonEsc(out, e.routeInfo);
    out += '}';
  }
  out += "],\"nodes\":[";
  int nShown = 0;
  for (size_t i = 0; i < g_nodeDb.capacity() && nShown < 24; ++i) {
    const NodeEntry* e = g_nodeDb.at(i);
    if (!e) continue;
    if (nShown++) out += ',';
    const char* nm = e->longName[0] ? e->longName : (e->shortName[0] ? e->shortName : "Node");
    out += "{\"net\":"; out += String(e->net);
    out += ",\"id\":"; out += String(e->id);
    out += ",\"name\":"; phoneJsonEsc(out, nm);
    out += ",\"rssi\":"; out += String(int(lroundf(e->lastRssi)));
    out += ",\"snr\":"; out += String(e->lastSnr, 1);
    out += ",\"hops\":"; out += String(e->lastHops);
    out += ",\"pki\":"; out += e->hasPubKey ? "true" : "false";
    out += '}';
  }
  out += "],\"logs\":[";
  int lShown = 0;
  for (int i = 0; i < g_logCount && lShown < 24; ++i) {
    int idx = (g_logHead - 1 - i + MAX_LOG) % MAX_LOG;
    const LogEntry& l = g_log[idx];
    if (lShown++) out += ',';
    out += "{\"net\":"; out += String(l.net);
    out += ",\"tx\":"; out += l.isTx ? "true" : "false";
    out += ",\"dup\":"; out += l.isDup ? "true" : "false";
    out += ",\"type\":"; phoneJsonEsc(out, l.type);
    out += ",\"len\":"; out += String(l.len);
    out += ",\"rssi\":"; out += String(int(lroundf(l.rssi)));
    out += ",\"snr\":"; out += String(l.snr, 1);
    out += '}';
  }
  out += "]}";
}

static bool phoneSendCb(uint8_t tgt, const char* text) {
  if (!text || !*text) return false;
  sendCompose(TxTarget(constrain(int(tgt), 0, 2)), text);
  return true;
}

static bool phoneSendDmCb(uint8_t net, uint32_t peerId, const char* text) {
  const NodeEntry* peer = (net == 0) ? g_nodeDb.findMt(peerId) : g_nodeDb.findMc(nullptr, peerId);
  if (!peer || !peer->hasPubKey) return false;
  const char* nm = peer->longName[0] ? peer->longName : (peer->shortName[0] ? peer->shortName : "Peer");
  return sendEncryptedDm(net, peer->id, peer->pubKey, nm, text);
}

static bool phoneConfigCb(WebServer& srv, String& errOut) {
  int pg = srv.hasArg("page") ? srv.arg("page").toInt() : 0;
  bool rebuild = false;
  if (pg == 0) {
    if (srv.hasArg("callsign")) {
      String cs = srv.arg("callsign"); cs.trim();
      if (cs.length() > 0) {
        strncpy(g_callsign, cs.c_str(), sizeof(g_callsign) - 1);
        g_callsign[sizeof(g_callsign) - 1] = '\0';
        prefs.putString("callsign", g_callsign);
      }
    }
    if (srv.hasArg("mode")) {
      int m = constrain(srv.arg("mode").toInt(), 0, 2);
      g_mode = RxMode(m);
      prefs.putUChar("mode", uint8_t(g_mode));
      rebuild = true;
    }
    if (srv.hasArg("relay")) {
      g_relayEnabled = (srv.arg("relay").toInt() == 1);
    }
    if (srv.hasArg("mtPreset")) {
      int pre = srv.arg("mtPreset").toInt();
      if (pre >= 0 && pre < int(MT_PRESET_COUNT)) {
        g_mtPresetIdx = uint8_t(pre);
        prefs.putUChar("mt_pre", g_mtPresetIdx);
        rebuild = true;
      }
    }
    if (srv.hasArg("mtSlot")) {
      uint8_t sl = uint8_t(constrain(srv.arg("mtSlot").toInt(), 0, MAX_CH - 1));
      g_mtChIdx = sl;
      prefs.putUChar("mt_idx", g_mtChIdx);
      if (srv.hasArg("mtCh")) {
        String nm = srv.arg("mtCh"); nm.trim();
        if (nm.length() > 0) {
          strncpy(g_mtCh[sl].name, nm.c_str(), sizeof(g_mtCh[sl].name) - 1);
          g_mtCh[sl].name[sizeof(g_mtCh[sl].name) - 1] = '\0';
        }
      }
      if (srv.hasArg("mtKey")) {
        String keyStr = srv.arg("mtKey"); keyStr.trim();
        if (keyStr.length() > 0) {
          uint8_t keyBuf[32]; uint8_t keyLen = 0;
          if (!parsePrivateKey(keyStr.c_str(), keyBuf, keyLen)) {
            errOut = "Invalid MT key (use Base64 or 32/64-char Hex)";
            return false;
          }
          memcpy(g_mtCh[sl].customPsk, keyBuf, keyLen);
          g_mtCh[sl].customPskLen = keyLen;
          g_mtCh[sl].pskId = 0;
        }
      } else if (srv.hasArg("mtPsk")) {
        int pk = srv.arg("mtPsk").toInt();
        if (pk >= 1 && pk <= 10) g_mtCh[sl].pskId = uint8_t(pk);
      }
      saveMtChannel(sl);
      rebuild = true;
    }
    if (srv.hasArg("mcSlot")) {
      uint8_t sl = uint8_t(constrain(srv.arg("mcSlot").toInt(), 0, MAX_CH - 1));
      g_mcChIdx = sl;
      prefs.putUChar("mc_idx", g_mcChIdx);
      if (srv.hasArg("mcCh")) {
        String nm = srv.arg("mcCh"); nm.trim();
        if (nm.length() > 0) {
          strncpy(g_mcCh[sl].name, nm.c_str(), sizeof(g_mcCh[sl].name) - 1);
          g_mcCh[sl].name[sizeof(g_mcCh[sl].name) - 1] = '\0';
        }
      }
      saveMcChannel(sl);
    }
    if (srv.hasArg("mcPath")) {
      uint8_t pb = uint8_t(constrain(srv.arg("mcPath").toInt(), 1, 3));
      g_mcPathBytes = pb;
      prefs.putUChar("mc_path", g_mcPathBytes);
    }
  } else if (pg == 1) {
    if (srv.hasArg("txPwr")) {
      int p = srv.arg("txPwr").toInt();
      if (p == 10 || p == 17 || p == 22) {
        if (p > REGIONS[g_regionIdx].maxTxDbm) p = REGIONS[g_regionIdx].maxTxDbm;
        g_txPower = int8_t(p);
        prefs.putChar("txpwr", g_txPower);
        rebuild = true;
      }
    }
    if (srv.hasArg("bright")) {
      g_brightIdx = uint8_t(srv.arg("bright").toInt() & 3);
      prefs.putUChar("bright", g_brightIdx);
      applyBrightness();
    }
    if (srv.hasArg("scrTo")) {
      g_scrTimeoutIdx = uint8_t(srv.arg("scrTo").toInt() & 3);
      prefs.putUChar("scr_to", g_scrTimeoutIdx);
    }
    if (srv.hasArg("updChk")) {
      g_updCheckIdx = uint8_t(srv.arg("updChk").toInt() & 3);
      prefs.putUChar("upd_chk", g_updCheckIdx);
    }
    if (srv.hasArg("ssid")) {
      String ss = srv.arg("ssid"); ss.trim();
      String pw = srv.hasArg("pass") ? srv.arg("pass") : String(g_wifiPass);
      saveWifiCreds(ss.c_str(), pw.c_str());
    }
  } else if (pg == 2) {
    if (srv.hasArg("region")) {
      int ri = srv.arg("region").toInt();
      if (ri >= 0 && ri < int(REGION_COUNT)) {
        g_regionIdx = uint8_t(ri);
        prefs.putUChar("region", g_regionIdx);
        if (g_txPower > REGIONS[g_regionIdx].maxTxDbm) {
          g_txPower = REGIONS[g_regionIdx].maxTxDbm;
          prefs.putChar("txpwr", g_txPower);
        }
        rebuild = true;
      }
    }
  }
  if (rebuild) {
    rebuildRadioProfiles(true);
    g_tunedProfile = -1;
    enterListenMode();
  }
  g_dirty = true;
  return true;
}

static bool phoneActionCb(const char* action, String& msgOut) {
  if (!action) return false;
  if (strcmp(action, "toggle_relay") == 0) {
    g_relayEnabled = !g_relayEnabled;
    msgOut = g_relayEnabled ? "Auto-Relay LIVE" : "Auto-Relay PAUSED";
    g_dirty = true;
    return true;
  }
  if (strcmp(action, "announce") == 0) {
    broadcastDualAnnounce();
    msgOut = "Announced MT + MC PKI keys";
    return true;
  }
  if (strcmp(action, "clear_log") == 0) {
    g_logCount = 0; g_logHead = 0; g_logScroll = 0;
    msgOut = "Radio log cleared";
    g_dirty = true;
    return true;
  }
  if (strcmp(action, "screen_home") == 0) {
    g_screen = SCR_HOME;
    g_dirty = true;
    msgOut = "Device switched to HOME";
    return true;
  }
  if (strcmp(action, "reboot") == 0) {
    g_phonePendingPwr = 1;
    g_phonePendingPwrMs = millis() + 300u;
    msgOut = "Rebooting device...";
    return true;
  }
  if (strcmp(action, "poweroff") == 0) {
    g_phonePendingPwr = 2;
    g_phonePendingPwrMs = millis() + 300u;
    msgOut = "Powering off device...";
    return true;
  }
  msgOut = "Unknown action";
  return false;
}

static void togglePhoneCompanion() {
  if (nexus::phone::g_phone.active) {
    nexus::phone::stopPhoneCompanion();
    showToast("Phone Companion OFF");
    g_dirty = true;
    return;
  }
#if !defined(NEXUS_BOARD_P45)
  if (g_hasSprite && ESP.getFreeHeap() < 76000u) {
    spr.deleteSprite();
    g_hasSprite = false;
    tft.fillScreen(C_BG);
  }
#endif
  char suf[8];
  snprintf(suf, sizeof(suf), "%04X", unsigned(g_nodeId & 0xFFFFu));
  nexus::phone::CompanionCallbacks cb;
  cb.buildStateJson = buildPhoneStateJson;
  cb.onSend         = phoneSendCb;
  cb.onSendDm       = phoneSendDmCb;
  cb.onConfig       = phoneConfigCb;
  cb.onAction       = phoneActionCb;
  if (nexus::phone::startPhoneCompanion(suf, cb)) {
    char msg[64];
    snprintf(msg, sizeof(msg), "WiFi:%s pw:darkwatch", nexus::phone::g_phone.ssid);
    showToast(msg);
  } else {
    showToast("Phone AP failed to start");
  }
  g_dirty = true;
}

static void enterOtaMode() {
  if (g_screen == SCR_OTA) return;
  if (nexus::phone::g_phone.active) nexus::phone::stopPhoneCompanion();
  if (g_screen == SCR_RF) stopRfSweepHardware(false);
  if (g_radioReady) {
    g_ackWaitNet = -1;
    radio.standby();
  }
  char suf[8];
  snprintf(suf, sizeof(suf), "%04X", unsigned(g_nodeId & 0xFFFFu));
  g_screen = SCR_OTA;
  otaCrumb(10);
#if !defined(NEXUS_BOARD_P45)
  // Free the 150 KB full-screen frame buffer on ESP32-S3 so Wi-Fi + two TLS handshakes
  // have enough contiguous internal heap (ESP32-P4 has 32 MB PSRAM + 768 KB SRAM).
  if (g_hasSprite) {
    spr.deleteSprite();
    g_hasSprite = false;
  }
#endif
  startOtaServer(suf, BOARD_OTA_KEY, FW_VER, g_wifiSsid, g_wifiPass, renderUi, saveWifiCreds);
  g_dirty = true;
}

static void exitOtaMode(Screen nextScr = SCR_SETTINGS) {
  if (g_ota.uploading || g_ota.cloudBusy) return;
  if (!g_hasSprite) {
    // The 150 KB frame buffer can't be rebuilt after Wi-Fi fragments the heap, and tearing
    // Wi-Fi down first then restarting hung on ESP32-S3 core 2.0.17. Restart while Wi-Fi is
    // still up (same path as the post-update reboot, which is reliable). The inbox survives
    // the restart in .noinit RAM.
    Serial.printf("[OTA] leaving update mode via restart (heap %u, max block %u)\n",
                  unsigned(ESP.getFreeHeap()), unsigned(ESP.getMaxAllocHeap()));
    tft.fillScreen(C_BG);
    tft.setFont(&fonts::DejaVu12);
    tft.setTextColor(C_SOFT);
    tft.drawCenterString("Leaving update mode - restarting...", 160, 112);
    otaCrumbClear();
    delay(300);
    ESP.restart();
    while (true) delay(10);
  }
  stopOtaServer();
  g_screen = nextScr;
  enterListenMode();
  showToast("OTA stopped · LoRa active");
  g_dirty = true;
}

static void cycleChannelKey(uint8_t net, uint8_t slot) {
  slot %= MAX_CH;
  if (net == 0) {
    g_mtCh[slot].pskId = (g_mtCh[slot].pskId >= 10) ? 1 : uint8_t(g_mtCh[slot].pskId + 1);
    saveMtChannel(slot);
    char msg[44];
    snprintf(msg, sizeof(msg), "MT CH%u Key -> K%u", unsigned(slot), unsigned(g_mtCh[slot].pskId));
    showToast(msg);
  } else {
    g_mcPathBytes = (g_mcPathBytes >= 3) ? 1 : uint8_t(g_mcPathBytes + 1);
    prefs.putUChar("mc_path", g_mcPathBytes);
    char msg[44];
    snprintf(msg, sizeof(msg), "MC Path -> %u-byte (%s)", unsigned(g_mcPathBytes),
             g_mcPathBytes == 1 ? "legacy" : "v1.14+");
    showToast(msg);
  }
  g_dirty = true;
}

static void submitCompose() {
  if (g_draftLen <= 0 && !(g_editMode == EDIT_MT_CH && g_chEditSlot == 0)) return;
  if (g_editMode == EDIT_CALLSIGN) {
    strncpy(g_callsign, g_draft, sizeof(g_callsign) - 1);
    g_callsign[sizeof(g_callsign) - 1] = '\0';
    prefs.putString("callsign", g_callsign);
    showToast("Device name saved!");
    g_screen = SCR_SETTINGS;
  } else if (g_editMode == EDIT_MT_CH) {
    const char* effName = (g_draftLen == 0 && g_chEditSlot == 0)
        ? MT_PRESETS[g_mtPresetIdx % MT_PRESET_COUNT].name
        : g_draft;
    strncpy(g_mtCh[g_chEditSlot].name, effName, sizeof(g_mtCh[g_chEditSlot].name) - 1);
    g_mtCh[g_chEditSlot].name[sizeof(g_mtCh[g_chEditSlot].name) - 1] = '\0';
    saveMtChannel(g_chEditSlot);
    g_mtChIdx = g_chEditSlot;
    prefs.putUChar("mt_idx", g_mtChIdx);
    showToast(g_draftLen == 0 ? "MT CH0 synced to preset!" : "MT channel saved!");
    g_screen = SCR_CHANNELS;
  } else if (g_editMode == EDIT_MT_KEY) {
    uint8_t keyBuf[32];
    uint8_t keyLen = 0;
    if (parsePrivateKey(g_draft, keyBuf, keyLen)) {
      memcpy(g_mtCh[g_chEditSlot].customPsk, keyBuf, keyLen);
      g_mtCh[g_chEditSlot].customPskLen = keyLen;
      g_mtCh[g_chEditSlot].pskId = 0;
      saveMtChannel(g_chEditSlot);
      g_mtChIdx = g_chEditSlot;
      prefs.putUChar("mt_idx", g_mtChIdx);
      showToast(keyLen == 32 ? "MT AES-256 key saved!" : "MT AES-128 key saved!");
      g_screen = SCR_CHANNELS;
    } else {
      showToast("Need 16B/32B Base64 or Hex");
    }
  } else if (g_editMode == EDIT_MC_CH) {
    // Normalize non-Public names with leading '#' unless 32-char hex or 16B Base64 key
    char norm[48];
    uint8_t dummy[32];
    uint8_t dummyLen = 0;
    bool isPub = (strcasecmp(g_draft, "Public") == 0);
    if (isPub) {
      strcpy(norm, "Public");
    } else if (parsePrivateKey(g_draft, dummy, dummyLen) && dummyLen == 16) {
      strncpy(norm, g_draft, sizeof(norm) - 1);
      norm[sizeof(norm) - 1] = '\0';
    } else if (g_draft[0] == '#') {
      strncpy(norm, g_draft, sizeof(norm) - 1);
      norm[sizeof(norm) - 1] = '\0';
    } else {
      snprintf(norm, sizeof(norm), "#%s", g_draft);
    }
    strncpy(g_mcCh[g_chEditSlot].name, norm, sizeof(g_mcCh[g_chEditSlot].name) - 1);
    g_mcCh[g_chEditSlot].name[sizeof(g_mcCh[g_chEditSlot].name) - 1] = '\0';
    saveMcChannel(g_chEditSlot);
    g_mcChIdx = g_chEditSlot;
    prefs.putUChar("mc_idx", g_mcChIdx);
    showToast("MC channel saved!");
    g_screen = SCR_CHANNELS;
  } else if (g_editMode == EDIT_DM) {
    char msgCopy[124];
    strncpy(msgCopy, g_draft, sizeof(msgCopy) - 1);
    msgCopy[sizeof(msgCopy) - 1] = '\0';
    g_draft[0] = '\0';
    g_draftLen = 0;
    g_editMode = EDIT_MSG;
    g_screen = SCR_INBOX;
    sendEncryptedDm(g_dmPeerNet, g_dmPeerId, g_dmPeerPub, g_dmPeerName, msgCopy);
    return;
  } else if (g_editMode == EDIT_FREQ) {
    float f = strtof(g_draft, nullptr);
    if (f >= 410.0f && f <= 930.0f) {
      if (!g_customRf[g_crfNet].enabled) seedCustomRfFromActive(g_crfNet);
      g_customRf[g_crfNet].enabled = true;
      g_customRf[g_crfNet].freqMhz = f;
      rebuildRadioProfiles(true);
      saveCustomRf(g_crfNet);
      char msg[40];
      snprintf(msg, sizeof(msg), "%s Freq -> %.3f MHz", g_crfNet == 0 ? "MT" : "MC", f);
      showToast(msg);
    } else {
      showToast("Freq must be 410-930 MHz");
    }
    g_vkSymbols = false;
    g_screen = SCR_CUSTOM_RF;
  } else {
    sendCompose(g_target, g_draft);
    g_draft[0] = '\0';
    g_draftLen = 0;
    if (g_inboxFilter == INBOX_MT && g_target == TGT_MC) g_inboxFilter = INBOX_MC;
    else if (g_inboxFilter == INBOX_MC && g_target == TGT_MT) g_inboxFilter = INBOX_MT;
    g_screen = SCR_INBOX;
    g_inboxScroll = 0;
    g_inboxSel = 0;
  }
  g_dirty = true;
}

static void activateCustomRfRow(int row, int dir = 1, bool preambleField = false) {
  g_crfRow = uint8_t(constrain(row, 0, 4));
  auto& c = g_customRf[g_crfNet];
  if (g_crfRow == 0) {
    if (!c.enabled) {
      seedCustomRfFromActive(g_crfNet);
      c.enabled = true;
      showToast(g_crfNet == 0 ? "MT Custom RF ON" : "MC Custom RF ON");
    } else {
      c.enabled = false;
      showToast(g_crfNet == 0 ? "MT reverted to Preset" : "MC reverted to Preset");
    }
    rebuildRadioProfiles(true);
    saveCustomRf(g_crfNet);
    g_dirty = true;
    return;
  }
  // Auto-enable custom override from current preset values on first parameter tweak
  if (!c.enabled) {
    seedCustomRfFromActive(g_crfNet);
    c.enabled = true;
  }
  if (g_crfRow == 1) {
    c.freqMhz = clampRfFreq(c.freqMhz + float(dir) * 0.025f);
    char msg[40];
    snprintf(msg, sizeof(msg), "%s Freq %.3f MHz", g_crfNet == 0 ? "MT" : "MC", c.freqMhz);
    showToast(msg);
  } else if (g_crfRow == 2) {
    int nsf = int(c.sf) + dir;
    if (nsf < 7) nsf = 12;
    else if (nsf > 12) nsf = 7;
    c.sf = uint8_t(nsf);
    char msg[36];
    snprintf(msg, sizeof(msg), "%s Spread -> SF%u", g_crfNet == 0 ? "MT" : "MC", unsigned(c.sf));
    showToast(msg);
  } else if (g_crfRow == 3) {
    c.bwKhz = stepRfBw(c.bwKhz, dir);
    char msg[36];
    snprintf(msg, sizeof(msg), "%s BW -> %.1f kHz", g_crfNet == 0 ? "MT" : "MC", c.bwKhz);
    showToast(msg);
  } else if (g_crfRow == 4) {
    if (preambleField) {
      c.preamble = stepRfPreamble(c.preamble, dir);
      char msg[36];
      snprintf(msg, sizeof(msg), "%s Preamble -> %u", g_crfNet == 0 ? "MT" : "MC", unsigned(c.preamble));
      showToast(msg);
    } else {
      int ncr = int(c.cr) + dir;
      if (ncr < 5) ncr = 8;
      else if (ncr > 8) ncr = 5;
      c.cr = uint8_t(ncr);
      char msg[36];
      snprintf(msg, sizeof(msg), "%s CR -> 4/%u", g_crfNet == 0 ? "MT" : "MC", unsigned(c.cr));
      showToast(msg);
    }
  }
  rebuildRadioProfiles(true);
  saveCustomRf(g_crfNet);
  g_dirty = true;
}

static void activateRegionRow(int row, int dir = 1) {
  g_regRow = uint8_t(constrain(row, 0, 4));
  if (g_regRow == 0) {
    g_regionIdx = uint8_t((int(g_regionIdx) + REGION_COUNT + dir) % REGION_COUNT);
    g_mcPresetIdx = REGIONS[g_regionIdx].defaultMcPreset;
    g_mtCustomSlot = 0; // reset to official AUTO slot for new region
    rebuildRadioProfiles(true);
    saveRegionToPrefs();
    char msg[52];
    snprintf(msg, sizeof(msg), "%s -> MT %.3f / MC %.3f", REGIONS[g_regionIdx].code, PROFILES[0].freqMhz, PROFILES[1].freqMhz);
    showToast(msg);
  } else if (g_regRow == 1) {
    g_mtPresetIdx = uint8_t((int(g_mtPresetIdx) + MT_PRESET_COUNT + dir) % MT_PRESET_COUNT);
    g_mtCustomSlot = 0;
    rebuildRadioProfiles(true);
    saveRegionToPrefs();
    char msg[48];
    snprintf(msg, sizeof(msg), "MT %s (%.3f MHz)", MT_PRESETS[g_mtPresetIdx].name, PROFILES[0].freqMhz);
    showToast(msg);
  } else if (g_regRow == 2) {
    uint16_t n = mtNumSlots(g_regionIdx, g_mtPresetIdx);
    if (n <= 1) {
      g_mtCustomSlot = 0;
      showToast("1 slot in this band (AUTO)");
    } else {
      int next = int(g_mtCustomSlot) + dir;
      if (next < 0) next = n;
      else if (next > int(n)) next = 0;
      g_mtCustomSlot = uint16_t(next);
      rebuildRadioProfiles(true);
      saveRegionToPrefs();
      char msg[44];
      if (g_mtCustomSlot == 0) snprintf(msg, sizeof(msg), "MT Slot AUTO (%.3f)", PROFILES[0].freqMhz);
      else snprintf(msg, sizeof(msg), "MT Slot %u (%.3f MHz)", unsigned(g_mtEffSlot), PROFILES[0].freqMhz);
      showToast(msg);
    }
  } else if (g_regRow == 3) {
    int nh = int(g_mtHopLimit) + dir;
    if (nh < 1) nh = 7;
    else if (nh > 7) nh = 1;
    g_mtHopLimit = uint8_t(nh);
    saveRegionToPrefs();
    char msg[32];
    snprintf(msg, sizeof(msg), "MT Hop Limit -> %u", unsigned(g_mtHopLimit));
    showToast(msg);
  } else if (g_regRow == 4) {
    g_mcPresetIdx = uint8_t((int(g_mcPresetIdx) + MC_PRESET_COUNT + dir) % MC_PRESET_COUNT);
    rebuildRadioProfiles(true);
    saveRegionToPrefs();
    char msg[48];
    snprintf(msg, sizeof(msg), "MC %s (%.3f)", MC_PRESETS[g_mcPresetIdx].name, PROFILES[1].freqMhz);
    showToast(msg);
  }
  g_dirty = true;
}

static void performDeviceReboot() {
  tft.fillScreen(C_BG);
  tft.setFont(&fonts::DejaVu12);
  tft.setTextColor(C_GOLD);
  tft.drawCenterString("Rebooting...", 160, 114);
  delay(300);
  ESP.restart();
}

static void performDevicePowerOff() {
  tft.fillScreen(C_BG);
  tft.setFont(&fonts::DejaVu12);
  tft.setTextColor(C_RED_HI);
  tft.drawCenterString("Powering off...", 160, 108);
  tft.setFont(&fonts::DejaVu9);
  tft.setTextColor(C_SOFT);
  tft.drawCenterString("Unplug USB if still lit", 160, 130);
  delay(400);
#if defined(NEXUS_BOARD_X2)
  x2PowerOff();
  // Wait for side power button release if held, then deep-sleep if USB 5V keeps MCU alive
  uint32_t t0 = millis();
  while (digitalRead(X2_BTN_PWR_GPIO) == HIGH && (millis() - t0) < 2000u) delay(20);
  tft.setBrightness(0);
  esp_deep_sleep_start();
#else
  tft.setBrightness(0);
  esp_deep_sleep_start();
#endif
}

static void activateSettingRow(int row, int touchX = -1) {
  (void)touchX;
  g_setRow = constrain(row, 0, 5);
  if (g_setPage == 0) {
    switch (g_setRow) {
      case 0:
        openEditor(EDIT_CALLSIGN);
        break;
      case 1:
        openChannels(0);
        break;
      case 2:
        openChannels(1);
        break;
      case 3:
        g_mode = RxMode((int(g_mode) + 1) % 3);
        prefs.putUChar("mode", uint8_t(g_mode));
        enterListenMode();
        showToast(g_mode == MODE_EDF_CAD ? "Mode: EDF CAD (MT + MC)"
                : (g_mode == MODE_MT_FIXED ? "Mode: MT LongFast Fixed" : "Mode: MC US Fixed"));
        break;
      case 4:
        g_relayEnabled = !g_relayEnabled;
        showToast(g_relayEnabled ? "Auto-Relay LIVE (MT <-> MC)" : "Auto-Relay PAUSED");
        break;
      case 5:
        g_setPage = 1;
        g_setRow = 0;
        g_dirty = true;
        break;
    }
  } else if (g_setPage == 1) {
    switch (g_setRow) {
      case 0: {
        g_txPower = (g_txPower == 10) ? 17 : ((g_txPower == 17) ? 22 : 10);
        if (g_txPower > REGIONS[g_regionIdx].maxTxDbm) g_txPower = REGIONS[g_regionIdx].maxTxDbm;
        prefs.putChar("txpwr", g_txPower);
        g_tunedProfile = -1;
        enterListenMode();
        showToast(g_txPower == 22 ? "TX Power: 22 dBm" : (g_txPower == 17 ? "TX Power: 17 dBm" : "TX Power: 10 dBm"));
        break;
      }
      case 1: {
        static constexpr uint8_t BRT_PCT[4] = {25, 50, 75, 100};
        g_brightIdx = uint8_t((g_brightIdx + 1) & 3);
        prefs.putUChar("bright", g_brightIdx);
        applyBrightness();
        char bmsg[28];
        snprintf(bmsg, sizeof(bmsg), "Brightness: %u%% (Level %u)",
                 unsigned(BRT_PCT[g_brightIdx & 3]), unsigned((g_brightIdx & 3) + 1));
        showToast(bmsg);
        break;
      }
      case 2:
        cycleScreenTimeout();
        break;
      case 3:
        cycleUpdCheck();
        break;
      case 4:
        enterOtaMode();
        break;
      case 5:
        g_setPage = 2;
        g_setRow = 0;
        g_dirty = true;
        break;
    }
  } else {
    switch (g_setRow) {
      case 0:
        openRfSuite(rf::RF_TAB_SUBGHZ);
        break;
      case 1:
        g_screen = SCR_REGION;
        g_regRow = 0;
        g_dirty = true;
        break;
      case 2:
        performDeviceReboot();
        break;
      case 3:
        performDevicePowerOff();
        break;
      case 4:
        togglePhoneCompanion();
        break;
      case 5:
        g_setPage = 0;
        g_setRow = 5;
        g_dirty = true;
        break;
    }
  }
}

static void inboxKeepSelVisible() {
  int visTotal = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, g_inboxFilter);
  if (visTotal <= 0) {
    g_inboxSel = 0;
    g_inboxScroll = 0;
    g_dirty = true;
    return;
  }
  if (g_inboxSel < 0) g_inboxSel = 0;
  if (g_inboxSel > visTotal - 1) g_inboxSel = visTotal - 1;
  if (g_inboxSel < g_inboxScroll) g_inboxScroll = g_inboxSel;
  if (g_inboxSel > g_inboxScroll + 3) g_inboxScroll = g_inboxSel - 3;
  int maxScroll = max(0, visTotal - 4);
  if (g_inboxScroll > maxScroll) g_inboxScroll = maxScroll;
  if (g_inboxScroll < 0) g_inboxScroll = 0;
  g_dirty = true;
}

static void openMessage(int row) {
  int rawIdx = inboxFilteredToRaw<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, row, g_inboxFilter);
  if (rawIdx < 0) return;
  g_inboxSel = row;
  inboxKeepSelVisible();
  g_msgIdx = rawIdx;
  g_msgScroll = 0;
  g_screen = SCR_MSG;
  g_dirty = true;
}

static void replyToMessage() {
  if (g_msgIdx < 0 || g_msgIdx >= MAX_INBOX) return;
  const InboxEntry& e = g_inbox[g_msgIdx];
  uint8_t net = e.net;
  uint8_t slot = e.chSlot % MAX_CH;
  char mention[40] = {0};
  if (!e.isTx && net == 1 && e.sender[0]) snprintf(mention, sizeof(mention), "@[%.30s] ", e.sender);
  // If replying to an incoming Meshtastic 2.8 LongTurbo (or 2.7 LongFast) message received on
  // the companion Dual-MT profile, auto-align our primary MT TX preset so the reply lands on-air!
  if (!e.isTx && net == 0 && !g_customRf[0].enabled &&
      e.rxPreset < MT_PRESET_COUNT && e.rxPreset != g_mtPresetIdx) {
    g_mtPresetIdx = e.rxPreset;
    g_mtCustomSlot = 0;
    rebuildRadioProfiles(true);
    saveRegionToPrefs();
    char tmsg[52];
    snprintf(tmsg, sizeof(tmsg), "MT TX aligned -> %s (%.3f)",
             MT_PRESETS[g_mtPresetIdx].name, PROFILES[0].freqMhz);
    showToast(tmsg);
  }
  g_target = (net == 0) ? TGT_MT : TGT_MC;
  if (net == 0 && g_mtChIdx != slot) selectChannelSlot(0, slot);
  if (net == 1 && g_mcChIdx != slot) selectChannelSlot(1, slot);
  openCompose(false);
  if (mention[0]) {
    strncpy(g_draft, mention, sizeof(g_draft) - 1);
    g_draft[sizeof(g_draft) - 1] = '\0';
    g_draftLen = int(strlen(g_draft));
  }
  g_dirty = true;
}

static void retryOpenMessage() {
  if (g_msgIdx < 0 || g_msgIdx >= MAX_INBOX) return;
  const InboxEntry& e = g_inbox[g_msgIdx];
  if (e.isTx && (e.status == DLV_TIMEOUT || e.status == DLV_NAK)) {
    retryInboxEntry(g_msgIdx);
    g_inboxSel = 0;
    g_screen = SCR_INBOX;
  }
}

static void sendMtTracerouteFromMsg() {
  if (!g_radioReady || g_msgIdx < 0 || g_msgIdx >= MAX_INBOX) return;
  const InboxEntry& e = g_inbox[g_msgIdx];
  if (e.isTx || e.net != 0 || e.senderNodeId == 0 || e.senderNodeId == g_nodeId) {
    showToast("Traceroute requires a Meshtastic sender");
    return;
  }
  uint8_t slot = e.chSlot % MAX_CH;
  uint8_t psk[32];
  uint8_t pskLen = mtSlotPsk(slot, psk);
  uint32_t pid = nextMtPacketId();
  uint8_t frame[96];
  size_t flen = mtEncodeTraceroute(frame, sizeof(frame), g_nodeId, e.senderNodeId, pid,
                                   psk, g_mtCh[slot].name, 5, pskLen, false);
  if (!flen) return;
  uint8_t txProf = 0;
  if (!g_customRf[0].enabled && e.rxPreset < MT_PRESET_COUNT && e.rxPreset != g_mtPresetIdx) {
    g_mtPresetIdx = e.rxPreset;
    g_mtCustomSlot = 0;
    rebuildRadioProfiles(true);
  }
  if (!tuneProfile(txProf)) {
    showToast("Radio busy - try again");
    return;
  }
  radio.setOutputPower(g_txPower);
  int16_t st = radio.transmit(frame, flen);
  if (st == RADIOLIB_ERR_NONE) {
    g_lastTraceId = pid;
    g_lastTraceMs = millis();
    g_ackWaitNet = 0;
    g_ackWaitUntilMs = millis() + 4500u;
    startFixedRx(txProf);
    pushLog(0, true, false, "TRACE", uint16_t(flen), 0, 0);
    char tmsg[48];
    snprintf(tmsg, sizeof(tmsg), "Traceroute sent -> %.16s", e.sender);
    showToast(tmsg, 3500);
  } else {
    showToast("Traceroute TX failed");
    enterListenMode();
  }
}

static void handleTouchAt(int x, int y) {
  if (wakeGate()) return;
  if (g_screen == SCR_OTA) {
    if (g_ota.uploading || g_ota.cloudBusy) return;
    if (y >= 210) {
      int tab = constrain(x / 64, 0, 4);
      exitOtaMode(tab == 1 ? SCR_HOME : Screen(tab));
      if (tab == 1) openCompose(false);
      return;
    }
    if (y >= 184 && y <= 212) {
      if (x <= 184) triggerCloudOta(false);
      else exitOtaMode(SCR_SETTINGS);
    }
    return;
  }
  // Bottom tab bar
  if (y >= 210) {
    int tab = constrain(x / 64, 0, 4);
    if (g_screen == SCR_RF) {
      if (tab == 1) openCompose(false);
      else if (tab == 2) openInbox(INBOX_ALL, false);
      else leaveRfSuite(Screen(tab));
      return;
    }
    if (tab == 1) {
      openCompose(false);
    } else if (tab == 2) {
      if (g_screen == SCR_INBOX) setInboxFilter(InboxFilter((int(g_inboxFilter) + 1) % 3), true);
      else if (g_screen == SCR_MSG) { g_screen = SCR_INBOX; g_dirty = true; }
      else openInbox(INBOX_ALL, false);
    } else if (tab == 4) {
      if (g_screen == SCR_SETTINGS) { g_setPage = uint8_t((g_setPage + 1) % 3); g_setRow = 0; }
      else { g_screen = SCR_SETTINGS; g_setPage = 0; g_setRow = 0; }
      g_dirty = true;
    } else {
      g_screen = Screen(tab);
      g_dirty = true;
    }
    return;
  }
  // Top-right relay pill
  if (y >= 18 && y <= 42 && x >= 180 && x <= 272) {
    g_relayEnabled = !g_relayEnabled;
    showToast(g_relayEnabled ? "Auto-Relay LIVE (MT <-> MC)" : "Auto-Relay PAUSED");
    return;
  }
  // Glowing UPD badge in sub-status bar -> 1-tap open Cloud OTA
  if (y >= 44 && y <= 63 && x >= 235 && hasUpdateAvailable()) {
    enterOtaMode();
    return;
  }
  // Home network cards: Green Meshtastic -> MT Inbox, Blue MeshCore -> MC Inbox
  if (g_screen == SCR_HOME && y >= 66 && y <= 168) {
    openInbox((x < 160) ? INBOX_MT : INBOX_MC, true);
    return;
  }
  // Home bottom EDF telemetry strip -> quick launch RF Suite
  if (g_screen == SCR_HOME && y >= 170 && y < 210) {
    openRfSuite(rf::RF_TAB_SUBGHZ);
    return;
  }
  if (g_screen == SCR_RF) {
    if (y >= 62 && y <= 80) {
      if (x < 59)       configureRfTab(rf::RF_TAB_SUBGHZ);
      else if (x < 110) configureRfTab(rf::RF_TAB_FOXHUNT);
      else if (x < 163) configureRfTab(rf::RF_TAB_SDR24);
      else if (x < 216) configureRfTab(rf::RF_TAB_SKYSPY);
      else if (x < 278) configureRfTab(rf::RF_TAB_RADAR);
      else              leaveRfSuite(SCR_SETTINGS);
      return;
    }
    if (g_rfTab == rf::RF_TAB_RADAR) {
      const NodeEntry* nodes[64];
      size_t nNodes = collectRadarNodes(nodes, 64);
      if (x < 158 && y >= 82 && nNodes > 0) {
        g_radarSelIdx = uint8_t((g_radarSelIdx + 1u) % nNodes);
        g_dirty = true;
      } else if (x >= 164 && y >= 144 && y <= 165) {
        if (nNodes > 0 && nodes[g_radarSelIdx % nNodes]->hasPubKey) {
          openDmComposer(*nodes[g_radarSelIdx % nNodes]);
        } else {
          broadcastDualAnnounce();
        }
      } else if (x >= 164 && x < 237 && y >= 166 && y <= 188) {
        broadcastDualAnnounce();
      } else if (x >= 237 && y >= 166 && y <= 188) {
        g_radarRepeatersOnly = !g_radarRepeatersOnly;
        g_radarSelIdx = 0;
        g_dirty = true;
      }
      return;
    }
    if (g_rfTab == rf::RF_TAB_FOXHUNT) {
      if (y >= 80 && y <= 98) {
        if (x >= 234) { g_foxhunt.directOnly = !g_foxhunt.directOnly; g_dirty = true; }
        else { g_foxhunt.reset(uint8_t((g_foxhunt.targetNet + 1) % 3), nullptr); g_dirty = true; }
        return;
      }
      if (y >= 99 && y < 170) {
        if (x >= 242 && y <= 118) {
          g_foxhunt.soundClicks = !g_foxhunt.soundClicks;
          g_foxhunt.geigerPulseOn = false;
#if defined(NEXUS_BOARD_L2)
          l2PcaWrite(L2_EXP_LED_USER, false);
#endif
          showToast(g_foxhunt.soundClicks ? "Geiger clicks ON" : "Geiger clicks MUTED");
          g_dirty = true;
          return;
        }
        const char* who = g_foxhunt.targetSender[0] ? g_foxhunt.targetSender : g_foxhunt.lastSender;
        const NodeEntry* gn = g_nodeDb.findBySenderLabel(g_foxhunt.targetNet, who);
        if (gn && gn->hasPos) {
          if (!g_hasFoxRefPos) {
            g_hasFoxRefPos = true; g_foxRefLatE7 = gn->latE7; g_foxRefLonE7 = gn->lonE7;
            showToast("GPS walk-origin pinned!");
          } else {
            g_hasFoxRefPos = false;
            showToast("GPS origin cleared");
          }
        } else {
          showToast("No target GPS beacon yet");
        }
        g_dirty = true;
        return;
      }
      if (y >= 170 && y < 210) {
        if (x >= 200 && x < 260) pingFoxhuntTarget();
        else if (x >= 260) { g_foxhunt.resetMeasurements(); showToast("Foxhunt BEST reset"); g_dirty = true; }
        else { g_foxhunt.reset(uint8_t((g_foxhunt.targetNet + 1) % 3), nullptr); g_dirty = true; }
        return;
      }
    } else if (g_rfTab == rf::RF_TAB_SKYSPY) {
      if (y >= 80 && y <= 98 && x >= 234) {
        g_skyAudioAlerts = !g_skyAudioAlerts;
        showToast(g_skyAudioAlerts ? "Sky-Spy alerts ON" : "Sky-Spy alerts MUTED");
        g_dirty = true;
        return;
      }
      if (y >= 99 && y < 170 && g_skyTable.count() > 0) {
        g_skySelIdx = uint8_t((g_skySelIdx + 1u) % g_skyTable.count());
        g_dirty = true;
        return;
      }
      if (y >= 170 && y < 210) {
        if (x < 144)      transmitSkySpyAlert();
        else if (x < 234) { g_target = TxTarget((int(g_target) + 1) % 3); g_dirty = true; }
        else              { g_skyTable.clear(); g_skySelIdx = 0; showToast("Sky-Spy tracks cleared"); g_dirty = true; }
        return;
      }
    } else {
      if (y >= 178 && y < 210) {
        if (x >= 254) {
          if (g_rfTab == rf::RF_TAB_SDR24 && espsdr::hasRawIqSdr()) {
            g_sdrUsbStream = !g_sdrUsbStream;
            g_sdrUsbFrames = 0;
            g_rfPaused = false;
            showToast(g_sdrUsbStream ? "USB IQ Stream ON (16 MS/s)" : "USB IQ Stream OFF");
            g_dirty = true;
          } else {
            g_rfWf.clearPeaks();
            g_rfPaused = false;
            g_dirty = true;
          }
        } else if (g_rfTab == rf::RF_TAB_SUBGHZ) {
          g_subSpanIdx = uint8_t((g_subSpanIdx + 1) % 3);
          configureRfTab(rf::RF_TAB_SUBGHZ);
        } else if (espsdr::hasRawIqSdr()) {
          g_sdrPresetIdx = uint8_t((g_sdrPresetIdx + 1) % SDR24_PRESET_COUNT);
          g_sdrCenterMhz = SDR24_PRESET_MHZ[g_sdrPresetIdx];
          g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
          g_dirty = true;
        }
        return;
      }
      if (g_rfTab == rf::RF_TAB_SDR24 && espsdr::hasRawIqSdr() && y >= 81 && y < 178) {
        int step = (x < 160) ? -5 : 5;
        g_sdrCenterMhz = uint16_t(constrain(int(g_sdrCenterMhz) + step, int(rf::SDR_S3_MIN_MHZ), int(rf::SDR_S3_MAX_MHZ)));
        g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
        g_dirty = true;
        return;
      }
    }
    return;
  }
  if (g_screen == SCR_SETTINGS) {
    if (y >= 60 && y <= 76 && x < 66) {
      g_setPage ^= 1u;
      g_setRow = 0;
      g_dirty = true;
      return;
    }
    if (y >= 60 && y <= 76 && x >= 66 && x < 130) {
      openRfSuite(rf::RF_TAB_SUBGHZ);
      return;
    }
    if (y >= 60 && y <= 76 && x >= 130 && x <= 218) {
      g_screen = SCR_REGION;
      g_dirty = true;
      return;
    }
    if (y >= 60 && y <= 76 && x >= 216) {
      enterOtaMode();
      return;
    }
    if (y >= 76 && y <= 208) {
      int row = (y - 76) / 22;
      if (row >= 0 && row < 6) activateSettingRow(row, x);
      return;
    }
  }
  if (g_screen == SCR_REGION) {
    if (y >= 60 && y <= 80 && x >= 90 && x < 174) {
      toggleMt28Preset();
      return;
    }
    if (y >= 60 && y <= 80 && x >= 174 && x <= 250) {
      g_screen = SCR_CUSTOM_RF;
      g_dirty = true;
      return;
    }
    if (y >= 60 && y <= 80 && x >= 251) {
      g_screen = SCR_SETTINGS;
      g_dirty = true;
      return;
    }
    if (y >= 80 && y < 186) {
      int row = (y - 81) / 21;
      if (row >= 0 && row < 5) activateRegionRow(row, (x < 120) ? -1 : 1);
      return;
    }
    return;
  }
  if (g_screen == SCR_CUSTOM_RF) {
    if (y >= 60 && y <= 81) {
      if (x < 106) { g_crfNet = 0; g_dirty = true; }
      else if (x < 208) { g_crfNet = 1; g_dirty = true; }
      else if (x < 262) {
        g_customRf[g_crfNet].enabled = false;
        rebuildRadioProfiles(true);
        saveCustomRf(g_crfNet);
        showToast(g_crfNet == 0 ? "MT reset to Preset" : "MC reset to Preset");
        g_dirty = true;
      } else {
        g_screen = SCR_REGION;
        g_dirty = true;
      }
      return;
    }
    if (y >= 81 && y < 188) {
      int row = (y - 82) / 21;
      if (row == 1 && x >= 230) {
        openEditor(EDIT_FREQ);
      } else if (row == 4 && x >= 220) {
        activateCustomRfRow(4, 1, true);
      } else if (row >= 0 && row < 5) {
        activateCustomRfRow(row, (x < 120) ? -1 : 1, false);
      }
      return;
    }
    return;
  }
  if (g_screen == SCR_CHANNELS) {
    if (y >= 63 && y <= 85) {
      if (x < 128) { g_chEditNet = 0; g_chEditSlot = g_mtChIdx; g_dirty = true; }
      else if (x < 250) { g_chEditNet = 1; g_chEditSlot = g_mcChIdx; g_dirty = true; }
      else { g_screen = SCR_SETTINGS; g_dirty = true; }
      return;
    }
    if (y >= 86 && y < 184) {
      int slot = (y - 88) / 24;
      if (slot >= 0 && slot < MAX_CH) {
        g_chEditSlot = uint8_t(slot);
        selectChannelSlot(g_chEditNet, g_chEditSlot);
      }
      return;
    }
    if (y >= 186 && y <= 210) {
      if (x < 108) openEditor(g_chEditNet == 0 ? EDIT_MT_CH : EDIT_MC_CH);
      else if (x < 215) cycleChannelKey(g_chEditNet, g_chEditSlot);
      else if (g_chEditNet == 0) openEditor(EDIT_MT_KEY);
      else selectChannelSlot(g_chEditNet, g_chEditSlot);
      return;
    }
    return;
  }
  if (g_screen == SCR_COMPOSE) {
    bool isMsg = (g_editMode == EDIT_MSG);
#if defined(NEXUS_HAS_TOUCH_VK)
    // Target pills + Channel picker + Quick PING (y = 63..84)
    if (isMsg && y >= 63 && y <= 84) {
      if (x < 180) {
        g_target = TxTarget(constrain((x - 6) / 58, 0, 2));
        g_dirty = true;
      } else if (x < 262) {
        openChannels(g_target == TGT_MC ? 1 : 0);
      } else {
        strncpy(g_draft, "PING", sizeof(g_draft) - 1);
        g_draftLen = 4;
        g_dirty = true;
      }
      return;
    }
    static constexpr const char* R0_LOW = "qwertyuiop";
    static constexpr const char* R1_LOW = "asdfghjkl";
    static constexpr const char* R2_LOW = "zxcvbnm";
    static constexpr const char* R0_UP  = "QWERTYUIOP";
    static constexpr const char* R1_UP  = "ASDFGHJKL";
    static constexpr const char* R2_UP  = "ZXCVBNM";
    static constexpr const char* R0_SYM = "1234567890";
    static constexpr const char* R1_SYM = "#-/:!?.,@";
    static constexpr const char* R2_SYM = "+=_$%&*";
    bool upper = (g_vkCase != 0);
    int maxLen = (isMsg || g_editMode == EDIT_DM) ? 120 : ((g_editMode == EDIT_MT_KEY || g_editMode == EDIT_MC_CH) ? 64 : 18);
    auto pushVkChar = [&](char ch) {
      if (g_draftLen < maxLen) {
        g_draft[g_draftLen++] = ch;
        g_draft[g_draftLen] = '\0';
        if (!g_vkSymbols && g_vkCase == 1) g_vkCase = 0; // one-shot Shift drops back to lowercase
        g_dirty = true;
      }
    };
    if (y >= 109 && y < 135) {
      int col = (x - 5) / 31;
      if (col >= 0 && col < 10) {
        pushVkChar((g_vkSymbols ? R0_SYM : (upper ? R0_UP : R0_LOW))[col]);
      }
      return;
    }
    if (y >= 135 && y < 161) {
      int col = (x - 20) / 31;
      if (col >= 0 && col < 9) {
        pushVkChar((g_vkSymbols ? R1_SYM : (upper ? R1_UP : R1_LOW))[col]);
      }
      return;
    }
    if (y >= 161 && y < 187) {
      if (x < 48) {
        if (g_vkSymbols) { g_vkSymbols = false; }
        else { g_vkCase = (g_vkCase + 1) % 3; } // abc -> SHFT -> CAPS -> abc
        g_dirty = true;
      } else if (x >= 268) {
        if (g_draftLen > 0) { g_draft[--g_draftLen] = '\0'; g_dirty = true; }
      } else {
        int col = (x - 51) / 31;
        if (col >= 0 && col < 7) {
          pushVkChar((g_vkSymbols ? R2_SYM : (upper ? R2_UP : R2_LOW))[col]);
        }
      }
      return;
    }
    if (y >= 187 && y <= 212) {
      if (x < 50) {
        g_vkSymbols = false;
        g_screen = cancelEditorScreen();
        g_dirty = true;
      } else if (x < 101) {
        g_vkSymbols = !g_vkSymbols;
        g_dirty = true;
      } else if (x < 231) {
        if (g_draftLen < maxLen) { g_draft[g_draftLen++] = ' '; g_draft[g_draftLen] = '\0'; g_dirty = true; }
      } else {
        submitCompose();
      }
      return;
    }
#else
    if (isMsg && y >= 63 && y <= 80 && x >= 250) {
      openChannels(g_target == TGT_MC ? 1 : 0);
      return;
    }
    if (isMsg && y >= 80 && y <= 106) {
      g_target = TxTarget(constrain((x - 8) / 102, 0, 2));
      g_dirty = true;
      return;
    }
    if (y >= 182 && y <= 210) {
      if (isMsg && x >= 56 && x <= 138) {
        openChannels(g_target == TGT_MC ? 1 : 0);
      } else if (x >= 140 && x <= 222) {
        g_screen = cancelEditorScreen();
        g_dirty = true;
      } else if (x >= 226) {
        submitCompose();
      }
      return;
    }
#endif
  }
  // Full message view: buttons + tap-to-scroll
  if (g_screen == SCR_MSG) {
    if (y >= 186 && y <= 212) {
      bool canTrace = (g_msgIdx >= 0 && g_msgIdx < MAX_INBOX &&
                       !g_inbox[g_msgIdx].isTx && g_inbox[g_msgIdx].net == 0 &&
                       g_inbox[g_msgIdx].senderNodeId != 0 && g_inbox[g_msgIdx].senderNodeId != g_nodeId);
      if (canTrace) {
        if (x < 82)       { g_screen = SCR_INBOX; g_dirty = true; }
        else if (x < 160) replyToMessage();
        else if (x < 236) sendMtTracerouteFromMsg();
        else              startFoxhuntFromInbox(g_msgIdx);
      } else {
        if (x < 108) { g_screen = SCR_INBOX; g_dirty = true; }
        else if (x < 212) replyToMessage();
        else if (g_msgIdx >= 0 && g_msgIdx < MAX_INBOX && !g_inbox[g_msgIdx].isTx) startFoxhuntFromInbox(g_msgIdx);
        else retryOpenMessage();
      }
    } else if (y >= 100 && y < 186) {
      if (y < 143) { if (g_msgScroll > 0) { g_msgScroll--; g_dirty = true; } }
      else if (g_msgScroll + MSG_VIS_LINES < g_msgLines) { g_msgScroll++; g_dirty = true; }
    }
    return;
  }
  // Inbox: network filter pills [ALL][MT][MC], [+SEND/+MT/+MC], scroll buttons, RETRY pill, tap card to open
  if (g_screen == SCR_INBOX) {
    const int visN = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, g_inboxFilter);
    if (y >= 60 && y < 80) {
      if (x < 70)       setInboxFilter(INBOX_ALL, false);
      else if (x < 133) setInboxFilter(INBOX_MT, true);
      else if (x < 196) setInboxFilter(INBOX_MC, true);
      else if (x < 259) openCompose(false);
      else if (x < 288) { if (g_inboxSel > 0) g_inboxSel--; inboxKeepSelVisible(); }
      else              { if (g_inboxSel < visN - 1) g_inboxSel++; inboxKeepSelVisible(); }
      return;
    }
    if (y >= 80 && y < 212 && visN > 0) {
      int row = (y - 80) / 33;
      int listRow = g_inboxScroll + row;
      if (row >= 0 && row < 4 && listRow < visN) {
        int idx = inboxFilteredToRaw<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, listRow, g_inboxFilter);
        if (idx >= 0) {
          const InboxEntry& e = g_inbox[idx];
          int rowY = 80 + row * 33;
          bool onRetry = (x >= 246 && y < rowY + 18);
          if (onRetry && e.isTx && (e.status == DLV_TIMEOUT || e.status == DLV_NAK)) {
            retryInboxEntry(idx);
            return;
          }
          openMessage(listRow);
        }
      }
    }
    return;
  }
  // Touch scroll for Log
  if (g_screen == SCR_LOG && y >= 70 && y < 210) {
    if (y < 140) {
      if (g_logScroll > 0) { g_logScroll--; g_dirty = true; }
    } else {
      g_logScroll++; g_dirty = true;
    }
  }
}

static void handleKey(char c) {
  if (g_screen == SCR_OTA) {
    if (g_ota.uploading || g_ota.cloudBusy) return;
    char lc = (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
    if (lc == 'c' || c == '\r' || c == '\n') triggerCloudOta(false);
    else if (lc == 'f') triggerCloudOta(true); // force re-flash latest
    else if (c == 0x1B || c == '\b' || lc == 's' || lc == 'q' || lc == 'o') exitOtaMode(SCR_SETTINGS);
    else if (lc == 'h') exitOtaMode(SCR_HOME);
    return;
  }
  if (g_screen == SCR_COMPOSE) {
    bool isMsg = (g_editMode == EDIT_MSG);
    if (c == 0x1B) {
      g_vkSymbols = false;
      g_screen = cancelEditorScreen();
      g_dirty = true;
      return;
    }
    if (c == '\t') {
      if (isMsg) { g_target = TxTarget((int(g_target) + 1) % 3); g_dirty = true; }
      return;
    }
    if (c == '\b' || c == 0x7F) {
      if (g_draftLen > 0) { g_draft[--g_draftLen] = '\0'; g_dirty = true; }
      return;
    }
    if (c == '\r' || c == '\n') {
      submitCompose();
      return;
    }
    int maxLen = (isMsg || g_editMode == EDIT_DM) ? 120 : ((g_editMode == EDIT_MT_KEY || g_editMode == EDIT_MC_CH) ? 64 : 18);
    if (c >= 32 && c <= 126 && g_draftLen < maxLen) {
      g_draft[g_draftLen++] = c;
      g_draft[g_draftLen] = '\0';
      g_dirty = true;
    }
    return;
  }

  char lc = (c >= 'A' && c <= 'Z') ? char(c + 32) : c;
  if (g_screen == SCR_RF) {
    if (c == 0x1B || c == '\b' || lc == 'q') { leaveRfSuite(SCR_SETTINGS); return; }
    if (lc == 'h') { leaveRfSuite(SCR_HOME); return; }
    if (lc == 'i') { leaveRfSuite(SCR_INBOX); return; }
    if (lc == 'l') { leaveRfSuite(SCR_LOG); return; }
    if (lc == 's') { leaveRfSuite(SCR_SETTINGS); return; }
    if (lc == 'w') { openCompose(false); return; }
    if (c == '1') { configureRfTab(rf::RF_TAB_SUBGHZ); return; }
    if (c == '2') { configureRfTab(rf::RF_TAB_FOXHUNT); return; }
    if (c == '3') { configureRfTab(rf::RF_TAB_SDR24); return; }
    if (c == '4') { configureRfTab(rf::RF_TAB_SKYSPY); return; }
    if (c == '5') { configureRfTab(rf::RF_TAB_RADAR); return; }
    if (g_rfTab == rf::RF_TAB_RADAR) {
      if (lc == 'a') { broadcastDualAnnounce(); return; }
      if (lc == 'r') { g_radarRepeatersOnly = !g_radarRepeatersOnly; g_radarSelIdx = 0; g_dirty = true; return; }
      if (c == '\r' || c == '\n') {
        const NodeEntry* nodes[64];
        size_t nNodes = collectRadarNodes(nodes, 64);
        if (nNodes > 0 && nodes[g_radarSelIdx % nNodes]->hasPubKey) openDmComposer(*nodes[g_radarSelIdx % nNodes]);
        else broadcastDualAnnounce();
        return;
      }
    }
    if (c == ' ') { g_rfPaused = !g_rfPaused; g_dirty = true; return; }
    if (lc == 'c') {
      if (g_rfTab == rf::RF_TAB_SKYSPY) {
        g_skyTable.clear(); g_skySelIdx = 0; showToast("Sky-Spy tracks cleared");
      } else {
        g_rfWf.clearPeaks(); g_rfPaused = false;
      }
      g_dirty = true;
      return;
    }
    if (g_rfTab == rf::RF_TAB_SUBGHZ && (lc == 'z' || c == '+' || c == '=' || c == '-')) {
      g_subSpanIdx = uint8_t((g_subSpanIdx + 1) % 3);
      configureRfTab(rf::RF_TAB_SUBGHZ);
      return;
    }
    if (g_rfTab == rf::RF_TAB_SDR24 && espsdr::hasRawIqSdr()) {
      if (lc == 'u') {
        g_sdrUsbStream = !g_sdrUsbStream;
        g_sdrUsbFrames = 0;
        g_rfPaused = false;
        showToast(g_sdrUsbStream ? "USB IQ Stream ON (16 MS/s)" : "USB IQ Stream OFF");
        g_dirty = true;
        return;
      }
      if (lc == 'z') {
        g_sdrPresetIdx = uint8_t((g_sdrPresetIdx + 1) % SDR24_PRESET_COUNT);
        g_sdrCenterMhz = SDR24_PRESET_MHZ[g_sdrPresetIdx];
        g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
        g_dirty = true;
        return;
      }
      if (c == '-' || c == '_' || c == '+' || c == '=') {
        int step = (c == '-' || c == '_') ? -5 : 5;
        g_sdrCenterMhz = uint16_t(constrain(int(g_sdrCenterMhz) + step, int(rf::SDR_S3_MIN_MHZ), int(rf::SDR_S3_MAX_MHZ)));
        g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
        g_dirty = true;
        return;
      }
    }
    if (g_rfTab == rf::RF_TAB_FOXHUNT) {
      if (lc == 'p' || c == '\r' || c == '\n') { pingFoxhuntTarget(); return; }
      if (lc == 'a') { broadcastMtNodeInfo(0, 0xFFFFFFFFu, false); return; }
      if (lc == 'g') {
        const char* who = g_foxhunt.targetSender[0] ? g_foxhunt.targetSender : g_foxhunt.lastSender;
        const NodeEntry* gn = g_nodeDb.findBySenderLabel(g_foxhunt.targetNet, who);
        if (gn && gn->hasPos) {
          if (!g_hasFoxRefPos) {
            g_hasFoxRefPos = true; g_foxRefLatE7 = gn->latE7; g_foxRefLonE7 = gn->lonE7;
            showToast("GPS walk-origin pinned!");
          } else {
            g_hasFoxRefPos = false;
            showToast("GPS origin cleared");
          }
        } else {
          showToast("No target GPS beacon yet");
        }
        g_dirty = true;
        return;
      }
      if (lc == 'm') {
        g_foxhunt.soundClicks = !g_foxhunt.soundClicks;
        g_foxhunt.geigerPulseOn = false;
#if defined(NEXUS_BOARD_L2)
        l2PcaWrite(L2_EXP_LED_USER, false);
#endif
        showToast(g_foxhunt.soundClicks ? "Geiger clicks ON" : "Geiger clicks MUTED");
        g_dirty = true;
        return;
      }
      if (lc == 'r') { g_foxhunt.resetMeasurements(); showToast("Foxhunt BEST reset"); g_dirty = true; return; }
      if (lc == 'n') { g_foxhunt.reset(uint8_t((g_foxhunt.targetNet + 1) % 3), nullptr); g_dirty = true; return; }
      if (c == '0')  { g_foxhunt.directOnly = !g_foxhunt.directOnly; g_dirty = true; return; }
    }
    if (g_rfTab == rf::RF_TAB_SKYSPY) {
      if (lc == 't' || c == '\r' || c == '\n') { transmitSkySpyAlert(); return; }
      if (lc == 'n') { g_target = TxTarget((int(g_target) + 1) % 3); g_dirty = true; return; }
      if (lc == 'm') {
        g_skyAudioAlerts = !g_skyAudioAlerts;
        showToast(g_skyAudioAlerts ? "Sky-Spy alerts ON" : "Sky-Spy alerts MUTED");
        g_dirty = true;
        return;
      }
    }
    return;
  }
  if (g_screen == SCR_MSG) {
    if (c == 0x1B || c == '\b' || c == 0x7F || c == '\r' || c == '\n' || lc == 'q') {
      g_screen = SCR_INBOX; g_dirty = true; return;
    }
    if (lc == 'w') { replyToMessage(); return; }
    if (lc == 'r') { retryOpenMessage(); return; }
    if (lc == 't') { sendMtTracerouteFromMsg(); return; }
    if (lc == 'f' && g_msgIdx >= 0 && g_msgIdx < MAX_INBOX && !g_inbox[g_msgIdx].isTx) {
      startFoxhuntFromInbox(g_msgIdx);
      return;
    }
  }
  if (g_screen == SCR_INBOX) {
    if (c == '\t' || c == ' ') {
      setInboxFilter(InboxFilter((int(g_inboxFilter) + 1) % 3), true);
      return;
    }
    if (c == '\r' || c == '\n') {
      int visN = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, g_inboxFilter);
      if (visN > 0) openMessage(g_inboxSel);
      else openCompose(false);
      return;
    }
  }
  if (g_screen == SCR_CUSTOM_RF) {
    if (c == 0x1B || c == '\b' || lc == 'g') { g_screen = SCR_REGION; g_dirty = true; return; }
    if (lc == 's') { g_screen = SCR_SETTINGS; g_dirty = true; return; }
    if (lc == 'm') { g_crfNet = 0; g_dirty = true; return; }
    if (lc == 'c') { g_crfNet = 1; g_dirty = true; return; }
    if (lc == 'e') { openEditor(EDIT_FREQ); return; }
    if (lc == 'r') {
      g_customRf[g_crfNet].enabled = false;
      rebuildRadioProfiles(true);
      saveCustomRf(g_crfNet);
      showToast(g_crfNet == 0 ? "MT reset to Preset" : "MC reset to Preset");
      g_dirty = true;
      return;
    }
    if (lc >= '1' && lc <= '5') { activateCustomRfRow(int(lc - '1'), 1, false); return; }
    if (lc == '6') { activateCustomRfRow(4, 1, true); return; }
    if (c == '-' || c == '_') { activateCustomRfRow(g_crfRow, -1, false); return; }
    if (c == '+' || c == '=' || c == '\r' || c == '\n') { activateCustomRfRow(g_crfRow, 1, false); return; }
  }
  if (g_screen == SCR_REGION) {
    if (c == 0x1B || c == '\b' || lc == 's') { g_screen = SCR_SETTINGS; g_dirty = true; return; }
    if (lc == 'v') { toggleMt28Preset(); return; }
    if (lc == 'x') { g_screen = SCR_CUSTOM_RF; g_dirty = true; return; }
    if (lc >= '1' && lc <= '5') { activateRegionRow(int(lc - '1'), 1); return; }
    if (c == '-' || c == '_') { activateRegionRow(g_regRow, -1); return; }
    if (c == '+' || c == '=' || c == '\r' || c == '\n') { activateRegionRow(g_regRow, 1); return; }
  }
  if (g_screen == SCR_CHANNELS) {
    if (c == 0x1B || c == '\b') { g_screen = SCR_SETTINGS; g_dirty = true; return; }
    if (lc == 'e') { openEditor(g_chEditNet == 0 ? EDIT_MT_CH : EDIT_MC_CH); return; }
    if (lc == 'p' && g_chEditNet == 0) { openEditor(EDIT_MT_KEY); return; }
    if (lc == 'k') { cycleChannelKey(g_chEditNet, g_chEditSlot); return; }
    if (lc == 'm') { g_chEditNet = 0; g_chEditSlot = g_mtChIdx; g_dirty = true; return; }
    if (lc == 'c') { g_chEditNet = 1; g_chEditSlot = g_mcChIdx; g_dirty = true; return; }
    if (lc >= '0' && lc <= '3') { g_chEditSlot = uint8_t(lc - '0'); selectChannelSlot(g_chEditNet, g_chEditSlot); return; }
    if (c == '\r' || c == '\n') { selectChannelSlot(g_chEditNet, g_chEditSlot); return; }
  }

  if (g_screen == SCR_SETTINGS && g_setPage > 0 && (c == 0x1B || c == '\b')) {
    g_setPage--; g_setRow = 5; g_dirty = true; return;
  }
  switch (lc) {
    case 'h': g_screen = SCR_HOME; g_dirty = true; break;
    case 'w': openCompose(false); break;
    case '\r':
    case '\n':
      if (g_screen == SCR_SETTINGS) activateSettingRow(g_setRow);
      else openCompose(false);
      break;
    case 'i':
      if (g_screen == SCR_INBOX) setInboxFilter(InboxFilter((int(g_inboxFilter) + 1) % 3), true);
      else if (g_screen == SCR_MSG) { g_screen = SCR_INBOX; g_dirty = true; }
      else openInbox(INBOX_ALL, false);
      break;
    case 'l': g_screen = SCR_LOG;   g_logScroll = 0;   g_dirty = true; break;
    case 's':
      if (g_screen == SCR_SETTINGS) { g_setPage = uint8_t((g_setPage + 1) % 3); g_setRow = 0; }
      else { g_screen = SCR_SETTINGS; g_setPage = 0; g_setRow = 0; }
      g_dirty = true;
      break;
    case 'n': openEditor(EDIT_CALLSIGN); break;
    case 'k': openChannels(0); break;
    case 'j': openChannels(1); break;
    case 'g': g_screen = SCR_REGION; g_dirty = true; break;
    case 'x': g_screen = SCR_CUSTOM_RF; g_dirty = true; break;
    case 'f': openRfSuite(rf::RF_TAB_SUBGHZ); break;
    case 'o': enterOtaMode(); break;
    case 'r':
      if (g_screen == SCR_INBOX) retryLatestUnconfirmed();
      break;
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
      if (g_txPower > REGIONS[g_regionIdx].maxTxDbm) g_txPower = REGIONS[g_regionIdx].maxTxDbm;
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
    case 'a':
      broadcastMtNodeInfo(0, 0xFFFFFFFFu, false);
      break;
    case 'v':
      toggleMt28Preset();
      break;
    case 't':
      cycleScreenTimeout();
      break;
    case 'u':
      cycleUpdCheck();
      break;
    default: break;
  }
}

#if defined(NEXUS_HAS_DPAD_VK)
static int dpadVkRowCols(int row) {
  switch (row) {
    case 0: return 5;  // MT, MC, BOTH, CH, PING
    case 1: return 10; // qwertyuiop / 1234567890
    case 2: return 9;  // asdfghjkl  / #-/:!?.,@
    case 3: return 9;  // SHFT + zxcvbnm + DEL
    default: return 4; // ESC, #123, SPACE, SEND/SAVE
  }
}

static void dpadVkMove(int dr, int dc) {
  int minRow = (g_editMode == EDIT_MSG) ? 0 : 1;
  int maxRow = 4;
  int oldCols = dpadVkRowCols(g_vkRow);
  if (dr != 0) {
    int nr = int(g_vkRow) + dr;
    if (nr < minRow) nr = maxRow;
    else if (nr > maxRow) nr = minRow;
    int newCols = dpadVkRowCols(nr);
    g_vkCol = int8_t((int(g_vkCol) * newCols) / oldCols);
    if (g_vkCol >= newCols) g_vkCol = int8_t(newCols - 1);
    g_vkRow = int8_t(nr);
  }
  if (dc != 0) {
    int cols = dpadVkRowCols(g_vkRow);
    g_vkCol = int8_t((int(g_vkCol) + cols + dc) % cols);
  }
  g_dirty = true;
}

static void dpadVkConfirm() {
  bool isMsg = (g_editMode == EDIT_MSG);
  static constexpr const char* R0_LOW = "qwertyuiop";
  static constexpr const char* R1_LOW = "asdfghjkl";
  static constexpr const char* R2_LOW = "zxcvbnm";
  static constexpr const char* R0_UP  = "QWERTYUIOP";
  static constexpr const char* R1_UP  = "ASDFGHJKL";
  static constexpr const char* R2_UP  = "ZXCVBNM";
  static constexpr const char* R0_SYM = "1234567890";
  static constexpr const char* R1_SYM = "#-/:!?.,@";
  static constexpr const char* R2_SYM = "+=_$%&*";
  bool upper = (g_vkCase != 0);
  int maxLen = isMsg ? 120 : ((g_editMode == EDIT_MT_KEY || g_editMode == EDIT_MC_CH) ? 64 : 18);
  auto pushCh = [&](char ch) {
    if (g_draftLen < maxLen) {
      g_draft[g_draftLen++] = ch;
      g_draft[g_draftLen] = '\0';
      if (!g_vkSymbols && g_vkCase == 1) g_vkCase = 0;
      g_dirty = true;
    }
  };
  if (g_vkRow == 0 && isMsg) {
    if (g_vkCol < 3) { g_target = TxTarget(g_vkCol); g_dirty = true; }
    else if (g_vkCol == 3) { g_vkActive = false; openChannels(g_target == TGT_MC ? 1 : 0); }
    else { strncpy(g_draft, "PING", sizeof(g_draft) - 1); g_draftLen = 4; g_dirty = true; }
  } else if (g_vkRow == 1) {
    pushCh((g_vkSymbols ? R0_SYM : (upper ? R0_UP : R0_LOW))[g_vkCol]);
  } else if (g_vkRow == 2) {
    pushCh((g_vkSymbols ? R1_SYM : (upper ? R1_UP : R1_LOW))[g_vkCol]);
  } else if (g_vkRow == 3) {
    if (g_vkCol == 0) {
      if (g_vkSymbols) g_vkSymbols = false;
      else g_vkCase = (g_vkCase + 1) % 3;
      g_dirty = true;
    } else if (g_vkCol == 8) {
      if (g_draftLen > 0) { g_draft[--g_draftLen] = '\0'; g_dirty = true; }
    } else {
      pushCh((g_vkSymbols ? R2_SYM : (upper ? R2_UP : R2_LOW))[g_vkCol - 1]);
    }
  } else {
    if (g_vkCol == 0) {
      g_vkActive = false;
      g_vkSymbols = false;
      if (!isMsg) g_screen = cancelEditorScreen();
      g_dirty = true;
    } else if (g_vkCol == 1) {
      g_vkSymbols = !g_vkSymbols;
      g_dirty = true;
    } else if (g_vkCol == 2) {
      pushCh(' ');
    } else {
      g_vkActive = false;
      submitCompose();
    }
  }
}
#endif

static void handleNavEvent(uint8_t ev) {
  if (wakeGate()) return;
  // 1=UP, 2=DOWN, 3=LEFT, 4=RIGHT, 5=CLICK/SELECT, 6=HOME, 7=CANCEL
#if defined(NEXUS_HAS_DPAD_VK)
  if (g_screen == SCR_COMPOSE) {
    if (g_vkActive) {
      if (ev == 1)      dpadVkMove(-1, 0);
      else if (ev == 2) dpadVkMove(1, 0);
      else if (ev == 3) dpadVkMove(0, -1);
      else if (ev == 4) dpadVkMove(0, 1);
      else if (ev == 5) dpadVkConfirm();
      else if (ev == 6) { g_vkActive = false; g_screen = SCR_HOME; g_dirty = true; }
      else if (ev == 7) {
        g_vkActive = false;
        g_vkSymbols = false;
        if (g_editMode != EDIT_MSG) g_screen = cancelEditorScreen();
        g_dirty = true;
      }
      return;
    }
    if (ev == 5) {
      g_vkActive = true;
      g_vkRow = 1;
      g_vkCol = 0;
      g_dirty = true;
      return;
    }
  }
#endif
  if (g_screen == SCR_OTA) {
    if (!g_ota.uploading && !g_ota.cloudBusy) {
      if (ev == 5 && g_wifiSsid[0]) triggerCloudOta(false);
      else if (ev == 5 || ev == 6 || ev == 7) exitOtaMode(ev == 6 ? SCR_HOME : SCR_SETTINGS);
    }
    return;
  }
  if (g_screen == SCR_RF) {
    if (ev == 3) {
      configureRfTab(rf::RfToolTab((int(g_rfTab) + 4) % 5));
    } else if (ev == 4) {
      configureRfTab(rf::RfToolTab((int(g_rfTab) + 1) % 5));
    } else if (ev == 1 || ev == 2) {
      if (g_rfTab == rf::RF_TAB_SUBGHZ) {
        g_subSpanIdx = uint8_t((int(g_subSpanIdx) + 3 + (ev == 1 ? -1 : 1)) % 3);
        configureRfTab(rf::RF_TAB_SUBGHZ);
      } else if (g_rfTab == rf::RF_TAB_SDR24 && espsdr::hasRawIqSdr()) {
        int step = (ev == 1) ? 5 : -5;
        g_sdrCenterMhz = uint16_t(constrain(int(g_sdrCenterMhz) + step, int(rf::SDR_S3_MIN_MHZ), int(rf::SDR_S3_MAX_MHZ)));
        g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
        g_dirty = true;
      } else if (g_rfTab == rf::RF_TAB_FOXHUNT) {
        g_foxhunt.reset(uint8_t((g_foxhunt.targetNet + 1) % 3), nullptr);
        g_dirty = true;
      } else if (g_rfTab == rf::RF_TAB_SKYSPY && g_skyTable.count() > 0) {
        size_t n = g_skyTable.count();
        g_skySelIdx = uint8_t((g_skySelIdx + n + (ev == 1 ? -1 : 1)) % n);
        g_dirty = true;
      } else if (g_rfTab == rf::RF_TAB_RADAR) {
        const NodeEntry* nodes[64];
        size_t n = collectRadarNodes(nodes, 64);
        if (n > 0) { g_radarSelIdx = uint8_t((g_radarSelIdx + n + (ev == 1 ? -1 : 1)) % n); g_dirty = true; }
      }
    } else if (ev == 5) {
      if (g_rfTab == rf::RF_TAB_FOXHUNT) pingFoxhuntTarget();
      else if (g_rfTab == rf::RF_TAB_SKYSPY) transmitSkySpyAlert();
      else if (g_rfTab == rf::RF_TAB_RADAR) {
        const NodeEntry* nodes[64];
        size_t n = collectRadarNodes(nodes, 64);
        if (n > 0 && nodes[g_radarSelIdx % n]->hasPubKey) openDmComposer(*nodes[g_radarSelIdx % n]);
        else broadcastDualAnnounce();
      }
      else if (g_rfTab == rf::RF_TAB_SUBGHZ) { g_subSpanIdx = uint8_t((g_subSpanIdx + 1) % 3); configureRfTab(rf::RF_TAB_SUBGHZ); }
      else if (espsdr::hasRawIqSdr()) {
        g_sdrPresetIdx = uint8_t((g_sdrPresetIdx + 1) % SDR24_PRESET_COUNT);
        g_sdrCenterMhz = SDR24_PRESET_MHZ[g_sdrPresetIdx];
        g_rfWf.reset(float(g_sdrCenterMhz) - 8.0f, float(g_sdrCenterMhz) + 8.0f, -116.0f, -28.0f);
        g_dirty = true;
      } else {
        g_rfWf.clearPeaks();
        g_dirty = true;
      }
    } else if (ev == 6) {
      leaveRfSuite(SCR_HOME);
    } else if (ev == 7) {
      leaveRfSuite(SCR_SETTINGS);
    }
    return;
  }
  if (g_screen == SCR_MSG) {
    if (ev == 1) { if (g_msgScroll > 0) { g_msgScroll--; g_dirty = true; } }
    else if (ev == 2) { if (g_msgScroll + MSG_VIS_LINES < g_msgLines) { g_msgScroll++; g_dirty = true; } }
    else if (ev == 3 || ev == 5 || ev == 7) { g_screen = SCR_INBOX; g_dirty = true; }
    else if (ev == 6) { g_screen = SCR_HOME; g_dirty = true; }
    return; // ev 4 (right) intentionally ignored: avoids trackball jitter opening Reply
  }
  if (g_screen == SCR_INBOX && (ev == 1 || ev == 2 || ev == 5)) {
    int visN = inboxCountFiltered<InboxEntry, MAX_INBOX>(g_inbox, g_inboxHead, g_inboxCount, g_inboxFilter);
    if (visN == 0) { if (ev == 5) openCompose(false); return; }
    if (ev == 5) { openMessage(g_inboxSel); return; }
    if (ev == 1 && g_inboxSel > 0) g_inboxSel--;
    else if (ev == 2 && g_inboxSel < visN - 1) g_inboxSel++;
    inboxKeepSelVisible();
    return;
  }
  if (ev == 1) {
    if (g_screen == SCR_SETTINGS) { g_setRow = (g_setRow + 5) % 6; g_dirty = true; }
    else if (g_screen == SCR_REGION) { g_regRow = uint8_t((g_regRow + 4) % 5); g_dirty = true; }
    else if (g_screen == SCR_CUSTOM_RF) { g_crfRow = uint8_t((g_crfRow + 4) % 5); g_dirty = true; }
    else if (g_screen == SCR_CHANNELS) {
      if (g_chActFocus) {
        g_chActFocus = false;
        g_chEditSlot = MAX_CH - 1;
        g_dirty = true;
      } else if (g_chEditSlot == 0) {
        g_chActFocus = true;
        g_dirty = true;
      } else {
        g_chEditSlot--;
        selectChannelSlot(g_chEditNet, g_chEditSlot);
      }
    }
    else if (g_screen == SCR_COMPOSE && g_editMode == EDIT_MSG) {
      if (g_target == TGT_MC) selectChannelSlot(1, uint8_t((g_mcChIdx + MAX_CH - 1) % MAX_CH));
      else selectChannelSlot(0, uint8_t((g_mtChIdx + MAX_CH - 1) % MAX_CH));
    }
    else if (g_screen == SCR_INBOX && g_inboxScroll > 0) { g_inboxScroll--; g_dirty = true; }
    else if (g_screen == SCR_LOG && g_logScroll > 0) { g_logScroll--; g_dirty = true; }
  } else if (ev == 2) {
    if (g_screen == SCR_SETTINGS) { g_setRow = (g_setRow + 1) % 6; g_dirty = true; }
    else if (g_screen == SCR_REGION) { g_regRow = uint8_t((g_regRow + 1) % 5); g_dirty = true; }
    else if (g_screen == SCR_CUSTOM_RF) { g_crfRow = uint8_t((g_crfRow + 1) % 5); g_dirty = true; }
    else if (g_screen == SCR_CHANNELS) {
      if (g_chActFocus) {
        g_chActFocus = false;
        g_chEditSlot = 0;
        selectChannelSlot(g_chEditNet, g_chEditSlot);
      } else if (g_chEditSlot + 1 >= MAX_CH) {
        g_chActFocus = true;
        g_chActIdx = 0;
        g_dirty = true;
      } else {
        g_chEditSlot++;
        selectChannelSlot(g_chEditNet, g_chEditSlot);
      }
    }
    else if (g_screen == SCR_COMPOSE && g_editMode == EDIT_MSG) {
      if (g_target == TGT_MC) selectChannelSlot(1, uint8_t((g_mcChIdx + 1) % MAX_CH));
      else selectChannelSlot(0, uint8_t((g_mtChIdx + 1) % MAX_CH));
    }
    else if (g_screen == SCR_INBOX) { g_inboxScroll++; g_dirty = true; }
    else if (g_screen == SCR_LOG) { g_logScroll++; g_dirty = true; }
  } else if (ev == 3) {
    if (g_screen == SCR_COMPOSE && g_editMode == EDIT_MSG && g_draft[0] != '\0') {
      g_target = TxTarget((int(g_target) + 2) % 3); g_dirty = true;
    } else if (g_screen == SCR_REGION) {
      activateRegionRow(g_regRow, -1);
    } else if (g_screen == SCR_CUSTOM_RF) {
      activateCustomRfRow(g_crfRow, -1, false);
    } else if (g_screen == SCR_CHANNELS) {
      if (g_chActFocus) { g_chActIdx = uint8_t((g_chActIdx + 2) % 3); g_dirty = true; }
      else { g_chEditNet = 0; g_chEditSlot = g_mtChIdx; g_dirty = true; }
    } else if (g_screen != SCR_COMPOSE || g_editMode == EDIT_MSG) {
      g_screen = Screen((int(g_screen) + 4) % 5); g_dirty = true;
    }
  } else if (ev == 4) {
    if (g_screen == SCR_COMPOSE && g_editMode == EDIT_MSG && g_draft[0] != '\0') {
      g_target = TxTarget((int(g_target) + 1) % 3); g_dirty = true;
    } else if (g_screen == SCR_REGION) {
      activateRegionRow(g_regRow, 1);
    } else if (g_screen == SCR_CUSTOM_RF) {
      activateCustomRfRow(g_crfRow, 1, false);
    } else if (g_screen == SCR_CHANNELS) {
      if (g_chActFocus) { g_chActIdx = uint8_t((g_chActIdx + 1) % 3); g_dirty = true; }
      else { g_chEditNet = 1; g_chEditSlot = g_mcChIdx; g_dirty = true; }
    } else if (g_screen != SCR_COMPOSE || g_editMode == EDIT_MSG) {
      g_screen = Screen((int(g_screen) + 1) % 5); g_dirty = true;
    }
  } else if (ev == 5) {
    if (g_screen == SCR_COMPOSE) {
      g_vkSymbols = false;
      g_screen = cancelEditorScreen();
      g_dirty = true;
    } else if (g_screen == SCR_REGION) {
      activateRegionRow(g_regRow, 1);
    } else if (g_screen == SCR_CUSTOM_RF) {
      activateCustomRfRow(g_crfRow, 1, false);
    } else if (g_screen == SCR_CHANNELS) {
      if (g_chActFocus) {
        if (g_chActIdx == 0) openEditor(g_chEditNet == 0 ? EDIT_MT_CH : EDIT_MC_CH);
        else if (g_chActIdx == 1) cycleChannelKey(g_chEditNet, g_chEditSlot);
        else if (g_chEditNet == 0) openEditor(EDIT_MT_KEY);
        else { selectChannelSlot(1, g_chEditSlot); g_chActFocus = false; g_screen = SCR_SETTINGS; g_dirty = true; }
      } else {
        selectChannelSlot(g_chEditNet, g_chEditSlot);
        g_chActFocus = true;
        g_chActIdx = 0;
        g_dirty = true;
      }
    } else if (g_screen == SCR_SETTINGS) {
      activateSettingRow(g_setRow);
    } else {
      openCompose(false);
    }
  } else if (ev == 6) {
    g_screen = SCR_HOME; g_dirty = true;
  } else if (ev == 7) {
    if (g_screen == SCR_SETTINGS && g_setPage > 0) {
      g_setPage--; g_setRow = 5; g_dirty = true;
    } else {
      g_screen = (g_screen == SCR_CUSTOM_RF) ? SCR_REGION
               : (g_screen == SCR_CHANNELS || g_screen == SCR_REGION) ? SCR_SETTINGS
               : (g_screen == SCR_COMPOSE) ? cancelEditorScreen()
               : SCR_HOME;
      g_dirty = true;
    }
  }
}

static void pollTrackball() {
#if defined(NEXUS_BOARD_TDECK)
  uint32_t now = millis();
  uint8_t u = digitalRead(TDECK_TB_UP), d = digitalRead(TDECK_TB_DOWN);
  uint8_t l = digitalRead(TDECK_TB_LEFT), r = digitalRead(TDECK_TB_RIGHT);
  uint8_t ck = digitalRead(TDECK_TB_CLICK);
  if (now < g_bootGraceUntilMs) {
    g_tbUp = u; g_tbDn = d; g_tbLt = l; g_tbRt = r; g_tbCk = ck;
    return;
  }
  bool ready = (now - g_lastTbMs) > 130;
  if (ready && u != g_tbUp)                  { g_lastTbMs = now; handleNavEvent(1); }
  else if (ready && d != g_tbDn)             { g_lastTbMs = now; handleNavEvent(2); }
  else if (ready && l != g_tbLt)             { g_lastTbMs = now; handleNavEvent(3); }
  else if (ready && r != g_tbRt)             { g_lastTbMs = now; handleNavEvent(4); }
  else if (ready && ck == LOW && g_tbCk == HIGH) { g_lastTbMs = now; handleNavEvent(5); }
  g_tbUp = u; g_tbDn = d; g_tbLt = l; g_tbRt = r; g_tbCk = ck;
#endif
}

static void handleRawKey(uint8_t raw) {
  if (!raw) return;
  if (wakeGate()) return;
#if defined(NEXUS_BOARD_M9)
  switch (raw) {
    case 0xB5: handleNavEvent(1); return; // Up
    case 0xB6: handleNavEvent(2); return; // Down
    case 0xB4: handleNavEvent(3); return; // Left
    case 0xB7: handleNavEvent(4); return; // Right
    case 0x88: // D-pad center -> Select/Confirm outside Compose
      if (g_screen != SCR_COMPOSE) handleNavEvent(5);
      return;
    case 0x0D:
    case 0xA3: // Enter / Enter long-press -> Submit in Compose, Select/Confirm everywhere else
      if (g_screen == SCR_COMPOSE) handleKey('\r');
      else handleNavEvent(5);
      return;
    case 0x08: // Del -> Backspace in Compose, Back everywhere else
      if (g_screen == SCR_COMPOSE) handleKey('\b');
      else handleNavEvent(7);
      return;
    case 0x82: handleNavEvent(6); return; // Home
    case 0x83: openInbox(INBOX_ALL, false); return; // Inbox shortcut
    case 0x84: openRfSuite(rf::RF_TAB_SUBGHZ); return; // RF Suite shortcut
    case 0x85:
    case 0x86: handleNavEvent(7); return; // FM / Cancel
    case 0x81: // Mute toggle
      g_m9Muted = !g_m9Muted;
      prefs.putBool("muted", g_m9Muted);
      showToast(g_m9Muted ? "Chimes MUTED" : "Chimes ON");
      if (!g_m9Muted) m9Beep(1320, 40);
      return;
    case 0x89: // Long Del -> clear draft or back
      if (g_screen == SCR_COMPOSE) { g_draft[0] = '\0'; g_draftLen = 0; g_dirty = true; }
      else handleNavEvent(6);
      return;
    default: break;
  }
#endif
  if (raw < 0x80) handleKey(char(raw));
}

static String extractJsonStr(const String& line, const char* key) {
  String pat = String("\"") + key + "\":\"";
  int i = line.indexOf(pat);
  if (i < 0) return "";
  i += pat.length();
  int j = line.indexOf('"', i);
  return (j > i) ? line.substring(i, j) : "";
}

static void handleSerialLine(const String& line) {
  if (line.indexOf("\"cmd\":\"state\"") >= 0 || line.indexOf("\"cmd\": \"state\"") >= 0) {
    Serial.printf("{\"ok\":true,\"type\":\"state\",\"board\":\"%s\",\"fw\":\"%s\",\"region\":\"%s\",\"mt_preset\":\"%s\",\"mt_freq\":%.3f,\"mt_dual\":%s,\"mt2_freq\":%.3f,\"mc_preset\":\"%s\",\"mc_freq\":%.3f,\"mt_hops\":%u,\"profile\":\"%s\",\"mt_ch\":\"%s\",\"mc_ch\":\"%s\",\"mc_path\":%u,\"rx_ready\":%s,\"mt_rx\":%lu,\"mc_rx\":%lu,\"mt_ok\":%lu,\"mc_ok\":%lu}\n",
                  BOARD_NAME, FW_VER, REGIONS[g_regionIdx].code,
                  MT_PRESETS[g_mtPresetIdx].name, PROFILES[0].freqMhz,
                  g_dualMtActive ? "true" : "false", g_dualMtActive ? PROFILES[2].freqMhz : 0.0f,
                  MC_PRESETS[g_mcPresetIdx].name, PROFILES[1].freqMhz,
                  unsigned(g_mtHopLimit),
                  g_mode == MODE_EDF_CAD ? "EDF CAD" : (g_mode == MODE_MT_FIXED ? "MT Fixed" : "MC Fixed"),
                  g_mtCh[g_mtChIdx].name, g_mcCh[g_mcChIdx].name, unsigned(g_mcPathBytes),
                  g_radioReady ? "true" : "false", (unsigned long)g_rxCount[0], (unsigned long)g_rxCount[1],
                  (unsigned long)g_okCount[0], (unsigned long)g_okCount[1]);
  } else if (line.indexOf("\"cmd\":\"toggle_mt28\"") >= 0) {
    toggleMt28Preset();
    Serial.printf("{\"ok\":true,\"mt_preset\":\"%s\",\"mt_freq\":%.3f,\"mt_dual\":%s}\n",
                  MT_PRESETS[g_mtPresetIdx].name, PROFILES[0].freqMhz, g_dualMtActive ? "true" : "false");
  } else if (line.indexOf("\"cmd\":\"set_region\"") >= 0) {
    String r = extractJsonStr(line, "region");
    int8_t ri = findRegionByCode(r.c_str());
    if (ri >= 0) {
      g_regionIdx = uint8_t(ri);
      g_mcPresetIdx = REGIONS[g_regionIdx].defaultMcPreset;
      g_mtCustomSlot = 0;
    }
    String mp = extractJsonStr(line, "mt_preset");
    int8_t mpi = findMtPresetByName(mp.c_str());
    if (mpi >= 0) { g_mtPresetIdx = uint8_t(mpi); g_mtCustomSlot = 0; }
    String mcp = extractJsonStr(line, "mc_preset");
    int8_t mcpi = findMcPresetByName(mcp.c_str());
    if (mcpi >= 0) g_mcPresetIdx = uint8_t(mcpi);
    int hi = line.indexOf("\"hops\":");
    if (hi >= 0) g_mtHopLimit = uint8_t(constrain(line.substring(hi + 7).toInt(), 1, 7));
    int sli = line.indexOf("\"slot\":");
    if (sli >= 0) g_mtCustomSlot = uint16_t(max(0L, line.substring(sli + 7).toInt()));
    rebuildRadioProfiles(true);
    saveRegionToPrefs();
    g_dirty = true;
    Serial.printf("{\"ok\":true,\"region\":\"%s\",\"mt_freq\":%.3f,\"mc_freq\":%.3f,\"hops\":%u}\n",
                  REGIONS[g_regionIdx].code, PROFILES[0].freqMhz, PROFILES[1].freqMhz, unsigned(g_mtHopLimit));
  } else if (line.indexOf("\"cmd\":\"set_rf\"") >= 0) {
    String net = extractJsonStr(line, "net");
    uint8_t idx = (net == "mt") ? 0 : 1;
    auto& c = g_customRf[idx];
    if (line.indexOf("\"custom\":false") >= 0) {
      c.enabled = false;
    } else {
      if (!c.enabled) seedCustomRfFromActive(idx);
      c.enabled = true;
      int fi = line.indexOf("\"freq\":"); if (fi >= 0) c.freqMhz = clampRfFreq(line.substring(fi + 7).toFloat());
      int si = line.indexOf("\"sf\":");   if (si >= 0) c.sf = uint8_t(constrain(line.substring(si + 5).toInt(), 7, 12));
      int bi = line.indexOf("\"bw\":");   if (bi >= 0) c.bwKhz = line.substring(bi + 5).toFloat();
      int ci = line.indexOf("\"cr\":");   if (ci >= 0) c.cr = uint8_t(constrain(line.substring(ci + 5).toInt(), 5, 8));
      int pi = line.indexOf("\"pre\":");  if (pi >= 0) c.preamble = uint16_t(constrain(line.substring(pi + 6).toInt(), 8, 64));
    }
    rebuildRadioProfiles(true);
    saveCustomRf(idx);
    g_dirty = true;
    Serial.printf("{\"ok\":true,\"net\":\"%s\",\"custom\":%s,\"freq\":%.3f,\"sf\":%u,\"bw\":%.1f,\"cr\":%u,\"pre\":%u}\n",
                  idx == 0 ? "mt" : "mc", c.enabled ? "true" : "false", PROFILES[idx].freqMhz,
                  unsigned(PROFILES[idx].sf), PROFILES[idx].bwKhz, unsigned(PROFILES[idx].cr), unsigned(PROFILES[idx].preamble));
  } else if (line.indexOf("\"cmd\":\"set_ch\"") >= 0) {
    int pi = line.indexOf("\"mc_path\":");
    if (pi >= 0) {
      g_mcPathBytes = uint8_t(constrain(line.substring(pi + 10).toInt(), 1, 3));
      prefs.putUChar("mc_path", g_mcPathBytes);
      g_dirty = true;
    }
    String net = extractJsonStr(line, "net");
    String name = extractJsonStr(line, "name");
    String psk = extractJsonStr(line, "psk");
    int si = line.indexOf("\"slot\":");
    uint8_t slot = (si >= 0) ? uint8_t(constrain(line.substring(si + 7).toInt(), 0, MAX_CH - 1)) : 0;
    if (net == "mt" && (name.length() > 0 || slot == 0)) {
      const char* effName = (name.length() == 0 && slot == 0)
          ? MT_PRESETS[g_mtPresetIdx % MT_PRESET_COUNT].name
          : name.c_str();
      strncpy(g_mtCh[slot].name, effName, sizeof(g_mtCh[slot].name) - 1);
      g_mtCh[slot].name[sizeof(g_mtCh[slot].name) - 1] = '\0';
      uint8_t keyBuf[32];
      uint8_t keyLen = 0;
      if (psk.length() > 0 && parsePrivateKey(psk.c_str(), keyBuf, keyLen)) {
        memcpy(g_mtCh[slot].customPsk, keyBuf, keyLen);
        g_mtCh[slot].customPskLen = keyLen;
        g_mtCh[slot].pskId = 0;
      } else if (psk.length() > 0) {
        g_mtCh[slot].pskId = uint8_t(constrain(psk.toInt(), 1, 10));
      }
      saveMtChannel(slot);
      selectChannelSlot(0, slot);
      Serial.printf("{\"ok\":true,\"net\":\"mt\",\"slot\":%u,\"name\":\"%s\",\"psk_bits\":%u}\n",
                    unsigned(slot), g_mtCh[slot].name,
                    g_mtCh[slot].pskId == 0 ? unsigned(g_mtCh[slot].customPskLen * 8) : 128u);
    } else if (net == "mc" && name.length() > 0) {
      strncpy(g_mcCh[slot].name, name.c_str(), sizeof(g_mcCh[slot].name) - 1);
      g_mcCh[slot].name[sizeof(g_mcCh[slot].name) - 1] = '\0';
      saveMcChannel(slot);
      selectChannelSlot(1, slot);
      Serial.printf("{\"ok\":true,\"net\":\"mc\",\"slot\":%u,\"name\":\"%s\",\"mc_path\":%u}\n",
                    unsigned(slot), g_mcCh[slot].name, unsigned(g_mcPathBytes));
    } else if (pi >= 0) {
      Serial.printf("{\"ok\":true,\"mc_path\":%u}\n", unsigned(g_mcPathBytes));
    } else {
      Serial.println("{\"ok\":false,\"error\":\"invalid set_ch\"}");
    }
  } else if (line.indexOf("\"cmd\":\"set_wifi\"") >= 0) {
    String s = extractJsonStr(line, "ssid");
    String p = extractJsonStr(line, "pass");
    if (s.length() > 0) {
      saveWifiCreds(s.c_str(), p.c_str());
      Serial.printf("{\"ok\":true,\"wifi_ssid\":\"%s\"}\n", g_wifiSsid);
      showToast("Home Wi-Fi saved!");
    } else {
      Serial.println("{\"ok\":false,\"error\":\"ssid required\"}");
    }
  } else if (line.indexOf("\"cmd\":\"cloud_ota\"") >= 0) {
    enterOtaMode();
    triggerCloudOta(line.indexOf("\"force\":true") >= 0);
    Serial.printf("{\"ok\":true,\"cloud_ota\":true,\"wifi_ssid\":\"%s\"}\n", g_wifiSsid);
  } else if (line.indexOf("\"cmd\":\"ota\"") >= 0) {
    enterOtaMode();
    Serial.printf("{\"ok\":true,\"ota_ssid\":\"%s\",\"ota_ip\":\"%s\"}\n", g_ota.ssid, g_ota.ip);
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

#if defined(NEXUS_BOARD_P45)
static void handleNavEvent(uint8_t ev);
static void handleKey(char c);

static void handleP45Touch(int rx, int ry) {
  if (wakeGate()) return;
  if (rx < P45_MAIN_W) {
    handleTouchAt(constrain(rx / 2, 0, 319), constrain(ry / 2, 0, 239));
    return;
  }
  int sx = rx - P45_MAIN_W;
  // Tapping the DIP/radio pill retries SX1262 init immediately if user just flipped the switch
  if (ry >= 40 && ry <= 88) {
    g_dirty = true;
    return;
  }
  if (ry >= 94 && ry < 136)  { openInbox(INBOX_MT, true); return; }
  if (ry >= 138 && ry < 182) { openInbox(INBOX_MC, true); return; }
  if (ry >= 188 && ry < 242) { handleNavEvent(sx < 78 ? 1 : 2); return; } // UP / DOWN
  if (ry >= 246 && ry < 300) { handleNavEvent(sx < 78 ? 3 : 4); return; } // LEFT / RIGHT
  if (ry >= 304 && ry < 358) {
    if (sx < 78) {
      if (g_screen == SCR_COMPOSE) submitCompose();
      else handleNavEvent(5); // ENTER
    } else {
      handleNavEvent(7); // BACK / CANCEL
    }
    return;
  }
  if (ry >= 362 && ry < 414) {
    if (g_screen != SCR_OTA) handleKey('b'); // Toggle Auto-Relay
    return;
  }
  if (ry >= 418 && ry < 474) {
    if (g_screen != SCR_OTA) openCompose(false);
    return;
  }
}

static bool p45TryInitRadio() {
  if (!p45IsWirelessSwitchOn()) return false;
  int16_t st = radio.begin(
      PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
      PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, P45_LORA_TCXO);
  if (st == RADIOLIB_ERR_NONE) {
    radio.setDio2AsRfSwitch(true);
    applyRadioRxPatches();
    radio.setDio1Action(onDio1);
    g_radioReady = true;
    g_tunedProfile = -1;
    enterListenMode();
    return true;
  }
  Serial.printf("CrowPanel P4 SX1262 init failed: %d\n", st);
  return false;
}
#endif

// ---------- Setup & Main Loop ----------
void setup() {
  // Claim ESP32-S3 physical 0x3fcd0000 RF I/Q dump aperture (~2-4 KB) before heap fragments
  espsdr::claimBootAperture();
#if defined(NEXUS_BOARD_M9)
  m9BoardEarlyInit();
#elif defined(NEXUS_BOARD_L2)
  l2BoardEarlyInit();
#elif defined(NEXUS_BOARD_X2)
  x2BoardEarlyInit();
#elif defined(NEXUS_BOARD_P45)
  p45BoardEarlyInit();
#else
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
#endif

  Serial.begin(115200);
  delay(200);
  Serial.printf("MESH NEXUS %s %s booting (%s)...\n", BOARD_SIG, FW_VER, g_flasherSignature);

  uint64_t mac = ESP.getEfuseMac();
  g_nodeId = uint32_t((mac >> 16) ^ (mac & 0xFFFFFFFFu));
  if (g_nodeId == 0 || g_nodeId == 0xFFFFFFFFu) g_nodeId = 0x54440001u;
  for (int i = 0; i < 4; ++i) detail::wr32(g_pktPermKey + i * 4, esp_random());
  g_pktPermCtr = esp_random();
  snprintf(g_callsign, sizeof(g_callsign), "%s-%04X", BOARD_PREFIX, unsigned(g_nodeId & 0xFFFFu));

  prefs.begin("nxdeck", false);
  String savedName = prefs.getString("callsign", "");
  if (savedName.length() > 0 && savedName.length() < sizeof(g_callsign)) {
    strncpy(g_callsign, savedName.c_str(), sizeof(g_callsign) - 1);
    g_callsign[sizeof(g_callsign) - 1] = '\0';
  }
  String savedSsid = prefs.getString("wifi_ssid", "");
  String savedPass = prefs.getString("wifi_pass", "");
  if (savedSsid.length() > 0 && savedSsid.length() < sizeof(g_wifiSsid)) {
    strncpy(g_wifiSsid, savedSsid.c_str(), sizeof(g_wifiSsid) - 1);
  }
  if (savedPass.length() > 0 && savedPass.length() < sizeof(g_wifiPass)) {
    strncpy(g_wifiPass, savedPass.c_str(), sizeof(g_wifiPass) - 1);
  }
  g_mode = RxMode(min<uint8_t>(prefs.getUChar("mode", 0), 2));
  g_txPower = prefs.getChar("txpwr", 17);
  if (g_txPower != 10 && g_txPower != 17 && g_txPower != 22) g_txPower = 17;
  g_brightIdx = prefs.getUChar("bright", 3) & 3;
  g_scrTimeoutIdx = prefs.getUChar("scr_to", 0) & 3;
  g_updCheckIdx = prefs.getUChar("upd_chk", 0) & 3;
  {
    String av = prefs.getString("upd_ver", "");
    if (av.length() > 0 && isNewerVersion(av.c_str(), FW_VER)) {
      strncpy(g_availVer, av.c_str(), sizeof(g_availVer) - 1);
      g_availVer[sizeof(g_availVer) - 1] = '\0';
    } else if (av.length() > 0) {
      prefs.putString("upd_ver", "");
    }
  }
  bool updDueAtBoot = prefs.getBool("upd_due", false);
  if (updDueAtBoot) prefs.putBool("upd_due", false);
  loadChannelsFromPrefs();
  initDmIdentities();
  restoreInbox();
  loadRegionFromPrefs();
#if defined(NEXUS_BOARD_M9)
  g_m9Muted = prefs.getBool("muted", false);
  m9InitKeypad();
  SPI.begin(M9_SPI_SCK, M9_SPI_MISO, M9_SPI_MOSI);
#elif defined(NEXUS_BOARD_L2)
  SPI.begin(L2_LORA_SCK, L2_LORA_MISO, L2_LORA_MOSI);
#elif defined(NEXUS_BOARD_X2)
  pinMode(X2_LORA_CS, OUTPUT);
  digitalWrite(X2_LORA_CS, HIGH);
  x2LoraSpi.begin(X2_LORA_SCK, X2_LORA_MISO, X2_LORA_MOSI, X2_LORA_CS);
#elif defined(NEXUS_BOARD_P45)
  // P45RadioHal manages SPI2_HOST on GPIO 26/47/48 directly
#else
  Wire.begin(TDECK_I2C_SDA, TDECK_I2C_SCL, 100000);
  initTouchGT911();
  SPI.begin(TDECK_SPI_SCK, TDECK_SPI_MISO, TDECK_SPI_MOSI);
#endif

  tft.init();
#if defined(NEXUS_BOARD_M9)
  tft.setRotation(3);
#elif defined(NEXUS_BOARD_L2) || defined(NEXUS_BOARD_P45) || defined(NEXUS_BOARD_X2)
  tft.setRotation(0);
#else
  tft.setRotation(1);
#endif
  tft.fillScreen(C_BG);
  applyBrightness();

  // Optional quiet GitHub update check BEFORE allocating the 150 KB sprite on ESP32-S3
  // so Wi-Fi + TLS always runs with >250 KB contiguous DRAM and zero heap fragmentation.
  bool skipBootUpd = (g_skipBootUpdMagic == SKIP_BOOT_UPD_MAGIC);
  g_skipBootUpdMagic = 0;
  bool ranBootUpdCheck = false;
  if (!skipBootUpd && g_wifiSsid[0] && (updDueAtBoot || g_updCheckIdx >= 1)) {
    ranBootUpdCheck = true;
    tft.fillRoundRect(36, 92, 248, 56, 8, C_CARD);
    tft.drawRoundRect(36, 92, 248, 56, 8, C_CYAN);
    tft.setFont(&fonts::DejaVu9);
    tft.setTextColor(C_GOLD);
    tft.drawCenterString("NEXUS GO  OTA CHECK", 160, 102);
    tft.setFont(&fonts::DejaVu12);
    tft.setTextColor(C_CYAN);
    tft.drawCenterString("Checking GitHub for updates...", 160, 120);
    runQuietUpdateCheck();
  }
  g_lastUpdCheckMs = millis();

  // Full-screen 320x240 zero-flicker sprite buffer
  spr.setColorDepth(16);
  g_hasSprite = (spr.createSprite(320, 240) != nullptr);
#if !defined(NEXUS_BOARD_P45)
  if (ranBootUpdCheck && !g_hasSprite) {
    // If ESP32-S3 lwIP fragmented internal DRAM below 153 KB, do a 1-shot clean warm restart
    // (preserves .noinit Inbox and skips the update check so the double-buffer sprite succeeds).
    g_skipBootUpdMagic = SKIP_BOOT_UPD_MAGIC;
    delay(30);
    ESP.restart();
  }
#endif
#if defined(NEXUS_BOARD_P45)
  g_p45SideSpr.setColorDepth(16);
  g_hasSideSprite = (g_p45SideSpr.createSprite(P45_SIDE_W, P45_LCD_H) != nullptr);
#endif

  // Exact Web UI Anubis Darkwatch intro animation while initializing LoRa radio
  uint32_t splashT0 = millis();
  char initMsg[44];
  snprintf(initMsg, sizeof(initMsg), "INITIALIZING %s LORA RADIO", RADIO_LABEL);
  runSplashPhase(splashT0, 750, initMsg);

#if defined(NEXUS_BOARD_M9)
  int16_t st = radio.begin(
      PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
      PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, M9_LORA_TCXO);
  if (st == RADIOLIB_ERR_NONE) {
    radio.setRfSwitchTable(M9_RFSWITCH_PINS, M9_RFSWITCH_TABLE);
    applyRadioRxPatches();
    radio.setPacketReceivedAction(onDio1);
    g_radioReady = true;
    g_tunedProfile = -1;
    runSplashPhase(splashT0, 1450, "STARTING EDF CAD (MT 2.7/2.8 + MC)");
    enterListenMode();
  } else {
    g_radioReady = false;
    Serial.printf("LR1110 init failed: %d\n", st);
    runSplashPhase(splashT0, 1450, "RADIO STANDBY (CHECK ANTENNA)");
  }
#elif defined(NEXUS_BOARD_X2)
  x2ResetRadio();
  radio.irqDioNum = X2_LORA_IRQ_DIO;
  radio.setRfSwitchTable(X2_RFSWITCH_PINS, X2_RFSWITCH_TABLE);
  int16_t st = radio.begin(
      PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
      PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, X2_LORA_TCXO);
  if (st != RADIOLIB_ERR_NONE) {
    delay(100);
    x2ResetRadio();
    st = radio.begin(
        PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
        PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, X2_LORA_TCXO);
  }
  if (st == RADIOLIB_ERR_NONE) {
    radio.setRfSwitchTable(X2_RFSWITCH_PINS, X2_RFSWITCH_TABLE);
    applyRadioRxPatches();
    radio.setPacketReceivedAction(onDio1);
    g_radioReady = true;
    g_tunedProfile = -1;
    runSplashPhase(splashT0, 1450, "STARTING EDF CAD (MT 2.7/2.8 + MC)");
    enterListenMode();
  } else {
    g_radioReady = false;
    Serial.printf("LR2021 init failed: %d\n", st);
    runSplashPhase(splashT0, 1450, "RADIO STANDBY (CHECK ANTENNA)");
  }
#elif defined(NEXUS_BOARD_P45)
  if (!p45IsWirelessSwitchOn()) {
    g_radioReady = false;
    Serial.println("CrowPanel P4 rear DIP switch is set to UART1 - flip to Wireless for SX1262");
    runSplashPhase(splashT0, 1450, "FLIP REAR DIP SWITCH -> WIRELESS");
  } else if (p45TryInitRadio()) {
    runSplashPhase(splashT0, 1450, "STARTING EDF CAD (MT 2.7/2.8 + MC)");
  } else {
    g_radioReady = false;
    runSplashPhase(splashT0, 1450, "CHECK SX1262 MODULE & ANTENNA");
  }
#elif defined(NEXUS_BOARD_L2)
  int16_t st = radio.begin(
      PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
      PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, L2_LORA_TCXO);
  if (st == RADIOLIB_ERR_NONE) {
    radio.setDio2AsRfSwitch(true);
    applyRadioRxPatches();
    radio.setDio1Action(onDio1);
    g_radioReady = true;
    g_tunedProfile = -1;
    runSplashPhase(splashT0, 1450, "STARTING EDF CAD (MT 2.7/2.8 + MC)");
    enterListenMode();
  } else {
    g_radioReady = false;
    Serial.printf("SX1262 init failed: %d\n", st);
    runSplashPhase(splashT0, 1450, "RADIO STANDBY (CHECK ANTENNA)");
  }
#else
  int16_t st = radio.begin(
      PROFILES[0].freqMhz, PROFILES[0].bwKhz, PROFILES[0].sf,
      PROFILES[0].cr, PROFILES[0].sync, g_txPower, PROFILES[0].preamble, TDECK_LORA_TCXO);
  if (st == RADIOLIB_ERR_NONE) {
    radio.setDio2AsRfSwitch(true);
    applyRadioRxPatches();
    radio.setDio1Action(onDio1);
    g_radioReady = true;
    g_tunedProfile = -1;
    runSplashPhase(splashT0, 1450, "STARTING EDF CAD (MT 2.7/2.8 + MC)");
    enterListenMode();
  } else {
    g_radioReady = false;
    Serial.printf("SX1262 init failed: %d\n", st);
    runSplashPhase(splashT0, 1450, "RADIO STANDBY (CHECK ANTENNA)");
  }
#endif

  runSplashPhase(splashT0, 2150, g_radioReady ? "DUAL-MESH READY" : "ONLINE · NO RADIO");

  // Sync resting hardware input states so boot ALWAYS lands cleanly on HOME
#if defined(NEXUS_BOARD_TDECK)
  g_tbUp = digitalRead(TDECK_TB_UP);
  g_tbDn = digitalRead(TDECK_TB_DOWN);
  g_tbLt = digitalRead(TDECK_TB_LEFT);
  g_tbRt = digitalRead(TDECK_TB_RIGHT);
  g_tbCk = digitalRead(TDECK_TB_CLICK);
#endif
  for (int i = 0; i < 8; ++i) { if (!pollKeyboardRaw()) break; }
  clearTouchStatus();
  g_lastTbMs = millis();
  g_lastTouchMs = millis();
  g_bootGraceUntilMs = millis() + 350u;
  g_lastActivityMs = millis();
  g_screen = SCR_HOME;

  Serial.printf("NEXUS GO %s %s | Node !%08lx (%s) | Radio=%s | Sprite=%d\n",
                BOARD_SIG, FW_VER, (unsigned long)g_nodeId, g_callsign, g_radioReady ? "OK" : "ERR", int(g_hasSprite));
#if defined(NEXUS_BOARD_M9)
  if (g_m9KbAddr) {
    char kbMsg[40];
    snprintf(kbMsg, sizeof(kbMsg), "M9 Keypad OK (0x%02X)", unsigned(g_m9KbAddr));
    showToast(kbMsg, 3200);
  } else {
    showToast("M9 Keypad not detected!", 4000);
  }
#endif
#if defined(NEXUS_BOARD_P45)
  if (!p45IsWirelessSwitchOn()) {
    showToast("Flip rear DIP switch to Wireless!", 8000);
  }
#endif
  {
    // Report unexpected resets so crashes / watchdogs / brownouts are visible on-device
    esp_reset_reason_t rr = esp_reset_reason();
    const char* rrTxt = (rr == ESP_RST_PANIC) ? "CRASH"
                      : (rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT || rr == ESP_RST_WDT) ? "WATCHDOG"
                      : (rr == ESP_RST_BROWNOUT) ? "LOW POWER" : nullptr;
    uint8_t crumbStage = 0;
    uint32_t crumbHeap = 0;
    bool hadCrumb = otaTakeCrumb(crumbStage, crumbHeap);
    Serial.printf("Reset reason: %d | OTA stage: %s (%u) | max heap block then: %u\n",
                  int(rr), hadCrumb ? otaCrumbName(crumbStage) : "none", unsigned(crumbStage), unsigned(crumbHeap));
    if (rrTxt) {
      char rmsg[64];
      if (hadCrumb) snprintf(rmsg, sizeof(rmsg), "%s @ %s (%uK)", rrTxt, otaCrumbName(crumbStage), unsigned(crumbHeap / 1024u));
      else snprintf(rmsg, sizeof(rmsg), "Last reboot: %s (code %d)", rrTxt, int(rr));
      showToast(rmsg, 12000);
    }
  }
  renderUi();
}

void loop() {
  const bool rfTakesLoRa = (g_screen == SCR_RF && (g_rfTab == rf::RF_TAB_SUBGHZ || g_rfTab == rf::RF_TAB_SDR24));
  if (g_screen == SCR_OTA) {
    serviceOtaServer();
  } else if (rfTakesLoRa) {
    serviceRfSuite();
  } else {
    serviceRadio();
    if (g_screen == SCR_RF) {
      if (g_rfTab == rf::RF_TAB_FOXHUNT) serviceFoxhuntGeiger();
      else if (g_rfTab == rf::RF_TAB_SKYSPY) serviceRfSuite();
    }
  }
  if (nexus::phone::g_phone.active) {
    nexus::phone::servicePhoneCompanion();
    if (g_phonePendingPwr && millis() >= g_phonePendingPwrMs) {
      uint8_t p = g_phonePendingPwr;
      g_phonePendingPwr = 0;
      nexus::phone::stopPhoneCompanion();
      if (p == 1) performDeviceReboot();
      else performDevicePowerOff();
    }
  }
  pollSerial();
  pollTrackball();

  int tx = 0, ty = 0;
  if (pollTouch(tx, ty)) {
#if defined(NEXUS_BOARD_P45)
    handleP45Touch(tx, ty);
#else
    handleTouchAt(tx, ty);
#endif
  }

#if defined(NEXUS_BOARD_P45)
  // Auto-bringup SX1262 live if user flips the rear DIP switch to Wireless after boot
  static uint32_t s_lastP45RadioProbeMs = 0;
  if (!g_radioReady && g_screen != SCR_OTA && (millis() - s_lastP45RadioProbeMs) >= 2000u) {
    s_lastP45RadioProbeMs = millis();
    if (p45IsWirelessSwitchOn() && p45TryInitRadio()) {
      showToast("SX1262 online · EDF CAD active!");
      g_dirty = true;
    }
  }
#endif

  uint8_t rawKey = pollKeyboardRaw();
  if (rawKey) handleRawKey(rawKey);

#if defined(NEXUS_BOARD_L2)
  {
    static bool prevWake = false;
    static uint32_t lastWakePollMs = 0;
    uint32_t wnow = millis();
    if ((wnow - lastWakePollMs) >= 60u) {
      lastWakePollMs = wnow;
      bool pressed = l2ReadWakeBtnPressed();
      if (pressed && !prevWake) {
        if (g_screenOff) screenWake();
        else if (g_screen != SCR_OTA && g_screen != SCR_RF) screenSleep();
      }
      prevWake = pressed;
    }
  }
#elif defined(NEXUS_BOARD_X2)
  {
    uint8_t x2Nav = x2PollNavButton();
    if (x2Nav) handleNavEvent(x2Nav);
    // Power/Wake button on GPIO 9 (active-HIGH): short press = sleep/wake, hold >= 2.5s = power off
    static bool pwrArmed = false;
    static bool pwrDown = false;
    static uint32_t pwrDownMs = 0;
    bool curPwr = (digitalRead(X2_BTN_PWR_GPIO) == HIGH);
    if (!curPwr) pwrArmed = true; // require at least one released read after boot
    uint32_t pnow = millis();
    if (pwrArmed && curPwr && !pwrDown) {
      pwrDown = true;
      pwrDownMs = pnow;
    } else if (pwrArmed && curPwr && pwrDown && (pnow - pwrDownMs) >= 2500u) {
      performDevicePowerOff();
    } else if (!curPwr && pwrDown) {
      pwrDown = false;
      if ((pnow - pwrDownMs) < 1500u) {
        if (g_screenOff) screenWake();
        else if (g_screen != SCR_OTA && g_screen != SCR_RF) screenSleep();
      }
    }
  }
#endif

  uint32_t now = millis();
  // Expire pending TX delivery confirmations after 6.0s -> NO ECHO (enables [R] RETRY)
  for (int i = 0; i < g_inboxCount; ++i) {
    int idx = (g_inboxHead - 1 - i + MAX_INBOX) % MAX_INBOX;
    InboxEntry& e = g_inbox[idx];
    if (e.isTx && e.status == DLV_WAIT && (now - e.txMs) >= 6000u) {
      e.status = DLV_TIMEOUT;
      g_dirty = true;
    }
  }
  if (g_toastUntilMs && now >= g_toastUntilMs) {
    g_toastUntilMs = 0;
    g_statusToast[0] = '\0';
    g_dirty = true;
  }
  bool rxLocked = (g_screen != SCR_OTA && !rfTakesLoRa &&
                   g_mode == MODE_EDF_CAD && g_edf.state() == EdfState::Lock);
  // Screen timeout: never sleep during Wi-Fi OTA or active RF Suite sweep/hunt
  uint32_t scrTo = SCR_TIMEOUT_MS[g_scrTimeoutIdx & 3];
  if (scrTo && !g_screenOff && g_screen != SCR_OTA && g_screen != SCR_RF && (now - g_lastActivityMs) >= scrTo) {
    screenSleep();
  }
  // Periodic scheduled update check (6H / 24H) when idle on HOME with saved Wi-Fi
  uint32_t updPeriod = UPD_CHK_MS[g_updCheckIdx & 3];
  if (updPeriod && g_wifiSsid[0] && g_screen == SCR_HOME && !rxLocked &&
      (now - g_lastUpdCheckMs) >= updPeriod && (now - g_lastActivityMs) >= 15000u) {
    g_lastUpdCheckMs = now;
#if defined(NEXUS_BOARD_P45)
    runQuietUpdateCheck();
    g_dirty = true;
#else
    // On ESP32-S3, defer quiet TLS check to a clean warm restart (preserves .noinit Inbox!)
    prefs.putBool("upd_due", true);
    delay(60);
    ESP.restart();
#endif
  }
  const bool liveRfHud = (g_screen == SCR_RF && (g_rfTab == rf::RF_TAB_FOXHUNT || g_rfTab == rf::RF_TAB_SKYSPY));
  const bool pulseUpd  = hasUpdateAvailable() && g_screen != SCR_OTA && g_screen != SCR_COMPOSE;
  if (!g_screenOff && !rxLocked && (g_dirty || ((g_screen == SCR_HOME || liveRfHud || pulseUpd) && (now - g_lastUiMs) >= 650u))) {
    g_pulseStep++;
    renderUi();
  }
  if (g_screen == SCR_OTA || rfTakesLoRa || g_mode != MODE_EDF_CAD) {
    delay(2);
  } else if (!g_dio1Irq && g_edf.state() != EdfState::Lock) {
    delayMicroseconds(250);
    yield();
  }
}
