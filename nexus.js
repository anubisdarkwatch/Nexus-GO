import { decorate } from './graphics.js?v=130';
import { boards } from './catalog.js?v=1948';

const byId = id => document.getElementById(id);
decorate();
const menu = byId('menu'), links = byId('links');
function toggleMenu(open) {
  menu.setAttribute('aria-expanded', String(open));
  links.classList.toggle('open', open);
}
menu.onclick = () => toggleMenu(!links.classList.contains('open'));
document.addEventListener('click', e => { if (!menu.contains(e.target)) toggleMenu(false); });
document.addEventListener('keydown', e => { if(e.key === 'Escape') toggleMenu(false); });
function select(group, render) {
  const buttons = [...byId(group).querySelectorAll('button')];
  function update(i) {
    buttons.forEach((b,j) => b.setAttribute('aria-pressed',String(i===j)));
    render(i);
  }
  buttons.forEach((b,i) => b.onclick = () => update(i));
  update(0);
}
const paths = [
 ['No radios required','Download Mesh Nexus USB and extract the ZIP. Run Start Beta.bat on Windows or sh start.sh on macOS and Linux. Choose 1, then simulate a message with forwarding paused.','desktop','Open the desktop guide', [['MT input','console'],['Simulator','desktop'],['MC output','proof']], 'Simulated forwarding • Enable to test both directions'],
 ['Two gateway radios','Plug a native Meshtastic radio and a MeshCore USB Companion into the same computer. Choose 4 to check ports, then restart and choose 2. Map private channels with SET. Confirm with START.','proof','Test both directions',[['MT radio','desktop'],['USB bridge','console'],['MC radio','desktop']], 'USB • Add one independent client per side to verify delivery'],
 ['One receiver','Fit an antenna and use a spare US 915 MHz receiver. Select an adaptive mode to sample two profiles, or stay on one for continuous reception. A radio can miss packets while tuned elsewhere.','deck','Set up a T-Deck Plus',[['LoRa signals','overview'],['T-Deck Plus','deck'],['Packet counts','logs']], 'Receive only • No messages cross between networks'],
 ['Two receivers and a recorder','Use one group key for a T-Deck Plus, W10 and Nano Vision. Choose SPLIT, verify both links and start a session on the recorder. Add Tab5 Atlas to view a route when position data is available.','split','Record a session',[['Deck + W10','pairing'],['Nano Vision','nano'],['Tab5 Atlas','atlas']], 'Wireless reporting • Tab5 is optional']
];
select('purpose', i => {
  const [title, description, chapter, label, nodes, caption] = paths[i];
  byId('steps').innerHTML = '<h3>'+title+'</h3><p>'+description+'</p><a href="docs.html#'+chapter+'">'+label+' →</a>';
  byId('diagram').innerHTML = '<div>'+nodes.map(([name, id]) => '<a href="docs.html#'+id+'">'+name+'</a>').join('<span>'+(i===1?'↔':'→')+'</span>')+'</div><p>'+caption+'</p>';
});
const devices = [
 ['Tanmatsu',1,'tanmatsu','Tanmatsu','Keyboard console · Beta','0.1.0-beta.2','Press F1 to switch between Nexus and Meshtastic chat. Add a wired MeshCore serial companion for two-way bridging.'],
 ['Universal',1,'universal','ESP32-S3 Universal Bridge','Radio bridge · Beta','0.1.0-beta.1','Generic boards with two external radios. The flasher detects the capacity.'],
 ['Micro',1,'micro','XIAO S3 Micro Bridge','Radio bridge · Beta','0.1.0-beta.1','Bare XIAO with two external radios. Meshtastic over Wi-Fi and MeshCore over Bluetooth.'],
 ['L2',1,'l2','Wio Tracker L2 Pro','All-in-One or BLE bridge','0.8.47-aio (USB IQ + Phone Companion) · 0.4.3 BLE','Standalone Touch QWERTY MT+MC (Phone Web Companion, Encrypted MT/MC DMs, Polar Radar, Sky-Spy Drone/Cam Recon, Geiger Foxhunt, Dual MT 2.8/2.7 + MC, 1.83–2.8G SDR, Cloud OTA) or BLE bridge.'],
 ['M9',1,'m9','Elecrow ThinkNode M9','All-in-One or BLE bridge','0.8.47-aio (USB IQ + Phone Companion) · 0.4.1 BLE','LR1110 + 37-key QWERTY · Standalone MT+MC (Phone Web Companion, Encrypted MT/MC DMs, Polar Radar, Sky-Spy, Geiger Buzzer Foxhunt, Dual MT 2.8/2.7 + MC, 1.83–2.8G SDR) or BLE bridge.'],
 ['X2',1,'x2','Seeed SenseCAP MeshPager X2','All-in-One LR2021 Handheld','0.8.47-aio (LR2021 + USB IQ + Phone)','ESP32-S3 + Semtech LR2021 · 2.0″ 320×240 IPS + 5-way D-pad · Phone Web Companion, D-Pad Keyboard, Encrypted MT/MC DMs, Polar Radar, Dual MT 2.8/2.7 + MC EDF CAD, Sky-Spy, Cloud OTA.'],
 ['P45',1,'p45','Elecrow CrowPanel 5″ P4','All-in-One 800×480 Deck','0.8.47-aio (Phone Companion + DMs)','ESP32-P4 v1.0/v1.2 + SX1262 Addon · 5″ 800×480 IPS Touch QWERTY + Phone Web Companion, Encrypted MT/MC DMs, Polar Radar, Sky-Spy UAV OUI Recon, Geiger Foxhunt, Dual MT 2.8/2.7 + MeshCore.'],
 ['Pi',1,'whisplay','Pi 5 + Whisplay Plus','USB bridge','0.6.0 preview 1','Touch display with two USB gateways.'],
 ['Deck',2,'deck','LILYGO T-Deck Plus','All-in-One or Receiver','0.8.47-comm (USB IQ + Phone Companion) · 0.7.0-dev RX','SX1262 · Standalone MT+MC communicator (Phone Web Companion, Encrypted MT/MC DMs, Polar Radar, Sky-Spy, Geiger Foxhunt, Dual MT 2.8/2.7 + MC, 1.83–2.8G SDR, Cloud OTA) or RX monitor.'],
 ['Lab',2,'w10','Meshnology W10 LAB','Receiver','0.4.0-atlas','E22-900MM22S · GPS route data.'],
 ['Xiao',2,'xiao','XIAO S3 + Wio SX1262','Serial receiver','0.2.3-dev','B2B kit · Standalone USB counters.'],
 ['Nano',3,'nano','Nano Vision','Recorder','0.7.0','1.47″ display · Record sessions to SD.'],
 ['Tab',4,'tab5','M5Stack Tab5 Atlas','Display','0.2.0','Early P4 · View Nano sessions and maps.'],
 ['D1001',4,'d-live','reTerminal D1001','Command Center','0.3.0','Wi-Fi bridge, desktop and Pi remotes, Nano Atlas and demo.']
];
select('filters', filter => {
  byId('hardware').innerHTML = devices.filter(d=>!filter||d[1]===filter).map(([id,group,chapter,name,role,version,desc])=>{
    const pi=id==='Pi';
    const image=pi?'pi.webp':id==='D1001'?'command.png':id+'.svg';
    const spec=pi?'64-bit Desktop':boards[id][3].join(' / ')+' MB';
    return '<article><a href="docs.html#'+chapter+'"><div class="device"><img loading="lazy" src="art/'+image+'" alt=""></div><small>'+role+' · '+spec+'</small><h3>'+name+'</h3><p>'+desc+'</p><p class="version">v'+version+'</p></a><div class="actions"><a href="docs.html#'+chapter+'">Guide →</a><a href="'+(pi?'#downloads':'./#'+id)+'">'+(pi?'Pi download':'Flasher')+' ↗</a></div></article>';
  }).join('');
});
