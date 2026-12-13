'use strict';
const $=id=>document.getElementById(id);
const presets={off:0,subtle:.15,standard:.32,darkwatch:.55};
const media=matchMedia('(prefers-reduced-motion: reduce)');
const canvas=$('rain'),ctx=canvas.getContext('2d');
let timer=null,columns=[];
function load(k,f){try{return localStorage.getItem(k)||f}catch{return f}}
function save(k,v){try{localStorage.setItem(k,v)}catch{}}
$('preset').value=load('nexus.rain','subtle');
if(!( $('preset').value in presets))$('preset').value='subtle';
$('gold').checked=load('nexus.gold','false')==='true';
function resize(){canvas.width=innerWidth;canvas.height=innerHeight;columns=Array.from({length:Math.ceil(innerWidth/22)},()=>Math.random()*innerHeight)}
function stop(){if(timer!==null)clearInterval(timer);timer=null;ctx.clearRect(0,0,canvas.width,canvas.height)}
function start(){stop();let intensity=presets[$('preset').value];if(!intensity||media.matches||document.hidden)return;resize();timer=setInterval(()=>{ctx.fillStyle='rgba(8,6,8,.22)';ctx.fillRect(0,0,canvas.width,canvas.height);ctx.font='18px serif';const glyphs=Array.from('𓂀𓃣𓆣𓋹𓊹𓇳𓅓𓏏');columns.forEach((y,i)=>{ctx.fillStyle=$('gold').checked&&Math.random()<.02?'rgba(210,155,55,.5)':'rgba(240,35,65,'+intensity+')';ctx.fillText(glyphs[Math.floor(Math.random()*glyphs.length)],i*22,y);columns[i]=y+7;if(y>canvas.height&&Math.random()<.12)columns[i]=0})},65)}
$('preset').addEventListener('change',()=>{save('nexus.rain',$('preset').value);start()});
$('gold').addEventListener('change',()=>save('nexus.gold',String($('gold').checked)));
media.addEventListener('change',start);document.addEventListener('visibilitychange',start);window.addEventListener('resize',start);start();
$('demo').onclick=()=>{$('mode').textContent='SIMULATED DATA · NO RF';$('state').textContent='Demo only — bridge paused';$('mt').textContent='24';$('mc').textContent='18';$('rf').textContent='Sample RSSI: MT −64 dBm / MC −71 dBm';$('scheduler').textContent='Scheduler: simulated';};
$('clear').onclick=()=>{$('mode').textContent='OFFLINE DEMO · NO RADIO CONTROL';$('state').textContent='Not connected';$('mt').textContent='—';$('mc').textContent='—';$('rf').textContent='No live telemetry available.';$('scheduler').textContent='Scheduler: not connected';};
