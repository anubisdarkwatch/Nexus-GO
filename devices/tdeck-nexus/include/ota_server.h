#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Update.h>
#include <time.h>
#include <mbedtls/sha256.h>
#if !defined(NEXUS_BOARD_P45)
  #include <esp_wifi.h>
#endif
#include "ota_certs.h"

namespace nexus::ota {

static constexpr const char* OTA_MANIFEST_URL =
    "https://anubisdarkwatch.github.io/Nexus-GO/firmware/ota.json";

struct OtaState {
  bool active = false;
  bool uploading = false;
  bool cloudBusy = false;
  bool cloudPending = false;
  bool cloudForce = false;
  bool doneOk = false;
  char apSuffix[8] = {0};
  char ssid[32] = {0};
  char pass[20] = "darkwatch";
  char ip[24] = "192.168.4.1";
  char wifiSsid[36] = {0};
  char wifiPass[64] = {0};
  char boardKey[16] = {0};
  char curVer[24] = {0};
  char latestVer[24] = {0};
  char status[64] = "Ready for OTA or Cloud Pull";
  size_t written = 0;
  size_t total = 0;
  int pct = 0;
};

static OtaState g_ota;
static WebServer* g_otaSrv = nullptr;
static void (*g_otaRenderCb)() = nullptr;
static void (*g_otaSaveWifiCb)(const char* ssid, const char* pass) = nullptr;

// ---------- Crash breadcrumbs (RTC memory survives panic / watchdog / brownout resets) ----------
static constexpr uint32_t OTA_CRUMB_MAGIC = 0x4E58C0DEu;
static RTC_NOINIT_ATTR uint32_t g_otaCrumbMagic;
static RTC_NOINIT_ATTR uint8_t  g_otaCrumbStage;
static RTC_NOINIT_ATTR uint32_t g_otaCrumbHeap;

static inline void otaCrumb(uint8_t stage) {
  g_otaCrumbMagic = OTA_CRUMB_MAGIC;
  g_otaCrumbStage = stage;
  g_otaCrumbHeap = ESP.getMaxAllocHeap();
}
static inline void otaCrumbClear() { g_otaCrumbMagic = OTA_CRUMB_MAGIC; g_otaCrumbStage = 0; }

static const char* otaCrumbName(uint8_t s) {
  switch (s) {
    case 1:  return "cloud start";
    case 2:  return "AP stop";
    case 3:  return "WiFi join";
    case 4:  return "clock sync";
    case 5:  return "manifest TLS";
    case 6:  return "download TLS";
    case 7:  return "flashing";
    case 8:  return "finalize";
    case 9:  return "AP start";
    case 10: return "enter OTA";
    default: return "?";
  }
}

// Returns true (and fills stage/heap) if the previous reset happened mid-OTA; always clears.
static bool otaTakeCrumb(uint8_t& stage, uint32_t& heap) {
  bool had = (g_otaCrumbMagic == OTA_CRUMB_MAGIC && g_otaCrumbStage != 0 && g_otaCrumbStage <= 10);
  stage = had ? g_otaCrumbStage : 0;
  heap = had ? g_otaCrumbHeap : 0;
  otaCrumbClear();
  return had;
}

static const char OTA_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mesh Nexus OTA</title>
<style>
body{margin:0;background:#07050a;color:#f3e8ea;font:15px/1.5 system-ui,sans-serif;display:grid;place-items:center;min-height:100vh;padding:16px;box-sizing:border-box}
.card{width:100%;max-width:440px;background:#110b12;border:1px solid #ff243c;border-radius:14px;padding:22px;box-shadow:0 0 36px #ff142c33}
h1{margin:0 0 2px;font-size:22px;letter-spacing:.08em;color:#ff3446}
h1 span{color:#30c8ff}
h2{margin:18px 0 6px;font-size:14px;letter-spacing:.08em;color:#1ee890;text-transform:uppercase;border-top:1px solid #2b1822;padding-top:14px}
small{color:#c49ca2;letter-spacing:.14em;font-size:11px;display:block;margin-bottom:10px}
p{color:#cbbcc0;font-size:13px;margin:0 0 12px}
input[type=text],input[type=password],input[type=file]{width:100%;padding:11px;border:1px solid #4a2030;border-radius:8px;background:#09060b;color:#fff;box-sizing:border-box;margin-bottom:10px;font-size:14px}
input[type=file]{border-style:dashed}
.row{display:flex;gap:8px}
button{width:100%;padding:12px;border:0;border-radius:8px;background:#ff243c;color:#fff;font-weight:700;font-size:14px;cursor:pointer}
button.alt{background:#182436;border:1px solid #30c8ff;color:#30c8ff}
button.ok{background:#0f3a26;border:1px solid #1ee890;color:#1ee890}
button:disabled{opacity:.5;cursor:default}
progress{width:100%;height:12px;margin-top:12px;accent-color:#1ee890}
#msg{margin-top:10px;font-size:13px;color:#30c8ff;min-height:20px}
</style></head><body><div class="card">
<small>ANUBIS DARKWATCH // DUAL-BOOT OTA</small>
<h1>NEXUS <span>OTA</span></h1>
<p id="meta">Loading device info...</p>

<h2>1. Cloud Update (GitHub via Home Wi-Fi)</h2>
<p>Save your Wi-Fi once. Next time, just tap <b>[C] Cloud Update</b> right on the device — Wi-Fi stays OFF during normal LoRa use.</p>
<form id="wf">
<input id="ssid" type="text" placeholder="Home Wi-Fi SSID (2.4 GHz)" maxlength="35" required>
<input id="wpass" type="password" placeholder="Wi-Fi Password" maxlength="63">
<div class="row">
<button id="saveBtn" class="alt" type="button">Save Wi-Fi Only</button>
<button id="pullBtn" class="ok" type="submit">Save &amp; Pull GitHub</button>
</div></form>

<h2>2. Manual .bin Upload (Offline)</h2>
<p>Upload a compiled <b>firmware.bin</b> directly with no internet needed.</p>
<form id="f"><input id="file" type="file" accept=".bin" required>
<button id="btn" type="submit">Upload &amp; Flash .bin</button></form>
<progress id="bar" value="0" max="100" hidden></progress>
<div id="msg"></div></div>
<script>
const msg=document.getElementById('msg'),bar=document.getElementById('bar'),meta=document.getElementById('meta');
const ssid=document.getElementById('ssid'),wpass=document.getElementById('wpass');
fetch('/info').then(r=>r.json()).then(d=>{
  meta.textContent=d.board+' · Running v'+d.version+(d.wifi?' · Saved Wi-Fi: '+d.wifi:'');
  if(d.wifi)ssid.value=d.wifi;
}).catch(()=>{});
function saveWifi(pull){
  if(!ssid.value.trim()){msg.textContent='Enter a 2.4 GHz Wi-Fi SSID.';return;}
  const body=new URLSearchParams({ssid:ssid.value.trim(),pass:wpass.value,pull:pull?'1':'0'});
  msg.style.color='#30c8ff';
  msg.textContent=pull?'Saving Wi-Fi & starting GitHub Cloud OTA (watch device screen)...':'Saving Wi-Fi...';
  fetch('/wifi',{method:'POST',body}).then(r=>r.text()).then(t=>{
    msg.style.color='#1ee890';msg.textContent=t;
  }).catch(()=>{msg.style.color='#ff5458';msg.textContent='Error saving Wi-Fi.';});
}
document.getElementById('saveBtn').onclick=()=>saveWifi(false);
document.getElementById('wf').onsubmit=e=>{e.preventDefault();saveWifi(true);};
document.getElementById('f').onsubmit=e=>{
  e.preventDefault();const file=document.getElementById('file'),btn=document.getElementById('btn');
  if(!file.files[0])return;
  btn.disabled=true;bar.hidden=false;bar.value=0;msg.style.color='#30c8ff';msg.textContent='Uploading...';
  const fd=new FormData();fd.append('firmware',file.files[0]);
  const x=new XMLHttpRequest();
  x.upload.onprogress=ev=>{if(ev.lengthComputable){const p=Math.round(ev.loaded*100/ev.total);bar.value=p;msg.textContent='Flashing '+p+'% ('+Math.round(ev.loaded/1024)+' KB)';}};
  x.onload=()=>{if(x.status===200){bar.value=100;msg.style.color='#1ee890';msg.textContent='Verified! Device is rebooting...';}else{msg.style.color='#ff5458';msg.textContent='Failed: '+x.responseText;btn.disabled=false;}};
  x.onerror=()=>{msg.style.color='#ff5458';msg.textContent='Connection lost during upload.';btn.disabled=false;};
  x.open('POST','/update');x.send(fd);
};
</script></body></html>)HTML";

static void otaSetStatus(const char* s, int pct = -1) {
  strncpy(g_ota.status, s, sizeof(g_ota.status) - 1);
  g_ota.status[sizeof(g_ota.status) - 1] = '\0';
  if (pct >= 0) g_ota.pct = constrain(pct, 0, 100);
  if (g_otaRenderCb) g_otaRenderCb();
}

static String otaJsonStr(const String& src, int fromIdx, const char* key) {
  String pat = String("\"") + key + "\"";
  int i = src.indexOf(pat, fromIdx);
  if (i < 0) return "";
  i = src.indexOf(':', i + pat.length());
  if (i < 0) return "";
  i = src.indexOf('"', i + 1);
  if (i < 0) return "";
  int j = src.indexOf('"', i + 1);
  return (j > i) ? src.substring(i + 1, j) : "";
}

static size_t otaJsonNum(const String& src, int fromIdx, const char* key) {
  String pat = String("\"") + key + "\"";
  int i = src.indexOf(pat, fromIdx);
  if (i < 0) return 0;
  i = src.indexOf(':', i + pat.length());
  if (i < 0) return 0;
  while (i + 1 < int(src.length()) && (src[i + 1] == ' ' || src[i + 1] == '\t')) ++i;
  return size_t(src.substring(i + 1).toInt());
}

static bool g_otaSrvRunning = false;

// Stop serving HTTP but keep the WebServer object (deleting it + tearing down the
// soft-AP crashed on ESP32-S3 Arduino core 2.0.17: "CRASH @ AP stop").
static void stopWebServer() {
  if (g_otaSrv && g_otaSrvRunning) {
    g_otaSrv->stop();
    g_otaSrvRunning = false;
  }
}

static void stopOtaServer() {
  stopWebServer();
  WiFi.mode(WIFI_OFF);
  g_ota.active = false;
  g_ota.uploading = false;
  g_ota.cloudBusy = false;
  g_ota.cloudPending = false;
  g_ota.doneOk = false;
}

// Cloud pull failed: drop only the home Wi-Fi link, keep the AP + portal running.
static void cloudBackToAp() {
  WiFi.disconnect(false);
  otaCrumbClear();
}

static bool startApPortal() {
  otaCrumb(9);
  if (WiFi.getMode() != WIFI_AP && WiFi.getMode() != WIFI_AP_STA) {
    WiFi.mode(WIFI_AP);
    delay(80);
    if (!WiFi.softAP(g_ota.ssid, g_ota.pass)) {
      otaCrumbClear();
      otaSetStatus("Wi-Fi AP start failed", 0);
      return false;
    }
  }
  IPAddress ip = WiFi.softAPIP();
  snprintf(g_ota.ip, sizeof(g_ota.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);

  if (!g_otaSrv) {
  g_otaSrv = new WebServer(80);
  g_otaSrv->on("/", HTTP_GET, []() {
    g_otaSrv->send_P(200, "text/html", OTA_HTML);
  });
  g_otaSrv->on("/info", HTTP_GET, []() {
    char buf[192];
    snprintf(buf, sizeof(buf), "{\"board\":\"%s\",\"version\":\"%s\",\"wifi\":\"%s\"}",
             g_ota.boardKey, g_ota.curVer, g_ota.wifiSsid);
    g_otaSrv->send(200, "application/json", buf);
  });
  g_otaSrv->on("/wifi", HTTP_POST, []() {
    String s = g_otaSrv->arg("ssid");
    String p = g_otaSrv->arg("pass");
    bool pull = (g_otaSrv->arg("pull") == "1");
    s.trim();
    if (s.length() == 0) {
      g_otaSrv->send(400, "text/plain", "SSID required");
      return;
    }
    strncpy(g_ota.wifiSsid, s.c_str(), sizeof(g_ota.wifiSsid) - 1);
    g_ota.wifiSsid[sizeof(g_ota.wifiSsid) - 1] = '\0';
    strncpy(g_ota.wifiPass, p.c_str(), sizeof(g_ota.wifiPass) - 1);
    g_ota.wifiPass[sizeof(g_ota.wifiPass) - 1] = '\0';
    if (g_otaSaveWifiCb) g_otaSaveWifiCb(g_ota.wifiSsid, g_ota.wifiPass);
    if (pull) {
      g_ota.cloudPending = true;
      g_ota.cloudForce = false;
      g_otaSrv->send(200, "text/plain", "Saved! Switching to Home Wi-Fi -> GitHub OTA. Watch device screen.");
    } else {
      otaSetStatus("Home Wi-Fi saved! Tap [C] Cloud Update");
      g_otaSrv->send(200, "text/plain", "Home Wi-Fi saved! You can now tap [C] Cloud Update on the device.");
    }
  });
  g_otaSrv->on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError() && g_ota.doneOk;
    g_otaSrv->send(ok ? 200 : 500, "text/plain", ok ? "OK" : g_ota.status);
    if (ok) {
      otaSetStatus("Verified! Rebooting...", 100);
      delay(900);
      ESP.restart();
    }
  }, []() {
    HTTPUpload& up = g_otaSrv->upload();
    if (up.status == UPLOAD_FILE_START) {
      g_ota.uploading = true;
      g_ota.doneOk = false;
      g_ota.written = 0;
      g_ota.total = up.totalSize;
      g_ota.pct = 0;
      char msg[64];
      snprintf(msg, sizeof(msg), "Flashing %s...", up.filename.c_str());
      otaSetStatus(msg, 0);
      if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
        snprintf(msg, sizeof(msg), "OTA begin err %u", unsigned(Update.getError()));
        otaSetStatus(msg, 0);
      }
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (Update.write(up.buf, up.currentSize) != up.currentSize) {
        char msg[48];
        snprintf(msg, sizeof(msg), "OTA write err %u", unsigned(Update.getError()));
        otaSetStatus(msg);
      } else {
        g_ota.written += up.currentSize;
        size_t est = (g_ota.total > 0) ? g_ota.total : 960000u;
        int np = constrain(int((g_ota.written * 100u) / max<size_t>(1, est)), 1, 99);
        if (np != g_ota.pct) {
          char msg[48];
          snprintf(msg, sizeof(msg), "Writing %u KB (%d%%)", unsigned(g_ota.written / 1024u), np);
          otaSetStatus(msg, np);
        }
      }
    } else if (up.status == UPLOAD_FILE_END) {
      if (Update.end(true)) {
        g_ota.doneOk = true;
        char msg[48];
        snprintf(msg, sizeof(msg), "OK (%u KB) Rebooting", unsigned(g_ota.written / 1024u));
        otaSetStatus(msg, 100);
      } else {
        char msg[48];
        snprintf(msg, sizeof(msg), "OTA end err %u", unsigned(Update.getError()));
        otaSetStatus(msg);
      }
      g_ota.uploading = false;
    } else if (up.status == UPLOAD_FILE_ABORTED) {
      Update.abort();
      g_ota.uploading = false;
      otaSetStatus("Upload aborted (old FW safe)", 0);
    }
  });
  }
  if (!g_otaSrvRunning) {
    g_otaSrv->begin();
    g_otaSrvRunning = true;
  }
  g_ota.active = true;
  otaCrumbClear();
  return true;
}

static bool startOtaServer(const char* suffixHex, const char* boardKey, const char* curVer,
                           const char* savedSsid, const char* savedPass,
                           void (*renderCb)(), void (*saveWifiCb)(const char*, const char*)) {
  g_otaRenderCb = renderCb;
  g_otaSaveWifiCb = saveWifiCb;
  g_ota = OtaState{};
  strncpy(g_ota.apSuffix, suffixHex, sizeof(g_ota.apSuffix) - 1);
  snprintf(g_ota.ssid, sizeof(g_ota.ssid), "NEXUS-OTA-%s", suffixHex);
  strcpy(g_ota.pass, "darkwatch");
  strncpy(g_ota.boardKey, boardKey ? boardKey : "DeckAio", sizeof(g_ota.boardKey) - 1);
  strncpy(g_ota.curVer, curVer ? curVer : "0.0.0", sizeof(g_ota.curVer) - 1);
  if (savedSsid && *savedSsid) strncpy(g_ota.wifiSsid, savedSsid, sizeof(g_ota.wifiSsid) - 1);
  if (savedPass && *savedPass) strncpy(g_ota.wifiPass, savedPass, sizeof(g_ota.wifiPass) - 1);
  strcpy(g_ota.status, g_ota.wifiSsid[0] ? "Tap [C] Cloud Update or open 192.168.4.1"
                                         : "Connect AP -> http://192.168.4.1");
  return startApPortal();
}

static void triggerCloudOta(bool force = false) {
  if (g_ota.uploading || g_ota.cloudBusy) return;
  if (!g_ota.wifiSsid[0]) {
    otaSetStatus("Set Wi-Fi first at http://192.168.4.1", 0);
    return;
  }
  g_ota.cloudForce = force;
  g_ota.cloudPending = true;
}

static void runCloudOta() {
  g_ota.cloudPending = false;
  if (!g_ota.wifiSsid[0]) {
    otaSetStatus("No Wi-Fi saved (use 192.168.4.1)", 0);
    return;
  }
  g_ota.cloudBusy = true;
  g_ota.doneOk = false;
  g_ota.pct = 0;
  otaCrumb(1);

  char msg[64];
  snprintf(msg, sizeof(msg), "Joining Wi-Fi: %.24s...", g_ota.wifiSsid);
  otaSetStatus(msg, 2);

  otaCrumb(2);
  // Keep the AP + portal up and add the home Wi-Fi link (no AP teardown = no crash)
  WiFi.mode(WIFI_AP_STA);
  delay(50);
  otaCrumb(3);
  WiFi.begin(g_ota.wifiSsid, g_ota.wifiPass);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 25000u) {
    delay(200);
    int p = 2 + int(((millis() - t0) * 8u) / 25000u);
    if (p != g_ota.pct) otaSetStatus(msg, p);
  }
  if (WiFi.status() != WL_CONNECTED) {
    wl_status_t ws = WiFi.status();
    if (ws == WL_NO_SSID_AVAIL) snprintf(msg, sizeof(msg), "Wi-Fi '%.16s' not found (2.4GHz?)", g_ota.wifiSsid);
    else if (ws == WL_CONNECT_FAILED) snprintf(msg, sizeof(msg), "Wi-Fi rejected - check password");
    else snprintf(msg, sizeof(msg), "Wi-Fi timeout (status %d)", int(ws));
    Serial.printf("[CLOUD OTA] Wi-Fi join failed: ssid='%s' status=%d\n", g_ota.wifiSsid, int(ws));
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus(msg, 0);
    return;
  }

  // Brief SNTP sync so TLS X.509 validity checks pass cleanly
  otaSetStatus("Connected! Syncing clock...", 12);
  otaCrumb(4);
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  uint32_t nt0 = millis();
  while (time(nullptr) < 1700000000L && (millis() - nt0) < 2500u) {
    delay(100);
  }

  otaSetStatus("Checking GitHub manifest...", 15);
  otaCrumb(5);
  WiFiClientSecure client;
  client.setCACert(OTA_ROOT_CA_PEM);
  client.setTimeout(15);

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  if (!http.begin(client, OTA_MANIFEST_URL)) {
    http.end();
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus("HTTPS init failed", 0);
    return;
  }

  int code = http.GET();
  if (code != 200) {
    snprintf(msg, sizeof(msg), "Manifest HTTP %d", code);
    http.end();
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus(msg, 0);
    return;
  }
  String json = http.getString();
  http.end();
  client.stop();

  String keyPat = String("\"") + g_ota.boardKey + "\"";
  int kpos = json.indexOf(keyPat);
  if (kpos < 0) {
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus("Board not found in ota.json", 0);
    return;
  }
  String ver = otaJsonStr(json, kpos, "version");
  String url = otaJsonStr(json, kpos, "url");
  String expSha = otaJsonStr(json, kpos, "sha256");
  size_t expSize = otaJsonNum(json, kpos, "size");
  expSha.toLowerCase();

  strncpy(g_ota.latestVer, ver.c_str(), sizeof(g_ota.latestVer) - 1);
  g_ota.latestVer[sizeof(g_ota.latestVer) - 1] = '\0';

  if (ver.length() == 0 || url.length() == 0 || expSha.length() != 64) {
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus("Invalid ota.json entry", 0);
    return;
  }

  if (!g_ota.cloudForce && ver == String(g_ota.curVer)) {
    snprintf(msg, sizeof(msg), "Up to date! (v%s)", g_ota.curVer);
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus(msg, 100);
    return;
  }

  snprintf(msg, sizeof(msg), "Downloading v%s...", ver.c_str());
  otaSetStatus(msg, 18);
  json = String(); // release manifest buffer before 2nd TLS handshake
  otaCrumb(6);

  WiFiClientSecure dlClient;
  dlClient.setCACert(OTA_ROOT_CA_PEM);
  dlClient.setTimeout(20);
  HTTPClient dl;
  dl.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  dl.setTimeout(20000);
  int dcode = -1;
  for (int attempt = 1; attempt <= 3; ++attempt) {
    if (!dl.begin(dlClient, url)) {
      dcode = -100;
    } else {
      dcode = dl.GET();
    }
    if (dcode == 200) break;
    char tlsErr[96] = {0};
    dlClient.lastError(tlsErr, sizeof(tlsErr));
    Serial.printf("[CLOUD OTA] firmware GET try %d -> HTTP %d | TLS: %s | heap %u max %u\n",
                  attempt, dcode, tlsErr, unsigned(ESP.getFreeHeap()), unsigned(ESP.getMaxAllocHeap()));
    dl.end();
    dlClient.stop();
    if (attempt < 3) {
      snprintf(msg, sizeof(msg), "Retry %d/3 (HTTP %d)...", attempt + 1, dcode);
      otaSetStatus(msg, 18);
      delay(1500);
    }
  }
  if (dcode != 200) {
    snprintf(msg, sizeof(msg), "FW HTTP %d heap%uK blk%uK", dcode,
             unsigned(ESP.getFreeHeap() / 1024u), unsigned(ESP.getMaxAllocHeap() / 1024u));
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus(msg, 0);
    return;
  }

  int clen = dl.getSize();
  size_t total = (clen > 0) ? size_t(clen) : expSize;
  if (total < 65536u || total > 6200000u) {
    dl.end();
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus("Invalid firmware size", 0);
    return;
  }
  if (!Update.begin(total, U_FLASH)) {
    snprintf(msg, sizeof(msg), "OTA begin err %u", unsigned(Update.getError()));
    dl.end();
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus(msg, 0);
    return;
  }

  mbedtls_sha256_context shaCtx;
  mbedtls_sha256_init(&shaCtx);
  mbedtls_sha256_starts(&shaCtx, 0);
  otaCrumb(7);

  WiFiClient* stream = dl.getStreamPtr();
  static uint8_t buf[2048]; // static: keep 2 KB off the loop task stack during TLS
  size_t written = 0;
  bool magicOk = false;
  uint32_t lastDataMs = millis();

  while (written < total && (millis() - lastDataMs) < 15000u) {
    int avail = stream->available();
    if (avail > 0) {
      int toRead = min<int>(avail, int(min<size_t>(sizeof(buf), total - written)));
      int n = stream->readBytes(buf, toRead);
      if (n > 0) {
        if (written == 0) {
          magicOk = (buf[0] == 0xE9);
          if (!magicOk) break;
        }
        if (Update.write(buf, size_t(n)) != size_t(n)) break;
        mbedtls_sha256_update(&shaCtx, buf, size_t(n));
        written += size_t(n);
        lastDataMs = millis();
        int np = 18 + int((written * 80u) / total);
        if (np != g_ota.pct) {
          snprintf(msg, sizeof(msg), "v%s · %u/%u KB (%d%%)", ver.c_str(),
                   unsigned(written / 1024u), unsigned(total / 1024u), np);
          otaSetStatus(msg, np);
        }
      }
    } else if (!dl.connected()) {
      break;
    } else {
      delay(4);
    }
  }

  uint8_t digest[32];
  mbedtls_sha256_finish(&shaCtx, digest);
  mbedtls_sha256_free(&shaCtx);
  dl.end();

  char gotSha[65];
  for (int i = 0; i < 32; ++i) snprintf(gotSha + i * 2, 3, "%02x", digest[i]);
  gotSha[64] = '\0';

  if (!magicOk || written != total || expSha != String(gotSha)) {
    Update.abort();
    g_ota.cloudBusy = false;
    cloudBackToAp();
    if (!magicOk) otaSetStatus("Bad image magic (old FW safe)", 0);
    else if (written != total) otaSetStatus("Download incomplete (old FW safe)", 0);
    else otaSetStatus("SHA-256 mismatch (old FW safe)", 0);
    return;
  }

  otaCrumb(8);
  if (!Update.end(true)) {
    snprintf(msg, sizeof(msg), "OTA finalize err %u", unsigned(Update.getError()));
    g_ota.cloudBusy = false;
    cloudBackToAp();
    otaSetStatus(msg, 0);
    return;
  }

  g_ota.doneOk = true;
  snprintf(msg, sizeof(msg), "SHA-256 OK! v%s rebooting...", ver.c_str());
  otaSetStatus(msg, 100);
  otaCrumbClear();
  delay(1000);
  ESP.restart();
}

static void serviceOtaServer() {
  if (g_ota.cloudPending && !g_ota.uploading && !g_ota.cloudBusy) {
    delay(400); // let HTTP 200 finish flushing to browser before dropping AP
    runCloudOta();
    return;
  }
  if (g_ota.active && g_otaSrv) g_otaSrv->handleClient();
}

// Quiet, STA-only manifest check (no SoftAP started). Fetches ota.json from GitHub HTTPS,
// extracts boardKey's "version" into outVer, and immediately turns Wi-Fi OFF.
// On ESP32-S3, call at boot before allocating the 150 KB framebuffer so TLS has >250 KB heap.
static bool otaCheckQuiet(const char* boardKey, const char* savedSsid, const char* savedPass,
                          char* outVer, size_t outCap, uint32_t wifiTimeoutMs = 6000u) {
  if (!boardKey || !savedSsid || !*savedSsid || !outVer || outCap < 8) return false;
  outVer[0] = '\0';

  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  delay(40);
  WiFi.begin(savedSsid, savedPass ? savedPass : "");

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < wifiTimeoutMs) {
    delay(120);
  }
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
#if !defined(NEXUS_BOARD_P45)
    esp_wifi_stop();
    esp_wifi_deinit();
#endif
    return false;
  }

  configTime(0, 0, "pool.ntp.org", "time.google.com");
  uint32_t nt0 = millis();
  while (time(nullptr) < 1700000000L && (millis() - nt0) < 1500u) {
    delay(80);
  }

  bool ok = false;
  {
    WiFiClientSecure client;
    client.setCACert(OTA_ROOT_CA_PEM);
    client.setTimeout(8);
    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(8000);
    if (http.begin(client, OTA_MANIFEST_URL)) {
      int code = http.GET();
      if (code == 200) {
        String json = http.getString();
        String keyPat = String("\"") + boardKey + "\"";
        int kpos = json.indexOf(keyPat);
        if (kpos >= 0) {
          String ver = otaJsonStr(json, kpos, "version");
          if (ver.length() > 0 && ver.length() < outCap) {
            strncpy(outVer, ver.c_str(), outCap - 1);
            outVer[outCap - 1] = '\0';
            ok = true;
          }
        }
      }
      http.end();
    }
    client.stop();
  }

  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
#if !defined(NEXUS_BOARD_P45)
  esp_wifi_stop();
  esp_wifi_deinit();
#endif
  return ok;
}

} // namespace nexus::ota
