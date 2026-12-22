#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <cmath>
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
  {"MC US",910.525,62.5,7,5,0x12,32},
  {"LoRaWAN US",903.9,125.0,7,5,0x34,8}
};
volatile bool irq = false;
void IRAM_ATTR onPacket(){irq=true;}
unsigned active=0;
bool ready=false;
uint32_t since=0;
uint32_t count[3]={0,0,0};
bool alternate=false;
bool adaptive=false;
bool jsonStream=false;
uint8_t slaveRole=0; // 0=standalone, 1=slave_mt, 2=slave_mc, 3=slave_lw
static const char* roleName(uint8_t r){
  switch(r){case 1:return "slave_mt";case 2:return "slave_mc";case 3:return "slave_lw";default:return "standalone";}
}
nexus::RxScheduler scheduler;
uint32_t scans=0,hits=0,misses=0,timeouts=0,errors=0,recoveries=0;
uint32_t retryAt=0;
uint32_t lockHeaders=0,lockPreambles=0;
unsigned consecutiveRecovery=0;
const char* failedStage="none";
bool initialized=false;
bool apOn=false;
float lastRssi[3]={0,0,0},lastSnr[3]={0,0,0};
Preferences prefs;
WebServer server(80);
void saveMode(uint8_t mode){prefs.putUChar("rxmode",mode);}
void saveRole(uint8_t role){slaveRole=role;prefs.putUChar("rxrole",role);}
void saveJsonStream(bool on){jsonStream=on;prefs.putBool("rxjson",on);}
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
  static bool routesRegistered=false;
  if(!routesRegistered){
    server.on("/",HTTP_GET,[]{
      server.sendHeader("Cache-Control","no-store");
      server.send(200,"text/html",R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Nexus GO</title><style>:root{color-scheme:dark;--bg:#08060a;--card:#130b11;--line:#5b2230;--red:#ff4c60;--gold:#e6be78;--mt:#62f5a4;--mc:#c4a0ff;--muted:#b7a5ad}*{box-sizing:border-box}body{margin:0;padding:18px;background:radial-gradient(ellipse at 50% -10%,#2b0914 0%,var(--bg) 55%);color:#f2ecef;font:15px/1.5 system-ui,-apple-system,sans-serif}main{max-width:680px;margin:auto;display:grid;gap:14px}header,section{background:linear-gradient(155deg,#1a0d14,#0f0a0e);border:1px solid var(--line);border-radius:16px;padding:18px;box-shadow:0 10px 28px #0008}header{text-align:center;border-top:2px solid var(--red)}header small{letter-spacing:.18em;color:var(--gold);font-weight:700;font-size:11px}h1{margin:6px 0 4px;font-size:32px;letter-spacing:.12em;color:#fff}h1 span{color:var(--red)}h2{margin:0 0 10px;font-size:12px;letter-spacing:.14em;color:var(--red)}.pill{display:inline-flex;align-items:center;gap:8px;margin-top:8px;padding:6px 12px;border-radius:999px;border:1px solid #7d2c3d;background:#220d15;font-size:12px;font-weight:700;color:#ffd4da}.dot{width:8px;height:8px;border-radius:50%;background:#62f5a4;box-shadow:0 0 10px #62f5a4}.dot.off{background:#ff5267;box-shadow:0 0 10px #ff5267}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}.card{border-top:2px solid var(--line)}.card.mt{border-top-color:var(--mt)}.card.mc{border-top-color:var(--mc)}.card h2{color:inherit}.mt{color:var(--mt)}.mc{color:var(--mc)}.big{display:block;font-size:34px;font-weight:800;margin:4px 0;color:#fff}.bar{height:5px;border-radius:99px;background:#2b1c23;overflow:hidden;margin:6px 0 8px}.bar i{display:block;height:100%;width:0;background:currentColor;transition:width .35s}.meta{display:flex;justify-content:space-between;gap:8px;flex-wrap:wrap;font-size:13px;color:var(--muted)}details{margin-top:10px}summary{cursor:pointer;color:var(--gold);font-size:13px;font-weight:600}pre{margin:10px 0 0;padding:12px;border-radius:10px;background:#090609;border:1px solid #351b22;font:12px/1.45 ui-monospace,monospace;white-space:pre-wrap;overflow-wrap:anywhere;color:#d6c7ce}@media(max-width:480px){.grid{grid-template-columns:1fr}}</style></head><body><main><header><small>ANUBIS DARKWATCH // PORTABLE RF</small><h1>NEXUS <span>GO</span></h1><div class="pill"><span id="dot" class="dot off"></span><span id="state">Connecting…</span></div></header><div class="grid"><section class="card mt"><h2>MESHTASTIC · 906.875 MHz</h2><b id="mt" class="big">—</b><div class="meta"><span id="mtrf">RSSI — · SNR —</span></div><div class="bar"><i id="mtbar"></i></div></section><section class="card mc"><h2>MESHCORE · 910.525 MHz</h2><b id="mc" class="big">—</b><div class="meta"><span id="mcrf">RSSI — · SNR —</span></div><div class="bar"><i id="mcbar"></i></div></section></div><section><h2>LIVE TELEMETRY // RX ONLY</h2><div class="meta"><span id="prof">Profile: —</span><span id="up">Uptime: —</span></div><details><summary>Raw JSON telemetry</summary><pre id="raw">Connecting…</pre></details></section></main><script>const $=id=>document.getElementById(id),fmt=ms=>{const s=Math.floor(ms/1000),h=Math.floor(s/3600),m=Math.floor(s%3600/60);return(h?h+'h ':'')+(m?m+'m ':'')+(s%60)+'s'},pct=r=>Math.max(0,Math.min(100,(r+130)/100*100))+'%';async function poll(){try{const r=await fetch('/api/status',{cache:'no-store'});if(!r.ok)throw Error();const d=await r.json();$('dot').className='dot'+(d.rx_ready?'':' off');$('state').textContent=(d.rx_ready?'RX READY':'RADIO OFFLINE')+' · '+d.profile;$('mt').textContent=d.mt_packets;$('mc').textContent=d.mc_packets;$('mtrf').textContent=d.mt_rf?'RSSI '+d.mt_rf.rssi+' dBm · SNR '+d.mt_rf.snr+' dB':'No signal sample yet';$('mcrf').textContent=d.mc_rf?'RSSI '+d.mc_rf.rssi+' dBm · SNR '+d.mc_rf.snr+' dB':'No signal sample yet';$('mtbar').style.width=d.mt_rf?pct(d.mt_rf.rssi):'0%';$('mcbar').style.width=d.mc_rf?pct(d.mc_rf.rssi):'0%';$('prof').textContent='Profile: '+d.profile+(d.slow_alternate?' (Slow Alternate)':'');$('up').textContent='Uptime: '+fmt(d.uptime_ms);$('raw').textContent=JSON.stringify(d,null,2)}catch{$('dot').className='dot off';$('state').textContent='Telemetry unavailable';$('raw').textContent='Telemetry unavailable'}finally{setTimeout(poll,2000)}}poll()</script></body></html>)HTML");
    });
    server.on("/api/status",HTTP_GET,[]{
      char body[640];
      char mt[64]="null",mc[64]="null",lw[64]="null";
      if(count[0]&&std::isfinite(lastRssi[0])&&std::isfinite(lastSnr[0]))snprintf(mt,sizeof(mt),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[0],lastSnr[0]);
      if(count[1]&&std::isfinite(lastRssi[1])&&std::isfinite(lastSnr[1]))snprintf(mc,sizeof(mc),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[1],lastSnr[1]);
      if(count[2]&&std::isfinite(lastRssi[2])&&std::isfinite(lastSnr[2]))snprintf(lw,sizeof(lw),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[2],lastSnr[2]);
      snprintf(body,sizeof(body),"{\"version\":\"0.2.4-dev\",\"proto\":\"anubis-serial-v1\",\"role\":\"%s\",\"json_stream\":%s,\"rx_ready\":%s,\"tx_enabled\":false,\"bridge_enabled\":false,\"profile\":\"%s\",\"slow_alternate\":%s,\"mt_packets\":%lu,\"mc_packets\":%lu,\"lw_packets\":%lu,\"mt_rf\":%s,\"mc_rf\":%s,\"lw_rf\":%s,\"uptime_ms\":%lu}",roleName(slaveRole),jsonStream?"true":"false",ready?"true":"false",profiles[active].name,alternate?"true":"false",(unsigned long)count[0],(unsigned long)count[1],(unsigned long)count[2],mt,mc,lw,(unsigned long)millis());
      server.sendHeader("Cache-Control","no-store");server.send(200,"application/json",body);
    });
    server.onNotFound([]{server.send(404,"text/plain","Not found");});
    routesRegistered=true;
  }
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
 Serial.printf("CAD mode=%s role=%s ready=%d scans=%lu hits=%lu misses=%lu timeouts=%lu errors=%lu recoveries=%lu MT=%lu MC=%lu LW=%lu lockHeaders=%lu lockPreambles=%lu\n",adaptive?"adaptive":alternate?"slow":"manual",roleName(slaveRole),ready,(unsigned long)scans,(unsigned long)hits,(unsigned long)misses,(unsigned long)timeouts,(unsigned long)errors,(unsigned long)recoveries,(unsigned long)count[0],(unsigned long)count[1],(unsigned long)count[2],(unsigned long)lockHeaders,(unsigned long)lockPreambles);
}
void emitJsonStatus(){
 char mt[64]="null",mc[64]="null",lw[64]="null";
 if(count[0]&&std::isfinite(lastRssi[0])&&std::isfinite(lastSnr[0]))snprintf(mt,sizeof(mt),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[0],lastSnr[0]);
 if(count[1]&&std::isfinite(lastRssi[1])&&std::isfinite(lastSnr[1]))snprintf(mc,sizeof(mc),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[1],lastSnr[1]);
 if(count[2]&&std::isfinite(lastRssi[2])&&std::isfinite(lastSnr[2]))snprintf(lw,sizeof(lw),"{\"rssi\":%.1f,\"snr\":%.1f}",lastRssi[2],lastSnr[2]);
 Serial.printf("{\"ok\":true,\"type\":\"state\",\"proto\":\"anubis-serial-v1\",\"app\":\"nexus-go\",\"version\":\"0.2.4-dev\",\"board\":\"%s\",\"role\":\"%s\",\"mode\":\"%s\",\"profile\":\"%s\",\"freq_mhz\":%.3f,\"rx_ready\":%s,\"json_stream\":%s,\"mt_packets\":%lu,\"mc_packets\":%lu,\"lw_packets\":%lu,\"mt_rf\":%s,\"mc_rf\":%s,\"lw_rf\":%s,\"cad\":{\"scans\":%lu,\"hits\":%lu,\"misses\":%lu,\"timeouts\":%lu,\"errors\":%lu,\"recoveries\":%lu},\"uptime_ms\":%lu}\n",
   boardName,roleName(slaveRole),adaptive?"adaptive":alternate?"slow":"manual",profiles[active].name,profiles[active].freq,ready?"true":"false",jsonStream?"true":"false",
   (unsigned long)count[0],(unsigned long)count[1],(unsigned long)count[2],mt,mc,lw,
   (unsigned long)scans,(unsigned long)hits,(unsigned long)misses,(unsigned long)timeouts,(unsigned long)errors,(unsigned long)recoveries,(unsigned long)millis());
}
void home(){
 ready=tune(1);scheduler.reset(millis());
 if(ready){consecutiveRecovery=0;}
 else{++errors;retryAt=millis();}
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
  if(jsonStream || slaveRole!=0){
    static const char hex[]="0123456789abcdef";
    char hexbuf[511];
    size_t n=len>255?255:len;
    for(size_t i=0;i<n;i++){hexbuf[i*2]=hex[data[i]>>4];hexbuf[i*2+1]=hex[data[i]&0x0F];}
    hexbuf[n*2]='\0';
    Serial.printf("{\"event\":\"rx\",\"proto\":\"anubis-serial-v1\",\"board\":\"%s\",\"role\":\"%s\",\"profile\":\"%s\",\"freq_mhz\":%.3f,\"bytes\":%u,\"rssi\":%.1f,\"snr\":%.1f,\"total\":%lu,\"uptime_ms\":%lu,\"hex\":\"%s\"}\n",
      boardName,roleName(slaveRole),profiles[active].name,profiles[active].freq,(unsigned)len,lastRssi[active],lastSnr[active],(unsigned long)count[active],(unsigned long)millis(),hexbuf);
  } else {
    Serial.printf("RX %s bytes=%u RSSI=%.1f SNR=%.1f total=%lu\n",profiles[active].name,(unsigned)len,lastRssi[active],lastSnr[active],(unsigned long)count[active]);
  }
 }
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
static bool jsonExtractStr(const String &line, const char *key, String &out){
  String pat = String("\"") + key + "\"";
  int p = line.indexOf(pat);
  if(p < 0) return false;
  p += pat.length();
  while(p < (int)line.length() && (line[p]==' '||line[p]==':'||line[p]=='\t')) p++;
  if(p >= (int)line.length() || line[p] != '"') return false;
  p++;
  int e = line.indexOf('"', p);
  if(e < 0) return false;
  out = line.substring(p, e);
  return true;
}
static bool jsonExtractBool(const String &line, const char *key, bool &out){
  String pat = String("\"") + key + "\"";
  int p = line.indexOf(pat);
  if(p < 0) return false;
  p += pat.length();
  while(p < (int)line.length() && (line[p]==' '||line[p]==':'||line[p]=='\t')) p++;
  if(line.startsWith("true", p) || (p < (int)line.length() && line[p]=='1')) { out=true; return true; }
  if(line.startsWith("false", p) || (p < (int)line.length() && line[p]=='0')) { out=false; return true; }
  return false;
}
static void applySlaveRole(uint8_t r){
  saveRole(r);
  if(!initialized) return;
  if(r==1){ adaptive=false; alternate=false; saveJsonStream(true); ready=tune(0); saveMode(0); }
  else if(r==2){ adaptive=false; alternate=false; saveJsonStream(true); ready=tune(1); saveMode(1); }
  else if(r==3){ adaptive=false; alternate=false; saveJsonStream(true); ready=tune(2); saveMode(3); }
}
static void handleJsonCommand(const String &line){
  String cmd;
  if(!jsonExtractStr(line, "cmd", cmd)){
    Serial.println("{\"ok\":false,\"err\":\"missing cmd\"}");
    return;
  }
  if(cmd=="ping"){
    Serial.printf("{\"ok\":true,\"proto\":\"anubis-serial-v1\",\"app\":\"nexus-go\",\"board\":\"%s\",\"role\":\"%s\"}\n",boardName,roleName(slaveRole));
  } else if(cmd=="state" || cmd=="status"){
    emitJsonStatus();
  } else if(cmd=="mode"){
    String m;
    if(!initialized || !jsonExtractStr(line, "mode", m)){ Serial.println("{\"ok\":false,\"err\":\"invalid mode\"}"); return; }
    if(m=="mt"){ adaptive=false; alternate=false; ready=tune(0); if(ready)saveMode(0); }
    else if(m=="mc"){ adaptive=false; alternate=false; ready=tune(1); if(ready)saveMode(1); }
    else if(m=="lw" || m=="lorawan"){ adaptive=false; alternate=false; ready=tune(2); if(ready)saveMode(3); }
    else if(m=="alt"){ adaptive=false; alternate=true; ready=tune(active>1?0:active); if(ready)saveMode(2); }
    else if(m=="cad"){
      if(apOn){server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);apOn=false;}
      alternate=false;adaptive=true;scans=hits=misses=timeouts=errors=recoveries=0;consecutiveRecovery=0;lockHeaders=lockPreambles=0;count[0]=count[1]=count[2]=0;home();
    } else { Serial.println("{\"ok\":false,\"err\":\"modes: mt|mc|lw|alt|cad\"}"); return; }
    emitJsonStatus();
  } else if(cmd=="role"){
    String r;
    if(!jsonExtractStr(line, "role", r)){ Serial.println("{\"ok\":false,\"err\":\"missing role\"}"); return; }
    if(r=="standalone") applySlaveRole(0);
    else if(r=="slave_mt") applySlaveRole(1);
    else if(r=="slave_mc") applySlaveRole(2);
    else if(r=="slave_lw") applySlaveRole(3);
    else { Serial.println("{\"ok\":false,\"err\":\"roles: standalone|slave_mt|slave_mc|slave_lw\"}"); return; }
    emitJsonStatus();
  } else if(cmd=="json"){
    bool on=false;
    saveJsonStream(jsonExtractBool(line, "on", on) ? on : !jsonStream);
    Serial.printf("{\"ok\":true,\"json_stream\":%s}\n",jsonStream?"true":"false");
  } else if(cmd=="portal"){
    bool on=false;
    if(jsonExtractBool(line, "on", on) && on){ if(adaptive)Serial.println("{\"ok\":false,\"err\":\"exit cad first\"}"); else { startPortal(); Serial.println("{\"ok\":true,\"portal\":true}"); } }
    else { if(apOn){server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);apOn=false;} Serial.println("{\"ok\":true,\"portal\":false}"); }
  } else if(cmd=="reset"){
    adaptive=false;alternate=false;ready=false;irq=false;consecutiveRecovery=0;
    int16_t st=radio.begin(906.875,250,11,5,0x2B,10,16,1.8);
    initialized=st==0;
    if(initialized){radio.setPacketReceivedAction(onPacket);ready=tune(slaveRole==2?1:(slaveRole==3?2:0));}
    Serial.printf("{\"ok\":%s,\"begin\":%d}\n",initialized?"true":"false",st);
  } else {
    Serial.println("{\"ok\":false,\"err\":\"unknown cmd\"}");
  }
}

