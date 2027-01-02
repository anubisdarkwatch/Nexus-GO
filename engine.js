import {validateProfile} from './profile.js?v=190';
import {ESPLoader,Transport,unzlibSync,md5} from './vendor.js';
import {boards,images} from './catalog.js?v=1945';
const APP=65536, MB=1048576, encoder=new TextEncoder();
export const check=(ok,msg)=>{if(!ok)throw new Error(msg)};
export const hex=a=>Array.from(a,x=>x.toString(16).padStart(2,'0')).join('');
const bin=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16));
const equal=(a,b)=>a.length===b.length&&a.every((x,i)=>x===b[i]);
const digest=async bytes=>new Uint8Array(await crypto.subtle.digest('SHA-256',bytes));
export const sha=async bytes=>hex(await digest(bytes));
const dv=a=>new DataView(a.buffer,a.byteOffset,a.byteLength);
function ints(...args){
 const out=new Uint8Array(args.length*4);
 args.forEach((n,i)=>dv(out).setUint32(4*i,n,true));
 return out;
}
export function variant(board,chip,rev,size){
 check(boards[board]?.[2]===chip,'Chip mismatch. Verify the board and USB port.');
 if(board==='Universal'){
  check(boards.Universal[3].includes(size/MB),'Universal Bridge requires 4, 8 or 16 MB of flash.');
  return 'Universal-'+size/MB+'MB';
 }
 if(board==='Tanmatsu'){
  check(rev>=1&&rev<=199&&size===16*MB,'Tanmatsu beta requires a 16 MB P4 v0.1 through v1.x.');
  return 'Tanmatsu';
 }
 if(chip==='ESP32-P4'){
  if(board==='P45'){
   check(rev>=1&&rev<=199&&size===16*MB,'CrowPanel 5" P4 v1.0/v1.2 requires a 16 MB early ESP32-P4 (pre-v3).');
   return 'P45aio';
  }
  if(rev>=1&&rev<=199)return board==='Tab'?'Tab':'D1001-prev3';
  check(board==='D1001'&&rev>=301&&rev<=399,'Unsupported P4 revision. Tab5 requires an early P4.');
  return 'D1001-postv3';
 }
 if(board==='X2')return 'X2aio';
 return board;
}
export async function group(seed){
 check(seed.length===32,'Invalid pairing file.');
 const derive=async label=>sha(new Uint8Array([...seed,...encoder.encode('mesh-nexus/v1/'+label)]));
 const id=(await derive('id')).slice(0,8);
 return {id,slots:[bin((await derive('deck')).slice(0,32)),bin((await derive('w10')).slice(0,32)),
    encoder.encode('NX-'+id),encoder.encode((await derive('dashboard')).slice(0,32))]};
}
export async function importGroup(bytes){
 const obj=JSON.parse(new TextDecoder().decode(bytes));
 check(obj.type==='mesh-nexus-v1'&&/^[0-9a-f]{64}$/.test(obj.seed),'Choose a Mesh Nexus .nxkey file.');
 const g=await group(bin(obj.seed));
 check(g.id===obj.id,'Pairing file is damaged.');return g;
}
export async function newGroup(){
 const seed=crypto.getRandomValues(new Uint8Array(32)), g=await group(seed);
 return {g,bytes:encoder.encode(JSON.stringify({type:'mesh-nexus-v1',seed:hex(seed),id:g.id}))};
}
function crcPosition(d,start){
 let pos=start+24, c=0xef;
 check(d[start]===233&&d[start+1]>=1&&d[start+1]<=16,'Invalid ESP image.');
 for(let i=0;i<d[start+1];i++){
  const n=dv(d).getUint32(pos+4,true);pos+=8;
  check(pos+n<=d.length,'Invalid segment.');
  for(let j=0;j<n;j++)c^=d[pos++];
 }
 return [pos-pos%16+15,c];
}
export function identify(d){
 if(d.length<APP+32||d[APP]!==233)return;
 const n=dv(d).getUint32(APP+28,true);
 if(n>0x640000||n+APP+32>d.length)return;
 const text=new TextDecoder().decode(d.subarray(APP+32,APP+32+n));
 const matches=Object.keys(boards).filter(k=>boards[k][4].every(m=>text.includes(m))||
   (k==='D1001'&&['MESH-D1001 ATLAS','D1001 firmware','NANO LIVE'].every(m=>text.includes(m))));
 check(matches.length<2,'Conflicting Nexus model identifiers.');return matches[0];
}
export async function assemble(board,rev,packed,g,key,size){
 const expected=variant(board,boards[board][2],rev,size);
 key??=expected;
 check(key===expected||(board==='L2'&&['L2aio','L2stable','L2channels','L2remote','L2pin','L2pinRemote'].includes(key))||
  (board==='M9'&&key==='M9aio')||(board==='Deck'&&key==='DeckAio')||(board==='P45'&&key==='P45aio')||(board==='X2'&&key==='X2aio')||
  (board==='D1001'&&[expected.replace('D1001-','D1001-live-'),expected.replace('D1001-','D1001-command-')].includes(key)),'Wrong firmware variant.');
 const chip=boards[board][2],spec=images[key],p4=chip==='ESP32-P4';
 check(await sha(packed)===spec.sha,'Firmware failed SHA-256 verification. Reload the page.');
 const d=unzlibSync(packed);
 check(d.length===spec.len&&identify(d)===board&&d[32768]===170&&d[32769]===80,'Unexpected firmware layout.');
 if(board==='Universal'){
  check(spec.mb*MB===size,'Firmware and detected flash size differ.');
  verifyUniversal(d,size);
 }
 if(spec.pairOffset){
  const off=spec.pairOffset,marker=encoder.encode('NXL2REMOTE-1');
  check(['L2remote','L2pinRemote'].includes(key)&&off>APP+32&&off+182<=APP+32+dv(d).getUint32(APP+28,true)&&
    equal(d.subarray(off,off+marker.length),marker)&&d.subarray(off+marker.length,off+182).every(v=>!v),'Expected an unpaired L2 template.');
  validateProfile(g?.profile);
  // The L2 uses the D1001 hotspot name, passphrase and shared remote key only.
  d.set(g.profile.subarray(20,182),off+20);
 }
 if(spec.profile){
  const off=spec.profile;
  check(board==='D1001'&&off>APP+32&&off+388<d.length-33&&
    equal(d.subarray(off,off+15),encoder.encode('NX3CONFIG-D1001'))&&d.subarray(off+15,off+388).every(v=>!v),'Expected blank profile.');
  validateProfile(g?.profile);
  d.set(g.profile,off);
 }
 for(const [slot,off,n] of spec.slots){
  const replacement=g?.slots[slot];
  check(replacement?.length===n&&off>=APP+32&&off+n<d.length-33&&d.subarray(off,off+n).every(b=>b===0),'Pairing data missing or invalid.');
  d.set(replacement,off);
 }
 for(const start of [p4?8192:0,APP]){
  const view=dv(d),lo=view.getUint16(start+15,true),hi=view.getUint16(start+17,true);
  check(d[start+23]===1&&view.getUint16(start+12,true)===(p4?18:9)&&rev>=lo&&(!hi||rev<=hi),'Unsupported image or chip revision.');
  const [pos,crc]=crcPosition(d,start);
  check(start===APP?pos+33===d.length:pos+33<=32768,'Unexpected image length.');
  const personalize=start===APP&&(spec.slots.length||spec.profile||spec.pairOffset);
  if(personalize)d[pos]=crc;
  const hash=await digest(d.subarray(start,pos+1));
  if(personalize)d.set(hash,pos+1);
  check(d[pos]===crc&&equal(d.subarray(pos+1,pos+33),hash),'ESP checksum failed.');
 }
 return d;
}
function verifyUniversal(d,size){
 const mb=size/MB, view=dv(d);
 check(boards.Universal[3].includes(mb)&&identify(d)==='Universal','Choose an ESP32-S3 Universal image.');
 for(const start of [0,APP]){
  check(d[start]===233&&d[start+2]===2&&2**(d[start+3]>>4)===mb,'Wrong flash mode or capacity.');
 }
 let end=0,app=false;
 for(let i=0x8000;i<0x8c00&&view.getUint16(i,true)===0x50aa;i+=32){
  const addr=view.getUint32(i+4,true),len=view.getUint32(i+8,true);
  check(addr>=end&&len>0&&addr+len<=size,'Invalid flash partitions.');
  end=addr+len;
  if(d[i+2]===0&&d[i+3]===16&&addr===APP&&d.length<=end)app=true;
 }
 check(app&&end===size,'Partition layout does not match the detected flash.');
}
export function plan(board,old,target){
 if(board==='Tanmatsu')check(old.length===16*MB&&identify(target)==='Tanmatsu','Check Tanmatsu firmware and flash size.');
 if(board==='Universal')verifyUniversal(target,old.length);
 const prior=identify(old);
 check(!prior||prior===board,'Existing Nexus firmware identifies a different model. Check your board.');
 const match=prior===board&&equal(old.subarray(0,0x8c00),target.subarray(0,0x8c00))&&
 (equal(old.subarray(0xe000,APP),target.subarray(0xe000,APP))||old.subarray(0xe000,APP).every(v=>v===255));
 if(match&&equal(old.subarray(APP,target.length),target.subarray(APP)))return {mode:'current'};
 const address=match?APP:0;
 return {mode:match?'update':'install',address,data:target.slice(address)};
}
// Allow a clean install only for the standalone bridge. Remote needs an existing L2.
export async function planL2(old,target,key){
 const action=plan('L2',old,target);
 if(action.mode==='install'){
  check(identify(old)!=='L2','Your L2 layout differs. Keep your backup and check the device guide before changing firmware.');
  check(['L2pin','L2','L2stable'].includes(key),'Install the standalone bridge first and finish Meshtastic setup.');
  return action;
 }
 if(action.mode==='current')return action;
 for(const id of ['L2pin','L2stable','L2','L2channels']){
  const spec=images[id];
  if(await sha(old.subarray(APP,spec.len))===spec.appSHA)return action;
 }
 // Exclude only the per-device pairing record and the ESP checksum trailer.
 for(const id of ['L2pinRemote','L2remote']){
  const spec=images[id],off=spec.pairOffset;
  if(old.length<spec.len)continue;
  const fixed=new Uint8Array(spec.len-APP-162-33);
  fixed.set(old.subarray(APP,off+20));fixed.set(old.subarray(off+182,spec.len-33),off+20-APP);
  if(await sha(fixed)===spec.staticSHA)return {...action,removesRemote:!images[key].pairOffset};
 }
 throw Error('Unrecognized L2 application. Keep your backup and check the device guide.');
}
// A full L2/M9 install erases LittleFS and writes app + LittleFS header as separate segments (no 10.5 MB 0xFF gap).
export async function fullL2(action,packed,board='L2',fsKey='L2fs'){
 check(action.mode==='install'&&action.address===0&&action.data.length<=0x650000&&identify(action.data)===board,'Invalid '+board+' installation.');
 check(await sha(packed)===images[fsKey].sha,board+' filesystem checksum failed.');
 const fs=unzlibSync(packed);
 check(fs.length===0x360000,'Unexpected '+board+' filesystem size.');
 let end=fs.length;
 while(end>4096&&fs.subarray(end-4096,end).every(v=>v===255))end-=4096;
 return {...action,erase:[{address:0xc90000,length:0x360000}],segments:[{address:0,data:action.data},{address:0xc90000,data:fs.subarray(0,end)}]};
}
// One local snapshot, bound to the selected model and the chip's factory ID.
export async function snapshot(dev,bytes){
 const head=encoder.encode(JSON.stringify({format:'NXB1',board:dev.board,uid:dev.uid,rev:dev.rev,sha:await sha(bytes)}));
 const payload=new Uint8Array(512+bytes.length);
 payload.set(head);payload.set(bytes,512);return payload;
}
export async function restore(dev,payload){
 check(payload.length===512+dev.size,'Backup size mismatch.');
 const header=JSON.parse(new TextDecoder().decode(payload.subarray(0,payload.indexOf(0))));
 const data=payload.subarray(512);
 check(header.format==='NXB1'&&header.board===dev.board&&header.uid===dev.uid&&header.rev===dev.rev,'This backup belongs to a different device.');
 check(header.sha===await sha(data),'Backup integrity check failed.');
 return {data,address:0,mode:'restore'};
}
export async function saveLocal(handle,bytes){
 const writable=await handle.createWritable();
 try{await writable.write(bytes);await writable.close()}catch(e){try{await writable.abort()}catch{} throw e}
 const saved=new Uint8Array(await (await handle.getFile()).arrayBuffer());
 check(equal(saved,bytes),'The saved file failed verification.');
}
// Use a fixed output buffer for each SLIP frame instead of joining thousands of small arrays.
export async function frame(t,n){
 const out=new Uint8Array(n);let pos=0,esc=false,started=false;
 const deadline=Date.now()+20000;
 while(Date.now()<deadline){
  const chunk=t.buffer;
  if(!chunk.length){await new Promise(r=>setTimeout(r,3));continue}
  t.buffer=new Uint8Array(0);
  for(let i=0;i<chunk.length;i++){
   let b=chunk[i];
   if(!started){if(b===192){started=true;}continue}
   if(esc){check(b===220||b===221,'Damaged USB frame.');b=b===220?192:219;esc=false}
   else if(b===219){esc=true;continue}
   else if(b===192){
    if(pos===0)continue; // ignore consecutive SLIP sync delimiters (0xC0 0xC0)
    check(pos===n,'Incomplete USB transfer.');t.buffer=chunk.subarray(i+1);return out;
   }
   check(pos<n,'Oversized USB frame.');out[pos++]=b;
  }
 }
 throw Error('USB read timed out. Reconnect in boot mode.');
}
export async function readAll(dev,progress){
 const {loader:l,size}=dev,t=l.transport;
 const buf=new Uint8Array(size);
 // Keep in-flight window modest (4x4KB on USB-CDC, 2x4KB on CH340K M9) and read in 1 MB chunks
 // with per-chunk MD5 verification + automatic retry to survive transient WebSerial/USB-hub hiccups.
 const chunkSize=Math.min(size,MB);
 for(let base=0;base<size;base+=chunkSize){
  const len=Math.min(chunkSize,size-base);
  let ok=false,lastErr=null;
  for(let attempt=0;attempt<3&&!ok;attempt++){
   const inFlight=attempt>0?1:(dev.board==='M9'?2:4);
   try{
    t.buffer=new Uint8Array(0);
    await l.checkCommand('read flash',0xd2,ints(base,len,4096,inFlight));
    for(let off=0;off<len;off+=4096){
     buf.set(await frame(t,4096),base+off);
     await t.write(ints(off+4096));
     if((base+off)%16384===0)progress((base+off)/size);
    }
    const sum=await frame(t,16);
    check(equal(sum,md5(buf.subarray(base,base+len))),'Backup transfer verification failed.');
    ok=true;
   }catch(e){
    lastErr=e;
    // Drain any in-flight bytes and resync stub before retrying at inFlight=1
    try{await t.write(ints(len))}catch{}
    for(let w=0;w<15;w++){t.buffer=new Uint8Array(0);await new Promise(r=>setTimeout(r,20));}
    try{await l.sync()}catch{}
   }
  }
  if(!ok)throw lastErr;
 }
 check(!buf.every(x=>x===0),'Backup transfer verification failed.');
 check(size!==32*MB||!equal(buf.subarray(0,16*MB),buf.subarray(16*MB)),'Unexpected mirrored flash.');
 progress(1);return buf;
}
export async function probe(l,board){
 await l.detectChip('default_reset',4);
 const c=l.chip;
 check(c?.CHIP_NAME===boards[board][2],'Wrong chip. Check the selected device and USB port.');
 const security=await l.getSecurityInfo();
 check(!l.secureDownloadMode&&!security.parsedFlags.SECURE_BOOT_EN&&!security.parsedFlags.SECURE_DOWNLOAD_ENABLE&&security.flashCryptCnt===0,'Protected chip or security state. Stopping without writing.');
 const rev=100*await c.getMajorChipVersion(l)+await c.getMinorChipVersion(l);
 if(board==='Universal'){
  // ESP32-S3 FLASH_TYPE in EFUSE_RD_REPEAT_DATA3, as in esptool 4.8.1. Read only.
  const efuse=await l.readReg(0x6000703c);
  check(Number.isInteger(efuse)&&efuse>=0&&efuse<=0xffffffff,'Could not verify the flash type.');
  check(!(efuse&0x200),'Octal flash detected. Universal Bridge requires standard SPI flash.');
 }
 const uid=await c.readMac(l);
 check(/^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(uid)&&!/^((00:){5}00|(ff:){5}ff)$/i.test(uid),'No reliable device ID.');
 if(c.postConnect)await c.postConnect(l);
 // The S3 inherits an ESP32-only revision getter. Use its own eFuse version fields above.
 c.getChipRevision=async()=>rev;
 await l.runStub();check(l.IS_STUB,'Flash helper failed to start.');
 if(l.baudrate!==l.romBaudrate)await l.changeBaud();
 const capacity=await l.detectFlashSize();
 const mb=boards[board][3].find(n=>capacity===n+'MB');
 check(mb,'Unexpected flash size. Confirm the exact board variant.');
 const size=mb*MB,key=variant(board,c.CHIP_NAME,rev,size);
 await l.checkCommand('set SPI parameters',0x0b,ints(0,size,65536,4096,256,65535));
 const speed=board==='M9'?' · '+l.baudrate+' baud':'';
 return {loader:l,port:l.transport?.device||null,board,uid,rev,key,size,description:c.CHIP_NAME+' v'+Math.floor(rev/100)+'.'+rev%100+' · '+mb+' MB'+speed+' · ID '+uid.slice(-5)};
}
export async function connect(port,board){
 const transport=new Transport(port,false);
 const baudrate=board==='M9'?460800:115200;
 try{
  const loader=new ESPLoader({transport,baudrate,romBaudrate:115200,serialOptions:{bufferSize:262144},terminal:{clean(){},write(){},writeLine(){}}});
  return await probe(loader,board);
 }catch(e){try{await transport.disconnect()}catch{} throw e}
}
// Standard ESP-IDF bootloader_common_ota_select_crc (IEEE CRC32 of 4-byte ota_seq with 0xFFFFFFFF init).
export function otaCrc(seq){
 const b=[seq&255,(seq>>>8)&255,(seq>>>16)&255,(seq>>>24)&255];
 let crc=0;
 for(const x of b){
  crc^=x;
  for(let i=0;i<8;i++)crc=(crc&1)?((crc>>>1)^0xedb88320)>>>0:(crc>>>1);
 }
 return (~crc)>>>0;
}
// Inspect ESP32 partition table (0x8000) and otadata (0xe000) for Dual-Boot / active OTA slot status.
export function inspectSlots(old){
 const res={ota0:null,ota1:null,otadata:null,activeSlot:'ota_0',maxSeq:0,dualBoot:false,summary:''};
 if(!old||old.length<0x10000)return res;
 const view=dv(old);
 for(let i=0x8000;i<0x8c00&&view.getUint16(i,true)===0x50aa;i+=32){
  const type=old[i+2],sub=old[i+3],addr=view.getUint32(i+4,true),len=view.getUint32(i+8,true);
  if(type===0&&sub===0x10){
   const valid=addr+32<=old.length&&old[addr]===233;
   res.ota0={address:addr,length:len,valid,model:valid&&addr===APP?identify(old):undefined};
  }else if(type===0&&sub===0x11){
   const valid=addr+32<=old.length&&old[addr]===233;
   let model;
   if(valid&&addr+APP<=old.length){
    const slice=new Uint8Array(Math.min(len,0x2a0000)+APP);
    slice.set(old.subarray(addr,Math.min(old.length,addr+slice.length-APP)),APP);
    model=identify(slice);
   }
   res.ota1={address:addr,length:len,valid,model};
  }else if(type===1&&sub===0){
   res.otadata={address:addr,length:len};
  }
 }
 const odAddr=res.otadata?.address??0xe000;
 if(odAddr+8192<=old.length){
  let bestSeq=0;
  for(const off of [odAddr,odAddr+4096]){
   const seq=view.getUint32(off,true),crc=view.getUint32(off+28,true);
   if(seq>0&&seq<0xffffffff&&crc===otaCrc(seq)&&seq>bestSeq){
    bestSeq=seq;res.activeSlot=(seq%2===1)?'ota_0':'ota_1';
   }
  }
  res.maxSeq=bestSeq;
 }
 res.dualBoot=!!(res.ota0?.valid&&res.ota1?.valid);
 if(res.dualBoot)res.summary='Dual-Boot detected · Active: '+(res.activeSlot==='ota_0'?'Slot A (ota_0)':'Slot B (ota_1)');
 else if(res.ota0?.valid)res.summary='Single app · Active: Slot A (ota_0)';
 return res;
}
// Build an 8 KB otadata image (0xe000) selecting 'ota_0' (Slot A) or 'ota_1' (Slot B) without touching app partitions.
export function buildOtaData(old,targetSlot){
 check(targetSlot==='ota_0'||targetSlot==='ota_1','Choose Slot A (ota_0) or Slot B (ota_1).');
 const info=inspectSlots(old);
 const target=targetSlot==='ota_0'?info.ota0:info.ota1;
 check(target?.valid,'Target slot ('+targetSlot+') does not contain a valid ESP32 firmware image.');
 const odAddr=info.otadata?.address??0xe000;
 const out=new Uint8Array(8192).fill(255);
 // Next sequence number strictly greater than current maxSeq with matching parity (odd => ota_0, even => ota_1).
 let nextSeq=info.maxSeq+1;
 const wantOdd=targetSlot==='ota_0';
 if((nextSeq%2===1)!==wantOdd)nextSeq++;
 const sector=nextSeq%2===1?0:4096;
 const v=dv(out);
 v.setUint32(sector,nextSeq,true);
 v.setUint32(sector+28,otaCrc(nextSeq),true);
 return {mode:'slot',address:odAddr,data:out,targetSlot,nextSeq};
}
export async function write(dev,action,progress){
 const l=dev.loader,{address,data}=action;
 const erase=action.erase||[];
 let segments=action.segments;
 if(!segments){
  if(action.mode==='restore'&&data?.length>524288){
   // Split full restores into 512 KB chunks so large 0xFF runs never trigger esptool-js stub block timeouts.
   segments=[];
   for(let off=0;off<data.length;off+=524288)segments.push({address:address+off,data:data.subarray(off,Math.min(off+524288,data.length))});
  }else segments=[{address,data}];
 }
 for(const r of erase)check(r.length>0&&r.address%4096===0&&r.length%4096===0&&r.address+r.length<=dev.size,'Invalid erase range.');
 for(const s of segments)check(s.data?.length&&s.address+s.data.length<=dev.size&&(action.mode==='restore'||action.mode==='slot'?s.address%4096===0:[0,APP,0xc90000].includes(s.address)),'Invalid flash range.');
 if(dev.board==='Tanmatsu'&&action.mode!=='restore'&&action.mode!=='slot'){
  check(dev.key===variant('Tanmatsu','ESP32-P4',dev.rev,dev.size),'Check the Tanmatsu board.');
  check((address===APP&&action.mode==='update')||(address===0&&action.mode==='install'),'Invalid Tanmatsu operation.');
  check(await sha(data)===(address===APP?images.Tanmatsu.appSHA:images.Tanmatsu.fullSHA),'Tanmatsu firmware checksum mismatch.');
 }
 if(dev.board==='Universal'&&action.mode!=='restore'&&action.mode!=='slot'){
  const app=address===APP;
  check(dev.key===variant('Universal','ESP32-S3',dev.rev,dev.size),'Device capacity changed.');
  if(app){
   check(action.mode==='update'&&data[0]===233&&data[2]===2&&2**(data[3]>>4)===dev.size/MB,'Wrong update image.');
  }else verifyUniversal(data,dev.size);
  check(await sha(data)===(app?images[dev.key].appSHA:images[dev.key].fullSHA),'Universal firmware checksum mismatch.');
 }
 check(await l.chip.readMac(l)===dev.uid,'Device changed. Stopping.');
 const eraseWeight=erase.length?0.06:0;
 for(let i=0;i<erase.length;i++){
  const r=erase[i];
  progress(eraseWeight*(i/erase.length));
  await l.checkCommand('erase region',0xd1,ints(r.address,r.length),0,0,l.timeoutPerMb(l.ERASE_REGION_TIMEOUT_PER_MB,r.length));
  progress(eraseWeight*((i+1)/erase.length));
 }
 const totalBytes=segments.reduce((sum,s)=>sum+s.data.length,0);
 const offsets=[];
 for(let i=0,acc=0;i<segments.length;i++){offsets.push(acc);acc+=segments[i].data.length;}
 await l.writeFlash({fileArray:segments,flashSize:'keep',flashMode:'keep',flashFreq:'keep',eraseAll:false,compress:true,
  reportProgress:(idx,n,total)=>{
   const frac=total?n/total:0;
   progress(eraseWeight+(1-eraseWeight)*((offsets[idx]+segments[idx].data.length*frac)/totalBytes));
  },calculateMD5Hash:bytes=>hex(md5(bytes))});
 progress(1);
}
export async function close(dev){
 if(!dev)return;
 try{
  if(dev.board==='M9'&&dev.loader?.transport){
   // Pulse EN via RTS on CH340K so battery-powered M9 units exit the flasher stub immediately.
   const t=dev.loader.transport;
   await t.setSignals(false,true);
   await new Promise(r=>setTimeout(r,120));
   await t.setSignals(false,false);
  }else await dev.loader.after('hard_reset');
 }catch{}
 try{await dev.loader.transport.disconnect()}catch{}
}
// Optional post-flash serial boot check (115200 baud) for UART-bridge boards like ThinkNode M9.
export async function verifyBoot(port,board,timeoutMs=4500){
 if(!port||typeof port.open!=='function')return {status:'skip',lines:[],summary:''};
 let opened=false,reader=null,text='';
 try{
  await new Promise(r=>setTimeout(r,250));
  await port.open({baudRate:115200});opened=true;
  if(board==='M9'){
   try{
    await port.setSignals({dataTerminalReady:false,requestToSend:true});
    await new Promise(r=>setTimeout(r,80));
    await port.setSignals({dataTerminalReady:false,requestToSend:false});
   }catch{}
  }
  const dec=new TextDecoder();
  reader=port.readable.getReader();
  const deadline=Date.now()+timeoutMs;
  while(Date.now()<deadline&&text.length<8192){
   const left=Math.max(50,deadline-Date.now());
   const chunk=await Promise.race([reader.read(),new Promise(r=>setTimeout(()=>r({timeout:true}),left))]);
   if(!chunk||chunk.timeout||chunk.done)break;
   if(chunk.value)text+=dec.decode(chunk.value,{stream:true});
   if(/Guru Meditation|Brownout detector|invalid header|flash read err/i.test(text))break;
   if(/MESH NEXUS|Meshtastic|THINKNODE M9|CROWPANEL P4|L2 PRO|Do TFT init|LR11x0/i.test(text))break;
  }
 }catch{
  return {status:'reenum',lines:[],summary:'USB port re-enumerated on reboot.'};
 }finally{
  try{if(reader){await reader.cancel();reader.releaseLock();}}catch{}
  try{if(opened)await port.close();}catch{}
 }
 const lines=text.replace(/\r\n?/g,'\n').split('\n').map(s=>s.trim()).filter(Boolean).slice(-24);
 if(/Guru Meditation|Brownout detector|invalid header|flash read err/i.test(text))
  return {status:'crash',lines,summary:'Boot warning detected in serial log. Capture a sanitized log in Diagnostics.'};
 if(/MESH NEXUS|Meshtastic|THINKNODE M9|CROWPANEL P4|L2 PRO|Do TFT init|LR11x0|rst:0x|boot:0x/i.test(text))
  return {status:'ok',lines,summary:'Boot verified over serial ('+lines.length+' log lines captured).'};
 return {status:'silent',lines,summary:'No serial boot output yet. Press the physical Reset button or toggle the power switch.'};
}
