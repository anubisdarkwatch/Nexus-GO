#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Nexus GO Phone Web Companion (Wi-Fi AP on http://192.168.4.1)
// Works 100% off-grid on iOS & Android with zero app install while LoRa EDF CAD stays live.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#if !defined(NEXUS_BOARD_P45)
  #include <esp_wifi.h>
#endif

namespace nexus::phone {

struct CompanionCallbacks {
  // Fill JSON response for /api/state (messages, nodes, radio/channel status)
  void (*buildStateJson)(String& out) = nullptr;
  // Send broadcast message: target 0=MT, 1=MC, 2=BOTH
  bool (*onSend)(uint8_t target, const char* text) = nullptr;
  // Send encrypted DM to peer (net 0=MT PKI, 1=MC E2E)
  bool (*onSendDm)(uint8_t net, uint32_t peerId, const char* text) = nullptr;
  // Broadcast dual MT NodeInfo (X25519) + MC Signed Advert (Ed25519)
  void (*onAnnounce)() = nullptr;
  // Apply quick settings (callsign, mtPresetIdx, relayEnabled, mtChName, mcChName)
  bool (*onConfig)(const char* callsign, int mtPreset, int relay, const char* mtCh, const char* mcCh) = nullptr;
};

struct CompanionState {
  bool active = false;
  char ssid[32] = {0};
  char pass[20] = "darkwatch";
  char ip[24]   = "192.168.4.1";
  uint8_t clients = 0;
};

static CompanionState g_phone;
static WebServer* g_phoneSrv = nullptr;
static CompanionCallbacks g_phoneCb;

static const char PHONE_UI_HTML[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>Nexus GO Companion</title>
<style>
:root{--bg:#090b10;--card:#121622;--card2:#191f30;--line:#273046;--txt:#eef2ff;--mut:#8d99b8;--red:#ff2846;--mt:#18e08c;--mc:#30b8ff;--gold:#ffc038}
*{box-sizing:border-box;margin:0;padding:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
body{background:var(--bg);color:var(--txt);max-width:540px;margin:0 auto;padding:10px 10px 84px}
header{display:flex;justify-content:space-between;align-items:center;padding:8px 10px;background:linear-gradient(135deg,#2a0812,#0e1220);border:1px solid #591b2b;border-radius:12px;margin-bottom:10px}
.brand{font-weight:800;font-size:1.05rem;letter-spacing:.04em}.brand b{color:var(--red)}.brand span{color:var(--mc)}
.pill{font-size:.72rem;padding:3px 8px;border-radius:99px;border:1px solid var(--line);background:var(--card2);color:var(--mut)}
.pill.ok{border-color:var(--mt);color:var(--mt)}
.stats{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:10px}
.stat{background:var(--card);border:1px solid var(--line);border-radius:10px;padding:7px 9px}
.stat small{display:block;font-size:.68rem;color:var(--mut);text-transform:uppercase}.stat strong{font-size:.95rem}
.tabs{display:grid;grid-template-columns:repeat(3,1fr);gap:6px;margin-bottom:10px}
.tabs button{padding:9px;border-radius:10px;border:1px solid var(--line);background:var(--card);color:var(--mut);font-weight:700;font-size:.84rem}
.tabs button.on{background:#2d0e1a;border-color:var(--red);color:#fff}
.filters{display:flex;gap:6px;margin-bottom:8px;flex-wrap:wrap}
.filters button{flex:1;padding:6px 8px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--mut);font-size:.76rem;font-weight:700}
.filters button.on{background:var(--card2);border-color:var(--mc);color:#fff}
.card{background:var(--card);border:1px solid var(--line);border-radius:11px;padding:10px 11px;margin-bottom:8px}
.card.mt{border-left:3px solid var(--mt)}.card.mc{border-left:3px solid var(--mc)}.card.dm{border-left:3px solid var(--gold)}
.meta{display:flex;justify-content:space-between;font-size:.74rem;color:var(--mut);margin-bottom:4px;gap:6px}
.meta b{color:var(--txt)}.body{font-size:.93rem;line-height:1.38;word-break:break-word}
.tag{font-size:.68rem;padding:1px 6px;border-radius:6px;font-weight:700}
.tag.mt{background:#092a1c;color:var(--mt)}.tag.mc{background:#0b223d;color:var(--mc)}.tag.dm{background:#332407;color:var(--gold)}
.composer{position:fixed;left:0;right:0;bottom:0;background:#0d1018ee;backdrop-filter:blur(8px);border-top:1px solid var(--line);padding:8px 10px}
.composer .in{max-width:540px;margin:0 auto}
.row{display:flex;gap:6px;margin-bottom:6px;align-items:center}
select,input{background:var(--card2);color:var(--txt);border:1px solid var(--line);border-radius:9px;padding:9px 10px;font-size:.9rem}
input{flex:1;min-width:0}
button.btn{background:linear-gradient(110deg,#d81c36,#ff3650);color:#fff;border:none;border-radius:9px;padding:9px 14px;font-weight:700;font-size:.86rem}
button.sec{background:var(--card2);color:var(--mc);border:1px solid var(--mc);border-radius:9px;padding:7px 11px;font-weight:700;font-size:.78rem}
.node{display:flex;justify-content:space-between;align-items:center;gap:8px}
.cfg label{display:block;font-size:.76rem;color:var(--mut);margin:8px 0 4px}
.cfg input,.cfg select{width:100%}
.toast{position:fixed;top:12px;left:50%;transform:translateX(-50%);background:#1d2538;border:1px solid var(--gold);color:var(--gold);padding:7px 14px;border-radius:99px;font-size:.8rem;font-weight:700;display:none;z-index:9}
.hide{display:none!important}
</style></head><body>
<div id="toast" class="toast"></div>
<header>
  <div><div class="brand"><b>NEXUS</b> <span>GO</span></div><div id="sub" style="font-size:.72rem;color:var(--mut)">Connecting...</div></div>
  <div id="bat" class="pill ok">LIVE</div>
</header>
<div class="stats">
  <div class="stat"><small>Meshtastic</small><strong id="sMt" style="color:var(--mt)">--</strong></div>
  <div class="stat"><small>MeshCore</small><strong id="sMc" style="color:var(--mc)">--</strong></div>
  <div class="stat"><small>EDF Scans</small><strong id="sSc">--</strong></div>
</div>
<div class="tabs">
  <button id="tChat" class="on" onclick="setTab(0)">Inbox</button>
  <button id="tNodes" onclick="setTab(1)">Nodes / DM</button>
  <button id="tCfg" onclick="setTab(2)">Settings</button>
</div>
<div id="vChat">
  <div class="filters">
    <button id="fAll" class="on" onclick="setFilt('all')">ALL</button>
    <button id="fMt" onclick="setFilt('mt')">MT</button>
    <button id="fMc" onclick="setFilt('mc')">MC</button>
    <button id="fDm" onclick="setFilt('dm')">DM</button>
  </div>
  <div id="msgs"></div>
</div>
<div id="vNodes" class="hide">
  <div class="row" style="justify-content:space-between;margin-bottom:8px">
    <span id="nCnt" style="font-size:.82rem;color:var(--mut)">0 nodes heard</span>
    <button class="sec" onclick="doAnnounce()">Announce PKI Keys</button>
  </div>
  <div id="nodes"></div>
</div>
<div id="vCfg" class="hide cfg card">
  <label>Device Callsign</label><input id="cName" maxlength="16">
  <label>Meshtastic Preset</label>
  <select id="cPre"><option value="0">LongFast (2.7)</option><option value="8">LongTurbo (2.8)</option><option value="7">LongModerate</option><option value="4">MediumFast</option><option value="6">ShortFast</option><option value="9">ShortTurbo</option></select>
  <label>Auto-Relay (MT &lt;-&gt; MC)</label>
  <select id="cRel"><option value="0">Paused</option><option value="1">LIVE Bridge</option></select>
  <label>Active MT Channel Name</label><input id="cMtCh" maxlength="12">
  <label>Active MC Channel Name</label><input id="cMcCh" maxlength="18">
  <div style="margin-top:12px"><button class="btn" style="width:100%" onclick="saveCfg()">Save Settings</button></div>
</div>
<div class="composer"><div class="in">
  <div class="row">
    <select id="tgt" style="max-width:132px"><option value="0">MT</option><option value="1">MC</option><option value="2">BOTH</option></select>
    <input id="txt" placeholder="Type message..." maxlength="120" onkeydown="if(event.key==='Enter')sendMsg()">
    <button class="btn" onclick="sendMsg()">Send</button>
  </div>
</div></div>
<script>
let S=null,tab=0,filt='all',dmPeer=null,cfgInit=false;
const $=id=>document.getElementById(id);
const esc=s=>String(s||'').replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));
function toast(m){const t=$('toast');t.textContent=m;t.style.display='block';clearTimeout(t._t);t._t=setTimeout(()=>t.style.display='none',2400)}
function setTab(n){tab=n;$('vChat').classList.toggle('hide',n!==0);$('vNodes').classList.toggle('hide',n!==1);$('vCfg').classList.toggle('hide',n!==2);
  $('tChat').classList.toggle('on',n===0);$('tNodes').classList.toggle('on',n===1);$('tCfg').classList.toggle('on',n===2);}
function setFilt(f){filt=f;['All','Mt','Mc','Dm'].forEach(k=>$('f'+k).classList.toggle('on',k.toLowerCase()===f));render();}
function pickDm(net,id,name){dmPeer={net,id,name};let sel=$('tgt');let opt=$('dmOpt');
  if(!opt){opt=document.createElement('option');opt.id='dmOpt';opt.value='dm';sel.appendChild(opt);}
  opt.textContent='DM:'+name.slice(0,10);sel.value='dm';setTab(0);$('txt').focus();toast('Encrypted DM -> '+name);}
function render(){
  if(!S)return;
  $('sub').textContent=S.board+' · '+S.callsign+' · '+S.region+' · '+S.fw;
  $('bat').textContent=(S.bat>0?S.bat.toFixed(2)+'V · ':'')+(S.radio?'READY':'NO RADIO');
  $('sMt').textContent=S.mtPreset+' ('+S.mtRx+')';
  $('sMc').textContent=S.mcCh+' ('+S.mcRx+')';
  $('sSc').textContent=S.scans;
  if(!cfgInit){cfgInit=true;$('cName').value=S.callsign;$('cPre').value=String(S.mtPresetIdx);$('cRel').value=S.relay?'1':'0';$('cMtCh').value=S.mtCh;$('cMcCh').value=S.mcCh;}
  const list=(S.msgs||[]).filter(m=>{
    if(filt==='mt')return m.net===0;
    if(filt==='mc')return m.net===1;
    if(filt==='dm')return m.ch==='DM';
    return true;
  });
  $('msgs').innerHTML=list.length?list.map(m=>{
    const cls=m.ch==='DM'?'dm':(m.net===0?'mt':'mc');
    const tag=m.ch==='DM'?'DM':(m.net===0?'MT':'MC');
    return `<div class="card ${cls}"><div class="meta"><span><span class="tag ${cls}">${tag}:${esc(m.ch)}</span> <b>${esc(m.from)}</b>${m.tx?' (TX)':''}</span><span>${m.rssi}dBm ${esc(m.route||'')}</span></div><div class="body">${esc(m.text)}</div></div>`;
  }).join(''):'<div class="card" style="text-align:center;color:var(--mut)">No messages yet</div>';
  const nd=S.nodes||[];$('nCnt').textContent=nd.length+' nodes heard';
  $('nodes').innerHTML=nd.length?nd.map(n=>`<div class="card ${n.net===0?'mt':'mc'} node"><div><div style="font-weight:700">${esc(n.name)} <span class="tag ${n.net===0?'mt':'mc'}">${n.net===0?'MT':'MC'}</span></div><div style="font-size:.74rem;color:var(--mut)">${n.rssi}dBm · SNR ${n.snr} · ${n.hops}h ${n.pki?'· PKI OK':''}</div></div>${n.pki?`<button class="sec" onclick="pickDm(${n.net},${n.id},'${esc(n.name).replace(/'/g,"")}')">DM</button>`:'<span class="pill">No key</span>'}</div>`).join(''):'<div class="card" style="text-align:center;color:var(--mut)">Listening for NodeInfo / Adverts...</div>';
}
async function poll(){try{const r=await fetch('/api/state');S=await r.json();render();}catch{}}
async function sendMsg(){const txt=$('txt').value.trim();if(!txt)return;const t=$('tgt').value;
  const p=new URLSearchParams({text:txt});
  let url='/api/send';
  if(t==='dm'&&dmPeer){url='/api/dm';p.set('net',dmPeer.net);p.set('id',dmPeer.id);}else p.set('tgt',t);
  const r=await fetch(url,{method:'POST',body:p});const j=await r.json();
  if(j.ok){$('txt').value='';toast(t==='dm'?'Encrypted DM sent!':'Sent!');poll();}else toast(j.err||'TX failed');}
async function doAnnounce(){await fetch('/api/announce',{method:'POST'});toast('Announced MT + MC keys!');}
async function saveCfg(){const p=new URLSearchParams({callsign:$('cName').value,mtPreset:$('cPre').value,relay:$('cRel').value,mtCh:$('cMtCh').value,mcCh:$('cMcCh').value});
  const r=await fetch('/api/config',{method:'POST',body:p});const j=await r.json();
  if(j.ok){toast('Settings saved!');poll();}else toast('Save failed');}
poll();setInterval(poll,2500);
</script></body></html>)HTML";

inline void stopPhoneCompanion() {
  if (g_phoneSrv) {
    g_phoneSrv->stop();
    delete g_phoneSrv;
    g_phoneSrv = nullptr;
  }
  if (g_phone.active) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
#if !defined(NEXUS_BOARD_P45)
    esp_wifi_stop();
    esp_wifi_deinit();
#endif
    g_phone.active = false;
    g_phone.clients = 0;
  }
}

inline bool startPhoneCompanion(const char* apSuffix, const CompanionCallbacks& cb) {
  stopPhoneCompanion();
  g_phoneCb = cb;
  snprintf(g_phone.ssid, sizeof(g_phone.ssid), "Nexus-Phone-%s", (apSuffix && *apSuffix) ? apSuffix : "GO");

  WiFi.mode(WIFI_AP);
  delay(80);
  if (!WiFi.softAP(g_phone.ssid, g_phone.pass)) {
    WiFi.mode(WIFI_OFF);
    return false;
  }
  delay(80);
  IPAddress ip = WiFi.softAPIP();
  snprintf(g_phone.ip, sizeof(g_phone.ip), "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);

  g_phoneSrv = new WebServer(80);
  g_phoneSrv->on("/", HTTP_GET, []() {
    g_phoneSrv->send_P(200, "text/html", PHONE_UI_HTML);
  });
  g_phoneSrv->on("/api/state", HTTP_GET, []() {
    String json;
    json.reserve(2400);
    if (g_phoneCb.buildStateJson) g_phoneCb.buildStateJson(json);
    else json = "{}";
    g_phoneSrv->send(200, "application/json", json);
  });
  g_phoneSrv->on("/api/send", HTTP_POST, []() {
    uint8_t tgt = uint8_t(constrain(g_phoneSrv->arg("tgt").toInt(), 0, 2));
    String text = g_phoneSrv->arg("text");
    text.trim();
    bool ok = (text.length() > 0 && g_phoneCb.onSend) ? g_phoneCb.onSend(tgt, text.c_str()) : false;
    g_phoneSrv->send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"TX error\"}");
  });
  g_phoneSrv->on("/api/dm", HTTP_POST, []() {
    uint8_t net = uint8_t(g_phoneSrv->arg("net").toInt() == 1 ? 1 : 0);
    uint32_t id = strtoul(g_phoneSrv->arg("id").c_str(), nullptr, 10);
    String text = g_phoneSrv->arg("text");
    text.trim();
    bool ok = (text.length() > 0 && g_phoneCb.onSendDm) ? g_phoneCb.onSendDm(net, id, text.c_str()) : false;
    g_phoneSrv->send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":\"DM failed\"}");
  });
  g_phoneSrv->on("/api/announce", HTTP_POST, []() {
    if (g_phoneCb.onAnnounce) g_phoneCb.onAnnounce();
    g_phoneSrv->send(200, "application/json", "{\"ok\":true}");
  });
  g_phoneSrv->on("/api/config", HTTP_POST, []() {
    String cs = g_phoneSrv->arg("callsign");
    int pre   = g_phoneSrv->hasArg("mtPreset") ? g_phoneSrv->arg("mtPreset").toInt() : -1;
    int rel   = g_phoneSrv->hasArg("relay")    ? g_phoneSrv->arg("relay").toInt()    : -1;
    String mt = g_phoneSrv->arg("mtCh");
    String mc = g_phoneSrv->arg("mcCh");
    bool ok = g_phoneCb.onConfig ? g_phoneCb.onConfig(cs.c_str(), pre, rel, mt.c_str(), mc.c_str()) : false;
    g_phoneSrv->send(200, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
  });
  g_phoneSrv->onNotFound([]() {
    g_phoneSrv->sendHeader("Location", String("http://") + g_phone.ip + "/", true);
    g_phoneSrv->send(302, "text/plain", "");
  });
  g_phoneSrv->begin();
  g_phone.active = true;
  g_phone.clients = 0;
  return true;
}

inline void servicePhoneCompanion() {
  if (!g_phone.active || !g_phoneSrv) return;
  g_phoneSrv->handleClient();
  g_phone.clients = uint8_t(WiFi.softAPgetStationNum());
}

} // namespace nexus::phone
