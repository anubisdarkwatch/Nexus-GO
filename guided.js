import {boards,images} from './catalog.js?v=1943';
import {decorate} from './graphics.js?v=130';
import {validateProfile,atlasProfile} from './profile.js?v=190';
import {connect,close,readAll,write,saveLocal,assemble,plan,planL2,fullL2,snapshot,importGroup,newGroup,verifyBoot,check} from './engine.js?v=1943';
import {markWriteStart,clearWriteMark,pendingWrite} from './recovery.js?v=190';
const $=id=>document.getElementById(id);
const text=(id,t)=>$(id).textContent=t;
const show=(id,yes)=>$(id).hidden=!yes;
const supported=!!(window.isSecureContext&&navigator.serial&&window.showSaveFilePicker&&window.showOpenFilePicker&&window.top===window);
const devices={
 L2:['Wio Tracker L2 Pro','All-in-One MT+MC or BLE Bridge','Seeed Studio · SX1262 · Standalone Touch QWERTY or BLE companion','l2',
 'Attach the antenna. Plug the L2 Pro into your computer. Leave any MeshCore companion unplugged from USB.',
 'Hold USER/BOOT, tap RST, then release USER/BOOT.'],
 M9:['Elecrow ThinkNode M9','All-in-One MT+MC or BLE Bridge · Beta','Elecrow · LR1110 + 37-key QWERTY · Standalone or BLE companion','m9',
 'Attach the antenna, power on the M9, and connect a USB-C data cable. Leave the MeshCore companion unplugged from USB. First boot may take ~30s to update LR1110 radio firmware.',
 'The M9 uses a WCH CH340 USB-serial chip that enters boot mode automatically. Install the CH340 driver if no port appears, close serial monitors, and retry with a data cable.'],
 P45:['Elecrow CrowPanel 5″ P4','All-in-One 800×480 Dual-Mesh Deck','Elecrow · ESP32-P4 v1.0/v1.2 + SX1262 Addon · 5″ IPS Touch + Wi-Fi 6','p45',
 'Plug the SX1262 LoRa module (with antenna attached) into the rear wireless slot, flip the rear DIP switch to Wireless (ON), and connect the UART USB-C port to your computer.',
 'Use the UART USB-C port on the CrowPanel P4. If auto-boot does not enter download mode, hold BOOT while tapping RESET, then release BOOT.'],
 X2:['SenseCAP MeshPager X2','All-in-One LR2021 Dual-Mesh Handheld','Seeed Studio · ESP32-S3 + Semtech LR2021 · 2.0″ IPS + D-Pad','x2',
 'Attach the antenna and connect the MeshPager X2 by USB-C data cable. Hold the Return/BOOT button while powering on (or plugging in USB) to enter DFU mode if needed.',
 'Hold Return (GPIO 0) while plugging in USB-C, release after 2 seconds, and select the ESP32-S3 USB port.'],
 Tanmatsu:['Tanmatsu','F1 switches to Meshtastic · Beta','Nicolai Electronics · 16 MB P4 v0.1–1.x · Meshtastic C6 required','tanmatsu',
 'First install replaces the P4 interface, launcher and app partitions. A matching standalone beta 1 can update just the app. Keep your backup. Leave the C6 on Meshtastic. Fit the antenna and unplug CATT accessories.',
 'Hold the minus key while powering on to enter the P4 bootloader. Release it and choose the P4 USB port.'],
 Micro:['XIAO S3 Micro Bridge','Bridge two existing radios · Beta','Bare Seeed XIAO ESP32-S3 · 8 MB · No Wio','micro',
 'Connect only a spare bare XIAO. Keep both radios on their own firmware. You need Meshtastic Wi-Fi on port 4403 and a dedicated MeshCore Bluetooth companion.',
 'Hold BOOT, tap RESET, then release BOOT.'],
 Universal:['ESP32-S3 Universal Bridge','Auto-detect 4, 8 or 16 MB · Beta','Generic ESP32-S3 · Standard SPI flash · No PSRAM required','universal',
 'Connect only the spare S3 board. Use native USB or USB-to-UART. Leave both radios on their own firmware. The flasher selects the image after checking your board.',
 'Hold BOOT, tap RESET or EN, then release BOOT. Disconnect accessories from GPIO0, 19, 20, 43 and 44 before flashing.'],
 D1001:['reTerminal D1001','Use a touchscreen dashboard','Seeed Studio · Command Center display','d-live',
 'Power on the D1001. Connect its P4 programming port to your computer.',
 'Check that the cable is plugged into the P4 programming port. Leave the C6 alone.'],
 Deck:['T-Deck Plus','All-in-One MT+MC or Field Receiver','LILYGO · SX1262 · US 915 MHz · Plus model only','deck',
 'Fit the antenna and plug in the T-Deck Plus. Hold the center trackball, tap RST, then release the trackball.',
 'Repeat the trackball and RST sequence. Check that this is the Plus model, not the T-Deck Pro.'],
 Lab:['W10 LAB','Receive mesh traffic','Meshnology · 1.54″ · E22-900MM22S · US 915 MHz','w10',
 'Fit both antennas and plug in the W10. Hold BOOT, tap RESET, then release BOOT.',
 'Check the antenna connections and repeat the BOOT and RESET sequence.'],
 Nano:['Nano Vision','Record field activity','Seeed · 1.47″ display with XIAO ESP32-S3 Plus','nano',
 'Stop recording. Plug in Nano Vision. Hold B near USB-C, tap R, then release B.',
 'Use the two buttons on the back of the recorder.'],
 Tab:['Tab5 Atlas','Display Nano Vision data','M5Stack Tab5 · Early P4 v0.1 to v1.x only','tab5',
 'Connect the Tab5 by USB-C. Hold power until the green LED blinks, then release it.',
 'Check the power button and the green LED. The flasher checks the P4 revision.'],
 Xiao:['XIAO + Wio','Receive over USB','Seeed XIAO ESP32-S3 + Wio SX1262 B2B · US 915 MHz','xiao',
 'Use a spare receiver. This replaces the existing radio firmware. Keep your MeshCore and Meshtastic gateways unplugged. Fit the antenna, connect USB, hold BOOT, tap RESET and release BOOT.',
 'Repeat BOOT and RESET with a data cable connected to the XIAO.']
};
const routes={'Tanmatsu-app':'appfs','Tanmatsu-usb':'standalone','L2-aio':'l2aio','L2-remote':'remote','L2-channels':'bridge','M9-aio':'m9aio','M9-bridge':'m9bridge','P45-aio':'p45aio','X2-aio':'x2aio','Deck-aio':'deckaio','Deck-rx':'deckrx','D1001-remote':'display','D1001-atlas':'atlas'};
const options={
 Tanmatsu:[
  ['appfs','I use the Tanmatsu launcher','Install or update the Nexus app with BadgeLink. Press F1 for Meshtastic chat.','Keep apps'],
  ['standalone','I boot into Meshtastic or Nexus','Back up the P4 and install or update Nexus over USB. The C6 radio stays on Meshtastic.','Full install']
 ],
 L2:[
  ['l2aio','All-in-One Standalone (No companion)','Sky-Spy Passive Drone Remote ID + UAV OUI, Geiger Foxhunt, MT/MC chat feeds, simultaneous MT 2.8/2.7 + MC, 64-node DB, Auto-ACK, 1.83–2.80G SDR, Cloud OTA.','v0.8.39-aio'],
  ['bridge','Bridge two radios (BLE companion)','Full Meshtastic + MeshCore BLE companion with custom channels 0–7 and PIN arrows.','v0.4.3'],
  ['remote','Connect to a D1001','Keep the dual-radio BLE bridge and add remote controls on your reTerminal.','v0.4.3R']
 ],
 M9:[
  ['m9aio','All-in-One Standalone (No companion)','Sky-Spy Passive Drone Remote ID + UAV OUI, Geiger Buzzer Foxhunt, MT/MC chat feeds, simultaneous MT 2.8/2.7 + MC, 64-node DB, Auto-ACK, 1.83–2.80G SDR, Cloud OTA.','v0.8.39-aio'],
  ['m9bridge','BLE Bridge (Full Meshtastic + MC companion)','Run full Meshtastic 2.8.4 + custom channels paired to a MeshCore BLE companion + on-device Compose.','v0.4.1']
 ],
 P45:[
  ['p45aio','All-in-One 800×480 Command Deck (MT + MC)','Sky-Spy 2.4 GHz UAV OUI Recon, Geiger Foxhunt, MT/MC chat feeds, simultaneous MT 2.8/2.7 + MC, 64-node Callsign/GPS DB, Auto-ACK, Cloud OTA.','v0.8.39-aio']
 ],
 X2:[
  ['x2aio','All-in-One LR2021 Standalone (MT + MC)','Semtech LR2021 Gen-4 radio · Simultaneous MT 2.8/2.7 + MeshCore EDF CAD, Traceroute, Sky-Spy Drone RID + Camera Recon, Geiger Foxhunt, 1.83–2.80G SDR, Cloud OTA.','v0.8.39-aio']
 ],
 Deck:[
  ['deckaio','All-in-One Communicator (MT + MC)','Sky-Spy Passive Drone Remote ID + UAV OUI, Geiger Foxhunt, MT/MC chat feeds, simultaneous MT 2.8/2.7 + MC, 64-node DB, Auto-ACK, 1.83–2.80G SDR, Cloud OTA.','v0.8.39-comm'],
  ['deckrx','Field Receiver (Nano Vision group)','Original RX-only Nexus GO monitor paired to a Nano Vision recorder using a .nxkey.','v0.7.0-dev']
 ],
 D1001:[
  ['display','Control an L2 Pro','Pair the display and L2 using one file.','L2 Remote'],
  ['atlas','Display Nano Vision data','Use your recorder’s existing pairing key.','Atlas'],
  ['profile','Connect to a computer, Pi or two radios','Use a Command Center setup profile.','v0.3.0'],
  ['demo','Try the offline demo','Explore the screen without connecting radios.','v0.1.1']
 ]
};
const complete={
 standalone:'Power cycle normally. Press the top-row red × (F1) to switch between Nexus and Meshtastic chat. In chat, F2 shows nodes and F3 selects channels. W requires a serial MeshCore node. Bridging starts paused.',
 Universal:'Use USB setup below to pair both radios. Check the detected flash size there. Forwarding starts paused.',
 Micro:'Open USB setup below to pair both radios. Forwarding starts paused.',
 l2aio:'No companion radio needed! Tap SEND (or a network card) to type with the on-screen Touch QWERTY keyboard and transmit to MT, MC, or BOTH. Open S SET to change Device Name, Radio Mode, Auto-Relay, TX Power, or Brightness.',
 bridge:'Verify the region in MT UI. Open Channels → BLE nodes → PIN. Tap or hold the arrows, choose Use PIN and select your MeshCore companion. Check both channels before enabling the bridge.',
 m9aio:'No companion radio needed! Use the 37-key QWERTY: press W to compose and send to MT, MC, or BOTH (Left/Right picks target, Enter sends), S for Settings (Device Name, Mode, Auto-Relay, TX Power, Brightness), or Mute for chimes.',
 p45aio:'Ensure the rear DIP switch is set to Wireless (ON) with an antenna on the SX1262 module! Use the 800×480 touchscreen + right-hand P4 Command Rail for Touch QWERTY compose, channel/region setup, Auto-Relay, and Wi-Fi 6 Cloud OTA.',
 x2aio:'No companion radio needed! Use the 5-way D-pad + Confirm/Return buttons to navigate Home, MT/MC Chat Feeds, Traceroute, RF Suite (Sky-Spy Drone RID + Camera Recon), and 2-page Settings. Short-press Power to sleep/wake; hold 2.5s to power off.',
 m9bridge:'Allow ~30s to boot (first boot may update LR1110 firmware). Use Arrows + Enter + Del: press M for MT UI to set your region (hold FM to return), L → BLE nodes to pair MeshCore, or W / Send to compose and transmit directly to MT, MC, or both.',
 deckaio:'No companion or pairing key needed! Press W (or tap SEND) to transmit to MT, MC, or BOTH. Open S SET (tap or trackball) to edit your Device Name, Radio Mode, Auto-Relay, TX Power, or Brightness.',
 deckrx:'Check for Nexus GO. Press M for LongFast or D for adaptive CAD.',
 remote:'On the L2, pair your companion under Channels → BLE nodes → PIN. On the D1001, open Connections → L2 Remote. Check both channels, then tap Channels → D1001 → Allow remote controls on the L2.',
 display:'Choose Connections → L2 Remote on the D1001. On the paired L2, open Channels → D1001 and allow controls when ready.',
 profile:'On the D1001, select the connection you configured in the setup kit. Verify both channels before enabling the bridge.',
 atlas:'Turn off the Tab5 if it is connected to the same Nano. Start Nano Vision and tap Nexus GO Atlas on the D1001. Look for NANO LIVE.',
 demo:'The demo shows simulated traffic. It works without radios.',
 Deck:'Check for Nexus GO. Press M for LongFast or D for adaptive CAD.',
 Lab:'Look for Nexus LAB in MC FIXED. Allow time for a GPS fix outdoors.',
 Nano:'Open AIR RX and select SPLIT. Check Links for the paired receivers.',
 Tab:'Start the paired Nano Vision and check Atlas on your Tab5.',
 Xiao:'Open a serial terminal at 115200 baud. Send lowercase d for adaptive CAD or s for statistics.'
};
const fileTypes={
 group:['Pair your field devices','Already have a Nexus GO device? Load its group key. For a new group, create one key and reuse it on every device.','Load group key','Create group key'],
 remote:['Pair your L2 and D1001','Load the same profile on both devices. If your D1001 is already set up, use its original profile.','Load D1001 profile','Create a new pair'],
 atlas:['Load the Nano Vision key','Choose the .nxkey file you used to set up the recorder. This installs Atlas only and replaces any other display profile.','Load Nano key'],
 profile:['Load your connection settings','Choose private/D1001.nxprofile from the Command Center setup kit.','Load D1001 profile']
};
let board='',goal='',profile=null,group=null,fileName='',backupName='',busy=false,device=null,backup=null,action=null,timer=null,phrase='',last='',nextPair=null;
const remote=()=>['remote','display'].includes(goal);
const fileKind=()=>remote()?'remote':['profile','atlas'].includes(goal)?goal:(goal==='deckrx'||['Lab','Nano','Tab'].includes(board))?'group':'';
const key=()=>board==='Universal'?device?.key:board==='D1001'?(goal==='demo'?device.key:device.key.replace('D1001-','D1001-command-')):goal==='l2aio'?'L2aio':goal==='remote'?'L2pinRemote':goal==='bridge'?'L2pin':goal==='m9aio'?'M9aio':goal==='m9bridge'?'M9':goal==='p45aio'?'P45aio':goal==='x2aio'?'X2aio':goal==='deckaio'?'DeckAio':goal==='deckrx'?'Deck':board;
const version=()=>goal==='demo'?'0.1.1':board==='D1001'?'0.3.0':images[key()]?.version||boards[board][1];
const routeName=()=>Object.keys(routes).find(k=>routes[k]===goal)||board||'flasher';
const offline='<a href="./apps/Mesh-Nexus-L2-Pro-v0.4.3-Offline.zip" download>Offline updater</a>';
function setBusy(v){
 busy=v;
 document.dispatchEvent(new CustomEvent('nexus-busy',{detail:v}));
 for(const b of document.querySelectorAll('#setupStage button'))b.disabled=v;
 for(const link of document.querySelectorAll('a'))link.toggleAttribute('inert',v);
}
function phase(num){
 for(const [i,li] of [...$('steps').children].entries()){
  li.classList.toggle('past',i+1<num);
  if(i+1===num)li.setAttribute('aria-current','step');else li.removeAttribute('aria-current');
  li.firstElementChild.textContent=i+1<num?'✓':String(i+1);
 }
 show('devices',num===1);show('flow',num!==1);show('setupStage',num===2);show('installStage',num===3);
 text('problem','');
}
function focus(id){
 if(!$('nxIntro').open)$(id).focus({preventScroll:true});
 window.scrollTo(0,0);
}
function showHelp(){
 text('browserTitle',supported?'Ready to connect':'Use a desktop browser');
 text('reason',supported?'Your browser supports the USB connection and local file saving.':'You can browse on this device. You need a computer with USB access to install firmware.');
 $('support').showModal();
}
function drawRecovery(){
 const rec=pendingWrite(),el=$('recoveryBanner');
 if(!el)return;
 el.hidden=!rec;
 if(!rec)return;
 $('recoveryText').textContent='An earlier '+rec.mode+' on '+rec.name+(rec.backupName?' (backup: '+rec.backupName+')':'')+' was interrupted before verification finished. Reconnect in boot mode to retry or restore your .nxb backup.';
 $('recoveryLink').href='./advanced.html#'+rec.board;
}
function pairing(){
 const kind=fileKind(),loaded=!!fileName;
 show('pairStep',!!kind);show('prepare',!kind||loaded);
 if(!kind)return;
 const [title,copy,load,create]=fileTypes[kind];
 text('pairHeading',title);text('pairCopy',copy);
 show('pairCopy',!loaded);show('fileActions',!loaded);show('pairDone',loaded);
 text('pairStatus',fileName+(group?' · Group '+group.id:''));
 $('existing').querySelector('span').textContent=load;
 show('fresh',!!create);$('fresh').querySelector('span').textContent=create||'';
 const help={remote:'A new pair is for L2 Remote only. It replaces the display’s previous pairing. To keep other modes, use the <a href="./apps/Mesh-Nexus-D1001-Command-Center-v0.3.0.zip" download>full setup kit</a>.',
  group:'Keep your .nxkey file private. Changing it disconnects devices using the old key.',
  profile:'Need a profile? <a href="./apps/Mesh-Nexus-D1001-Command-Center-v0.3.0.zip" download>Download the setup kit</a> and run Setup-Windows.cmd or setup.py.',
  atlas:'To keep other display modes, load a full D1001 profile that includes your Nano key instead.'};
 $('pairTip').innerHTML=loaded?(kind==='remote'?'Keep this file private. Use it on both devices.':''):help[kind];
}
function drawSetup(){
 const d=devices[board];
 phase(2);
 $('product').src='./art/'+board+'.svg';
 text('model',d[0]);text('variant',d[2]+(goal?' · v'+version():''));
 $('advanced').href='./advanced.html#'+(board==='L2'?routeName():board);
 $('manual').href='./docs.html#'+d[3];$('manual').querySelector('span').textContent='Device guide';
 show('options',!!options[board]);
 const list=$('choices');list.replaceChildren();
 const opt=options[board]?.find(o=>o[0]===goal);
 if(options[board]){
  text('goal',opt?'Your setup':board==='Tanmatsu'?'What appears at startup?':board==='D1001'?'How will you use the display?':'What do you want to do?');
  for(const [id,label,hint,badge] of options[board]){
   if(opt&&id!==goal)continue;
   const button=document.createElement('button');button.className='option';button.dataset.id=id;
   button.innerHTML='<span><b>'+label+'</b><small>'+hint+'</small></span><span class="badge">'+badge+'</span><span class="go">'+(opt?'Change':'→')+'</span>';
   if(opt)button.setAttribute('aria-label','Change setup. Currently '+label);
   button.onclick=()=>{
    if(busy)return;
    goal=opt?'':id;resetFile();
    last=routeName();history.replaceState(null,'','#'+last);drawSetup();
   };
   list.append(button);
  }
 }
 show('prepare',false);show('pairStep',false);
 if(goal==='appfs'){
  show('prepNote',true);
  $('prepNote').innerHTML='<strong>Launcher app · Hardware testing pending</strong><br>Download this application and use BadgeLink in USB device mode. Never write this file at a flash address.<br><br><a href="./firmware/Mesh-Nexus-Tanmatsu-v0.1.0-beta.2-AppFS.bin" download>Download AppFS BIN</a> &nbsp; · &nbsp; <a href="./docs.html#tanmatsu">Installation steps →</a>';
 }else if(goal){
  text('plug',d[4]);text('bootCopy','Use a USB data cable, close other serial programs and unplug other boards. '+d[5]);
  $('boot').open=false;
  text('connectTitle','Connect your '+d[0]);
  pairing();
  show('prepNote',board==='Tanmatsu'||board==='Universal'||board==='Micro'||board==='L2'||board==='M9'||goal==='display');
  $('prepNote').innerHTML=board==='Tanmatsu'?'Beta · Hardware testing pending. <a href="./docs.html#tanmatsu">Check requirements and recovery</a>.':board==='M9'?'Beta · Hardware testing pending. Always save the full 16 MB .nxb backup first so you can restore stock firmware. <a href="./docs.html#m9">Read the ThinkNode M9 keypad &amp; test guide →</a>':board==='Universal'?'Beta · Check the <a href="./docs.html#universal">pin and flash requirements</a>. Use a dedicated MeshCore companion. Already installed? <a href="./universal.html">Open USB setup →</a>':board==='Micro'?'Beta · Hardware testing pending. The companion queue is consumed even while paused. Already flashed? <a href="./micro.html">Open USB setup →</a>':goal==='remote'?'Update an existing L2 bridge. Keep Meshtastic Wi-Fi off. If your D1001 is already paired, reuse its profile. '+offline:goal==='display'?'Use v0.4.3R on the L2. Only the display is flashed in this step.':goal==='bridge'?'For D1001 controls, choose Connect to a D1001 instead. '+offline:'';
  if(!supported){show('prepare',false);show('fileActions',false)}
 }else show('prepNote',false);
 focus('model');
}
function route(){
 if(busy){history.replaceState(null,'','#'+last);return}
 const raw=location.hash.slice(1),low=raw.toLowerCase();
 if(['apps','keys','guide','compat','m9guide'].includes(low)){location.replace('./advanced.html#'+low);return}
 const devKey=Object.keys(devices).find(k=>k.toLowerCase()===low)||'';
 const routeKey=Object.keys(routes).find(k=>k.toLowerCase()===low)||'';
 board=devKey||(routeKey?routeKey.split('-')[0]:'');
 goal=board?(routeKey?routes[routeKey]:options[board]?'':board):'';
 const canon=routeKey||devKey||raw;
 if(canon&&canon!==raw)history.replaceState(null,'','#'+canon);
 last=canon;resetFile();
 if(nextPair&&canon===nextPair.hash){profile=nextPair.profile;fileName=nextPair.name}
 nextPair=null;
 if(board)drawSetup();
 else{
  phase(1);$('advanced').href='./advanced.html';$('manual').href='./docs.html#inventory';$('manual').querySelector('span').textContent='Help me identify my device';focus('pickTitle');
 }
}
function remoteProfile(){
 // An L2-only profile uses the same record layout as the D1001 setup kit.
 const p=new Uint8Array(388),enc=new TextEncoder();
 const random=n=>Array.from(crypto.getRandomValues(new Uint8Array(n)),x=>x.toString(16).padStart(2,'0')).join('');
 p.set(enc.encode('NX3CONFIG-D1001'));p.set(enc.encode('NX-L2-'+random(4)),20);
 p.set(enc.encode(random(14)),53);p.set(enc.encode(random(32)),117);validateProfile(p);return p;
}
function resetFile(){group=profile=null;fileName=''}
async function chooseFile(create){
 if(busy||!supported)return;
 const kind=fileKind();setBusy(true);text('problem','');
 try{
  if(create){
   const isGroup=kind==='group';
   check(isGroup||kind==='remote','Choose an existing file for this device.');
   const file=await showSaveFilePicker({suggestedName:isGroup?'Nexus-GO.nxkey':'D1001.nxprofile'});
   check(!(await file.getFile()).size,'Save under a new name. Your existing file was left untouched.');
   check(file.name.toLowerCase().endsWith(isGroup?'.nxkey':'.nxprofile'),'Keep the suggested file extension.');
   if(isGroup){
    const {g,bytes}=await newGroup();await saveLocal(file,bytes);group=g;
   }else{
    const p=remoteProfile();await saveLocal(file,p);profile=p;
   }
   fileName=file.name;
  }else{
   const isGroup=kind==='group'||kind==='atlas';
   const [file]=await showOpenFilePicker({multiple:false,types:[{
    description:isGroup?'Nexus GO group key':'D1001 profile',
    accept:{'application/octet-stream':[isGroup?'.nxkey':'.nxprofile']}
   }]});
   const f=await file.getFile();
   if(isGroup){
    check(f.size<=1024&&/\.nxkey$/i.test(f.name),'Choose the .nxkey you saved for your group.');
    const g=await importGroup(new Uint8Array(await f.arrayBuffer())).catch(()=>{throw Error('This group key is invalid. Choose the original .nxkey file.')});
    if(kind==='atlas')profile=atlasProfile(g);else group=g;
   }else{
    check(f.size===388&&/\.nxprofile$/i.test(f.name),'Choose the D1001.nxprofile from your setup folder.');
    const p=new Uint8Array(await f.arrayBuffer());validateProfile(p);profile=p;
   }
   fileName=f.name;
  }
  pairing();
 }catch(e){resetFile();pairing();text('problem',e.name==='AbortError'?'File selection cancelled. Choose a file when ready.':e.message)}
 finally{setBusy(false)}
 if(fileName)$('connect').focus();
}
function update(title,message,controls=[]){
 text('task',title);text('message',message);
 for(const id of ['universalSetup','microSetup','meter','backup','review','write','cancel','retry','nextDevice','done'])show(id,controls.includes(id));
 $('meter').removeAttribute('value');text('readout','');text('problem','');
}
function rate(f){const p=Math.max(0,Math.min(100,f*100));$('meter').value=p;text('readout',p>=100?'100%':p.toFixed(1)+'%')}
async function firmware(k){
 const r=await fetch('./firmware/'+k+'.nx',{cache:'no-store'});
 check(r.ok,'Could not download the firmware. Check your connection and retry.');
 return new Uint8Array(await r.arrayBuffer());
}
async function finish(title,msg,completeOK=false){
 clearTimeout(timer);action=null;backup=null;
 const active=device;device=null;
 update('Disconnecting…','Release any boot buttons.');
 await close(active);setBusy(false);
 if(completeOK&&remote()){
  text('nextDevice',goal==='remote'?'Set up the D1001 next':'Set up the L2 Pro next');
  $('nextDevice').onclick=()=>{
   const hash=goal==='remote'?'D1001-remote':'L2-remote';
   nextPair={hash,profile,name:fileName};
   location.hash=hash;
  };
  msg+=' If the other device already uses this profile, you’re done. Otherwise, switch USB cables and continue here to reuse the same file.';
 }
 update(title,msg,completeOK?(board==='Universal'?['universalSetup','done']:board==='Micro'?['microSetup','done']:remote()?['nextDevice','done']:['done']):['retry','done']);
 if(completeOK){text('done','Choose another device →')}else text('done','Choose a different device');
 $('task').focus();
}
async function start(){
 if(busy||!supported||!board||!goal||goal==='appfs'||(fileKind()&&!fileName))return;
 setBusy(true);phase(3);show('saved',false);text('variant',(options[board]?.find(o=>o[0]===goal)?.[1]||'Firmware')+' · v'+version()+(fileName?' · '+fileName:''));
 update('Choose the USB port','Select the port for your '+devices[board][0]+' in the browser window.',['meter']);focus('task');
 try{
  const port=await navigator.serial.requestPort();
  update('Checking your device','Checking the chip and flash size before reading the firmware.',['meter']);
  device=await connect(port,board);
  const k=key();
  text('variant',$('variant').textContent+' · '+device.description);
  const target=await assemble(board,device.rev,await firmware(k),profile?{profile}:group,k,device.size);
  update('Reading your device',board==='M9'?'Reading 16 MB backup over CH340 USB-serial. Keep USB connected and this tab in the foreground (about 4–7 minutes at 460800 baud).':'Keep USB connected and this tab open. This can take a few minutes.',['meter']);
  const old=await readAll(device,rate);
  const isAio=['L2aio','M9aio','X2aio','DeckAio','P45aio'].includes(k);
  action=(board==='L2'&&!isAio)?await planL2(old,target,k):plan(board,old,target);
  if(action.mode==='current')return await finish('Already up to date','The selected firmware and pairing match. '+complete[goal],true);
  if(action.mode==='install'&&board==='L2'&&!isAio)action=await fullL2(action,await firmware('L2fs'));
  if(action.mode==='install'&&board==='M9'&&!isAio)action=await fullL2(action,await firmware('M9fs'),'M9','M9fs');
  backup=await snapshot(device,old);
  update('Save a backup','Save your current firmware to a new file. Keep it private. You can restore it on this device if needed.',['backup','cancel']);
 }catch(e){
  const cancel=e.name==='NotFoundError'||e.name==='AbortError';
  if(board==='L2'&&e.message.startsWith('Install the standalone bridge'))return await finish('Install the bridge first','Nothing was written. Choose Change, select Bridge two radios and install v0.4.3. Finish Meshtastic setup before returning to this update.');
  await finish(cancel?'No port selected':'Couldn’t prepare the install',cancel?'Nothing was written. Connect the board and choose its USB port when ready.':e.message+' Nothing was written.');
 }
}
async function save(){
 if(!device||!action||!backup||$('backup').disabled||$('backup').hidden)return;
 $('cancel').disabled=$('backup').disabled=true;text('problem','');
 try{
  const file=await showSaveFilePicker({suggestedName:board+'-'+device.uid.replace(/:/g,'').slice(-4)+'-'+new Date().toISOString().replace(/\D/g,'').slice(0,14)+'.nxb'});
  check(!(await file.getFile()).size,'Choose a new name. Your existing file was left untouched.');
  check(/\.nxb$/i.test(file.name),'Keep the .nxb extension so you can restore this backup.');
  await saveLocal(file,backup);backup=null;backupName=file.name;
  text('saved','✓ Backup verified · '+file.name);show('saved',true);
  const full=action.mode==='install';
  const notice=full&&board==='Tanmatsu'?'Replaces the P4 interface, launcher, app partitions and settings. Keep the verified backup to restore your old setup. The C6 radio stays unchanged.':full?'This replaces firmware, partitions and device settings.'+((board==='L2'||board==='M9')?' It also resets Meshtastic files and Bluetooth pairings.':''):action.removesRemote?'This removes D1001 remote controls. Cancel and choose Connect to a D1001 to keep them.':'Only the application will be updated.';
  const pairingInfo=remote()?' This pairs the device with your chosen profile. Remote controls start locked.':profile?' This replaces the current display profile with '+validateProfile(profile)+'.':group?' Wireless group '+group.id+' will be used.':'';
  update(full?'Review full installation':'Review update',notice+pairingInfo,['review','write','cancel']);
  phrase=full?'INSTALL '+board.toUpperCase():'';
  $('check').checked=false;$('typed').value='';$('write').disabled=true;
  text('checkCopy','I’ve checked that the connected device is the '+devices[board][0]+'.');
  show('typeLabel',full);text('typeText',full?'Type '+phrase+' to confirm the reset.':'');
  text('write',full?'Install firmware and reset settings':'Install update');
  timer=setTimeout(()=>finish('Review timed out','No changes were made. Connect again when ready.'),300000);
 }catch(e){text('problem',e.name==='AbortError'?'Backup cancelled. Save a backup to continue or cancel setup.':e.message)}
 finally{$('cancel').disabled=$('backup').disabled=false}
}
function ready(){return !$('review').hidden&&!!device&&!!action&&!backup&&$('check').checked&&(!phrase||$('typed').value.trim().toUpperCase()===phrase)}
async function commit(){
 if(!ready())return;
 clearTimeout(timer);update('Installing firmware','Leave USB connected until verification finishes.',['meter']);
 markWriteStart({board,name:devices[board][0],mode:action.mode,version:version(),backupName});
 const port=device.port;
 try{
  await write(device,action,rate);
  clearWriteMark();
  let bootNote='';
  if(board==='M9'&&port){
   update('Verifying device boot…','Rebooting ThinkNode M9 and checking 115200-baud serial output.',['meter']);
   const active=device;device=null;
   await close(active);
   const boot=await verifyBoot(port,board);
   if(boot.summary)bootNote=' '+boot.summary;
  }
  await finish('Installation verified','Release any boot buttons. Restart if needed. '+complete[goal]+bootNote,true);
 }catch(e){await finish('Couldn’t verify the installation',e.message+' Keep your backup. Reconnect in boot mode to retry or restore it under Advanced & restore.')}
}
for(const [id,[name,role]] of Object.entries(devices)){
 const link=document.createElement('a');link.href='#'+id;link.dataset.board=id;
 link.innerHTML='<span class="photo"><img src="./art/'+id+'.svg" alt=""></span><span class="name"><b>'+name+'</b><span>'+role+'</span></span><span class="go" aria-hidden="true">→</span>';
 $('models').append(link);
}
$('existing').onclick=()=>chooseFile(false);$('fresh').onclick=()=>chooseFile(true);
$('replace').onclick=()=>{resetFile();pairing();$('existing').focus()};
$('connect').onclick=start;$('backup').onclick=save;
$('check').onchange=$('typed').oninput=()=>{$('write').disabled=!ready()};
$('write').onclick=commit;
$('cancel').onclick=()=>finish('Cancelled','Nothing was written. You can disconnect now.');
$('retry').onclick=()=>{drawSetup();if(fileName)pairing()};
$('cap').onclick=showHelp;$('gotit').onclick=()=>$('support').close();
text('captext',supported?'USB supported':'Browser help');$('cap').classList.toggle('no',!supported);
show('unsupported',!supported);
window.addEventListener('beforeunload',e=>{if(busy){e.preventDefault();e.returnValue=true}});
window.addEventListener('hashchange',route);
document.addEventListener('click',e=>{if(busy&&e.target.closest('a'))e.preventDefault()});
if($('recoveryDismiss'))$('recoveryDismiss').onclick=()=>{clearWriteMark();drawRecovery()};
decorate();drawRecovery();route();
