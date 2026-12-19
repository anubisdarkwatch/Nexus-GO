// Match setup.py's 388-byte, NUL-padded record. Only data is imported, never executable bytes.
const enc=new TextEncoder(), decode=new TextDecoder('utf-8',{fatal:true});
const lengths=[20,33,64,65,33,64,16,16,16,16,12,33],marker='NX3CONFIG-D1001';
function requireField(ok){if(!ok)throw Error('Invalid D1001 profile. Run setup.py and select private/D1001.nxprofile.')}
function privateIP(ip){
 if(!ip)return true;
 const a=ip.split('.').map(Number);
 return a.length===4&&a.join('.')===ip&&a.every(x=>Number.isInteger(x)&&x>=0&&x<=255)&&
   (a[0]===10||a[0]===172&&a[1]>=16&&a[1]<=31||a[0]===192&&a[1]===168);
}
export function validateProfile(data){
 requireField(data instanceof Uint8Array&&data.length===388);
 let p=0;
 const fields=lengths.map(n=>{
  const raw=data.subarray(p,p+=n),end=raw.indexOf(0);
  requireField(end>=0&&raw.subarray(end).every(x=>!x));
  return decode.decode(raw.subarray(0,end));
 });
 const [tag,ap,password,key,ssid,psk,desktop,pi,mt,mc,nano,pass]=fields;
 requireField(tag===marker&&/^NX-L2-[0-9a-f]{8}$/.test(ap)&&/^[0-9a-f]{28}$/.test(password)&&/^[0-9a-f]{64}$/.test(key));
 requireField([desktop,pi,mt,mc].every(privateIP)&&((!mt&&!mc)||(mt&&mc&&mt!==mc)));
 requireField(ssid?enc.encode(psk).length>=8:!(psk||desktop||pi||mt||mc));
 requireField(nano?/^NX-[0-9a-f]{8}$/.test(nano)&&/^[0-9a-f]{32}$/.test(pass):!pass);
 return [mt&&'Standalone',desktop&&'Desktop',pi&&'Pi',nano&&('Atlas '+nano.slice(3))].filter(Boolean).join(' · ')||'L2 profile only · separate L2 build required';
}
export function atlasProfile(group){
 const data=new Uint8Array(388);
 const rand=n=>Array.from(crypto.getRandomValues(new Uint8Array(n)),x=>x.toString(16).padStart(2,'0')).join('');
 let offset=0;
 requireField(group?.slots?.[2]?.length===11&&group.slots[3]?.length===32);
 [marker,'NX-L2-'+rand(4),rand(14),rand(32),'','','','','','',group.slots[2],group.slots[3]].forEach((v,i)=>{
   data.set(typeof v==='string'?enc.encode(v):v,offset);offset+=lengths[i];
 });
 validateProfile(data);return data;
}
