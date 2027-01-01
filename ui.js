import {atlasProfile,validateProfile} from './profile.js?v=190';
import {boards} from './catalog.js?v=1939';
import {connect,readAll,write,close,snapshot,restore,fullL2,assemble,plan,planL2,inspectSlots,buildOtaData,verifyBoot,newGroup,importGroup,saveLocal,check} from './engine.js?v=1939';
import {markWriteStart,clearWriteMark,pendingWrite} from './recovery.js?v=190';
const $=id=>document.getElementById(id), txt=(id,t)=>$(id).textContent=t;
import {decorate} from './graphics.js?v=130';
const info={
 Tanmatsu:['CONSOLE · BETA','16 MB P4 v0.1–1.x with Meshtastic C6. Standalone replaces the launcher and apps.','For the launcher app use the device guide. Standalone only. Hold the minus key while powering on to enter the P4 bootloader. Release it and choose the P4 USB port.','Press the red × (F1) to switch between Nexus and Meshtastic. F2 shows nodes and F3 selects channels in chat. W requires a wired MeshCore companion.'],
 Universal:['BRIDGE · BETA','Generic ESP32-S3 with standard SPI flash • Meshtastic TCP and MeshCore BLE','Plug in only the bridge board. Hold BOOT, tap RESET or EN, release BOOT.','Open Universal Bridge USB setup to pair the two radios.'],
 Micro:['BRIDGE · BETA','Bare Seeed XIAO ESP32-S3 • Meshtastic TCP + MeshCore BLE','Connect the XIAO alone. Hold BOOT, tap RESET and release BOOT.','Open Micro Bridge USB setup to pair your radios.'],
 L2:['BRIDGE','Seeed Studio • Meshtastic ↔ MeshCore BLE','Attach the antenna and connect USB-C. For manual boot, hold USER/BOOT, tap RST, then release USER/BOOT.','Set your region. Open Link → BLE nodes, pair MeshCore, check the channels and enable the bridge.'],
 M9:['BRIDGE · BETA','Elecrow ThinkNode M9 • LR1110 • Meshtastic ↔ MeshCore BLE + on-device QWERTY Compose','Attach the antenna, power on, and connect a USB-C data cable. Auto-boot uses the CH340 USB-serial chip (install WCH CH340 driver if no port appears).','Allow ~30s to boot (first boot may update LR1110 firmware). Use Arrows + Enter + Del: press M for MT UI to set your region (hold FM to return), L → BLE nodes to pair MeshCore, or W / Send to type and send messages directly to MT, MC, or both.'],
 P45:['COMMAND · AIO','Elecrow CrowPanel 5″ ESP32-P4 (v1.0/v1.2) • 800×480 IPS Touch + SX1262 Addon + C6 Wi-Fi 6','Fit the SX1262 addon with antenna, set the rear DIP switch to Wireless (ON), and connect the UART USB-C port. If needed, hold BOOT, tap RESET, then release BOOT.','Verify DIP: SX1262 LIVE on the P4 Command Rail. Tap SEND or QUICK COMPOSE for Touch QWERTY TX to MT, MC, or BOTH, or S SET for Region, Custom RF, and Cloud OTA.'],
 X2:['HANDHELD · AIO','Seeed SenseCAP MeshPager X2 • ESP32-S3 + Semtech LR2021 • 2.0″ IPS + D-Pad','Attach the antenna and connect USB-C. Hold Return (GPIO 0) while plugging in USB-C if download mode does not start automatically.','Use D-pad + Confirm/Return to navigate Dual-Mesh (MT 2.8/2.7 + MC), Traceroute, Sky-Spy Drone RID + Camera Recon, and Settings. Short-press Power for sleep/wake; hold 2.5s to power off.'],
 Deck:['RECEIVER','LILYGO T-Deck Plus • SX1262 • US 915 MHz. Excludes T-Deck Pro.','Fit the antenna. Hold the center trackball, tap RST, then release the trackball.','Look for Nexus GO. Press M for LongFast or D for adaptive CAD.'],
 Lab:['RECEIVER','Meshnology W10 • 1.54″ • E22-900MM22S • US 915 MHz.','Fit antennas. Hold BOOT, tap RESET, then release BOOT.','Look for Nexus LAB in MC FIXED. A GPS fix may take time outdoors.'],
 Nano:['RECORDER','Seeed 1.47″ touch display • XIAO ESP32-S3 Plus. This is the screen and recorder.','Stop recording. On the back, hold B near USB-C, tap R, then release B.','Open AIR RX and select SPLIT. Check Links for both paired receivers.'],
 Tab:['DASHBOARD','M5Stack Tab5 • early P4 only (v0.1–v1.x). Leaves the C6 unchanged.','Connect USB-C. Hold power until the green LED blinks, then release.','Tap Preview simulated data or connect your paired Nano Vision. Check Atlas.'],
 D1001:['COMMAND','Seeed reTerminal D1001 • Command Center','Power on and connect a USB-C data cable. Use the P4 programming port.','Calibrate if prompted. To turn the display 180°, tap System → Flip screen. Hold a blank area for 4 seconds to recalibrate.'],
 Xiao:['RECEIVER','Seeed XIAO ESP32-S3 + Wio SX1262 B2B • US 915 MHz. Standalone serial receiver.','Use a spare unit only. Fit the antenna. Hold BOOT, tap RESET and release BOOT.','Open serial at 115200. Send lowercase d for adaptive CAD and s for statistics.']
};
const supported=!!(window.isSecureContext&&navigator.serial&&window.showSaveFilePicker&&window.showOpenFilePicker&&window.top===window);
const visible=(id,on)=>$(id).hidden=!on;
let board='L2',opMode='install',group=null,dev=null,action=null,source=null,backup=null,backupName='',slotInfo=null,phrase='',pending=false,timer=null;
const recover=()=>opMode==='restore';
const slotMode=()=>opMode==='slot';
const dLive=()=>!recover()&&!slotMode()&&board==='D1001'&&$('drelease').value==='live';
let profile=null, profileFor='';
const l2remote=()=>!recover()&&!slotMode()&&board==='L2'&&['L2pinRemote','L2remote'].includes($('release').value);
const channelsBuild=()=>!recover()&&!slotMode()&&board==='L2'&&['L2pin','L2channels'].includes($('release').value);
const l2version=()=>({L2aio:'0.8.39-aio All-in-One',L2pin:'0.4.3 Standalone',L2pinRemote:'0.4.3R D1001',L2:'0.4.0',L2stable:'0.3.9',L2channels:'0.4.1 Channels',L2remote:'0.4.2R D1001'})[$('release').value];
const m9version=()=>({M9aio:'0.8.39-aio All-in-One',M9:'0.4.1 BLE Bridge'})[$('m9release').value];
const deckversion=()=>({DeckAio:'0.8.39-comm All-in-One',Deck:'0.7.0-dev Field RX'})[$('deckrelease').value];
const command=()=>!recover()&&!slotMode()&&board==='D1001'&&$('drelease').value==='command';
const paired=()=>!recover()&&!slotMode()&&((board==='Deck'&&$('deckrelease').value==='Deck')||['Lab','Nano','Tab'].includes(board)||dLive());
const chapters={Tanmatsu:'tanmatsu',Universal:'universal',Micro:'micro',L2:'l2',M9:'m9',X2:'x2',P45:'p45',Deck:'deck',Lab:'w10',Tab:'tab5',Nano:'nano',Xiao:'xiao',D1001:'d1001'};
function drawRecovery(){
 const rec=pendingWrite(),el=$('recoveryBanner');
 if(!el)return;
 el.hidden=!rec;
 if(!rec)return;
 $('recoveryText').textContent='Interrupted '+rec.mode+' on '+rec.name+(rec.backupName?' (backup: '+rec.backupName+')':'')+'. Select Restore and load your .nxb backup to recover.';
}
function ready(){
 $('start').disabled=pending||(supported&&(!$('confirm').checked||(paired()&&!group)||((command()||l2remote())&&(!profile||profileFor!==board))||(recover()&&!source)));
}
function busy(value){
 pending=value;
 document.dispatchEvent(new CustomEvent('nexus-busy',{detail:value}));
 for(const b of document.querySelectorAll('#switch button,#filters button,#release,#m9release,#deckrelease,#drelease,#grid button,#confirm,#profileLoad,#create,#open,#load'))b.disabled=value;
 $('grid').classList.toggle('busy',value);ready();
}
function pairInfo(){
 txt('pairtext',group?'Group '+group.id+' selected. Use this key on every linked device.':'Load the recorder’s .nxkey or create one key for a new group.');
 $('pairtext').classList.toggle('ok',!!group);
}
function choose(k,scroll=false){
 board=k;source=null;visible('universalHelp',k==='Universal'&&opMode==='install');visible('microHelp',k==='Micro'&&opMode==='install');
 if($('simpleLink'))$('simpleLink').href='./#'+(l2remote()?'L2-remote':channelsBuild()?'L2-channels':k);
 const [name,v,chip,mb]=boards[k], [role,what,boot]=info[k];
 txt('title',name);txt('spec',chip+'  ·  '+mb.join(' / ')+' MB  ·  '+(k==='D1001'?(recover()?'Restore':slotMode()?'Slot A/B':command()?'Command Center':dLive()?'Nano Live':'Offline demo'):role[0]+role.slice(1).toLowerCase()));
 if((!command()&&!l2remote())||profileFor!==k){profile=null;profileFor=''}
 visible('provision',command()||l2remote());visible('betaHelp',opMode==='install'&&k==='L2'&&$('release').value.startsWith('L2pin'));
 txt('profileTitle',l2remote()?'D1001 Remote':'Connection profile');
 txt('profileLabel',l2remote()?'Load D1001.nxprofile':'Load profile or Nano key');
 txt('profileHint',l2remote()?'Only pairing settings go on the L2. Keep Meshtastic Wi-Fi off.':'For L2 Remote, use the same setup profile on the L2 Pro v0.4.3R. Files stay on your computer.');
 txt('profileState',profile?(l2remote()?'D1001 profile loaded. Verify it matches your display.':validateProfile(profile)):l2remote()?'Load the same private/D1001.nxprofile used for Command Center v0.3.0. A Nano key alone cannot pair this remote.':'Choose your Nano .nxkey for Atlas only, or a D1001.nxprofile from the setup kit for other connections.');
 txt('betaText','Tap or hold the arrows in Channels → BLE nodes → PIN, then choose Use PIN. '+(l2remote()?'Open L2 Remote on the display. On the L2, tap Channels → D1001 to allow controls.':'Tap Channels on Home to select both radios. This build runs without the D1001.'));
 visible('installOptions',opMode==='install');visible('l2version',k==='L2');visible('m9version',k==='M9');visible('deckversion',k==='Deck');visible('fixedversion',!['L2','M9','Deck','D1001'].includes(k));visible('dversion',k==='D1001');
 visible('slotBox',slotMode());
 $('manual').href='./docs.html#'+((command()||dLive())&&opMode==='install'?'d-live':chapters[k]);
 txt('fixedversion','Firmware v'+v+(k==='M9'?' · Beta (hardware test)':k==='D1001'?' · Auto-select P4 revision':''));
 const lead=slotMode()?'Switch the active ESP32 Dual-Boot OTA slot (Slot A / ota_0 ↔ Slot B / ota_1) without overwriting app partitions. ':k==='D1001'?(recover()?'':command()?'Loading a profile replaces previous connections. Save your backup and keep your original pairing files. ':dLive()?'Nano Vision v0.7.0 supports one display. Turn off the Tab5 and use the Nano’s group key. ':'Tested simulator. No live data or key required. '):k==='L2'?((l2remote()||$('release').value==='L2channels')?'Update only. Install the standalone bridge first on a new L2. ':''):what+' ';
 txt('boot',lead+boot);
 txt('error','');txt('load','Choose backup');
 txt('physical','I verified the '+name+' model and unplugged other radios.');
 for(const b of $('grid').children)b.setAttribute('aria-pressed',b.dataset.k===k);
 $('confirm').checked=false;
 visible('pair',paired());visible('restorefile',recover());pairInfo();ready();
 if(scroll&&innerWidth<761)$('summary').scrollIntoView({behavior:'smooth'});
}
function mode(value){
 opMode=value;
 $('install').setAttribute('aria-pressed',value==='install');
 $('restore').setAttribute('aria-pressed',value==='restore');
 if($('slotBtn'))$('slotBtn').setAttribute('aria-pressed',value==='slot');
 choose(board);
}
function error(e){txt('error',e.name==='AbortError'||e.name==='NotFoundError'?'Selection cancelled.':e.message||String(e))}
async function packed(key){
 const r=await fetch('./firmware/'+key+'.nx',{credentials:'same-origin',cache:'no-store'});
 check(r.ok,'Firmware download failed. Reload and retry.');
 return new Uint8Array(await r.arrayBuffer());
}
async function fileTask(kind){
 if(!supported)return support();
 busy(true);txt('error','');$('confirm').checked=false;
 try{
  if(kind==='profile'){profile=null;profileFor='';txt('profileState','Select a pairing file to continue.')}
  if(kind==='new'){
   const file=await showSaveFilePicker({suggestedName:'Nexus-'+new Date().toISOString().replace(/\D/g,'').slice(0,14)+'.nxkey'});
   check(!(await file.getFile()).size,'Choose a new filename. Existing keys cannot be overwritten.');
   const {g,bytes}=await newGroup();await saveLocal(file,bytes);group=g;
  }else{
   const [file]=await showOpenFilePicker({multiple:false});
   const f=await file.getFile();
   if(kind==='profile'){
    if(l2remote())check(f.size===388&&/\.nxprofile$/i.test(f.name),'Choose the D1001.nxprofile installed on your display.');
    else check(f.size<=1024,'Choose a .nxkey or D1001.nxprofile file.');
    const data=new Uint8Array(await f.arrayBuffer());
    const candidate=/\.nxkey$/i.test(f.name)?atlasProfile(await importGroup(data)):data;
    const summary=validateProfile(candidate);
    txt('profileState',l2remote()?'D1001 profile loaded. Verify it matches your display.':summary);
    profile=candidate;profileFor=board;
   }else if(kind==='key'){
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
 if(!supported)return support();
 busy(true);txt('error','');txt('device','');txt('saved','');
 visible('setup',false);visible('job',true);
 txt('step',boards[board][0]+(recover()?' • RESTORE':slotMode()?' • SLOT '+($('slotTarget').value==='ota_0'?'A':'B'):' • v'+(board==='L2'?l2version():board==='M9'?m9version():board==='Deck'?deckversion():command()?'0.3.0 Command Center':dLive()?'0.2.0 Nano Live':board==='D1001'?'0.1.1 demo':boards[board][1])));
 show('Connect USB','Choose the boot port for the selected device.',[],true);
 try{
  const port=await navigator.serial.requestPort();
  show('Checking board','Checking chip, security state and flash size.',[],true);
  dev=await connect(port,board);txt('device',dev.description);
  let target,selectedKey=dev.key;
  if(recover()){
   action=await restore(dev,new Uint8Array(await (await source.getFile()).arrayBuffer()));
  }else if(!slotMode()){
   selectedKey=board==='L2'?$('release').value:board==='M9'?$('m9release').value:board==='Deck'?$('deckrelease').value:command()?dev.key.replace('D1001-','D1001-command-'):dLive()?dev.key.replace('D1001-','D1001-live-'):dev.key;
   target=await assemble(board,dev.rev,await packed(selectedKey),(command()||l2remote())?{profile}:group,selectedKey,dev.size);
  }
  show('Reading full flash',board==='M9'?'Reading 16 MB backup over CH340 USB-serial (about 4–7 minutes at 460800 baud). Keep USB connected and this tab in the foreground.':'Allow several minutes. Keep USB connected and this tab in the foreground.',[],true);
  const old=await readAll(dev,rate);
  slotInfo=inspectSlots(old);
  if(slotInfo.summary)txt('device',dev.description+' · '+slotInfo.summary);
  if(slotMode()){
   const want=$('slotTarget').value;
   if(slotInfo.activeSlot===want)return await finish('Already active','The device is already set to boot '+(want==='ota_0'?'Slot A (ota_0)':'Slot B (ota_1)')+'. No changes made.');
   action=buildOtaData(old,want);
  }else if(!recover()){
   const isAio=['L2aio','M9aio','X2aio','DeckAio','P45aio'].includes(selectedKey);
   action=(board==='L2'&&!isAio)?await planL2(old,target,selectedKey):plan(board,old,target);
   if(action.mode==='install'&&board==='L2'&&!isAio)action=await fullL2(action,await packed('L2fs'));
   if(action.mode==='install'&&board==='M9'&&!isAio)action=await fullL2(action,await packed('M9fs'),'M9','M9fs');
   if(action.mode==='current')return await finish('Already installed','The selected firmware and settings match. No changes made. Reset if needed.');
  }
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
  await saveLocal(file,backup);backup=null;backupName=file.name;
  txt('saved','Backup verified · '+file.name);
  const m=action.mode;
  const dualWarn=m==='install'&&slotInfo?.dualBoot?' Dual-Boot detected on this chip—a full install will replace both OTA slots and partition table.':'';
  const notice={install:'Full installation replaces firmware, partitions and settings.'+((board==='L2'||board==='M9')?' This resets the Meshtastic filesystem and BLE pairing. Cancel if you expected an app update.':'')+dualWarn,update:action.removesRemote?'This removes D1001 remote controls. Cancel and select D1001 Remote to keep them.':'Only the application will be replaced.',restore:'All flash will be replaced from '+source?.name+'.',slot:'Only the 8 KB otadata boot selector will be updated to boot '+(action.targetSlot==='ota_0'?'Slot A (ota_0)':'Slot B (ota_1)')+'. App partitions stay untouched.'};
  if(m==='install'&&board==='Tanmatsu')notice.install='This replaces the P4 launcher, apps, partitions and settings. Keep the verified backup. The C6 radio stays unchanged.';
  phrase=m.toUpperCase()+' '+board.toUpperCase();
  show('Review '+m,notice[m]+(l2remote()?' This pairs the L2 to the selected D1001. Remote controls start locked.':command()?' This replaces your profile with '+validateProfile(profile)+'.':paired()?' Wireless pairing will use group '+group.id+'.':'')+' Confirm within five minutes.',['review','cancel']);
  $('phrase').value='';$('write').disabled=true;txt('prompt','Type '+phrase+' to proceed.');
  timer=setTimeout(()=>finish('Review expired','No write was made.'),300000);
 }catch(e){error(e)}
 finally{$('save').disabled=$('cancel').disabled=false}
}
async function commit(){
 if($('review').hidden||$('write').disabled||$('phrase').value!==phrase||!action||backup||!dev)return;
 clearTimeout(timer);
 show('Writing and verifying','Keep power connected. Leave this tab open until verification completes.',[],true);
 markWriteStart({board,name:boards[board][0],mode:action.mode,version:boards[board][1],backupName});
 const port=dev.port;
 try{
  await write(dev,action,rate);
  clearWriteMark();drawRecovery();
  let bootNote='';
  if(board==='M9'&&port){
   show('Checking boot output…','Rebooting ThinkNode M9 and listening at 115200 baud.',[],true);
   const current=dev;dev=null;
   await close(current);
   const boot=await verifyBoot(port,board);
   if(boot.summary)bootNote=' '+boot.summary;
  }
  await finish('Write verified','Release boot controls and reset if needed. '+(recover()?'Backup restored.':slotMode()?'Boot slot switched to '+(action?.targetSlot==='ota_0'?'Slot A (ota_0)':'Slot B (ota_1)')+'.':l2remote()?'On the display open Connections → L2 Remote. On the L2, check Channels → BLE nodes, then Channels → D1001 → Allow remote controls.':channelsBuild()?'Tap Channels → BLE nodes, verify both channel numbers and confirm Enable bridge.':command()?'Choose a connection. For Nano, switch off the Tab5, tap Nexus GO Atlas and check for NANO LIVE.':dLive()?'Leave Tab5 off. Start the paired Nano and check for NANO LIVE. Hold a blank area for four seconds to recalibrate.':info[board][3])+bootNote);
 }catch(e){await finish('Verification incomplete','Keep your original backup. Re-enter boot mode to retry or restore.');error(e)}
}
function back(){
 txt('error','');visible('setup',true);visible('job',false);busy(false);choose(board);
}
const order=['L2','M9','X2','P45','Micro','Universal','Tanmatsu','Deck','Lab','Nano','Tab','Xiao','D1001'];
const family=k=>['L2','M9','X2','P45','D1001','Micro','Universal','Tanmatsu'].includes(k)?'Mesh Nexus':'Nexus GO';
const hash=()=>location.hash.slice(1);
function selectFilter(f,key){
 const keys=order.filter(k=>f==='All'||family(k)===f||k==='D1001');
 for(const b of $('filters').children)b.setAttribute('aria-pressed',b.dataset.f===f);
 for(const b of $('grid').children)b.hidden=!keys.includes(b.dataset.k);
 txt('tally',keys.length);choose(keys.includes(key)?key:keys[0]);
}
for(const b of $('filters').children)b.onclick=()=>{
 selectFilter(b.dataset.f,board);
 history.replaceState(null,'','#'+board);
};
for(const k of order){
 const [name,v,chip]=boards[k];
 const b=document.createElement('button');b.className='card';b.dataset.k=k;
 b.innerHTML='<span class="row"><span class="tag">'+info[k][0]+'</span><i class="tick" data-i="check"></i></span><span class="art"><img src="./art/'+(k==='D1001'?'command.png':k+'.svg')+'" alt=""></span><b>'+name+'</b><span class="sub">'+chip+' <span></span> v'+v+(k==='L2'?' · D1001 Remote available':'')+'</span>';
 b.onclick=()=>{choose(k,true);last=l2remote()?'L2-remote':channelsBuild()?'L2-channels':k;history.replaceState(null,'','#'+last)};
 $('grid').append(b);
 const row=document.createElement('div');row.className='row';
 row.innerHTML='<a href="#'+k+'">'+name+'</a> <span>v'+v+(k==='L2'?' / v0.4.3R / v0.8.25-aio All-in-One':k==='M9'?' BLE Bridge / v0.8.25-aio All-in-One':k==='P45'?' All-in-One 800×480':k==='Deck'?' / v0.8.25-comm All-in-One':k==='D1001'?' / v0.2.0 / v0.1.1 demo':'')+'</span>';
 $('versions').append(row);
}
$('install').onclick=()=>mode('install');$('restore').onclick=()=>mode('restore');
if($('slotBtn'))$('slotBtn').onclick=()=>mode('slot');
if($('recoveryDismiss'))$('recoveryDismiss').onclick=()=>{clearWriteMark();drawRecovery()};
$('confirm').onchange=ready;$('start').onclick=start;
$('profileLoad').onclick=()=>fileTask('profile');
$('create').onclick=()=>fileTask('new');$('open').onclick=()=>fileTask('key');$('load').onclick=()=>fileTask('restore');
$('save').onclick=save;$('cancel').onclick=()=>finish('Cancelled','No write was made. Release boot controls and reset if needed.');
$('again').onclick=back;$('phrase').oninput=()=>$('write').disabled=$('phrase').value!==phrase;$('write').onclick=commit;
window.addEventListener('beforeunload',e=>{if(pending){e.preventDefault();e.returnValue=''}});

function support(){$('support').showModal()}
$('cap').onclick=support;$('gotit').onclick=()=>$('support').close();
$('cap').classList.toggle('no',!supported);
txt('captext',supported?'Web Serial ready':'Browser check');
txt('browserTitle',supported?'Browser ready':'USB flashing unavailable');
txt('reason',supported?'Web Serial and local file access are available. The board will be checked after you select a USB port.':
 window.top!==window?'Embedded previews cannot access this flasher. Open the standalone page.':
 !isSecureContext?'This connection needs HTTPS or localhost.':'This browser lacks Web Serial or the required local file pickers. You can still explore devices and download apps.');
if(!supported)txt('starttext','USB requirements');
$('drelease').onchange=()=>choose('D1001');
$('m9release').onchange=()=>choose('M9');
$('deckrelease').onchange=()=>choose('Deck');
$('release').onchange=()=>{
 choose('L2');
 last=$('release').value==='L2aio'?'L2-aio':l2remote()?'L2-remote':channelsBuild()?'L2-channels':'L2';
 history.replaceState(null,'','#'+last);
};
let last='';
function route(){
 if(pending){history.replaceState(null,'','#'+last);return}
 const anchor=hash(),low=anchor.toLowerCase();
 const l2Alias=low==='l2-remote'?'L2-remote':low==='l2-channels'?'L2-channels':low==='l2-aio'?'L2-aio':'';
 const m9Alias=low==='m9-aio'?'M9-aio':low==='m9-bridge'?'M9-bridge':'';
 const deckAlias=low==='deck-aio'?'Deck-aio':low==='deck-rx'?'Deck-rx':'';
 const boardHit=order.find(k=>k.toLowerCase()===low)||'';
 const h=l2Alias?'L2':m9Alias?'M9':deckAlias?'Deck':boardHit||low;
 const apps=h==='apps',guide=['guide','keys','compat','m9guide'].includes(h),flash=!apps&&!guide;
 last=l2Alias||m9Alias||deckAlias||boardHit||h;visible('apps',apps);visible('guide',guide);visible('station',flash);
 for(const [id,active] of [['navflash',flash],['navapps',apps],['navguide',guide]]){
  if(active)$(id).setAttribute('aria-current','page');else $(id).removeAttribute('aria-current');
 }
 $('heroTitle').innerHTML=apps?'Bridge <em>Apps</em>':guide?'Flashing <em>Guide</em>':'Advanced <em>Flasher</em>';
 txt('subtitle',apps?'Download the Mesh Nexus bridge or connect legacy Nexus GO devices.':guide?'Choose compatible hardware, pair your devices, and recover a backup.':'Install, update, or restore Mesh Nexus and Nexus GO firmware over USB.');
 if(flash){
  if(h==='L2'){
   $('release').value=l2Alias==='L2-remote'?'L2pinRemote':l2Alias==='L2-channels'?'L2pin':'L2aio';
   opMode='install';$('restore').setAttribute('aria-pressed',false);$('install').setAttribute('aria-pressed',true);if($('slotBtn'))$('slotBtn').setAttribute('aria-pressed',false);
  }else if(h==='M9'){
   $('m9release').value=m9Alias==='M9-bridge'?'M9':'M9aio';
  }else if(h==='Deck'){
   $('deckrelease').value=deckAlias==='Deck-rx'?'Deck':'DeckAio';
  }
  back();selectFilter('All',order.includes(h)?h:board);
 }
 requestAnimationFrame(()=>{
  if(guide&&h!=='guide'){$(h).open=true;$(h).scrollIntoView()}
  else if(flash&&order.includes(h)&&innerWidth<=760)$('summary').scrollIntoView();
  else scrollTo(0,0);
 });
}
document.addEventListener('click',e=>{if(pending&&e.target.closest('a'))e.preventDefault()});
window.addEventListener('hashchange',route);
decorate();drawRecovery();route();

