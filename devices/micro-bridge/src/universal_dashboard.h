const char panelHtml[] PROGMEM=R"UNIVERSAL(<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Mesh Nexus | Universal Bridge</title><style>*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at 75% 0,#36111c,transparent 610px),#0b0b10;color:#f8f5f6;font:15px/1.55 Jakarta,system-ui,sans-serif;color-scheme:dark}main{width:min(100% - 30px,750px);margin:20px auto 52px}header,.row,nav{display:flex;align-items:center;justify-content:space-between;gap:14px;flex-wrap:wrap}header{padding:0 0 20px;border-bottom:1px solid #592133}header b,h1{font:850 19px Orbitron,system-ui;letter-spacing:.035em}header b{display:flex;align-items:center;gap:10px}header img{width:46px;border-radius:10px}h1{font-size:clamp(24px,6vw,38px);text-transform:uppercase;margin:9px 0}h2{font-size:19px;margin:0 0 10px}section{margin:15px 0;padding:clamp(16px,3vw,24px);border-radius:19px;border:1px solid #40313d;background:#17141c}p{color:#c9c3cf;margin:7px 0 14px}section>:last-child{margin-bottom:0}small,.tag{font:600 12px/1.7 monospace;letter-spacing:.09em;color:#ff8193;text-transform:uppercase}.tag{display:inline-block;margin-top:25px}a{color:#ff93a2;text-underline-offset:4px;font-weight:600}button,input,select{font:inherit;color:inherit;border:1px solid #604456;border-radius:11px;background:#27202e;min-height:46px;max-width:100%;padding:10px 14px}button{cursor:pointer;font-weight:700}button:hover{border-color:#ffabb5}button.primary{background:#c21f40;border-color:#fa4766}button:disabled{opacity:.5;cursor:default}input,select{display:block;width:100%;margin:4px 0;background:#100f16}label{display:block;margin:13px 0 3px;color:#f5edf3;font-weight:600}.grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px}.card{border:1px solid #413241;background:#211d28;border-radius:13px;padding:14px}.card strong{font-size:24px;display:block}#toggle{min-width:155px}#status,#tip,#reason,footer{font-size:14px;color:#bdb5c5;overflow-wrap:anywhere}.light{padding:5px 14px;background:#37282b;border-radius:22px;color:#ffcf7f;font-weight:700}.ok,.on strong{color:#7eead8}.on{background:#113233;color:#7eead8}.feed{display:grid;grid-template-columns:auto 1fr auto;gap:12px;align-items:baseline;padding:11px 0;border-bottom:1px solid #362c36;overflow-wrap:anywhere}.feed b{color:#72e9dc}.feed b.mc{color:#aabaff}.feed span{font-size:13px;color:#c6b8cd}#error{color:#ffb5b5;font-weight:bold;margin:12px 0}#usbRow{margin-top:16px}#link{display:block;margin-top:11px}#intro{max-width:62ch}summary{cursor:pointer;color:#f4cccf}details{margin-top:15px}footer{padding:4px 0 18px}nav{padding:14px 0 0}#notice{color:#ffde9f}button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid #ff92a2;outline-offset:2px}[hidden]{display:none!important}@media(max-width:490px){.grid.setup{grid-template-columns:1fr;gap:0}.grid{gap:8px}.card{padding:10px;font-size:13px}.card strong{font-size:21px}header b{font-size:15px}.row{gap:9px}header img{width:34px}header{padding-bottom:12px}input,select{font-size:16px}}
</style><body><main><header><b>MESH NEXUS</b><small>UNIVERSAL BRIDGE</small></header><span class="tag">Local console / Beta</span><h1>Bridge activity</h1><p id="error" role="alert"></p><section id="monitor" hidden>
<div class="row"><span class="light" id="state">Paused</span><button id="toggle" class="primary" disabled>Enable bridge</button></div>
<p id="reason"></p>
<div class="grid"><div class="card"><small id="mtSlot">Meshtastic</small><strong id="mtCount">0</strong>to MeshCore<p id="mt"></p></div><div class="card"><small id="mcSlot">MeshCore</small><strong id="mcCount">0</strong>to Meshtastic<p id="mc"></p></div></div>
<p id="stats"></p><p>Counts show submissions. Verify delivery on a separate receiving radio.</p>
<h2>Recent channel text</h2><div id="messages"></div>
</section>
<footer>Only selected broadcast channels are linked. A drop pauses the bridge. Use USB setup to change settings.</footer></main><script>'use strict';
const $=id=>document.getElementById(id);
const text=(id,v)=>$(id).textContent=v;
let current=null;
function show(s){
 current=s;$('monitor').hidden=false;
 text('state',s.live?'● Live':'● Paused');$('state').classList.toggle('on',s.live);
 text('reason',s.reason+' · Wi-Fi '+s.wifi);text('toggle',s.live?'Pause bridge':'Enable bridge');
 $('toggle').disabled=!s.ready&&!s.live;
 text('mtSlot','MT / CH '+s.mtSlot);text('mcSlot','MC / CH '+s.mcSlot);
 text('mtCount',s.mtToMc);text('mcCount',s.mcToMt);
 for(const k of ['mt','mc']){text(k,(k==='mt'?'Meshtastic':'MeshCore')+' · '+s[k]);$(k).classList.toggle('ok',s[k]==='Ready')}
 text('stats',s.pending+' queued · '+s.duplicates+' duplicates · '+s.blocked+' filtered');
 const el=$('messages');el.replaceChildren();
 for(const m of s.log){
  const div=document.createElement('div'),net=document.createElement('b'),stamp=document.createElement('span'),body=document.createElement('div');
  div.className='feed';net.textContent=m.net;net.className=m.net==='MC'?'mc':'mt';stamp.textContent=m.age<60?m.age+'s':Math.floor(m.age/60)+'m';body.textContent=m.body;
  div.append(net,body,stamp);el.append(div);
 }
 if(!s.log.length)el.textContent='Waiting for channel messages.';
}
function decision(){
 if(!current)return;
 if(current.live)return 'pause';
 if(current.ready&&confirm('Forward new text both ways between Meshtastic channel '+current.mtSlot+' and MeshCore channel '+current.mcSlot+'? Verify both audiences allow relaying.'))return 'enable';
}

const key=location.hash.slice(1);
let active=false;
async function poll(cmd='status'){
 if(active)return; active=true;$('toggle').disabled=true;
 try{
  if(!/^[0-9a-f]{32}$/.test(key))throw Error('Use the private dashboard link in USB setup.');
  const r=await fetch('/'+cmd,{method:cmd==='status'?'GET':'POST',headers:{'X-Nexus-Key':key},signal:AbortSignal.timeout(12000)});
  if(!r.ok)throw Error('Reconnect via USB to get the current dashboard link.');
  show(await r.json());text('error','');
 }catch(e){text('error',e.message);$('monitor').hidden=true;current=null}
 finally{active=false}
}
$('toggle').onclick=()=>{const cmd=decision();if(cmd)poll(cmd)};
poll();setInterval(()=>poll(),4000);
</script></body></html>)UNIVERSAL";
