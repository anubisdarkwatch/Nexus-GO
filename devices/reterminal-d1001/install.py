"""Revision-aware USB install or rollback on the Seeed reTerminal D1001 P4 only."""
import argparse, hashlib, os, struct, time
from pathlib import Path
import esptool as esp

BASE=Path(__file__).resolve().parent
def check(ok,msg):
    if not ok:raise SystemExit(msg)
def variant(rev):
    if 1<=rev<=199:return 'prev3',1,199
    if 301<=rev<=399:return 'postv3',301,399
    raise SystemExit('Unsupported P4 revision. Stopping.')
def image(directory,rev):
    name,lo,hi=variant(rev)
    path=directory/('D1001-'+name+'-merged.bin')
    digest=dict(reversed(l.split()) for l in (directory/'SHA256SUMS.txt').read_text().splitlines())
    data=path.read_bytes()
    check(hashlib.sha256(data).hexdigest()==digest[path.name],'Image checksum failed')
    for offset in (8192,65536):
        check(data[offset]==233 and struct.unpack_from('<HH',data,offset+15)==(lo,hi),'Chip revision mismatch')
    return data

def perform(chip,args):
    check(chip.CHIP_NAME=='ESP32-P4','Wrong USB device. Select the D1001 ESP32-P4 port.')
    check(not chip.secure_download_mode and not chip.get_secure_boot_enabled() and not chip.get_flash_encryption_enabled(),
          'Protected device. Stopping.')
    rev=chip.get_chip_revision()
    name=variant(rev)[0]
    uid=bytes(chip.read_mac()).hex()
    chip=esp.run_stub(chip)
    esp.attach_flash(chip)
    cap=esp.detect_flash_size(chip)
    check(cap in ('16MB','32MB'),'Unexpected flash capacity.')
    size=int(cap[:-2])*1048576
    print(f'D1001 candidate, ESP32-P4 v{rev//100}.{rev%100}, {cap}, {name}. Confirm the board label yourself.')
    prefix=f'D1001-{uid}-'
    if args.restore:
        old=args.restore
        data=old.read_bytes()
        check(old.name.startswith(prefix) and len(data)==size and
              hashlib.sha256(data).hexdigest()==old.with_suffix('.sha256').read_text().strip(),
              'Restore requires the original full backup and checksum for this exact device.')
        action='RESTORE'
    else:
        data=image(BASE/('firmware' if args.demo else 'private'),rev)
        action='INSTALL'
    check(input(f'This replaces P4 software and settings. Type {action} D1001 to back up and continue > ')==action+' D1001','Cancelled.')
    if not args.slow:chip.change_baud(460800)
    folder=BASE/'backups'
    folder.mkdir(mode=0o700,exist_ok=True)
    out=folder/(prefix+time.strftime('%Y%m%d-%H%M%S')+'.bin')
    print('Saving full P4 flash. Keep USB connected.')
    raw=esp.read_flash(chip,0,size)
    check(raw and len(raw)==size,'Backup incomplete')
    with out.open('xb') as stream:stream.write(raw)
    digest=hashlib.sha256(raw).hexdigest()
    check(hashlib.sha256(out.read_bytes()).hexdigest()==digest,'Backup verification failed')
    out.with_suffix('.sha256').write_text(digest+'\n')
    print('Backup saved at',out)
    esp.write_flash(chip,[(0,data)])
    esp.verify_flash(chip,[(0,data)])
    esp.reset_chip(chip)
    print('P4 write verified. The D1001 can restart now.')
def main():
    os.umask(0o077)
    check(esp.__version__=='5.2.0','Install esptool 5.2.0 first')
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('port')
    p.add_argument('--slow',action='store_true',help='Stay at 115200 baud')
    group=p.add_mutually_exclusive_group()
    group.add_argument('--demo',action='store_true',help='Use the unpaired D1001 image')
    group.add_argument('--restore',type=Path,help='Restore the entire P4 from a backup made by this program')
    args=p.parse_args()
    if not args.demo and not args.restore:
        check((BASE/'private'/'SHA256SUMS.txt').exists(),'Run setup.py first or add --demo')
    with esp.detect_chip(port=args.port) as chip:perform(chip,args)
if __name__=='__main__':main()
