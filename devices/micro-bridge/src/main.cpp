#include <Arduino.h>
#include <lwip/sockets.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <NimBLEDevice.h>
#include <atomic>
#include "protocol.h"
#ifdef NX_UNIVERSAL
#include "universal_dashboard.h"
#else
#include "dashboard.h"
#endif

using namespace micro;
constexpr char version[] = "0.1.0-beta.1";
#ifdef NX_UNIVERSAL
constexpr char product[] = "NEXUS UNIVERSAL BRIDGE";
constexpr char bleName[] = "Nexus Universal";
constexpr char configNamespace[] = "nx-universal";
#else
constexpr char product[] = "NEXUS MICRO BRIDGE";
constexpr char bleName[] = "Nexus Micro";
constexpr char configNamespace[] = "nx-micro";
#endif
constexpr char serviceId[] = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
constexpr char writeId[] = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";
constexpr char notifyId[] = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";
struct Config {
  U magic;
  char ssid[33], pass[64], ip[16], peer[18], pin[7];
  B type, mt, mc, ap;
};
Config cfg{};
Preferences prefs;
WebServer http(80);
WiFiClient tcp;
NimBLEClient *client;
NimBLERemoteCharacteristic *out = nullptr;
struct Packet {
  B data[256];
  uint16_t len;
};
QueueHandle_t inbox;
std::atomic<bool> lost(false), overflow(false);
Bridge engine;
MC mc;
MT mt;
Parser parser;
bool live = false, configured = false, web = false;
const char *reason = "Setup required", *mtNote = "Offline", *mcNote = "Offline";
U mtRetry = 0, mcRetry = 0, since = 0, beat = 0, waitWifi = 0;
unsigned submissions[2] = {}, ack = 0, tooLong = 0;
struct Entry {
  U at;
  bool fromMT;
  Bytes body;
};
Entry journal[8];
unsigned count = 0;
char token[33];
void pauseBridge(const char *why) {
  live = false;
  engine.pause();
  reason = why;
}
bool wifiUp() { return cfg.ap ? WiFi.softAPgetStationNum() > 0 : WiFi.status() == WL_CONNECTED; }
bool ready() {
  return configured && mt.ready && mc.ready && !lost && !overflow && wifiUp() && tcp.connected() &&
         client->isConnected();
}
bool enable() {
  if (!ready())
    return false;
  live = engine.enable();
  reason = live ? "Forwarding" : "Check channel map";
  return live;
}
void ingest(const Message &m) {
  if (m.text.find("[NEXUS") != Bytes::npos || m.text.find("[nexus") != Bytes::npos)
    return;
  journal[count++ % 8] = {millis(), m.net == Net::MT, m.text};
  if (live) {
    if (m.net == Net::MT && m.text.size() > 104) {
      ++tooLong;
      return;
    }
    engine.ingest(m, millis());
  }
}
void stopMT(const char *why) {
  if (live)
    pauseBridge("Meshtastic lost");
  mt = MT{};
  mtNote = why;
  tcp.stop();
  mtRetry = millis() + 7000;
}
void stopMC(const char *why) {
  if (live)
    pauseBridge("MeshCore lost");
  out = nullptr;
  mc = MC{};
  mcNote = why;
  if (client->isConnected())
    client->disconnect();
  mcRetry = millis() + 12000;
}
bool due(U t) { return int32_t(millis() - t) >= 0; }
bool txMT(const Bytes &s) {
  if (!tcp.connected() || tcp.write((const B *)s.data(), s.size()) != s.size()) {
    stopMT("TCP write failed");
    return false;
  }
  return true;
}
void serviceMT() {
  if (!tcp.connected()) {
    if (mt.want) {
      stopMT("TCP disconnected");
      return;
    }
    if (!due(mtRetry))
      return;
    IPAddress ip;
    ip.fromString(cfg.ip);
    if (!tcp.connect(ip, 4403, 600)) {
      stopMT("Check IP and port 4403");
      return;
    }
    tcp.setNoDelay(true);
    int yes = 1, idle = 15, interval = 4, tries = 3;
    tcp.setSocketOption(SOL_SOCKET, SO_KEEPALIVE, &yes, sizeof yes);
    tcp.setOption(TCP_KEEPIDLE, &idle);
    tcp.setOption(TCP_KEEPINTVL, &interval);
    tcp.setOption(TCP_KEEPCNT, &tries);
    since = beat = millis();
    parser.at = 0;
    mtNote = "Reading channels";
    if (!txMT(mt.begin(esp_random(), cfg.mt)))
      return;
  }
  if (!mt.ready && millis() - since > 60000) {
    stopMT("Config timeout");
    return;
  }
  if (millis() - beat > 12000) {
    beat = millis();
    if (!txMT(frame(Bytes("\x3a\x00", 2))))
      return;
  }
  int budget = 4096;
  while (tcp.available() > 0 && budget > 0) {
    B raw[256];
    int n = tcp.read(raw, sizeof(raw));
    if (n <= 0)
      break;
    budget -= n;
    for (int i = 0; i < n; i++) {
      int len = parser.push(raw[i]);
      if (len < 0) {
        stopMT("Invalid serial frame");
        return;
      }
      if (!len)
        continue;
      Message m;
      int r = mt.receive({parser.data, size_t(len)}, m);
      if (r < 0) {
        stopMT("Check MT channel or restart");
        return;
      }
      if (mt.ready)
        mtNote = "Ready";
      if (r == 1)
        ingest(m);
    }
  }
}
struct ClientHooks : NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient *) override { lost = true; }
  uint32_t onPassKeyRequest() override { return strtoul(cfg.pin, nullptr, 10); }
  bool onConfirmPIN(uint32_t v) override { return v == strtoul(cfg.pin, nullptr, 10); }
} hooks;
void onFrame(NimBLERemoteCharacteristic *, B *data, size_t n, bool) {
  Packet p;
  if (!n || n > sizeof(p.data)) {
    overflow = true;
    return;
  }
  p.len = n;
  memcpy(p.data, data, n);
  if (!xQueueSend(inbox, &p, 0))
    overflow = true;
}
bool txMC(const Bytes &s) {
  if (!out || lost || !client->isConnected() || s.size() + 3 > client->getMTU() ||
      !out->writeValue((const B *)s.data(), s.size(), true)) {
    stopMC("BLE write failed or small MTU");
    return false;
  }
  return true;
}
void connectMC() {
  lost = false;
  overflow = false;
  xQueueReset(inbox);
  if (!client->connect(NimBLEAddress(Bytes(cfg.peer), cfg.type), true)) {
    stopMC("Waiting for selected node");
    return;
  }
  if ((!client->getConnInfo().isEncrypted() && !client->secureConnection()) ||
      !client->getConnInfo().isEncrypted() || !client->getConnInfo().isAuthenticated()) {
    stopMC("Pairing failed. Check PIN and bonds");
    return;
  }
  if (client->getMTU() < 160) {
    stopMC("BLE MTU below 160");
    return;
  }
  auto srv = client->getService(serviceId);
  auto rx = srv ? srv->getCharacteristic(writeId) : nullptr;
  auto tx = srv ? srv->getCharacteristic(notifyId) : nullptr;
  if (!rx || !tx || !rx->canWrite() || !tx->canNotify() || !tx->subscribe(true, onFrame, true)) {
    stopMC("MeshCore BLE service unavailable");
    return;
  }
  out = rx;
  mcNote = "Checking channel and draining backlog";
  txMC(mc.begin(cfg.mc, millis()));
}
void serviceMC() {
  if (!out) {
    if (!client->isConnected() && due(mcRetry))
      connectMC();
    return;
  }
  if (lost || overflow || !client->isConnected()) {
    stopMC(overflow ? "BLE queue full" : "BLE disconnected");
    return;
  }
  Packet p;
  for (unsigned i = 0; i < 12 && xQueueReceive(inbox, &p, 0); ++i) {
    Message m;
    Bytes next;
    int r = mc.receive(p.data, p.len, millis(), m, next);
    if (r < 0) {
      stopMC(mc.phase == MC::Channel ? "Check MC channel" : "MeshCore command rejected");
      return;
    }
    if (r == 1)
      ingest(m);
    if (r == 2)
      ++ack;
    if (mc.ready)
      mcNote = "Ready";
    if (!next.empty() && !txMC(next))
      return;
  }
  if (mc.expired(millis())) {
    stopMC("MeshCore timeout");
    return;
  }
  Bytes cmd = mc.tick(millis());
  if (!cmd.empty())
    txMC(cmd);
}
void dispatch() {
  if (!live)
    return;
  if (!ready()) {
    pauseBridge("Check both radios");
    return;
  }
  if (mc.phase != MC::Idle)
    return;
  Message m;
  if (!engine.take(millis(), m))
    return;
  if (m.net == Net::MC) {
    if (txMC(mc.send(m, millis())))
      ++submissions[0];
  } else if (txMT(mtSend(m, cfg.mt)))
    ++submissions[1];
}
IPAddress local() { return cfg.ap ? WiFi.softAPIP() : WiFi.localIP(); }
bool privateIP(const char *s) {
  IPAddress ip;
  if (!ip.fromString(s) || ip.toString() != s || !ip[3] || ip[3] == 255)
    return false;
  return ip[0] == 10 || (ip[0] == 192 && ip[1] == 168) || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31);
}
bool valid(const Config &c) {
  if (c.magic != 0x4d420101 || c.ssid[32] || c.pass[63] || c.peer[17] || c.pin[6] || c.ip[15])
    return false;
  if (!c.ssid[0] || strlen(c.pass) < 8 || !privateIP(c.ip) || strlen(c.peer) != 17 || c.type > 1 ||
      c.ap > 1 || c.mt > 7 || c.mc > 63 || strlen(c.pin) != 6)
    return false;
  for (int i = 0; i < 17; i++)
    if (i % 3 == 2 ? c.peer[i] != ':' : !isxdigit((unsigned char)c.peer[i]))
      return false;
  for (int i = 0; i < 6; i++)
    if (!isdigit(c.pin[i]))
      return false;
  return true;
}
String status(bool usb) {
  DynamicJsonDocument doc(4608);
  doc["product"] = product;
#ifdef NX_UNIVERSAL
  doc["flashMB"] = ESP.getFlashChipSize() / 1048576;
#endif
  doc["version"] = version;
  doc["configured"] = configured;
  doc["ready"] = ready();
  doc["live"] = live;
  doc["reason"] = reason;
  doc["wifi"] = configured ? (cfg.ap ? (wifiUp() ? "Hotspot active" : "Hotspot waiting")
                                     : (wifiUp() ? "Connected" : "Joining"))
                           : "Setup required";
  doc["mt"] = mtNote;
  doc["mc"] = mcNote;
  doc["mtSlot"] = cfg.mt;
  doc["mcSlot"] = cfg.mc;
  doc["mtToMc"] = submissions[0];
  doc["mcToMt"] = submissions[1];
  doc["acceptedMC"] = ack;
  doc["pending"] = engine.pending();
  doc["duplicates"] = engine.stats().duplicates;
  doc["blocked"] = engine.stats().blocked + engine.stats().overflow + tooLong;
  if (usb && web)
    doc["dashboard"] = "http://" + local().toString() + "/#" + String(token);
  auto a = doc.createNestedArray("log");
  for (unsigned i = 0; i < 8 && i < count; i++) {
    auto &e = journal[(count - 1 - i) % 8];
    auto o = a.createNestedObject();
    o["net"] = e.fromMT ? "MT" : "MC";
    o["body"] = e.body;
    o["age"] = (millis() - e.at) / 1000;
  }
  String s;
  serializeJson(doc, s);
  return s;
}
bool auth() {
  http.sendHeader("Cache-Control", "no-store");
  if (http.header("X-Nexus-Key") == token && http.hostHeader() == local().toString())
    return true;
  http.send(403, "text/plain", "Open the private dashboard link from USB setup.");
  return false;
}
void startWeb() {
  const char *headers[] = {"X-Nexus-Key"};
  http.collectHeaders(headers, 1);
  http.on("/", HTTP_GET, [] {
    http.sendHeader("Cache-Control", "no-store");
    http.sendHeader("Content-Security-Policy",
                    "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                    "connect-src 'self'; frame-ancestors 'none'; base-uri 'none'");
    http.send_P(200, "text/html", panelHtml);
  });
  http.on("/status", HTTP_GET, [] {
    if (auth())
      http.send(200, "application/json", status(false));
  });
  http.on("/pause", HTTP_POST, [] {
    if (auth()) {
      pauseBridge("Paused");
      http.send(200, "application/json", status(false));
    }
  });
  http.on("/enable", HTTP_POST, [] {
    if (auth()) {
      enable();
      http.send(200, "application/json", status(false));
    }
  });
  http.begin();
  web = true;
}
// Separate line buffers and replies. A second cable cannot receive the first port's dashboard key.
class Console {
  Stream &port;
  char buf[768]{};
  unsigned len = 0;
  bool drop = false;

public:
  explicit Console(Stream &stream) : port(stream) {}
  void serialError(const char *msg) { port.printf("{\"error\":\"%s\"}\n", msg); }
  void restart() {
    pauseBridge("Restarting");
    port.println("{\"restart\":true}");
    delay(350);
    ESP.restart();
  }
  void command(char *line) {
    StaticJsonDocument<1280> d;
    if (deserializeJson(d, line)) {
      serialError("Invalid command");
      return;
    }
    const char *cmd = d["cmd"] | "";
    if (!strcmp(cmd, "status")) {
      port.println(status(true));
      return;
    }
    if (!strcmp(cmd, "enable") && d["confirm"] == true) {
      enable();
      port.println(status(true));
      return;
    }
    if (!strcmp(cmd, "pause")) {
      pauseBridge("Paused");
      port.println(status(true));
      return;
    }
    if (!strcmp(cmd, "reset") && d["confirm"] == true) {
      if (!prefs.clear()) {
        serialError("Reset failed");
        return;
      }
      NimBLEDevice::deleteAllBonds();
      restart();
      return;
    }
    if (!strcmp(cmd, "scan")) {
      pauseBridge("Scanning paused the bridge");
      stopMC("Scanning");
      mcRetry = millis() + 60000;
      auto scan = NimBLEDevice::getScan();
      scan->setActiveScan(true);
      scan->setMaxResults(64);
      auto result = scan->start(5, false);
      DynamicJsonDocument list(3072);
      auto nodes = list.createNestedArray("nodes");
      for (int i = 0; i < result.getCount() && nodes.size() < 12; i++) {
        auto peer = result.getDevice(i);
        if (!peer.isAdvertisingService(NimBLEUUID(serviceId)))
          continue;
        auto node = nodes.createNestedObject();
        node["address"] = peer.getAddress().toString();
        node["type"] = peer.getAddressType();
        node["name"] = peer.getName().substr(0, 32);
        node["rssi"] = peer.getRSSI();
      }
      scan->clearResults();
      String reply;
      serializeJson(list, reply);
      port.println(reply);
      return;
    }
    if (!strcmp(cmd, "save")) {
      Config n{};
      n.magic = 0x4d420101;
      auto copy = [&](char *dest, size_t sz, const char *k) {
        const char *s = d[k] | "";
        return strlcpy(dest, s, sz) < sz;
      };
      if (!copy(n.ssid, sizeof n.ssid, "ssid") || !copy(n.pass, sizeof n.pass, "pass") ||
          !copy(n.ip, sizeof n.ip, "ip") || !copy(n.pin, sizeof n.pin, "pin") ||
          !copy(n.peer, sizeof n.peer, "address") || !d["type"].is<B>() || !d["mt"].is<B>() ||
          !d["mc"].is<B>() || !d["ap"].is<bool>()) {
        serialError("Check settings");
        return;
      }
      n.type = d["type"];
      n.mt = d["mt"];
      n.mc = d["mc"];
      n.ap = d["ap"].as<bool>();
      if (!valid(n) || (n.ap && strncmp(n.ip, "192.168.4.", 10)) || (n.ap && !strcmp(n.ip, "192.168.4.1"))) {
        serialError("Check PIN, address, channels and Wi-Fi");
        return;
      }
      if (prefs.putBytes("config", &n, sizeof n) != sizeof n) {
        serialError("Settings could not be stored");
        return;
      }
      restart();
      return;
    }
    serialError("Unknown command");
  }
  void poll() {
    for (int i = 0; i < 1024 && port.available(); i++) {
      int c = port.read();
      if (c < 0)
        return;
      if (c == '\n') {
        if (!drop && len) {
          buf[len] = 0;
          command(buf);
        }
        memset(buf, 0, sizeof buf);
        drop = false;
        len = 0;
      } else if (c != '\r') {
        if (len >= sizeof(buf) - 1 || !c)
          drop = true;
        else
          buf[len++] = char(c);
      }
    }
  }
};
Console nativeConsole(Serial);
#ifdef NX_UNIVERSAL
Console uartConsole(Serial0);
#endif

void setup() {
  Serial.setRxBufferSize(1024);
  Serial.setTxBufferSize(4096);
  Serial.begin(115200);
#ifdef NX_UNIVERSAL
  // Standard ESP32-S3 UART0 USB bridge. Reserve only the documented serial pins.
  Serial0.setRxBufferSize(1024);
  Serial0.setTxBufferSize(4096);
  Serial0.begin(115200, SERIAL_8N1, 44, 43);
#else
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
#endif
  pinMode(0, INPUT_PULLUP);
  prefs.begin(configNamespace, false);
  configured = prefs.getBytesLength("config") == sizeof cfg &&
               prefs.getBytes("config", &cfg, sizeof cfg) == sizeof cfg && valid(cfg);
  WiFi.persistent(false);
  WiFi.mode(configured && cfg.ap ? WIFI_AP : WIFI_STA);
  inbox = xQueueCreate(16, sizeof(Packet));
  if (!inbox)
    ESP.restart();
  NimBLEDevice::init(bleName);
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_KEYBOARD_ONLY);
  NimBLEDevice::setMTU(247);
  client = NimBLEDevice::createClient();
  if (!client)
    ESP.restart();
  client->setConnectTimeout(4);
  client->setClientCallbacks(&hooks, false);
  for (int j = 0; j < 4; j++)
    snprintf(token + j * 8, 9, "%08lx", (unsigned long)esp_random());
  if (!configured)
    return;
  reason = "Paused on boot";
  engine.configure({slot(cfg.mt), slot(cfg.mc)});
  if (cfg.ap) {
    if (!WiFi.softAP(cfg.ssid, cfg.pass)) {
      reason = "Hotspot failed";
      return;
    }
    startWeb();
  } else {
    WiFi.setAutoReconnect(true);
    WiFi.begin(cfg.ssid, cfg.pass);
  }
}
void loop() {
  nativeConsole.poll();
#ifdef NX_UNIVERSAL
  uartConsole.poll();
#endif
  if (configured) {
    if (!cfg.ap && !wifiUp() && millis() - waitWifi > 20000) {
      WiFi.reconnect();
      waitWifi = millis();
    }
    if (wifiUp()) {
      if (!web)
        startWeb();
      serviceMT();
      serviceMC();
      dispatch();
    } else {
      if (mt.want)
        stopMT("Wi-Fi lost");
      if (out)
        stopMC("Wi-Fi lost");
      if (live)
        pauseBridge("Wi-Fi lost");
    }
    if (web)
      http.handleClient();
    static U held = 0;
    // A BOOT button still held from a reset must not start forwarding.
    static bool done = true;
    if (digitalRead(0)) {
      held = 0;
      done = false;
    } else if (!done) {
      if (!held)
        held = millis();
      if (millis() - held >= 2500) {
        done = true;
        if (live)
          pauseBridge("Paused by BOOT");
        else
          enable();
      }
    }
  }
#ifndef NX_UNIVERSAL
  digitalWrite(LED_BUILTIN, live ? LOW : ready() ? ((millis() % 2000) < 140 ? LOW : HIGH) : HIGH);
#endif
  delay(3);
}
