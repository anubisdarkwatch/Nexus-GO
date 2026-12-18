const icons={
 chip:'M6 4h12q2 0 2 2v12q0 2-2 2H6q-2 0-2-2V6q0-2 2-2ZM9 9h6v6H9zM9 2v2m6-2v2M9 20v2m6-2v2M2 9h2m-2 6h2M20 9h2m-2 6h2',
 apps:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
 book:'M12 6Q7 3 2 5v14q5-2 10 1 5-3 10-1V5q-5-2-10 1v14',
 git:'M9 21v-3q0-2 1-2.5C6 15 3 14 3 9q0-2 1.6-3.5Q4 4 5 2q2 0 4 1.6a14 14 0 016 0Q17 2 19 2q1 2 .4 3.5Q21 7 21 9c0 5-3 6-7 6.5q1 .5 1 2.5v3M9 19Q5 20 4 17l-2-1',
 shield:'M12 2 3 6v5q0 7 9 11 9-4 9-11V6zM8 12l3 3 5-6',
 sliders:'M3 6h4m4 0h10M3 18h10m4 0h4M9 4a2 2 0 100 4 2 2 0 000-4ZM15 16a2 2 0 100 4 2 2 0 000-4ZM3 12h12m4 0h2M17 10a2 2 0 100 4 2 2 0 000-4Z',
 download:'M12 3v12m-5-5 5 5 5-5M3 15v4q0 2 2 2h14q2 0 2-2v-4',
 restore:'M3 4v5h5M3 9a9 9 0 1 1 1 9M12 7v5l3 2',chevron:'M6 9l6 6 6-6',plus:'M12 5v14M5 12h14',
 folder:'M3 18V6a2 2 0 012-2h5l2 3h7a2 2 0 012 2v2M3 19l3-8h16l-3 9H4q-1 0-1-1Z',
 plug:'M9 3v5m6-5v5M5 8h14M7 8v4a5 5 0 0010 0V8M12 17v5',
 usb:'M12 18V2l-2.5 3m2.5-3 2.5 3M12 16 6 12v-2M12 13l6-4V7M6 7a1.5 1.5 0 100 3 1.5 1.5 0 000-3ZM16.5 4h3v3h-3zM12 18a2 2 0 100 4 2 2 0 000-4Z',
 lock:'M5 10h14v11H5zM8 10V7a4 4 0 018 0v3M12 15v2',check:'M5 12l5 5L20 7'
};
export function decorate(){
 for(const el of document.querySelectorAll('[data-i]')){
  el.innerHTML='<svg viewBox="0 0 24 24" aria-hidden="true" width="20" height="20" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linejoin="round" stroke-linecap="round"><path d="'+icons[el.dataset.i]+'"/></svg>';
 }
}
export function landscape(canvas){
 const ctx=canvas.getContext('2d');
 if(!ctx)return;
 function draw(){
  const w=canvas.clientWidth,h=canvas.clientHeight,d=Math.min(2,devicePixelRatio||1);
  if(!w||!h)return;
  canvas.width=w*d;canvas.height=h*d;ctx.scale(d,d);
  const node=(x,y,r)=>{
   const g=ctx.createRadialGradient(x,y,0,x,y,r*6);
   g.addColorStop(0,'#ffbcc0');g.addColorStop(.16,'#ff172ede');g.addColorStop(.48,'#fd022f50');g.addColorStop(1,'#ff0f2d00');
   ctx.fillStyle=g;ctx.fillRect(x-r*6,y-r*6,12*r,12*r);ctx.beginPath();ctx.arc(x,y,r*.65,0,7);ctx.fillStyle='#fff4f3';ctx.fill();
  };
  let seed=103;
  const rand=()=>((seed=seed*16807%2147483647)/2147483647);
  for(let i=0;i<270;i++){ctx.fillStyle='rgba(255,84,99,'+rand()*.7+')';ctx.fillRect((.4+rand()*.6)*w,rand()*h,1.3,1.3)}
  const gaussian=t=>Math.exp(-t*t);
  const pt=(u,z)=>{
   const x=u+.15*z*(u-.84)+.015*Math.sin(z*4+u*11);
   const y=.73+z*.5-.49*gaussian((x-.765+.107*z)/.068)*gaussian((z-.28)/.46)-.43*gaussian((x-.963-.028*z)/.08)*gaussian((z-.5)/.42)
    -.14*Math.sin(x*24-7*z+1)-.06*Math.cos(38*x+z*10)-.053*Math.sin(60*x-1.8*z);
   return [w*x,h*y];
  };
  let prior;
  for(let j=0;j<=36;j++){
   const z=j/36;
   const row=Array.from({length:92},(_,i)=>pt(.35+i*.008,z));
   ctx.beginPath();ctx.moveTo(...row[0]);for(const p of row)ctx.lineTo(...p);
   ctx.strokeStyle='rgba(255,27,58,'+(.26+.5*gaussian((z-.38)/.26))+')';ctx.lineWidth=.78;ctx.stroke();
   ctx.lineTo(w*1.1,h*1.8);ctx.lineTo(0,h*1.8);ctx.closePath();ctx.fillStyle='#32000d36';ctx.fill();
   if(prior){
    ctx.beginPath();
    row.forEach((p,i)=>{ctx.moveTo(...p);ctx.lineTo(...prior[i]);if(i&&j%2===0)ctx.lineTo(...row[i-1])});
    ctx.strokeStyle='#ff264c79';ctx.lineWidth=.58;ctx.stroke();
   }
   for(const [x,y] of row)if(rand()<.048)node(x,y,.5+rand()*.65);
   prior=row;
  }
  const pts=[[.48,.59],[.558,.37],[.61,.69],[.646,.49],[.736,.148],[.783,.48],[.856,.33],[.891,.69],[.963,.22],[1.04,.52]].map(([x,y])=>[x*w,y*h]);
  ctx.strokeStyle='#ff486489';ctx.lineWidth=.85;ctx.beginPath();
  pts.forEach((a,i)=>{for(const b of pts.slice(i+1,i+3)){ctx.moveTo(...a);ctx.lineTo(...b)}});ctx.stroke();
  pts.forEach(([x,y],i)=>node(x,y,i%3===1?3.6:2.35));
  ctx.globalCompositeOperation='destination-in';
  const fade=ctx.createLinearGradient(0,0,w,0);fade.addColorStop(.36,'transparent');fade.addColorStop(.65,'white');fade.addColorStop(1,'#ffffffb0');ctx.fillStyle=fade;ctx.fillRect(0,0,w,h);
 }
 new ResizeObserver(draw).observe(canvas);
}
