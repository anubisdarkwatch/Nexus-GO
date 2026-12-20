'use strict';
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
const generic=!!$('before');
const boardName=generic?'ESP32-S3':'XIAO';
let port=null,reader=null,busy=false,verified=false,waiting=null;
const val=id=>$(id).value;
function lock(b){
 busy=b;for(const id of ['scan','save','clear','connect'])$(id).disabled=b;
 $('toggle').disabled=b||!current||(!current.ready&&!current.live);
}
function display(s){
 if(s.product!==(generic?'NEXUS UNIVERSAL BRIDGE':'NEXUS MICRO BRIDGE'))
  throw Error(generic?'Select the ESP32-S3 running Universal Bridge firmware.':'Choose a XIAO with Micro Bridge firmware.');
 if(generic){
  if(![4,8,16].includes(s.flashMB))throw Error('Unexpected flash capacity. Check your firmware.');
  $('before').hidden=true;
 }
 verified=true; text('connect','Disconnect');$('editor').hidden=false;
 text('status',(generic?'ESP32-S3 · '+s.flashMB+' MB · ':'')+(s.configured?'USB connected · v'+s.version:'Connected. Complete both radio settings below.'));
 $('link').hidden=$('security').hidden=!s.dashboard;
 $('link').removeAttribute('href');
 if(s.dashboard&&/^http:\/\/([0-9]{1,3}\.){3}[0-9]{1,3}\/#([a-f0-9]{32})$/.test(s.dashboard))$('link').href=s.dashboard;
 if(s.configured)show(s);
}
function reset(){
 verified=false;current=null;text('connect',generic?'Connect S3':'Connect XIAO');if(generic)$('before').hidden=false;
 for(const id of ['editor','monitor','link','security'])$(id).hidden=true;
 $('link').removeAttribute('href');$('pass').value=$('pin').value='';
 $('node').replaceChildren(new Option('Scan first',''));text('tip','');
}
async function closePort(){
 const p=port;port=null;reset();text('status','USB disconnected.');
 if(waiting)waiting.fail(Error('USB disconnected. Reconnect the '+boardName+'.'));
 if(reader){try{await reader.cancel()}catch{}}
 try{if(p)await p.close()}catch{}
}
async function receive(p){
 const r=p.readable.getReader();reader=r;
 let line='';const decoder=new TextDecoder();
 try{
  while(port===p){
   const {done,value}=await r.read();if(done)break;
   line+=decoder.decode(value,{stream:true});
   const rows=line.split('\n');line=rows.pop();if(line.length>10000)line='';
   for(const row of rows){let s;try{s=JSON.parse(row)}catch{continue}
    if(waiting){if(s.error)waiting.fail(Error(s.error));else waiting.ok(s)}
   }
  }
 }catch{}finally{r.releaseLock();reader=null;if(port===p)await closePort()}
}
async function request(cmd,extra={}){
 if(!port||(!verified&&cmd!=='status'))throw Error('Reconnect the bridge first.');
 const wr=port.writable.getWriter();
 try{
  return await new Promise((resolve,reject)=>{
   const end=(fn,v)=>{clearTimeout(timer);waiting=null;fn(v)};
   const timer=setTimeout(()=>end(reject,Error('No reply. Check the selected USB port and restart the '+boardName+'.')),40000);
   waiting={ok:v=>end(resolve,v),fail:e=>end(reject,e)};
   wr.write(new TextEncoder().encode(JSON.stringify({cmd,...extra})+'\n')).catch(waiting.fail);
  });
 }finally{wr.releaseLock()}
}
async function task(fn){
 if(busy)return;lock(true);text('error','');
 try{await fn()}catch(e){text('error',e.name==='NotFoundError'?'No port selected.':e.message);if(!verified&&port)await closePort()}
 finally{lock(false)}
}
$('connect').onclick=()=>task(async()=>{
 if(port)return closePort();
 if(!navigator.serial)throw Error('Open in desktop Chrome or Edge with Web Serial.');
 port=await navigator.serial.requestPort();await port.open({baudRate:115200,bufferSize:16384});
 receive(port);text('status','Checking firmware…');await new Promise(r=>setTimeout(r,generic?1200:450));display(await request('status'));
});
$('scan').onclick=()=>task(async()=>{
 text('tip','Scanning nearby devices for five seconds…');$('node').replaceChildren(new Option('Select a companion',''));
 const s=await request('scan');
 for(const n of s.nodes)$('node').add(new Option((n.name||'MeshCore')+' · '+n.address+' · '+n.rssi+' dBm',n.address+'|'+n.type));
 text('tip',s.nodes.length?'Check the Bluetooth address before pairing.':'No companions found. Disconnect the phone app and try again.');
 if(s.nodes.length===1)$('node').selectedIndex=1;
});
$('mode').onchange=()=>{
 const field=val('mode')==='field';$('field').hidden=!field;$('ip').value=field?'192.168.4.2':'';
};
async function reboot(cmd,data){
 const s=await request(cmd,data);if(!s.restart)throw Error('Unexpected reply. Reconnect and check settings.');
 await closePort();text('status','Restarting. Wait a few seconds, then reconnect to check status.');$('form').reset();$('field').hidden=true;
}
$('form').onsubmit=e=>{
 e.preventDefault();task(async()=>{
  const [address,t]=val('node').split('|');
  await reboot('save',{address,type:Number(t),pin:val('pin'),ip:val('ip').trim(),ap:val('mode')==='field',ssid:val('ssid'),pass:val('pass'),mt:Number(val('mtIndex')),mc:Number(val('mcIndex'))})
 });
};
$('clear').onclick=()=>{if(confirm('Clear settings and Bluetooth bonds on this '+boardName+'?'))task(()=>reboot('reset',{confirm:true}))};
$('toggle').onclick=()=>{const cmd=decision();if(cmd)task(async()=>display(await request(cmd,{confirm:true})))};
setInterval(()=>{if(verified&&!busy)task(async()=>display(await request('status')))},3500);
