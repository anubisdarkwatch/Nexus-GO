'use strict';
const $=id=>document.getElementById(id), articles=[...document.querySelectorAll('article')],nav=[...$('chapters').querySelectorAll('a')],q=$('q');
const norm=s=>s.toLowerCase().replace(/[–‑-]/g,' ').replace(/\s+/g,' ').trim();
const content=articles.map(a=>[...a.querySelectorAll('h1,h2,p,tr,aside,pre,.pathTitle')].map(el=>el.tagName==='TR'?[...el.cells].map(c=>c.textContent).join(' · '):el.textContent));
function menu(on){
 $('chapters').classList.toggle('open',on);
 $('toggle').setAttribute('aria-expanded',on);
}
function read(){
 const key=location.hash.slice(1).toLowerCase(),i=Math.max(0,articles.findIndex(a=>a.id.toLowerCase()===key));
 menu(false);$('results').hidden=true;q.value='';
 articles.forEach((a,n)=>{a.hidden=n!==i;nav[n].toggleAttribute('aria-current',i===n);if(i===n)nav[n].setAttribute('aria-current','page')});
 document.title=articles[i].querySelector('h1').textContent+' | Mesh Nexus Field Guide';
 if(innerWidth>820)$('chapters').scrollTop=nav[i].offsetTop-$('chapters').clientHeight/2;
 window.scrollTo(0,0);
}
function search(){
 const words=norm(q.value).split(' ').filter(Boolean);
 if(!words.length){read();return}
 menu(false);
 const hits=$('hits');hits.replaceChildren();
 const found=[];
 articles.forEach((a,i)=>{
  a.hidden=true;
  const rows=content[i],text=norm(rows.join(' '));
  if(!words.every(w=>text.includes(w)))return;
  const score=t=>words.filter(w=>norm(t).includes(w)).length;
  const line=rows.slice(1).sort((a,b)=>score(b)-score(a))[0];
  const el=document.createElement('a');el.href='#'+a.id;
  const title=document.createElement('b');title.textContent=rows[0];
  const summary=document.createElement('p');summary.textContent=line;
  el.append(title,summary);found.push([score(rows[0])*10+score(line),el]);
 });
 for(const [,el] of found.sort((a,b)=>b[0]-a[0]))hits.append(el);
 $('matches').textContent=found.length?found.length+(found.length===1?' chapter':' chapters'):'No matches';
 if(!found.length)hits.textContent='Try the model name, a status such as WAIT RX, or a shorter search.';
 $('results').hidden=false;window.scrollTo(0,0);
}
q.addEventListener('input',search);
q.addEventListener('keydown',e=>{if(e.key==='Escape')read();if(e.key==='Enter')$('hits').querySelector('a')?.click()});
$('toggle').onclick=()=>menu(!$('chapters').classList.contains('open'));
window.addEventListener('hashchange',read);
document.addEventListener('click',e=>{
 const a=e.target.closest('a[href^="#"]');
 if(a&&!e.ctrlKey&&!e.metaKey&&!e.shiftKey){e.preventDefault();if(a.hash!==location.hash)history.pushState(null,'',a.hash);read()}
});
if('scrollRestoration' in history)history.scrollRestoration='manual';
read();

const mode=$('mode');
function setLight(on){
 document.documentElement.classList.toggle('light',on);
 mode.textContent=on?'Dark mode':'Light mode';
 try{localStorage.setItem('nx.reading',on?'light':'dark')}catch{}
}
try{setLight(localStorage.getItem('nx.reading')==='light')}catch{}
mode.onclick=()=>setLight(!document.documentElement.classList.contains('light'));
$('print').onclick=()=>{if(!$('results').hidden)read();window.print()};
for(const pre of document.querySelectorAll('pre')){
 const b=document.createElement('button');
 b.className='copy';b.textContent='Copy';pre.after(b);
 b.onclick=async()=>{
  try{await navigator.clipboard.writeText(pre.textContent);b.textContent='Copied'}
  catch{const range=document.createRange();range.selectNodeContents(pre);const sel=getSelection();sel.removeAllRanges();sel.addRange(range);b.textContent='Selected · copy manually'}
  setTimeout(()=>b.textContent='Copy',2100);
 };
}
const term=new URLSearchParams(location.search).get('q');
if(term&&!location.hash){q.value=term.slice(0,100);history.replaceState(null,"",location.pathname);search()}
