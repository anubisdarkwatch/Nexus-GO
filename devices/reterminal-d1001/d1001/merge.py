"""Build the two release images from Arduino build folders. See BUILD.md."""
from pathlib import Path
import hashlib, subprocess, sys, struct
out = Path(__file__).resolve().parent/'firmware'
def tool(*args):
    subprocess.run([sys.executable,'-m','esptool','--chip','esp32p4',*map(str,args)],check=True)
def merge(name,lo,hi,build,lib):
    root=Path(build)/name
    stem='NexusD1001.ino.'
    parts=root/(stem+'partitions.bin')
    loader=root/'release-boot.bin'
    app=root/'release-app.bin'
    for src, dst, original, options in [
        (Path(lib)/'bin/bootloader_dio_80m.elf',loader,'bootloader.bin',[]),
        (root/(stem+'elf'),app,'bin',['--elf-sha256-offset','0xb0'])]:
        tool('elf2image','--flash-mode','dio','--flash-size','16MB','--flash-freq','80m',
             '--min-rev-full',lo,'--max-rev-full',hi,*options,'-o',dst,src)
        generated=dst.read_bytes()
        old=(root/(stem+original)).read_bytes()
        assert generated[:15]==old[:15] and generated[19:-32]==old[19:-32]
        assert struct.unpack_from('<HH',generated,15)==(lo,hi)
        assert hashlib.sha256(generated[:-32]).digest()==generated[-32:]
        tool('image-info',dst)
    (root/"boot_app0.bin").write_bytes((root/(stem+"merged.bin")).read_bytes()[0xe000:0x10000])
    path=out/f'D1001-{name}-merged.bin'
    tool('merge-bin','-o',path,'0x2000',loader,'0x8000',parts,'0xe000',root/'boot_app0.bin','0x10000',app)
    data=path.read_bytes()
    old=(root/(stem+'merged.bin')).read_bytes()
    for offset,src in ((8192,loader),(32768,parts),(57344,root/'boot_app0.bin'),(65536,app)):
        assert data[offset:offset+src.stat().st_size]==src.read_bytes()
    assert data[:8192]==b'\xff'*8192 and data[0x8000:0x10000]==old[0x8000:0x10000]
    assert data[0x10000:]==app.read_bytes()
    return hashlib.sha256(data).hexdigest()+'  '+path.name+'\n'
if __name__=='__main__':
    build,early,late=sys.argv[1:]
    out.mkdir(exist_ok=True)
    sums=merge('prev3',1,199,build,early)+merge('postv3',301,399,build,late)
    (out/'SHA256SUMS.txt').write_text(sums,encoding='ascii')
