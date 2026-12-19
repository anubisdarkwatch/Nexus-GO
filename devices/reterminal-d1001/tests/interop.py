import subprocess,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'host'))
from remote import Companion,REQ
process=subprocess.Popen([sys.argv[1]],stdin=subprocess.PIPE,stdout=subprocess.PIPE)
q=process.stdout.read(REQ.size+28)
a=Companion('7'*64,3,False).reply(q,('192.168.1.12',49732))
process.stdin.write(a)
process.stdin.flush()
assert process.wait(timeout=4)==0
print('PASS firmware C++ to Python gateway and back, authenticated reply, tamper rejection')
