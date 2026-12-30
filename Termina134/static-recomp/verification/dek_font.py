# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate the upstream rasterizer with platform digest support in place of Qt."""
from pathlib import Path
import sys
root=Path(__file__).resolve().parents[1]/'vendor/dekui'
out=Path(sys.argv[1])
src=root/'src/mm3d'
data=(root/'externals/rocknroll-one/latin.ttf').read_bytes()
template=(src/'hd_font_data.h.in').read_text()
(out/'hd_font_data.h').write_text(template.replace('@ROCKNROLL_FONT_BYTES@',','.join(map(str,data))))
code=(src/'hd_font.cpp').read_text().replace('#include <QCryptographicHash>','#include "mm_digest.hpp"')
a=code.index('    const auto hash = QCryptographicHash')
b=code.index('    const auto it =',a)
code=code[:a]+'    const auto hash = dekDigest(tiled);\n'+code[b:].replace('hash.toStdString()', 'hash')
(out/'dek_font.cpp').write_text(code)

# Only the v2 generated numeric glyphs. Expand once on the build host.
import re, struct, zlib
src_code=(src/'counter_font.cpp').read_text()
digest=re.findall(r'"([a-f0-9]{64})"',src_code.split('constexpr std::array Digests{',1)[1].split('};',1)[0])
data=(src/'saria_counter_art.bin').read_bytes()
raw=zlib.decompress(data[4:])
assert len(raw)==int.from_bytes(data[:4],'big')
glyphs=[];pixels=bytearray();i=0
while i<len(raw):
    sheet,x,y,w,h=struct.unpack_from('<BHHHH',raw,i)
    i+=9
    size=w*h*32
    if sheet in (0,1,3):
        assert x+w<=128 and y+h<=128 and w*h
        glyphs.append((int(sheet==1),x,y,w,h,len(pixels)))
        pixels.extend(raw[i:i+size])
    i+=size
assert i==len(raw) and len(glyphs)==51
with (out/'dek_digits.inc').open('w') as f:
    f.write('static constexpr const char* ids[]={"'+digest[0]+'","'+digest[1]+'"};\n')
    f.write('static constexpr unsigned cells[][6]={'+','.join('{'+','.join(map(str,c))+'}' for c in glyphs)+'};\n')
    f.write('static constexpr unsigned char ink[]={\n')
    for j in range(0,len(pixels),128):f.write(','.join(map(str,pixels[j:j+128]))+',\n')
    f.write('};\n')

# Press Start uses the v2 Thin artwork. The first locale is the US English
# atlas identified by this port. Bake both cells at the profile glow setting.
import json
art=(src/'press_start.bin').read_bytes()
raw=zlib.decompress(art[4:])
cell=208*32*4*4*2
assert len(raw)==int.from_bytes(art[:4],'big')==6*3*cell
glow=int(json.loads((root/'resources/mm3d/defaults/presentation.json').read_text())['startup_press_glow_percent'])
assert 0<=glow<=250
width=150 if glow>100 else 100
weight=abs(glow-100)
endpoint=2*cell+(cell//2 if glow>100 else 0)
press=bytearray(raw[:2*cell])
for i in range(cell//2):
    at=cell+2*i+1
    press[at]=(press[at]*(width-weight)+raw[endpoint+i]*weight+width//2)//width
with (out/'dek_press.inc').open('w') as f:
    f.write('static constexpr unsigned char ink[]=\n')
    for j in range(0,len(press),96):
        f.write('"'+''.join('\\x%02x'%x for x in press[j:j+96])+'"\n')
    f.write(';\n')

# DekUI v2 CounterFont::LabelPatches and PaintWorldMap. The US runtime
# decodes the texture top-down, so preserve the source row order here.
def unpack_labels(name):
    data=(src/name).read_bytes()
    raw=zlib.decompress(data[4:])
    assert len(raw)==int.from_bytes(data[:4],'big')
    return raw

labels=unpack_labels('menu_lettering.bin')
regions=[(28,80,116,24),(144,104,144,24),(144,80,144,24),(144,56,144,24),
         (0,104,144,24),(28,56,116,24),(0,32,144,24),(144,32,144,24),
         (288,56,144,24),(288,80,144,24),(288,104,144,24)]
cells=[]
ink=bytearray()
def patch(sheet,region,raw,offset):
    x,y,w,h=region
    size=w*h*32
    cells.append((sheet,x,y,w,h,len(ink)))
    ink.extend(raw[offset:offset+size])
    return offset+size

pos=(64*16+44*24)*32
for region in regions:
    pos=patch(0,region,labels,pos)
for x in (0,42,84):
    pos=patch(1,(x,0,42,24),labels,pos)
pos=patch(2,(0,50,128,22),labels,5*pos)
assert pos+4*44*24*32==len(labels)
world=unpack_labels('world_map_labels_en.bin')
pos=0
for x,y,w,h,n in [(0,0,144,19,9),(144,0,130,19,9),(274,0,130,19,6),
                  (404,0,108,21,4),(0,180,192,19,4),(213,208,111,16,3)]:
    for row in range(n):
        pos=patch(3,(x,y+row*h,w,h),world,pos)
assert pos==len(world)
with (out/'dek_labels.inc').open('w') as f:
    f.write('static constexpr unsigned regions[][6]={'+','.join('{'+','.join(map(str,c))+'}' for c in cells)+'};\n')
    f.write('static constexpr unsigned char art[]=\n')
    for j in range(0,len(ink),96):
        f.write('"'+''.join('\\x%02x'%x for x in ink[j:j+96])+'"\n')
    f.write(';\n')

# A/B tracks, shared number track, then five smaller HUD captions.
# Keep only this port's three languages. Each tile is uploaded separately.
actions=unpack_labels('action_prompts.bin')
extra=zlib.decompress(Path(__file__).with_name('prompt_ink.bin').read_bytes())
action_cells=[(x*64,94+y*18,64,18) for y in range(9) for x in range(5 if y<2 else 4)]
numbers=[(384+i*16,240,16,16) for i in range(8)]
aux=[(256,y,64,16) for y in (0,16,32)]+[(440,y,48,16) for y in (144,192)]
stride=38*64*18*32
assert len(actions)==7*stride+8*16*16*32
cells.clear()
ink.clear()
pos=0
for lang in range(3):
    at=lang*stride
    for cell in action_cells:
        at=patch(lang,cell,actions,at)
    assert at==(lang+1)*stride
    at=7*stride
    for cell in numbers:
        at=patch(lang,cell,actions,at)
    for cell in aux:
        pos=patch(lang,cell,extra,pos)
assert pos==len(extra)
with (out/'dek_actions.inc').open('w') as f:
    f.write('static constexpr unsigned regions[][6]={'+','.join('{'+','.join(map(str,c))+'}' for c in cells)+'};\n')
    f.write('static constexpr unsigned char ink[]=\n')
    for j in range(0,len(ink),96):
        f.write('"'+''.join('\\x%02x'%x for x in ink[j:j+96])+'"\n')
    f.write(';\n')
