// Run in a browser with this module's smoke() function against the served Pages checkout.
// Tests use the real adapter logic and compressed images. No Web Serial permission is requested.
export async function smoke() {
  const e = await import('./engine.js?v=170');
  const MB = 1048576;
  const check = (ok,why) => {if(!ok)throw Error(why)};
  let rejected=0, writes=0;
  async function reject(f,pattern) {
    try{await f()}catch(err){if(!pattern.test(err.message))throw err;rejected++;return}
    throw Error('Expected refusal '+pattern);
  }
  const packed = async key => new Uint8Array(await (await fetch('./firmware/'+key+'.nx')).arrayBuffer());
  function fake(mb,flashType=0,secure=false,chip='ESP32-S3'){
    return {
      chip:{CHIP_NAME:chip,getMajorChipVersion:async()=>0,getMinorChipVersion:async()=>2,
            readMac:async()=>'12:34:56:78:9a:bc'},
      detectChip:async()=>{},getSecurityInfo:async()=>({parsedFlags:{SECURE_BOOT_EN:secure},flashCryptCnt:0}),
      readReg:async addr=>{check(addr===0x6000703c,'wrong flash eFuse');return flashType},
      runStub:async()=>{},IS_STUB:true,detectFlashSize:async()=>mb+'MB',checkCommand:async()=>{},
      writeFlash:async opts=>{check(!opts.eraseAll&&opts.flashSize==='keep','unsafe write options');writes++}
    };
  }
  const probe=(...args)=>e.probe(fake(...args),'Universal');
  for (const size of [0,2,32])await reject(()=>probe(size),/flash size/);
  await reject(()=>probe(4,512),/Octal/);
  await reject(()=>probe(4,null),/flash type/);
  await reject(()=>probe(8,0,true),/Protected/);
  await reject(()=>probe(16,0,false,'ESP32-C3'),/Wrong chip/);
  const micro=await e.assemble('Micro',2,await packed('Micro'),null,'Micro');
  const xiao=await e.assemble('Xiao',2,await packed('Xiao'),null,'Xiao');
  check(e.identify(micro)==='Micro'&&e.identify(xiao)==='Xiao','XIAO regression');
  for(const mb of [4,8,16]){
    const dev=await probe(mb),size=mb*MB,key='Universal-'+mb+'MB';
    check(dev.key===key&&dev.size===size,'wrong selection');
    const nx=await packed(key),bin=await e.assemble('Universal',2,nx,null,key,size);
    const old=new Uint8Array(size).fill(255);
    const action=e.plan('Universal',old,bin);
    check(action.address===0&&action.mode==='install','expected full install');
    await e.write(dev,action,()=>{});
    const bk=await e.snapshot(dev,old);
    check((await e.restore(dev,bk)).data.length===size,'restore failed');
    await reject(()=>e.restore({...dev,uid:'ff:ba:21:32:43:54'},bk),/different device/);
    bk[550]^=1;await reject(()=>e.restore(dev,bk),/integrity/);
    old.set(bin);check(e.plan('Universal',old,bin).mode==='current','current failed');
    old[bin.length-45]^=1;
    const update=e.plan('Universal',old,bin);
    check(update.address===0x10000&&update.mode==='update','update failed');
    await e.write(dev,update,()=>{});
    update.data[update.data.length-1]^=1;
    await reject(()=>e.write(dev,update,()=>{}),/checksum/);
    await reject(()=>e.assemble('Universal',2,nx,null,key,mb===4?8*MB:4*MB),/Wrong firmware/);
    nx[42]^=1;await reject(()=>e.assemble('Universal',2,nx,null,key,size),/verification/);
    bin[3]^=16;await reject(()=>e.plan('Universal',old,bin),/flash mode/);bin[3]^=16;
    bin[0x8007]^=1;await reject(()=>e.plan('Universal',old,bin),/partitions/);bin[0x8007]^=1;
    if(mb===8)for(const image of [micro,xiao]){
      old.fill(255);old.set(image);await reject(()=>e.plan('Universal',old,bin),/different model/);
      await reject(()=>e.plan(e.identify(image),bin,image),/different model/);
    }
  }
  check(writes===6,'unexpected writes');
  return {writes,rejected};
}
