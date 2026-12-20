from pathlib import Path
p=Path(__file__).resolve().parent
read=lambda n:(p/n).read_text()
view=read('monitor.html')
script=read('monitor.js')
panel="""<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Mesh Nexus | Micro Bridge</title><style>"""+read('micro.css').split('}*',1)[1].replace('{box-sizing','*{box-sizing',1)+"""</style><body><main><header><b>MESH NEXUS</b><small>MICRO BRIDGE</small></header><span class="tag">Local console / Beta</span><h1>Bridge activity</h1><p id="error" role="alert"></p>"""+view+"""<footer>Only selected broadcast channels are linked. A drop pauses the bridge. Use USB setup to change settings.</footer></main><script>"""+script+"""
const key=location.hash.slice(1);
let active=false;
async function poll(cmd='status'){
 if(active)return; active=true;$('toggle').disabled=true;
 try{
  if(!/^[0-9a-f]{32}$/.test(key))throw Error('Use the private dashboard link in USB setup.');
  const r=await fetch('/'+cmd,{method:cmd==='status'?'GET':'POST',headers:{'X-Nexus-Key':key},signal:AbortSignal.timeout(12000)});
  if(!r.ok)throw Error('Reconnect via USB to get the current dashboard link.');
  show(await r.json());text('error','');
 }catch(e){text('error',e.message);$('monitor').hidden=true;current=null}
 finally{active=false}
}
$('toggle').onclick=()=>{const cmd=decision();if(cmd)poll(cmd)};
poll();setInterval(()=>poll(),4000);
</script></body></html>"""
(p.parent/'src/dashboard.h').write_text('const char panelHtml[] PROGMEM=R"MICRO('+panel+')MICRO";\n')
generic=panel.replace("MICRO BRIDGE","UNIVERSAL BRIDGE").replace("Micro Bridge","Universal Bridge")
(p.parent/'src/universal_dashboard.h').write_text('const char panelHtml[] PROGMEM=R"UNIVERSAL('+generic+')UNIVERSAL";\n')
if __name__=='__main__':
 import sys
 if len(sys.argv)>1:
  out=Path(sys.argv[1])
  (out/'micro.html').write_text(read('micro.html').replace('<!--MONITOR-->',view))
  (out/'micro.js').write_text(script+read('usb.js'))
  (out/'micro.css').write_text(read('micro.css'))

  (out/'universal.html').write_text(read('universal.html').replace('<!--MONITOR-->',view))
  (out/'universal.js').write_text(script+read('usb.js'))
