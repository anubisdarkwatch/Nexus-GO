"""Local Mesh Nexus USB v0.6.0 companion. One D1001 per listener."""
import argparse, hmac, ipaddress, json, re, secrets, socket, struct, time
from pathlib import Path
from urllib.request import Request, ProxyHandler, build_opener
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.exceptions import InvalidTag

REQ = struct.Struct('<16s16s6B101s')
STATE = struct.Struct('<16s16s8B5I64s' + '128s'*5)
assert REQ.size == 139 and STATE.size == 764
PORT = 49731
RADIOS = ('MT','MC')
nets = list(map(ipaddress.ip_network, ('10.0.0.0/8','172.16.0.0/12','192.168.0.0/16')))
def private(addr):
    return any(ipaddress.IPv4Address(addr) in net for net in nets)

def line(x, limit):
    return ' '.join(str(x).split()).encode('ascii','replace')[:limit-1]

opener = build_opener(ProxyHandler({}))
def api(path, body=None, token=''):
    req = Request('http://127.0.0.1:8765'+path, None if body is None else json.dumps(body).encode(),
                  {'X-Nexus-Token':token, 'Content-Type':'application/json'})
    with opener.open(req,timeout=.55) as stream:
        data = stream.read(3000000)
    if path=='/':
        return re.search(rb"token='([A-Za-z0-9_-]+)'",data).group(1).decode()
    return json.loads(data)

def status(s):
    ready = sum(1<<i for i,p in enumerate(RADIOS) if s['status'][p]==('Simulator' if s['sim'] else 'Connected'))
    mt,mc = (s['config'][p]['channel'] for p in RADIOS)
    if not (0<=mt<=7 and 0<=mc<=7):
        raise ValueError('Choose channel slots in range 0 through 7')
    return ready,mt,mc,int(s['sim'])

class Companion:
    def __init__(self,key,mode,control):
        self.aes = AESGCM(bytes.fromhex(key))
        if len(key)!=64 or mode not in (3,4): raise ValueError('Check pairing file')
        self.mode,self.control = mode,control
        self.proof = None
        self.last = float('-inf')
        self.note = 'Controls enabled' if control else 'View only. Restart companion with --control to send.'
    def execute(self,token,action,mt,mc,sim,raw):
        if action in (1,2):
            if not api('/api',{'action':'toggle','enabled':action==1},token)['ok']: raise ValueError
            return 'Forwarding enabled' if action==1 else 'Bridge paused'
        if action not in (3,4,5): raise ValueError
        text = raw.split(b'\0')[0].decode('ascii')
        if not text.isprintable() or not text.strip() or len(text)>100 or '[NEXUS' in text: raise ValueError
        if time.monotonic()-self.last<5: return 'Wait 5 seconds and review again'
        dest = ('MT','MC','both')[action-3]
        review = api('/api',dict(action='review',dest=dest,text=text),token)
        routes = {p:v for p,v in zip(RADIOS,(mt,mc)) if dest in (p,'both')}
        if (review['payload']!='[NEXUS LOCAL] '+text or review['simulator']!=bool(sim)
                or review['channels']!=routes): raise ValueError('Review changed')
        self.last = time.monotonic()
        api('/api',dict(action='send',ticket=review['ticket']),token)
        return 'Submitted locally. Verify receipt at the destination.'
    def reply(self,data,peer):
        if len(data)!=REQ.size+28:return
        try:
            plain=self.aes.decrypt(data[:12],data[28:]+data[12:28],b'NX3Q')
        except InvalidTag: return
        rid,proof,mode,action,mt,mc,sim,_,raw=REQ.unpack(plain)
        if mode!=self.mode:return
        old,self.proof=self.proof,None
        token=api('/') if self.control else ''
        s=api('/api/state')
        state=status(s)
        if action:
            valid=(self.control and old and hmac.compare_digest(proof,old[0])
                   and old[1:5]==(peer,token,state,s['enabled']) and time.monotonic()<old[5]
                   and state[1:]==(mt,mc,sim) and (state[0]==3 or action==2))
            if not valid: self.note='Rejected. Check controls, link and channels.'
            else:
                try: self.note=self.execute(token,action,mt,mc,sim,raw)
                except Exception: self.note='Check the local dashboard before retrying.'
                s=api('/api/state')
                state=status(s)
        ready,mt,mc,sim=state
        challenge=secrets.token_bytes(16)
        self.proof=(challenge,peer,token,state,s['enabled'],time.monotonic()+3.5)
        rows=[line(e['time'][-8:]+'  '+e['kind']+'  '+e['text'],128) for e in reversed(s['events'][-5:])]
        body=STATE.pack(rid,challenge,mode,ready,s['enabled'],mt,mc,sim,self.control,0,
            s['rx']['MT'],s['rx']['MC'],s['count']['MT → MC'],s['count']['MC → MT'],s['uptime'],
            line(self.note,64),*(rows+[b'']*(5-len(rows))))
        nonce=secrets.token_bytes(12)
        out=self.aes.encrypt(nonce,body,b'NX3R')
        return nonce+out[-16:]+out[:-16]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('device',choices=['desktop','pi'])
    p.add_argument('--config',type=Path,default=Path(__file__).resolve().parents[1]/'private'/'host.json')
    p.add_argument('--control',action='store_true')
    args=p.parse_args()
    cfg=json.loads(args.config.read_text())
    ip=cfg[args.device]
    if not ip or not private(ip): p.error('Pair the private IPv4 address of this device first')
    app=Companion(cfg['key'],3 if args.device=='desktop' else 4,args.control)
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as udp:
        udp.bind((ip,PORT))
        print('Listening on',ip,PORT,app.note,flush=True)
        while True:
            data,peer=udp.recvfrom(2048)
            if not private(peer[0]) or peer[1]!=PORT+1:continue
            try:
                out=app.reply(data,peer)
                if out:udp.sendto(out,peer)
            except Exception as err:
                app.proof=None
                print('Check local USB bridge on port 8765.',type(err).__name__,flush=True)

if __name__=='__main__':
    try:main()
    except KeyboardInterrupt:pass