void setup(){
  Serial.begin(115200); delay(1500);
  Serial.printf("NEXUS GO 0.2.4-dev / RX ONLY / %s\n",boardName);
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
  slaveRole=prefs.getUChar("rxrole",0);
  jsonStream=prefs.getBool("rxjson",slaveRole!=0);
  uint8_t mode=prefs.getUChar("rxmode",0);
  if(slaveRole==1){ alternate=false; ready=tune(0); }
  else if(slaveRole==2){ alternate=false; ready=tune(1); }
  else if(slaveRole==3){ alternate=false; ready=tune(2); }
  else {
    alternate=mode==2;
    ready=tune(mode==1?1:(mode==3?2:0));
  }
  Serial.println("Serial: m=MT, c=MC, l=LoRaWAN RX, a=alternate, d=CAD, s=stats, j=JSON RX toggle, r=reset, w=AP, x=AP off | JSON API: {\"cmd\":\"state|mode|role|ping\"}");
}
static String jsonBuf;
static bool inJsonLine=false;
void loop(){
  if(apOn)server.handleClient();
  while(Serial.available()){
    char c=Serial.read();
    if(inJsonLine){
      if(c=='\r'||c=='\n'){
        inJsonLine=false;
        if(jsonBuf.length()>0){ handleJsonCommand(jsonBuf); jsonBuf=""; }
      } else if(jsonBuf.length()<240){
        jsonBuf+=c;
      }
      continue;
    }
    if(c=='{'){ inJsonLine=true; jsonBuf="{"; continue; }
    if(c=='s')stats();
    if(c=='j'){saveJsonStream(!jsonStream);Serial.printf("{\"ok\":true,\"json_stream\":%s}\n",jsonStream?"true":"false");}
    if(c=='r'){adaptive=false;alternate=false;ready=false;irq=false;consecutiveRecovery=0;int16_t st=radio.begin(906.875,250,11,5,0x2B,10,16,1.8);Serial.printf("RESET SX1262 begin=%d\n",st);initialized=st==0;if(initialized){radio.setPacketReceivedAction(onPacket);ready=tune(0);}}
    if(c=='w'){if(adaptive)Serial.println("Exit CAD with m/c/l/a before Wi-Fi");else startPortal();}
    if(initialized&&c=='d'){if(apOn){server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);apOn=false;}alternate=false;adaptive=true;scans=hits=misses=timeouts=errors=recoveries=0;consecutiveRecovery=0;lockHeaders=lockPreambles=0;count[0]=count[1]=count[2]=0;home();Serial.println("ADAPTIVE CAD RX ONLY / MC home / MT peek");}
    if(c=='x'&&apOn){server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);apOn=false;}
    if(initialized&&(c=='m'||c=='c'||c=='l')){adaptive=false;alternate=false;unsigned idx=c=='c'?1:(c=='l'?2:0);ready=tune(idx);if(ready)saveMode(c=='l'?3:(c=='c'?1:0));}
    if(initialized&&c=='a'){adaptive=false;alternate=true;ready=tune(active>1?0:active);if(ready)saveMode(2);}
  }
  if(adaptive){adaptiveTick();delay(1);return;}
  if(!ready){delay(10);return;}
  if(irq){
    irq=false;
    packet();
    int16_t rxSt=radio.startReceive();
    ready=rxSt==0;
    if(!ready){++errors;Serial.printf("RX restart failed status=%d\n",rxSt);}
    since=millis();
  }
  // Slow alternation is a bring-up test, NOT the adaptive CAD scheduler.
  if(ready&&alternate&&millis()-since>=2000)ready=tune(1-(active%2));
  delay(1);
}
