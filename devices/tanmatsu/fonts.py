"""Regenerate the embedded type atlas from the flasher checkout using Pillow."""
from pathlib import Path
from PIL import ImageFont
import sys
root=Path(sys.argv[1])
data=bytearray()
for family,sz in [('ui750',17),('ui750',22),('orbit850',28)]:
    font=ImageFont.truetype(str(root/(family+'.ttf')),sz)
    for code in range(32,127):
        char=chr(code)
        mask,(x,y)=font.getmask2(char,mode='L',anchor='ls')
        data.extend([round(font.getlength(char)),*mask.size,x+64,y+64])
        buf=bytes(mask)+b'\0'
        data.extend((buf[i]&240)|(buf[i+1]>>4) for i in range(0,len(buf)-1,2))
Path('main/type.bin').write_bytes(data)
