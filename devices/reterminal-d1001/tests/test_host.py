"""Start the included USB bridge simulator on loopback before running."""
import sys,os,secrets,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'host'))
from remote import *
if not api('/api/state')['sim']:raise SystemExit('Requires simulator. Refusing hardware.')
peer=('192.168.0.4',49732)
def test(mode):
    key=secrets.token_hex(32)
    app=Companion(key,mode,False)
    aes=AESGCM(bytes.fromhex(key))
    proof=bytes(16)
    def request(action=0,msg=b'',slot=0,sim=1):
        rid=secrets.token_bytes(16)
        q=REQ.pack(rid,proof,mode,action,slot,0,sim,0,msg)
        iv=secrets.token_bytes(12)
        enc=aes.encrypt(iv,q,b'NX3Q')
        return rid,iv+enc[-16:]+enc[:-16]
    def exchange(pair):
        nonlocal proof
        rid,q=pair
        out=app.reply(q,peer)
        s=STATE.unpack(aes.decrypt(out[:12],out[28:]+out[12:28],b'NX3R'))
        assert s[0]==rid and s[2]==mode and s[7] and s[3]==3
        proof=s[1]
        return s
    bad=bytearray(request()[1]);bad[-1]^=1
    assert app.reply(bytes(bad),peer) is None
    assert not exchange(request())[8]
    assert not exchange(request(1))[4]
    app.control=True
    assert exchange(request())[8]
    assert not exchange(request(1,slot=4))[4]
    assert not exchange(request(1,sim=0))[4]
    assert exchange(request(1))[4]
    assert not exchange(request(2))[4]
    app.proof=(*app.proof[:-1],time.monotonic()-1)
    assert not exchange(request(1))[4]
    for a in (3,4,5):
        app.last=-10
        pair=request(a,b'Mesh Nexus simulation')
        s=exchange(pair)
        assert s[15].startswith(b'Submitted'),s[15]
        assert exchange(pair)[15].startswith(b'Rejected')
        assert exchange(request(a,b'Retry'))[15].startswith(b'Wait')
    assert not api('/api/state')['enabled']
    print('PASS',mode,'authentication, read-only, channel binding, expiry, pause, all destinations, replay and rate limit')
test(3)
test(4)
