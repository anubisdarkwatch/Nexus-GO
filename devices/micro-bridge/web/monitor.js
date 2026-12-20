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
