import hashlib,json,sys,tempfile,struct,subprocess
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import setup,install
from install import image,variant
for n in [0,200,300,400]:
    try:variant(n)
    except SystemExit:pass
    else:raise AssertionError('Invalid revision accepted')
with tempfile.TemporaryDirectory() as folder:
    base=Path(folder)
    nx=base/'nano.nxkey'
    k=bytes(range(32))
    ident=hashlib.sha256(k+b'mesh-nexus/v1/id').hexdigest()[:8]
    nx.write_text(json.dumps({'type':'mesh-nexus-v1','id':ident,'seed':k.hex()}))
    out=base/'private'
    setup.provision(out,'Sample','sample987','192.168.2.3','192.168.2.4','192.168.2.5','192.168.2.6',nx)
    for rev in [1,199,301,399]:
        data=image(out,rev)
        fields=setup.FORMAT.unpack_from(data,data.index(setup.MARK))
        assert (out/'D1001.nxprofile').read_bytes()==setup.FORMAT.pack(*fields)
        assert fields[-2].rstrip(b'\0')==('NX-'+ident).encode()
        assert fields[3].rstrip(b'\0').decode()==json.loads((out/'host.json').read_text())['key']
        app=base/'app.bin'
        app.write_bytes(data[65536:])
        report=subprocess.check_output([sys.executable,'-m','esptool','image-info',str(app)])
        assert report.count(b'(valid)')>=2
    try:setup.provision(out)
    except FileExistsError:pass
    else:raise AssertionError('Re-pairing overwrote the private folder')
    for bad in ['127.0.0.1','8.8.8.8','0.0.0.0']:
        try:setup.address(bad)
        except ValueError:pass
        else:raise AssertionError('Bad LAN address')
    chip=SimpleNamespace(CHIP_NAME='ESP32-P4',secure_download_mode=False,get_secure_boot_enabled=lambda:False,
        get_flash_encryption_enabled=lambda:False,get_chip_revision=lambda:301,read_mac=lambda:bytes(6))
    args=SimpleNamespace(restore=None,demo=False,slow=True)
    install.BASE=base
    with patch.object(install,'esp') as es,patch('builtins.input',side_effect=['INSTALL D1001','RESTORE D1001']):
        es.detect_flash_size.return_value='16MB'
        es.read_flash.return_value=b'X'*16777216
        install.perform(chip,args)
        assert es.write_flash.call_args[0][1]==[(0,data)]
        args.restore=next((base/'backups').glob('*.bin'))
        with patch.object(install.time,'strftime',return_value='second'):
            install.perform(chip,args)
        assert es.write_flash.call_args[0][1]==[(0,b'X'*16777216)]
        assert es.verify_flash.call_count==2
print('PASS setup, Nano group, personal images, checksums, revisions, IP filters and mock backup / install / restore')
