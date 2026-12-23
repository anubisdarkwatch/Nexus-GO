#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>

namespace nexus::ota {

struct OtaState {
  bool active = false;
  bool uploading = false;
  bool doneOk = false;
  char ssid[32] = {0};
  char pass[20] = "darkwatch";
  char ip[24] = "192.168.4.1";
  char status[64] = "Ready for firmware.bin";
  size_t written = 0;
  size_t total = 0;
  int pct = 0;
};

static OtaState g_ota;
static WebServer* g_otaSrv = nullptr;
static void (*g_otaRenderCb)() = nullptr;

static const char OTA_HTML[] PROGMEM = R"HTML(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mesh Nexus OTA</title>
<style>
body{margin:0;background:#07050a;color:#f3e8ea;font:15px/1.5 system-ui,sans-serif;display:grid;place-items:center;min-height:100vh;padding:16px;box-sizing:border-box}
.card{width:100%;max-width:420px;background:#110b12;border:1px solid #ff243c;border-radius:14px;padding:24px;box-shadow:0 0 36px #ff142c33}
h1{margin:0 0 4px;font-size:22px;letter-spacing:.08em;color:#ff3446}
h1 span{color:#30c8ff}
small{color:#c49ca2;letter-spacing:.15em;font-size:11px;display:block;margin-bottom:14px}
p{color:#cbbcc0;font-size:13px;margin:0 0 16px}
input[type=file]{width:100%;padding:12px;border:1px dashed #6b2434;border-radius:8px;background:#09060b;color:#fff;box-sizing:border-box;margin-bottom:14px}
button{width:100%;padding:13px;border:0;border-radius:8px;background:#ff243c;color:#fff;font-weight:700;font-size:15px;cursor:pointer}
button:disabled{opacity:.5;cursor:default}
progress{width:100%;height:12px;margin-top:14px;accent-color:#1ee890}
#msg{margin-top:10px;font-size:13px;color:#30c8ff;min-height:20px}
</style></head><body><div class="card">
<small>ANUBIS DARKWATCH // DUAL-BOOT OTA</small>
<h1>NEXUS <span>OTA</span></h1>
<p>Select a compiled <b>firmware.bin</b> for this board. Writes safely to the inactive OTA slot and reboots automatically.</p>
<form id="f"><input id="file" type="file" accept=".bin" required>
<button id="btn" type="submit">Upload &amp; Flash</button></form>
<progress id="bar" value="0" max="100" hidden></progress>
<div id="msg"></div></div>
<script>
const f=document.getElementById('f'),file=document.getElementById('file'),btn=document.getElementById('btn'),bar=document.getElementById('bar'),msg=document.getElementById('msg');
f.onsubmit=e=>{
 e.preventDefault();if(!file.files[0])return;
 btn.disabled=true;bar.hidden=false;bar.value=0;msg.textContent='Uploading...';
 const fd=new FormData();fd.append('firmware',file.files[0]);
 const x=new XMLHttpRequest();
 x.upload.onprogress=ev=>{if(ev.lengthComputable){const p=Math.round(ev.loaded*100/ev.total);bar.value=p;msg.textContent='Flashing '+p+'% ('+Math.round(ev.loaded/1024)+' KB)';}};
 x.onload=()=>{if(x.status===200){bar.value=100;msg.style.color='#1ee890';msg.textContent='Verified! Device is rebooting...';}else{msg.style.color='#ff5458';msg.textContent='Failed: '+x.responseText;btn.disabled=false;}};
 x.onerror=()=>{msg.style.color='#ff5458';msg.textContent='Connection lost during upload.';btn.disabled=false;};
 x.open('POST','/update');x.send(fd);
};
</script></body></html>)HTML";

static void stopOtaServer() {
  if (g_otaSrv) {
    g_otaSrv->stop();
    delete g_otaSrv;
    g_otaSrv = nullptr;
  }
  if (g_ota.active) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  g_ota.active = false;
  g_ota.uploading = false;
  g_ota.doneOk = false;
}

static bool startOtaServer(const char* suffixHex, void (*renderCb)()) {
  g_otaRenderCb = renderCb;
  g_ota = OtaState{};
  snprintf(g_ota.ssid, sizeof(g_ota.ssid), "NEXUS-OTA-%s", suffixHex);
  strcpy(g_ota.pass, "darkwatch");
  strcpy(g_ota.status, "Connect Wi-Fi -> http://192.168.4.1");

  WiFi.mode(WIFI_AP);
  delay(80);
  if (!WiFi.softAP(g_ota.ssid, g_ota.pass)) {
    strcpy(g_ota.status, "Wi-Fi AP start failed");
    return false;
  }
  IPAddress ip = WiFi.softAPIP();
  snprintf(g_ota.ip, sizeof(g_ota.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);

  g_otaSrv = new WebServer(80);
  g_otaSrv->on("/", HTTP_GET, []() {
    g_otaSrv->send_P(200, "text/html", OTA_HTML);
  });
  g_otaSrv->on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError() && g_ota.doneOk;
    g_otaSrv->send(ok ? 200 : 500, "text/plain", ok ? "OK" : g_ota.status);
    if (ok) {
      strcpy(g_ota.status, "Verified! Rebooting...");
      g_ota.pct = 100;
      if (g_otaRenderCb) g_otaRenderCb();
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
      snprintf(g_ota.status, sizeof(g_ota.status), "Flashing %s...", up.filename.c_str());
      if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
        snprintf(g_ota.status, sizeof(g_ota.status), "OTA begin err %u", unsigned(Update.getError()));
      }
      if (g_otaRenderCb) g_otaRenderCb();
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (Update.write(up.buf, up.currentSize) != up.currentSize) {
        snprintf(g_ota.status, sizeof(g_ota.status), "OTA write err %u", unsigned(Update.getError()));
      } else {
        g_ota.written += up.currentSize;
        size_t est = (g_ota.total > 0) ? g_ota.total : 820000u;
        int np = constrain(int((g_ota.written * 100u) / max<size_t>(1, est)), 1, 99);
        if (np != g_ota.pct) {
          g_ota.pct = np;
          snprintf(g_ota.status, sizeof(g_ota.status), "Writing %u KB (%d%%)", unsigned(g_ota.written / 1024u), g_ota.pct);
          if (g_otaRenderCb) g_otaRenderCb();
        }
      }
    } else if (up.status == UPLOAD_FILE_END) {
      if (Update.end(true)) {
        g_ota.doneOk = true;
        g_ota.pct = 100;
        snprintf(g_ota.status, sizeof(g_ota.status), "OK (%u KB) Rebooting", unsigned(g_ota.written / 1024u));
      } else {
        snprintf(g_ota.status, sizeof(g_ota.status), "OTA end err %u", unsigned(Update.getError()));
      }
      g_ota.uploading = false;
      if (g_otaRenderCb) g_otaRenderCb();
    } else if (up.status == UPLOAD_FILE_ABORTED) {
      Update.abort();
      g_ota.uploading = false;
      strcpy(g_ota.status, "Upload aborted (old FW safe)");
      if (g_otaRenderCb) g_otaRenderCb();
    }
  });
  g_otaSrv->begin();
  g_ota.active = true;
  return true;
}

static void serviceOtaServer() {
  if (g_ota.active && g_otaSrv) g_otaSrv->handleClient();
}

} // namespace nexus::ota
