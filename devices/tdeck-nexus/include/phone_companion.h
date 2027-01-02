#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// Nexus GO Full Handheld Mirror Web Companion (Wi-Fi AP on http://192.168.4.1)
// Mirrors HOME, SEND/DM, MSG, LOG, and all 3 SET pages (Channels, PSKs, Region, Display, Wi-Fi, Power)
// 100% off-grid on iOS & Android with zero app install while LoRa EDF CAD stays live.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#if !defined(NEXUS_BOARD_P45)
  #include <esp_wifi.h>
#endif

namespace nexus::phone {

struct CompanionCallbacks {
  void (*buildStateJson)(String& out) = nullptr;
  bool (*onSend)(uint8_t target, const char* text) = nullptr;
  bool (*onSendDm)(uint8_t net, uint32_t peerId, const char* text) = nullptr;
  bool (*onConfig)(WebServer& srv, String& errOut) = nullptr;
  bool (*onAction)(const char* action, String& msgOut) = nullptr;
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
<title>NEXUS GO · Web Console</title>
<style>
:root{--bg:#080a10;--card:#111522;--card2:#181f32;--line:#26314a;--txt:#eef3ff;--mut:#8d9ab8;--red:#ff2949;--mt:#18e68c;--mc:#34b8ff;--gold:#ffc23d}
*{box-sizing:border-box;margin:0;padding:0;font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif}
body{background:var(--bg);color:var(--txt);max-width:560px;margin:0 auto;padding:8px 8px 74px}
.hdr{background:linear-gradient(135deg,#2d0713,#0d1222);border:1px solid #631c30;border-radius:12px;padding:8px 10px;margin-bottom:8px}
.htop{display:flex;justify-content:space-between;align-items:center;gap:6px}
.brand{font-weight:900;font-size:1.05rem;letter-spacing:.05em}.brand b{color:var(--red)}.brand span{color:var(--mc)}
.hsub{display:flex;justify-content:space-between;font-size:.7rem;color:var(--mut);margin-top:4px;border-top:1px solid #2b1d2a;padding-top:4px}
.pill{font-size:.69rem;padding:3px 8px;border-radius:99px;border:1px solid var(--line);background:var(--card2);color:var(--mut);font-weight:700;cursor:pointer}
.pill.live{border-color:var(--mt);color:var(--mt);background:#08261a}.pill.off{border-color:var(--red);color:#ff7b90;background:#2b0d17}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-bottom:8px}
.netbox{background:var(--card);border-radius:12px;padding:10px;cursor:pointer;transition:.12s}
.netbox.mt{border:1.5px solid var(--mt);box-shadow:0 0 12px #18e68c22}
.netbox.mc{border:1.5px solid var(--mc);box-shadow:0 0 12px #34b8ff22}
.netbox h3{font-size:.9rem;margin-bottom:4px;display:flex;justify-content:space-between}
.netbox.mt h3{color:var(--mt)}.netbox.mc h3{color:var(--mc)}
.bignum{font-size:1.55rem;font-weight:900;line-height:1.1}
.netmeta{font-size:.7rem;color:var(--mut);margin-top:3px;line-height:1.35}
.rfrow{display:flex;justify-content:space-between;margin-top:6px;padding-top:5px;border-top:1px solid var(--line);font-size:.74rem;font-weight:700}
.edf{display:grid;grid-template-columns:repeat(4,1fr);gap:6px;margin-bottom:8px}
.edf div{background:var(--card);border:1px solid var(--line);border-radius:9px;padding:6px;text-align:center}
.edf small{display:block;font-size:.63rem;color:var(--mut)}.edf strong{font-size:.9rem}
.card{background:var(--card);border:1px solid var(--line);border-radius:11px;padding:9px 10px;margin-bottom:7px}
.card.mt{border-left:3px solid var(--mt)}.card.mc{border-left:3px solid var(--mc)}.card.dm{border-left:3px solid var(--gold)}
.meta{display:flex;justify-content:space-between;font-size:.72rem;color:var(--mut);margin-bottom:3px;gap:6px}
.meta b{color:var(--txt)}.body{font-size:.92rem;line-height:1.35;word-break:break-word}
.tag{font-size:.66rem;padding:1px 6px;border-radius:5px;font-weight:800}
.tag.mt{background:#092a1c;color:var(--mt)}.tag.mc{background:#0a223e;color:var(--mc)}.tag.dm{background:#332306;color:var(--gold)}
.subtabs{display:flex;gap:5px;margin-bottom:8px}
.subtabs button{flex:1;padding:7px 6px;border-radius:8px;border:1px solid var(--line);background:var(--card);color:var(--mut);font-size:.74rem;font-weight:700;cursor:pointer}
.subtabs button.on{background:#2a101c;border-color:var(--red);color:#fff}
.row{display:flex;gap:6px;align-items:center;margin-bottom:7px}
select,input,textarea{background:var(--card2);color:var(--txt);border:1px solid var(--line);border-radius:9px;padding:8px 10px;font-size:.88rem;width:100%}
textarea{resize:none;min-height:66px}
button.btn{background:linear-gradient(110deg,#d81c36,#ff3650);color:#fff;border:none;border-radius:9px;padding:9px 13px;font-weight:800;font-size:.84rem;cursor:pointer}
button.sec{background:var(--card2);color:var(--mc);border:1px solid var(--mc);border-radius:8px;padding:6px 10px;font-weight:700;font-size:.76rem;cursor:pointer}
button.warn{background:#2e1018;color:#ff6b81;border:1px solid var(--red);border-radius:8px;padding:8px 12px;font-weight:800;font-size:.8rem;cursor:pointer}
label{display:block;font-size:.73rem;color:var(--mut);margin:7px 0 3px;font-weight:600}
.slot{display:flex;justify-content:space-between;align-items:center;padding:7px 9px;border-radius:8px;border:1px solid var(--line);background:var(--card2);margin-bottom:5px;font-size:.82rem;cursor:pointer}
.slot.on{border-color:var(--gold);background:#251e0f}
.logline{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:.74rem;padding:5px 7px;border-bottom:1px solid #1b2236;display:flex;justify-content:space-between;gap:6px}
.nav{position:fixed;left:0;right:0;bottom:0;background:#0b0e17f2;backdrop-filter:blur(8px);border-top:1px solid var(--line);padding:6px}
.nav .in{max-width:560px;margin:0 auto;display:grid;grid-template-columns:repeat(5,1fr);gap:5px}
.nav button{padding:9px 4px;border-radius:9px;border:1px solid var(--line);background:var(--card);color:var(--mut);font-weight:800;font-size:.74rem;cursor:pointer}
.nav button.on{background:#310d1b;border-color:var(--red);color:#fff}
.toast{position:fixed;top:10px;left:50%;transform:translateX(-50%);background:#1a2236;border:1px solid var(--gold);color:var(--gold);padding:7px 14px;border-radius:99px;font-size:.78rem;font-weight:700;display:none;z-index:20}
.hide{display:none!important}
</style></head><body>
<div id="toast" class="toast"></div>
<div class="hdr">
  <div class="htop">
    <div><div class="brand"><b>NEXUS</b> <span>GO</span></div><div id="hBoard" style="font-size:.69rem;color:var(--mut)">Connecting...</div></div>
    <div style="display:flex;gap:5px;align-items:center">
      <button id="hRel" class="pill off" onclick="act('toggle_relay')">RELAY OFF</button>
      <span id="hBat" class="pill live">--V</span>
    </div>
  </div>
  <div class="hsub"><span id="hReg">--</span><span id="hMode">EDF CAD</span><span id="hCall">--</span><span id="hRad" style="color:var(--mt)">READY</span></div>
</div>

<!-- 0: HOME (Mirrors X2 Home Screen) -->
<div id="scr0">
  <div class="grid2">
    <div class="netbox mt" onclick="openMsg('mt')">
      <h3><span>Meshtastic</span><span id="mMtCnt" class="bignum">0</span></h3>
      <div class="netmeta" id="mMtMeta">CH0 · --</div>
      <div class="rfrow"><span id="mMtRssi">-- dBm</span><span id="mMtSnr">-- dB</span></div>
    </div>
    <div class="netbox mc" onclick="openMsg('mc')">
      <h3><span>MeshCore</span><span id="mMcCnt" class="bignum">0</span></h3>
      <div class="netmeta" id="mMcMeta">CH0 · --</div>
      <div class="rfrow"><span id="mMcRssi">-- dBm</span><span id="mMcSnr">-- dB</span></div>
    </div>
  </div>
  <div class="edf">
    <div><small>EDF SCANS</small><strong id="eSc" style="color:var(--mc)">0</strong></div>
    <div><small>HITS</small><strong id="eHi" style="color:var(--mt)">0</strong></div>
    <div><small>FALSE</small><strong id="eFa" style="color:var(--gold)">0</strong></div>
    <div><small>ERRORS</small><strong id="eEr" style="color:var(--red)">0</strong></div>
  </div>
  <div class="card" style="display:flex;justify-content:space-between;align-items:center;gap:6px">
    <span style="font-size:.78rem;color:var(--mut)">Tap green MT or blue MC box to filter messages</span>
    <button class="sec" onclick="act('announce')">Announce</button>
  </div>
</div>

<!-- 1: SEND + NODES/DM -->
<div id="scr1" class="hide">
  <div class="card">
    <div class="row">
      <select id="sTgt" style="max-width:165px"><option value="0">Meshtastic</option><option value="1">MeshCore</option><option value="2">BOTH (MT+MC)</option></select>
      <button class="sec" onclick="act('announce')">Announce PKI</button>
    </div>
    <textarea id="sTxt" placeholder="Type message or encrypted DM..." maxlength="120"></textarea>
    <div style="margin-top:7px"><button class="btn" style="width:100%" onclick="sendMsg('sTgt','sTxt')">Transmit</button></div>
  </div>
  <div style="font-size:.76rem;color:var(--mut);margin:8px 2px 6px;display:flex;justify-content:space-between">
    <span id="nCnt">0 nodes heard</span><span>Tap DM for E2E encrypted direct message</span>
  </div>
  <div id="nodes"></div>
</div>

<!-- 2: MSG (Inbox) -->
<div id="scr2" class="hide">
  <div class="subtabs">
    <button id="fAll" class="on" onclick="setFilt('all')">ALL</button>
    <button id="fMt" onclick="setFilt('mt')">MT</button>
    <button id="fMc" onclick="setFilt('mc')">MC</button>
    <button id="fDm" onclick="setFilt('dm')">DM</button>
  </div>
  <div class="row">
    <select id="qTgt" style="max-width:110px"><option value="0">MT</option><option value="1">MC</option><option value="2">BOTH</option></select>
    <input id="qTxt" placeholder="Quick reply..." maxlength="120" onkeydown="if(event.key==='Enter')sendMsg('qTgt','qTxt')">
    <button class="btn" onclick="sendMsg('qTgt','qTxt')">Send</button>
  </div>
  <div id="msgs"></div>
</div>

<!-- 3: LOG -->
<div id="scr3" class="hide">
  <div class="card" style="padding:4px 6px">
    <div style="display:flex;justify-content:space-between;align-items:center;padding:4px 4px 6px;border-bottom:1px solid var(--line)">
      <span style="font-size:.78rem;color:var(--gold);font-weight:700">Live Radio &amp; Bridge Log</span>
      <button class="sec" onclick="act('clear_log')">Clear</button>
    </div>
    <div id="logs"></div>
  </div>
</div>

<!-- 4: SET (Full 3-Page Settings Mirror) -->
<div id="scr4" class="hide">
  <div class="subtabs">
    <button id="sp0" class="on" onclick="setSp(0)">1/3 Mesh</button>
    <button id="sp1" onclick="setSp(1)">2/3 Display/Wi-Fi</button>
    <button id="sp2" onclick="setSp(2)">3/3 Region/Power</button>
  </div>

  <!-- SET 1/3 -->
  <div id="set0" class="card">
    <label>Device Name / Callsign</label><input id="cName" maxlength="16">
    <div class="grid2" style="margin-top:6px">
      <div><label>Radio Mode</label><select id="cMode"><option value="0">EDF CAD (MT+MC)</option><option value="1">MT Fixed</option><option value="2">MC Fixed</option></select></div>
      <div><label>Auto-Relay</label><select id="cRel"><option value="0">PAUSED</option><option value="1">LIVE (MT&lt;-&gt;MC)</option></select></div>
    </div>
    <label>Meshtastic Modem Preset</label>
    <select id="cPre"><option value="0">LongFast (2.7)</option><option value="8">LongTurbo (2.8)</option><option value="7">LongModerate</option><option value="4">MediumFast</option><option value="6">ShortFast</option><option value="9">ShortTurbo</option></select>

    <label style="color:var(--mt);margin-top:10px">Meshtastic Channels (Tap slot to select/edit)</label>
    <div id="mtSlots"></div>
    <div class="grid2">
      <div><label>MT Slot Name</label><input id="cMtNm" maxlength="12"></div>
      <div><label>MT Simple PSK</label><select id="cMtPsk"><option value="1">K1 (AQ== Default)</option><option value="2">K2</option><option value="3">K3</option><option value="4">K4</option><option value="0">Custom Hex/B64</option></select></div>
    </div>
    <label>Optional Custom MT Key (Base64 or 32/64-char Hex)</label>
    <input id="cMtKey" placeholder="Leave blank to keep current key" maxlength="64">

    <label style="color:var(--mc);margin-top:10px">MeshCore Channels (Tap slot to select/edit)</label>
    <div id="mcSlots"></div>
    <div class="grid2">
      <div><label>MC Slot Name</label><input id="cMcNm" maxlength="18"></div>
      <div><label>MC Path Hash Size</label><select id="cMcPath"><option value="1">1-Byte (Standard)</option><option value="2">2-Byte (v1.14+)</option><option value="3">3-Byte (v1.14+)</option></select></div>
    </div>
    <div style="margin-top:10px"><button class="btn" style="width:100%" onclick="saveSet(0)">Save Mesh &amp; Channels</button></div>
  </div>

  <!-- SET 2/3 -->
  <div id="set1" class="card hide">
    <div class="grid2">
      <div><label>TX Power</label><select id="cPwr"><option value="10">10 dBm</option><option value="17">17 dBm</option><option value="22">22 dBm</option></select></div>
      <div><label>Brightness</label><select id="cBrt"><option value="0">25% (Lv1)</option><option value="1">50% (Lv2)</option><option value="2">75% (Lv3)</option><option value="3">100% (Lv4)</option></select></div>
    </div>
    <div class="grid2">
      <div><label>Screen Timeout</label><select id="cTo"><option value="0">Always On</option><option value="1">30 sec</option><option value="2">60 sec</option><option value="3">90 sec</option></select></div>
      <div><label>Auto-Update Check</label><select id="cUpd"><option value="0">Off</option><option value="1">On Boot</option><option value="2">Every 6h</option><option value="3">Every 24h</option></select></div>
    </div>
    <label style="color:var(--gold);margin-top:10px">Saved Wi-Fi for Cloud OTA Updates</label>
    <label>Wi-Fi SSID</label><input id="cSsid" maxlength="32" placeholder="Home Wi-Fi name">
    <label>Wi-Fi Password</label><input id="cPass" type="password" maxlength="63" placeholder="Leave blank to keep saved password">
    <div style="margin-top:10px"><button class="btn" style="width:100%" onclick="saveSet(1)">Save Display &amp; Wi-Fi</button></div>
  </div>

  <!-- SET 3/3 -->
  <div id="set2" class="card hide">
    <label>LoRa Region</label><select id="cReg"></select>
    <div style="margin-top:8px"><button class="btn" style="width:100%" onclick="saveSet(2)">Apply LoRa Region</button></div>
    <label style="color:var(--mc);margin-top:12px">Device Controls &amp; Power</label>
    <div class="grid2" style="margin-top:6px">
      <button class="sec" onclick="act('screen_home')">Show Home on Screen</button>
      <button class="sec" onclick="act('announce')">Broadcast PKI Keys</button>
    </div>
    <div class="grid2" style="margin-top:8px">
      <button class="warn" onclick="if(confirm('Reboot Nexus GO device?'))act('reboot')">Reboot Device</button>
      <button class="warn" onclick="if(confirm('Power off Nexus GO device?'))act('poweroff')">Power Off</button>
    </div>
  </div>
</div>

<div class="nav"><div class="in">
  <button id="n0" class="on" onclick="setScr(0)">HOME</button>
  <button id="n1" onclick="setScr(1)">SEND</button>
  <button id="n2" onclick="setScr(2)">MSG</button>
  <button id="n3" onclick="setScr(3)">LOG</button>
  <button id="n4" onclick="setScr(4)">SET</button>
</div></div>

<script>
let S=null,scr=0,sp=0,filt='all',dmPeer=null,cfgInit=false,edMt=0,edMc=0;
const $=id=>document.getElementById(id);
const esc=s=>String(s||'').replace(/[&<>]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;'}[c]));
function toast(m){const t=$('toast');t.textContent=m;t.style.display='block';clearTimeout(t._t);t._t=setTimeout(()=>t.style.display='none',2400);}
function setScr(n){scr=n;for(let i=0;i<5;i++){$('scr'+i).classList.toggle('hide',i!==n);$('n'+i).classList.toggle('on',i===n);}}
function setSp(n){sp=n;for(let i=0;i<3;i++){$('set'+i).classList.toggle('hide',i!==n);$('sp'+i).classList.toggle('on',i===n);}}
function openMsg(f){setFilt(f);$('qTgt').value=(f==='mc'?'1':'0');setScr(2);}
function setFilt(f){filt=f;['All','Mt','Mc','Dm'].forEach(k=>$('f'+k).classList.toggle('on',k.toLowerCase()===f));render();}
function pickDm(net,id,name){dmPeer={net,id,name};['sTgt','qTgt'].forEach(sid=>{const sel=$(sid);let o=sel.querySelector('option[value="dm"]');if(!o){o=document.createElement('option');o.value='dm';sel.appendChild(o);}o.textContent='DM:'+name.slice(0,10);sel.value='dm';});setScr(1);$('sTxt').focus();toast('Encrypted DM -> '+name);}
function selMt(i){edMt=i;if(!S)return;const c=S.mtChs[i];$('cMtNm').value=c.n;$('cMtPsk').value=String(c.k);$('cMtKey').value='';renderSlots();}
function selMc(i){edMc=i;if(!S)return;const c=S.mcChs[i];$('cMcNm').value=c.n;renderSlots();}
function renderSlots(){
  if(!S)return;
  $('mtSlots').innerHTML=(S.mtChs||[]).map((c,i)=>`<div class="slot ${i===edMt?'on':''}" onclick="selMt(${i})"><span>CH${i}: <b>${esc(c.n)}</b></span><span>${i===S.mtChIdx?'ACTIVE · ':''}${c.k===0?'AES'+c.b:'K'+c.k}</span></div>`).join('');
  $('mcSlots').innerHTML=(S.mcChs||[]).map((c,i)=>`<div class="slot ${i===edMc?'on':''}" onclick="selMc(${i})"><span>CH${i}: <b>${esc(c.n)}</b></span><span>${i===S.mcChIdx?'ACTIVE':''}</span></div>`).join('');
}
function render(){
  if(!S)return;
  $('hBoard').textContent=S.board+' · '+S.fw;
  $('hBat').textContent=(S.bat>0?S.bat.toFixed(2)+'V':'USB');
  $('hRel').textContent=S.relay?'RELAY LIVE':'RELAY OFF';
  $('hRel').className='pill '+(S.relay?'live':'off');
  $('hReg').textContent=S.region;
  $('hMode').textContent=['EDF CAD','MT FIXED','MC FIXED'][S.mode]||'EDF CAD';
  $('hCall').textContent=S.callsign;
  $('hRad').textContent=S.radio?'READY':'NO RADIO';
  $('hRad').style.color=S.radio?'var(--mt)':'var(--red)';

  $('mMtCnt').textContent=S.mtMsgs;
  $('mMtMeta').innerHTML=`R${S.mtRx} T${S.mtTx} OK${S.mtOk}<br>CH${S.mtChIdx} ${esc(S.mtPreset)} · ${S.mtFreq}M`;
  $('mMtRssi').textContent=S.mtHasRf?(S.mtRssi.toFixed(1)+' dBm'):'-- dBm';
  $('mMtSnr').textContent=S.mtHasRf?((S.mtSnr>=0?'+':'')+S.mtSnr.toFixed(1)+' dB'):'-- dB';

  $('mMcCnt').textContent=S.mcMsgs;
  $('mMcMeta').innerHTML=`R${S.mcRx} T${S.mcTx} OK${S.mcOk}<br>CH${S.mcChIdx} ${esc(S.mcCh)} ${S.mcPath}B · ${S.mcFreq}M`;
  $('mMcRssi').textContent=S.mcHasRf?(S.mcRssi.toFixed(1)+' dBm'):'-- dBm';
  $('mMcSnr').textContent=S.mcHasRf?((S.mcSnr>=0?'+':'')+S.mcSnr.toFixed(1)+' dB'):'-- dB';

  $('eSc').textContent=S.scans;$('eHi').textContent=S.hits;$('eFa').textContent=S.falseCad;$('eEr').textContent=S.errors;

  if(!cfgInit){
    cfgInit=true;edMt=S.mtChIdx;edMc=S.mcChIdx;
    $('cName').value=S.callsign;$('cMode').value=String(S.mode);$('cRel').value=S.relay?'1':'0';
    $('cPre').value=String(S.mtPresetIdx);$('cMcPath').value=String(S.mcPath);
    $('cPwr').value=String(S.txPwr);$('cBrt').value=String(S.bright);$('cTo').value=String(S.scrTo);$('cUpd').value=String(S.updChk);
    $('cSsid').value=S.wifiSsid||'';
    $('cReg').innerHTML=(S.regions||[]).map((r,i)=>`<option value="${i}">${esc(r)}</option>`).join('');
    $('cReg').value=String(S.regionIdx);
    selMt(edMt);selMc(edMc);
  } else { renderSlots(); }

  const list=(S.msgs||[]).filter(m=>filt==='mt'?m.net===0:(filt==='mc'?m.net===1:(filt==='dm'?m.ch==='DM':true)));
  $('msgs').innerHTML=list.length?list.map(m=>{
    const cls=m.ch==='DM'?'dm':(m.net===0?'mt':'mc'),tag=m.ch==='DM'?'DM':(m.net===0?'MT':'MC');
    return `<div class="card ${cls}"><div class="meta"><span><span class="tag ${cls}">${tag}:${esc(m.ch)}</span> <b>${esc(m.from)}</b>${m.tx?' (TX)':''}</span><span>${m.rssi}dBm ${esc(m.route||'')}</span></div><div class="body">${esc(m.text)}</div></div>`;
  }).join(''):'<div class="card" style="text-align:center;color:var(--mut)">No messages yet</div>';

  const nd=S.nodes||[];$('nCnt').textContent=nd.length+' nodes heard';
  $('nodes').innerHTML=nd.length?nd.map(n=>`<div class="card ${n.net===0?'mt':'mc'}" style="display:flex;justify-content:space-between;align-items:center;gap:8px"><div><div style="font-weight:700">${esc(n.name)} <span class="tag ${n.net===0?'mt':'mc'}">${n.net===0?'MT':'MC'}</span></div><div style="font-size:.72rem;color:var(--mut)">${n.rssi}dBm · SNR ${n.snr} · ${n.hops}h ${n.pki?'· PKI OK':''}</div></div>${n.pki?`<button class="sec" onclick="pickDm(${n.net},${n.id},'${esc(n.name).replace(/'/g,"")}')">DM</button>`:'<span class="pill">No key</span>'}</div>`).join(''):'<div class="card" style="text-align:center;color:var(--mut)">Listening for NodeInfo / Adverts...</div>';

  const lg=S.logs||[];
  $('logs').innerHTML=lg.length?lg.map(l=>`<div class="logline"><span style="color:${l.net===0?'var(--mt)':'var(--mc)'}">${l.net===0?'MT':'MC'} ${l.tx?'TX':'RX'}${l.dup?' DUP':''} ${esc(l.type)}</span><span style="color:var(--mut)">${l.len}B · ${l.rssi}dBm · ${l.snr}dB</span></div>`).join(''):'<div style="padding:12px;text-align:center;color:var(--mut);font-size:.8rem">No radio events yet</div>';
}
async function poll(){try{const r=await fetch('/api/state');S=await r.json();render();}catch{}}
async function sendMsg(tId,xId){const txt=$(xId).value.trim();if(!txt)return;const t=$(tId).value;
  const p=new URLSearchParams({text:txt});let u='/api/send';
  if(t==='dm'&&dmPeer){u='/api/dm';p.set('net',dmPeer.net);p.set('id',dmPeer.id);}else p.set('tgt',t);
  const r=await fetch(u,{method:'POST',body:p});const j=await r.json();
  if(j.ok){$(xId).value='';toast(t==='dm'?'Encrypted DM sent!':'Transmitted!');poll();}else toast(j.err||'TX failed');}
async function act(a){const r=await fetch('/api/action',{method:'POST',body:new URLSearchParams({a})});const j=await r.json();toast(j.msg||(j.ok?'Done':'Failed'));poll();}
async function saveSet(pg){
  const p=new URLSearchParams({page:String(pg)});
  if(pg===0){p.set('callsign',$('cName').value);p.set('mode',$('cMode').value);p.set('relay',$('cRel').value);p.set('mtPreset',$('cPre').value);
    p.set('mtSlot',String(edMt));p.set('mtCh',$('cMtNm').value);p.set('mtPsk',$('cMtPsk').value);
    if($('cMtKey').value.trim())p.set('mtKey',$('cMtKey').value.trim());
    p.set('mcSlot',String(edMc));p.set('mcCh',$('cMcNm').value);p.set('mcPath',$('cMcPath').value);}
  else if(pg===1){p.set('txPwr',$('cPwr').value);p.set('bright',$('cBrt').value);p.set('scrTo',$('cTo').value);p.set('updChk',$('cUpd').value);
    p.set('ssid',$('cSsid').value);if($('cPass').value)p.set('pass',$('cPass').value);}
  else{p.set('region',$('cReg').value);}
  const r=await fetch('/api/config',{method:'POST',body:p});const j=await r.json();
  if(j.ok){$('cMtKey').value='';$('cPass').value='';toast('Saved!');cfgInit=false;poll();}else toast(j.err||'Save failed');}
poll();setInterval(poll,2200);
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
    json.reserve(4096);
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
  g_phoneSrv->on("/api/config", HTTP_POST, []() {
    String err;
    bool ok = g_phoneCb.onConfig ? g_phoneCb.onConfig(*g_phoneSrv, err) : false;
    if (ok) g_phoneSrv->send(200, "application/json", "{\"ok\":true}");
    else g_phoneSrv->send(200, "application/json", "{\"ok\":false,\"err\":\"" + err + "\"}");
  });
  g_phoneSrv->on("/api/action", HTTP_POST, []() {
    String a = g_phoneSrv->arg("a");
    String msg;
    bool ok = g_phoneCb.onAction ? g_phoneCb.onAction(a.c_str(), msg) : false;
    g_phoneSrv->send(200, "application/json",
                     String("{\"ok\":") + (ok ? "true" : "false") + ",\"msg\":\"" + msg + "\"}");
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
