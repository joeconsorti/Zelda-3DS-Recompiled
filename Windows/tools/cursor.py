"""Pack the original pointer as a multi-resolution Windows alpha cursor."""
from pathlib import Path
import struct,subprocess,sys
out=Path(sys.argv[1])
src=Path(__file__).resolve().parents[1]/'src/pointer.svg'
sizes=[32,40,48,56,64,80,96,128]
index=struct.pack('<HHH',0,2,len(sizes))
data=b''
for w in sizes:
    png=subprocess.check_output(['inkscape',src,'-w',str(w),'-o','-','--export-type=png'])
    pixels=subprocess.check_output(['convert','png:-','-flip','-depth','8','bgra:-'],input=png)
    assert len(pixels)==w*w*4
    mask=bytearray((w+31)//32*4*w)
    for i,a in enumerate(pixels[3::4]):
        if not a: mask[i//w*((w+31)//32)*4+i%w//8]|=128>>(i%8)
    dib=struct.pack('<IiiHHIIiiII',40,w,2*w,1,32,0,len(pixels),0,0,0,0)+pixels+mask
    index+=struct.pack('<BBBBHHII',w,w,0,0,round(w/16),round(w/16),len(dib),6+16*len(sizes)+len(data))
    data+=dib
out.write_bytes(index+data)
