"""Offline provisioning for the Mesh Nexus D1001. No device writes."""
from pathlib import Path
import getpass, hashlib, ipaddress, json, os, re, secrets, struct
from functools import reduce
from operator import xor
BASE=Path(__file__).resolve().parent
APP=0x10000
MARK=b'NX3CONFIG-D1001'
FORMAT=struct.Struct('<20s33s64s65s33s64s16s16s16s16s12s33s')
def need(ok,msg):
    if not ok: raise ValueError(msg)

def pairing(path):
    if not path:return '',''
    g=json.loads(Path(path).read_text(encoding='utf-8-sig'))
    need(g['type']=='mesh-nexus-v1' and re.fullmatch('[a-f0-9]{64}',g['seed']),'Invalid .nxkey file')
    derive=lambda label:hashlib.sha256(bytes.fromhex(g['seed'])+b'mesh-nexus/v1/'+label).hexdigest()
    ident=derive(b'id')[:8]
    need(ident==g['id'],'Check the original pairing file')
    return 'NX-'+ident,derive(b'dashboard')[:32]

def address(s):
    if not s:return ''
    ip=ipaddress.IPv4Address(s)
    need(any(ip in ipaddress.ip_network(n) for n in ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')),'Use a private IPv4 address')
    return str(ip)

def patch(raw,cfg):
    b=bytearray(raw)
    need(len(cfg)==388 and b[APP]==233 and b[APP+23]==1,'Unexpected image')
    pos=APP+24
    segments=[]
    for i in range(b[APP+1]):
        length=struct.unpack_from('<I',b,pos+4)[0]
        pos+=8
        segments.append((pos,pos+length))
        pos+=length
    end=(pos//16)*16+15
    need(end+33==len(b),'Incorrect application size')
    def checksum():
        c=0xef
        for a,z in segments:c=reduce(xor,b[a:z],c)
        return c
    digest=lambda:hashlib.sha256(b[APP:end+1]).digest()
    need(checksum()==b[end] and digest()==b[end+1:],'Original image verification failed')
    k=b.find(MARK,APP)
    need(b.count(MARK)==1 and any(a<=k and k+388<=z for a,z in segments)
         and b[k:k+388]==MARK.ljust(388,b'\0'),'Expected a blank D1001 profile')
    b[k:k+388]=cfg
    b[end]=checksum()
    b[end+1:]=digest()
    return b

def provision(out,ssid='',password='',desktop='',pi='',mt='',mc='',nano='',allow=False):
    desktop,pi,mt,mc=map(address,(desktop,pi,mt,mc))
    need((not mt and not mc) or (mt and mc and mt!=mc),'Enter two distinct radio addresses, or leave both blank')
    need(not (desktop or pi or mt) or ssid,'Enter a Wi-Fi network for LAN modes')
    need(len(ssid.encode())<=32 and '\x00' not in ssid,'SSID must be at most 32 bytes')
    need((not ssid and not password) or (ssid and 8<=len(password.encode())<=63 and '\x00' not in password),'Use a private Wi-Fi network with an 8 to 63 byte password')
    ap='NX-L2-'+secrets.token_hex(4)
    psk=secrets.token_hex(14)
    key=secrets.token_hex(32)
    values=(ap,psk,key,ssid,password,desktop,pi,mt,mc,*pairing(nano))
    cfg=FORMAT.pack(MARK,*(v.encode() for v in values))
    blobs={}
    folder=BASE/'firmware'
    sums=dict(reversed(l.split()) for l in (folder/'SHA256SUMS.txt').read_text().splitlines())
    for variant in ('prev3','postv3'):
        name='D1001-'+variant+'-merged.bin'
        data=(folder/name).read_bytes()
        need(hashlib.sha256(data).hexdigest()==sums[name],'Template checksum failed')
        blobs[name]=patch(data,cfg)
    out.mkdir(mode=0o700,exist_ok=False)
    for name,data in blobs.items():(out/name).write_bytes(data)
    (out/'SHA256SUMS.txt').write_text(''.join(hashlib.sha256(b).hexdigest()+'  '+n+'\n' for n,b in blobs.items()))
    (out/'D1001.nxprofile').write_bytes(cfg)
    (out/'host.json').write_text(json.dumps(dict(desktop=desktop,pi=pi,key=key),indent=2))
    (out/'RemoteKeys.h').write_text('#pragma once\nnamespace nxkeys {\n'
        f'constexpr char ap[]="{ap}", pass[]="{psk}", secret[]="{key}";\n'
        'constexpr bool control='+str(bool(allow)).lower()+';\n}\n')
def main():
    os.umask(0o077)
    out=BASE/'private'
    need(not out.exists(),'Save the existing private folder securely under a new name before re-pairing')
    print('Mesh Nexus   /   reTerminal D1001   /   Offline setup\nLeave unused fields empty. No radio or display will be flashed.')
    ssid=input('2.4 GHz Wi-Fi name for desktop, Pi or two XIAOs [skip for L2 or Atlas only] > ')
    profiles={}
    if ssid:
        profiles['password']=getpass.getpass('Wi-Fi password (hidden) > ')
        for key,label in [('desktop','Desktop'),('pi','Pi 5'),('mt','Meshtastic XIAO'),('mc','MeshCore Wi-Fi XIAO')]:
            profiles[key]=input(label+' private IPv4 [optional] > ').strip()
    nano=input('Original Nano .nxkey file path [optional] > ').strip().strip('"')
    allow=input('Allow the paired D1001 to control the L2 build? Type YES or leave blank for view only > ')=='YES'
    provision(out,ssid=ssid,nano=nano,allow=allow,**profiles)
    print('Ready. For browser installation select private/D1001.nxprofile. Keep the entire private folder secret, including the BIN files. Read START-HERE.html before flashing.')
if __name__=='__main__':
    try:main()
    except (OSError,ValueError,KeyError,struct.error) as e:raise SystemExit('Setup stopped. '+str(e))
