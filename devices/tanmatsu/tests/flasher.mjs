// Invoke smoke() from a browser module in the root of the served gh-pages branch.
export async function smoke() {
  const e = await import('./engine.js?v=181');
  const key='Tanmatsu', size=16*1048576;
  const bytes=async f=>new Uint8Array(await (await fetch('./firmware/'+f)).arrayBuffer());
  const packed=await bytes('Tanmatsu.nx');
  const check=(v,msg)=>{if(!v)throw Error(msg)};
  let blocked=0,writes=0;
  async function deny(f) {
    try{await f()}catch{blocked++;return}
    throw Error('Expected refusal');
  }
  const uid='12:34:56:78:9a:bc';
  const dev={board:key,key,size,rev:1,uid,loader:{
    chip:{readMac:async()=>uid},writeFlash:async args=>{
      check(!args.eraseAll&&args.flashSize==='keep','flash options');writes++;
    }
  }};
  const build=(p,rev=1)=>e.assemble(key,rev,p,null,key,size);
  const full=await build(packed),app=await bytes('Mesh-Nexus-Tanmatsu-v0.1.0-beta.2-AppFS.bin');
  check(e.identify(full)===key&&app.length===full.length-65536&&app.every((v,i)=>v===full[65536+i]),'AppFS mismatch');
  for(const rev of [0,200,301])await deny(()=>build(packed,rev));
  await deny(()=>e.variant(key,'ESP32-S3',1,size));
  await deny(()=>e.variant(key,'ESP32-P4',1,size/2));
  const wrong=packed.slice();wrong[128]^=1;await deny(()=>build(wrong));
  const old=new Uint8Array(size).fill(255);
  const previous=await bytes('Mesh-Nexus-Tanmatsu-v0.1.0-beta.1-AppFS.bin');
  const v1=new Uint8Array(size).fill(255);
  v1.set(full.slice(0,65536));v1.set(previous,65536);
  const upgrade=e.plan(key,v1,full);
  check(upgrade.mode==='update'&&upgrade.address===65536&&upgrade.data.length===app.length,'beta 1 upgrade');
  const install=e.plan(key,old,full);check(install.mode==='install'&&install.address===0,'install');
  await e.write(dev,install,()=>{});
  old.set(full);check(e.plan(key,old,full).mode==='current','current');
  const backup=await e.snapshot(dev,old);
  check((await e.restore(dev,backup)).data.length===size,'restore');
  await deny(()=>e.restore({...dev,uid:'aa:bb:cc:dd:ee:ff'},backup));
  old[full.length-1]^=1;
  const update=e.plan(key,old,full);check(update.address===65536,'update');
  await e.write(dev,update,()=>{});
  update.data[128]^=1;await deny(()=>e.write(dev,update,()=>{}));
  check(writes===2,'unexpected writes');
  return {bytes:full.length,blocked,writes};
}
