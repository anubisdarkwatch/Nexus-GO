import {boards} from './catalog.js';
import {connect,readAll,write,close,snapshot,restore,assemble,plan,newGroup,importGroup,saveLocal,check} from './engine.js';
const $=id=>document.getElementById(id), txt=(id,t)=>$(id).textContent=t;
const info={
 Deck:['RECEIVER','LILYGO T-Deck Plus • SX1262 • US 915 MHz. Excludes T-Deck Pro.','Fit the antenna. Hold the center trackball, tap RST, then release the trackball.','Look for Nexus GO. Press M for LongFast or D for adaptive CAD.'],
 Lab:['RECEIVER','Meshnology W10 • 1.54″ • E22-900MM22S • US 915 MHz.','Fit antennas. Hold BOOT, tap RESET, then release BOOT.','Look for Nexus LAB in MC FIXED. A GPS fix may take time outdoors.'],
 Nano:['RECORDER','Seeed 1.47″ touch display • XIAO ESP32-S3 Plus. This is the screen and recorder.','Stop recording. On the back, hold B near USB-C, tap R, then release B.','Open AIR RX and select SPLIT. Check Links for both paired receivers.'],
 Tab:['DASHBOARD','M5Stack Tab5 • early P4 only (v0.1–v1.x). Leaves the C6 unchanged.','Connect USB-C. Hold power until the green LED blinks, then release.','Tap Preview simulated data or connect your paired Nano Vision. Check Atlas.'],
 D1001:['OFFLINE DEMO','Seeed reTerminal D1001 • simulated traffic only. Rotated 180° from v0.1.0. Use System → Flip screen to switch back.','Power on and connect a USB-C data cable. Use the P4 programming port.','Calibrate if prompted. To turn the display 180°, tap System → Flip screen. Hold a blank area for 4 seconds to recalibrate.'],
 Xiao:['RECEIVER','Seeed XIAO ESP32-S3 + Wio SX1262 B2B • US 915 MHz. Separate serial receiver. Rebuilt for this kit.','Use a spare unit only. Fit the antenna. Hold BOOT, tap RESET and release BOOT.','Open serial at 115200. Send lowercase d for adaptive CAD and s for statistics.']
};
const supported=!!(window.isSecureContext&&navigator.serial&&window.showSaveFilePicker&&window.showOpenFilePicker&&window.top===window);
const visible=(id,on)=>$(id).hidden=!on;
let board='Deck',recover=false,group=null,dev=null,action=null,source=null,backup=null,phrase='',pending=false,timer=null;
const paired=()=>!recover&&['Deck','Lab','Nano','Tab'].includes(board);
function ready(){
 $('start').disabled=!supported||pending||!$('confirm').checked||(paired()&&!group)||(recover&&!source);
}
function busy(value){
 pending=value;
 for(const b of document.querySelectorAll('#switch button,#grid button,#confirm,#create,#open,#load'))b.disabled=value;
 $('grid').classList.toggle('busy',value);ready();
}
function pairInfo(){
 txt('pairtext',group?'Group '+group.id+' selected. Use this key for all four devices.':'Create one private key file for the four linked devices or open your existing key.');
 $('pairtext').classList.toggle('ok',!!group);
}
function choose(k,scroll=false){
 board=k;source=null;
 const [name,v,chip,mb]=boards[k], [role,what,boot]=info[k];
 txt('role',role+'  /  '+v);txt('title',name);txt('spec',chip+'  ·  '+mb.join(' / ')+' MB');
 txt('what',what);txt('boot',boot);txt('error','');txt('load','Choose backup');
 txt('physical','I checked the '+name+' model. Both gateway radios are unplugged.');
 for(const b of $('grid').children)b.setAttribute('aria-pressed',b.dataset.k===k);
 $('confirm').checked=false;
 visible('pair',paired());visible('restorefile',recover);pairInfo();ready();
 if(scroll&&innerWidth<761)$('summary').scrollIntoView({behavior:'smooth'});
}
function mode(value){
 recover=value;
 $('restore').setAttribute('aria-pressed',value);
 $('install').setAttribute('aria-pressed',!value);choose(board);
}
function error(e){txt('error',e.name==='AbortError'||e.name==='NotFoundError'?'Selection cancelled.':e.message||String(e))}
async function fileTask(kind){
 busy(true);txt('error','');$('confirm').checked=false;
 try{
  if(kind==='new'){
   const file=await showSaveFilePicker({suggestedName:'Nexus-'+new Date().toISOString().replace(/\D/g,'').slice(0,14)+'.nxkey'});
   check(!(await file.getFile()).size,'Choose a new filename. Existing keys cannot be overwritten.');
   const {g,bytes}=await newGroup();await saveLocal(file,bytes);group=g;
  }else{
   const [file]=await showOpenFilePicker({multiple:false});
   const f=await file.getFile();
   if(kind==='key'){
    check(f.size<1024,'Choose the .nxkey file.');
    group=await importGroup(new Uint8Array(await f.arrayBuffer()));
   }else{
    check(boards[board][3].some(n=>n*1048576+512===f.size),'Wrong backup size. Select a .nxb for this model.');
    source=file;txt('load',f.name);
   }
  }
  pairInfo();
 }catch(e){error(e)}
 finally{busy(false)}
}
function show(title,description,buttons=[],progress=false){
 txt('status',title);txt('description',description);
 for(const id of ['review','again','cancel','save'])visible(id,buttons.includes(id));
 visible('progress',progress);$('progress').removeAttribute('value');
}
function rate(f){$('progress').value=100*f}
async function finish(title,message){
 clearTimeout(timer);action=null;backup=null;
 const current=dev;dev=null;
 show('Disconnecting…','Release boot controls.');
 await close(current);
 show(title,message,['again']);pending=false;
}
async function start(){
 if($('start').disabled)return;
 busy(true);txt('error','');txt('device','');txt('saved','');
 visible('setup',false);visible('job',true);
 txt('step',recover?'RESTORE':paired()?'GROUP '+group.id:'STANDALONE');
 show('Connect USB','Choose the boot port for the selected device.',[],true);
 try{
  const port=await navigator.serial.requestPort();
  show('Checking board','Checking chip, security state and flash size.',[],true);
  dev=await connect(port,board);txt('device',dev.description);
  let target;
  if(recover){
   action=await restore(dev,new Uint8Array(await (await source.getFile()).arrayBuffer()));
  }else{
   const r=await fetch('./firmware/'+dev.key+'.nx',{credentials:'omit',cache:'no-store'});
   check(r.ok,'Firmware download failed. Reload and retry.');
   target=await assemble(board,dev.rev,new Uint8Array(await r.arrayBuffer()),group);
  }
  show('Reading full flash','Allow several minutes. Keep USB connected and this tab in the foreground.',[],true);
  const old=await readAll(dev,rate);
  if(!recover)action=plan(board,old,target);
  if(action.mode==='current')return await finish('Already installed','The app and group match. No changes made. Reset if needed.');
  backup=await snapshot(dev,old);
  show('Save the current firmware','Choose a new private .nxb file. This includes the current settings and may contain credentials. The saved file is checked before you can write.',['save','cancel']);
 }catch(e){await finish('No write attempted','If needed, reset in boot mode and try again.');error(e)}
}
async function save(){
 $('save').disabled=$('cancel').disabled=true;txt('error','');
 try{
  const file=await showSaveFilePicker({suggestedName:board+'-'+dev.uid.replace(/:/g,'').slice(-4)+'-'+new Date().toISOString().replace(/\D/g,'').slice(0,14)+'.nxb'});
  check(!source||!await file.isSameEntry(source),'Select a separate file for the current backup.');
  check(!(await file.getFile()).size,'Choose a new filename. Existing backups cannot be overwritten.');
  await saveLocal(file,backup);backup=null;
  txt('saved','Backup verified · '+file.name);
  const m=action.mode;
  const notice={install:'Full installation replaces firmware, partitions and settings.',update:'Only the application will be replaced.',restore:'All flash will be replaced from '+source?.name+'.'};
  phrase=m.toUpperCase()+' '+board.toUpperCase();
  show('Review '+m,notice[m]+(paired()?' Wireless pairing will use group '+group.id+'.':'')+' Confirm within five minutes.',['review','cancel']);
  $('phrase').value='';$('write').disabled=true;txt('prompt','Type '+phrase+' to proceed.');
  timer=setTimeout(()=>finish('Review expired','No write was made.'),300000);
 }catch(e){error(e)}
 finally{$('save').disabled=$('cancel').disabled=false}
}
async function commit(){
 if($('phrase').value!==phrase||!action||backup||!dev)return;
 clearTimeout(timer);
 show('Writing and verifying','Keep power connected. Leave this tab open until verification completes.',[],true);
 try{
  await write(dev,action,rate);
  await finish('Write verified','Release boot controls and reset if needed. '+(recover?'Backup restored.':info[board][3]));
 }catch(e){await finish('Verification incomplete','Keep your original backup. Re-enter boot mode to retry or restore.');error(e)}
}
function back(){
 txt('error','');visible('setup',true);visible('job',false);busy(false);choose(board);
}
for(const [k,[name,v]] of Object.entries(boards)){
 const b=document.createElement('button');b.className='card';b.dataset.k=k;
 b.innerHTML='<span class="tag"></span><span class="art"><span class="unit '+k.toLowerCase()+'"></span></span><b></b><em></em>';
 if(k!=='Xiao'){let p=new Image();p.src='./'+k.toLowerCase()+'.png';p.alt='';b.querySelector('.unit').append(p)}
 b.querySelector('.tag').textContent=info[k][0];b.querySelector('b').textContent=name;b.querySelector('em').textContent='v'+v;
 b.onclick=()=>choose(k,true);$('grid').append(b);
}
$('install').onclick=()=>mode(false);$('restore').onclick=()=>mode(true);
$('confirm').onchange=ready;$('start').onclick=start;
$('create').onclick=()=>fileTask('new');$('open').onclick=()=>fileTask('key');$('load').onclick=()=>fileTask('restore');
$('save').onclick=save;$('cancel').onclick=()=>finish('Cancelled','No write was made. Release boot controls and reset if needed.');
$('again').onclick=back;$('phrase').oninput=()=>$('write').disabled=$('phrase').value!==phrase;$('write').onclick=commit;
window.addEventListener('beforeunload',e=>{if(pending){e.preventDefault();e.returnValue=''}});
visible('support',!supported);
if(Object.hasOwn(boards,location.hash.slice(1)))board=location.hash.slice(1);
back();
