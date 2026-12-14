#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include "rx_scheduler.h"

#ifdef NEXUS_TDECK
constexpr const char* boardName="T-Deck Plus";
SX1262 radio = new Module(9,45,17,13);
#else
constexpr const char* boardName="XIAO B2B";
SX1262 radio = new Module(41,39,42,40);
#endif
struct Profile { const char* name; float freq; float bw; uint8_t sf, cr, sync; uint16_t pre; };
constexpr Profile profiles[] = {
  {"MT LongFast",906.875,250,11,5,0x2B,16},
  {"MC US",910.525,62.5,7,5,0x12,32}
};
volatile bool irq = false;
void IRAM_ATTR onPacket(){irq=true;}
unsigned active=0;
bool ready=false;
uint32_t since=0;
uint32_t count[2]={0,0};
bool alternate=false;
bool adaptive=false;
nexus::RxScheduler scheduler;
uint32_t scans=0,hits=0,misses=0,timeouts=0,errors=0,recoveries=0;
uint32_t retryAt=0;
uint32_t lockHeaders=0,lockPreambles=0;
unsigned consecutiveRecovery=0;
const char* failedStage="none";
bool initialized=false;
bool apOn=false;
float lastRssi[2]={0,0},lastSnr[2]={0,0};
Preferences prefs;
WebServer server(80);
void saveMode(uint8_t mode){prefs.putUChar("rxmode",mode);}
void startPortal(){
  if(apOn)return;
  // Unique randomly generated credential, available only via physical serial.
  String pass=prefs.getString("apkey","");
  if(pass.length()!=16){
    char key[17];snprintf(key,sizeof(key),"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
    pass=key;if(prefs.putString("apkey",pass)!=pass.length()){Serial.println("AP credential storage failed");return;}
  }
  WiFi.mode(WIFI_AP);
  if(!WiFi.softAP("NEXUS-GO",pass.c_str(),1,0,2)){WiFi.mode(WIFI_OFF);Serial.println("AP failed");return;}
  server.on("/",HTTP_GET,[]{
    server.sendHeader("Cache-Control","no-store");
    server.send(200,"text/html",R"HTML(<!doctype html><html><meta name="viewport" content="width=device-width,initial-scale=1"><title>Nexus GO</title><style>body{background:#080608;color:#eee;font:16px system-ui;margin:20px}main{max-width:650px;margin:auto}h1,h2{color:#ff5267}section{background:#180d13;border:1px solid #742635;border-radius:12px;padding:18px;margin:12px 0}pre{white-space:pre-wrap;overflow-wrap:anywhere}small{color:#bcaeb5}</style><main><small>ANUBIS DARKWATCH</small><h1>NEXUS GO</h1><section><h2>RX ONLY</h2>Live radio diagnostics. No transmission or bridging.</section><section><h2>RADIO STATUS</h2><pre id="status">Connecting...</pre></section></main><script>async function poll(){try{const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error();const d=await r.json();document.getElementById('status').textContent=JSON.stringify(d,null,2)}catch{document.getElementById('status').textContent='Telemetry unavailable'}finally{setTimeout(poll,2000)}}poll()</script></html>)HTML");
  });
  server.on("/api/status",HTTP_GET,[]{
    char body[512];
    char mt[64]="null",mc[64]="null";
    if(count[0])snprintf(mt,sizeof(mt),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[0],lastSnr[0]);
    if(count[1])snprintf(mc,sizeof(mc),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[1],lastSnr[1]);
    snprintf(body,sizeof(body),"{\"version\":\"0.2.3-dev\",\"rx_ready\":%s,\"tx_enabled\":false,\"bridge_enabled\":false,\"profile\":\"%s\",\"slow_alternate\":%s,\"mt_packets\":%lu,\"mc_packets\":%lu,\"mt_rf\":%s,\"mc_rf\":%s,\"uptime_ms\":%lu}",ready?"true":"false",profiles[active].name,alternate?"true":"false",(unsigned long)count[0],(unsigned long)count[1],mt,mc,(unsigned long)millis());
    server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",body);
  });
  server.onNotFound([]{server.send(404,"text/plain","Not found");});
  server.begin();apOn=true;
  Serial.printf("AP NEXUS-GO password=%s URL=http://%s/\n",pass.c_str(),WiFi.softAPIP().toString().c_str());
}
int16_t configure(unsigned i) {
  failedStage="standby";
  int16_t s=radio.standby();
  if(s)return s;
  irq=false;
  const auto &p=profiles[i];
  failedStage="frequency";s=radio.setFrequency(p.freq);
  if(!s){failedStage="bandwidth";s=radio.setBandwidth(p.bw);}
  if(!s){failedStage="spreadingFactor";s=radio.setSpreadingFactor(p.sf);}
  if(!s){failedStage="codingRate";s=radio.setCodingRate(p.cr);}
  if(!s){failedStage="syncWord";s=radio.setSyncWord(p.sync);}
  if(!s){failedStage="preamble";s=radio.setPreambleLength(p.pre);}
  if(!s){active=i;failedStage="none";}
  return s;
}
constexpr uint32_t rxFlags=RADIOLIB_IRQ_RX_DEFAULT_FLAGS | (1UL<<RADIOLIB_IRQ_PREAMBLE_DETECTED);
int16_t startRx(){return adaptive ? radio.startReceive(RADIOLIB_SX126X_RX_TIMEOUT_INF,rxFlags,RADIOLIB_IRQ_RX_DEFAULT_MASK,0) : radio.startReceive();}
bool tune(unsigned i) {
  int16_t s=configure(i);
  if(!s){failedStage="startRx";s=startRx();}
  if(!adaptive||s)Serial.printf("PROFILE %s status=%d stage=%s\n",profiles[i].name,s,s?failedStage:"ok");
  if(s)return false;
  active=i; since=millis(); return true;
}
void stats(){
 Serial.printf("CAD mode=%s ready=%d scans=%lu hits=%lu misses=%lu timeouts=%lu errors=%lu recoveries=%lu MT=%lu MC=%lu lockHeaders=%lu lockPreambles=%lu\n",adaptive?"adaptive":alternate?"slow":"manual",ready,(unsigned long)scans,(unsigned long)hits,(unsigned long)misses,(unsigned long)timeouts,(unsigned long)errors,(unsigned long)recoveries,(unsigned long)count[0],(unsigned long)count[1],(unsigned long)lockHeaders,(unsigned long)lockPreambles);
}
void home(){
 ready=tune(1);scheduler.reset(millis());
 if(!ready){++errors;retryAt=millis();}
}
void peek(){
 int16_t s=configure(0);
 if(!s){
   ChannelScanConfig_t cfg{};
   cfg.cad.symNum=RADIOLIB_SX126X_CAD_ON_2_SYMB;
   cfg.cad.detPeak=RADIOLIB_SX126X_CAD_PARAM_DEFAULT;
   cfg.cad.detMin=RADIOLIB_SX126X_CAD_PARAM_DEFAULT;
   cfg.cad.exitMode=RADIOLIB_SX126X_CAD_GOTO_STDBY;
   cfg.cad.timeout=0; // CAD only; explicit continuous RX on hit
   cfg.cad.irqFlags=RADIOLIB_IRQ_CAD_DEFAULT_FLAGS;
   cfg.cad.irqMask=RADIOLIB_IRQ_CAD_DEFAULT_MASK;
   failedStage="startCAD";s=radio.startChannelScan(cfg);
 }
 if(s){++errors;Serial.printf("CAD start failed status=%d stage=%s\n",s,failedStage);home();return;}
 ++scans;
}
void packet(){
 uint8_t data[255];size_t len=radio.getPacketLength();
 int16_t s=len&&len<=sizeof(data)?radio.readData(data,len):-1;
 if(!s){++count[active];lastRssi[active]=radio.getRSSI();lastSnr[active]=radio.getSNR();
 Serial.printf("RX %s bytes=%u RSSI=%.1f SNR=%.1f total=%lu\n",profiles[active].name,(unsigned)len,lastRssi[active],lastSnr[active],(unsigned long)count[active]);}
 else {++errors;Serial.printf("RX error=%d\n",s);}
}
void adaptiveTick(){
 using namespace nexus;
 if(!ready){
   if(millis()-retryAt<2000)return;
   if(consecutiveRecovery>=3){adaptive=false;alternate=false;Serial.println("CAD halted after 3 failed recovery attempts; r resets radio");return;}
   ++consecutiveRecovery;++recoveries;
   Serial.printf("RECOVERY attempt=%u reinitializing SX1262\n",consecutiveRecovery);
   int16_t st=radio.begin(906.875,250,11,5,0x2B,10,16,1.8);
   if(!st){radio.setPacketReceivedAction(onPacket);home();}
   else {++errors;retryAt=millis();Serial.printf("RECOVERY begin=%d\n",st);}
   return;
 }
 uint32_t f=radio.getIrqFlags(), now=millis();
 irq=false;
 auto state=scheduler.state();
 if(state==RxState::Peek && (f&RADIOLIB_SX126X_IRQ_CAD_DONE)){
   bool detected=f&RADIOLIB_SX126X_IRQ_CAD_DETECTED;
   if(detected){++hits;scheduler.cadResult(true,now);int16_t st=startRx();if(st){++errors;Serial.printf("CAD handoff startRx=%d\n",st);home();}return;}
   else {++misses;scheduler.cadResult(false,now);home();return;}
 }
 if(f&RADIOLIB_SX126X_IRQ_RX_DONE){
   packet();
   if(scheduler.state()!=RxState::Home){home();return;}
   scheduler.finished();ready=startRx()==0;scheduler.reset(millis());if(!ready){++errors;retryAt=millis();}return;
 }
 if(f&(RADIOLIB_SX126X_IRQ_HEADER_ERR|RADIOLIB_SX126X_IRQ_CRC_ERR|RADIOLIB_SX126X_IRQ_TIMEOUT)){
   ++errors;home();return;
 }
 if(scheduler.state()!=RxState::Peek){
   if(f&RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED){if(scheduler.state()==RxState::Lock)++lockPreambles;scheduler.preamble(now);radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED);}
   if(f&RADIOLIB_SX126X_IRQ_HEADER_VALID){if(scheduler.state()==RxState::Lock)++lockHeaders;scheduler.header(now);radio.clearIrqFlags(RADIOLIB_SX126X_IRQ_HEADER_VALID);}
 }
 auto action=scheduler.tick(now);
 if(action==RxAction::StartPeek)peek();
 else if(action==RxAction::StartHome){++timeouts;home();}
}
void setup(){
  Serial.begin(115200); delay(1500);
  Serial.printf("NEXUS GO 0.2.3-dev / RX ONLY / %s\n",boardName);
  if(!prefs.begin("nexus",false)){Serial.println("NVS unavailable");return;}
#ifdef NEXUS_TDECK
  pinMode(10,OUTPUT); digitalWrite(10,HIGH); delay(100);
  // Shared SPI bus: deselect display and SD before accessing LoRa.
  pinMode(12,OUTPUT); digitalWrite(12,HIGH);
  pinMode(39,OUTPUT); digitalWrite(39,HIGH);
  pinMode(42,OUTPUT); digitalWrite(42,LOW);
  SPI.begin(40,38,41,9);
#else
  SPI.begin(7,8,9,41);
  pinMode(38,OUTPUT); digitalWrite(38,HIGH);
#endif
  int16_t s=radio.begin(906.875,250,11,5,0x2B,10,16,1.8);
  Serial.printf("SX1262 begin=%d\n",s);
  if(s)return;
  initialized=true;
  radio.setPacketReceivedAction(onPacket);
  uint8_t mode=prefs.getUChar("rxmode",0);
  alternate=mode==2;
  ready=tune(mode==1?1:0);
  Serial.println("Serial: m = Meshtastic, c = MeshCore, a = alternate (experimental), d = adaptive CAD, s = stats, r = radio reset, w = Wi-Fi status AP, x = Wi-Fi off");
}
void loop(){
  if(apOn)server.handleClient();
  while(Serial.available()){
    char c=Serial.read();
    if(c=='s')stats();
    if(c=='r'){adaptive=false;alternate=false;ready=false;int16_t st=radio.begin(906.875,250,11,5,0x2B,10,16,1.8);Serial.printf("RESET SX1262 begin=%d\n",st);initialized=st==0;if(initialized){radio.setPacketReceivedAction(onPacket);ready=tune(0);}}
    if(c=='w'){if(adaptive)Serial.println("Exit CAD with m/c/a before Wi-Fi");else startPortal();}
    if(initialized&&c=='d'){if(apOn){server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);apOn=false;}alternate=false;adaptive=true;scans=hits=misses=timeouts=errors=recoveries=0;consecutiveRecovery=0;lockHeaders=lockPreambles=0;count[0]=count[1]=0;home();Serial.println("ADAPTIVE CAD RX ONLY / MC home / MT peek");}
    if(c=='x'&&apOn){server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);apOn=false;}
    if(initialized&&(c=='m'||c=='c')){adaptive=false;alternate=false;ready=tune(c=='c');if(ready)saveMode(c=='c'?1:0);}
    if(initialized&&c=='a'){adaptive=false;alternate=true;ready=tune(active);if(ready)saveMode(2);}
  }
  if(adaptive){adaptiveTick();delay(1);return;}
  if(!ready){delay(10);return;}
  if(irq){
    irq=false;
    uint8_t data[255];
    size_t len=radio.getPacketLength();
    int16_t s=len&&len<=sizeof(data)?radio.readData(data,len):-1;
    if(!s){++count[active];lastRssi[active]=radio.getRSSI();lastSnr[active]=radio.getSNR();Serial.printf("RX %s bytes=%u RSSI=%.1f SNR=%.1f total=%lu\n",profiles[active].name,(unsigned)len,radio.getRSSI(),radio.getSNR(),(unsigned long)count[active]);}
    else Serial.printf("RX error=%d\n",s);
    ready=radio.startReceive()==0;
    since=millis();
  }
  // Slow alternation is a bring-up test, NOT the adaptive CAD scheduler.
  if(ready&&alternate&&millis()-since>=2000)ready=tune(1-active);
  delay(1);
}
