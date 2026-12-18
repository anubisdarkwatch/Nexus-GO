// Command Center startup sequence. Independent of device selection and USB permissions.
(()=>{
 const $=id=>document.getElementById(id);
 const modal=$('nxIntro'),reduce=matchMedia('(prefers-reduced-motion: reduce)');
 const atlas=new Image(),layer=modal.querySelector('canvas'),seal=modal.querySelector('img');
 const pref='meshNexusFlasher.';
 function get(k){try{return localStorage.getItem(pref+k)}catch{return null}}
 function save(k,v){try{localStorage.setItem(pref+k,v)}catch{}}
 let mode=get('rain'),busy=false,visible=true,header=null,raf=0,timer=0,last=-100;
 if(!['subtle','darkwatch','off'].includes(mode))mode='subtle';
 function paint(t){
  if(t-last<48){raf=requestAnimationFrame(paint);return}
  last=t;
  const intro=modal.open, c=intro?layer:header;
  if(!c)return;
  const ctx=c.getContext('2d');
  if(!ctx)return;
  const w=c.clientWidth,h=c.clientHeight;
  if(w!==c.width||h!==c.height){c.width=w;c.height=h}
  ctx.clearRect(0,0,w,h);
  const rich=mode==='darkwatch';
  const spacing=intro?35:28;
  for(let i=0;i<w/spacing;i++){
   if(!intro&&!rich&&i%3===1)continue;
   const dy=(t*(.037+(i*13%11)*.007)*(intro?1:rich?.94:.54)+i*149)%(h+430)-60;
   for(let j=0;j<12;j++){
    const y=dy-j*(intro?30:25);
    if(y < -30||y>h)continue;
    ctx.globalAlpha=(12-j)*(intro?.038:rich?.048:.025);
    ctx.drawImage(atlas,(i*7+j*3)%16*40,0,40,40,spacing*i,y,intro?26:21,intro?26:21);
   }
  }
  raf=requestAnimationFrame(paint);
 }
 function update(){
  cancelAnimationFrame(raf);
  if(document.hidden||busy||reduce.matches||mode==='off'||!atlas.naturalWidth){
   for(const c of [layer,header])if(c)c.getContext('2d')?.clearRect(0,0,c.width,c.height);
   return;
  }
  if(modal.open||(visible&&header))raf=requestAnimationFrame(paint);
 }
 function dismiss(){
  clearTimeout(timer);
  if(modal.open)modal.close();
  update();
 }
 function reveal(){
  if(!modal.open||!modal.classList.contains('waiting'))return;
  clearTimeout(timer);modal.classList.remove('waiting');
  timer=setTimeout(dismiss,2550);
 }
 function play(){
  if(busy||document.hidden||reduce.matches||!modal.showModal||modal.open)return;
  modal.classList.add('waiting');
  modal.showModal();$('nxSkip').focus({preventScroll:true});
  timer=setTimeout(reveal,1200);
  if(seal.complete)reveal();
  update();
 }
 seal.addEventListener('load',reveal);
 seal.addEventListener('error',reveal);
 modal.addEventListener('click',dismiss);
 modal.addEventListener('cancel',dismiss);
 document.addEventListener('visibilitychange',()=>document.hidden?dismiss():update());
 document.addEventListener('nexus-busy',e=>{
  busy=e.detail;
  $('nxReplay').disabled=busy;
  $('appearance').disabled=busy;
  if(busy)dismiss();else update();
 });
 atlas.onload=update;atlas.src='./art/glyphs.png';
 let seen=false;
 try { seen=sessionStorage.getItem('nexus.intro.seen')==='yes' } catch {}
 if(!seen && get('intro')!=='off'){
  play();
  if(modal.open)try{sessionStorage.setItem('nexus.intro.seen','yes')}catch{}
 }
 document.addEventListener('DOMContentLoaded',()=>{
  header=$('headerRain');
  const choices=document.querySelectorAll('[data-rain]');
  function sync(){
   for(const b of choices){b.setAttribute('aria-pressed',b.dataset.rain===mode);b.disabled=reduce.matches}
   $('nxReplay').hidden=reduce.matches;
   $('motionNote').hidden=!reduce.matches;
   $('nxAuto').disabled=reduce.matches;
   update();
  }
  $('nxAuto').checked=get('intro')!=='off';
  $('nxAuto').onchange=e=>save('intro',e.target.checked?'on':'off');
  for(const b of choices)b.onclick=()=>{mode=b.dataset.rain;save('rain',mode);sync()};
  $('appearance').onclick=()=>$('theme').showModal();
  $('themeClose').onclick=$('themeDone').onclick=()=>$('theme').close();
  $('nxReplay').onclick=play;
  reduce.addEventListener('change',()=>{dismiss();sync()});
  sync();
  if('IntersectionObserver' in window)new IntersectionObserver(([entry])=>{
   visible=entry.isIntersecting;update();
  }).observe(header);
 });
})();
