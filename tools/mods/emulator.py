# SPDX-License-Identifier: GPL-2.0-or-later
"""Match emulator texture names to private prepared data. Never extract ZIP paths."""
from collections import defaultdict
import io
import json
from pathlib import Path, PurePosixPath
import re
from struct import iter_unpack, unpack_from, pack
from tempfile import TemporaryDirectory
from zipfile import ZipFile, BadZipFile

FORMATS = [0x14016752,0x14016754,0x80346752,0x83636754,0x80336752,0x14016758,
           0x80000006,0x14016756,0x14016757,0x67606758,0x67616756,0x67616757,0x675a,0x675b]
BPP = [32,24,16,16,16,16,16,8,8,8,4,4,4,8]
TEX = re.compile(r'^tex1_(\d+)x(\d+)_([a-f0-9]{1,16})_(\d+)(?:_mip(\d+))?$', re.I)
MAX = 64 << 20


def directory(rom):
    count, = unpack_from('<I',rom,8)
    return {rom[k:k+n].decode():(off,length)
            for k,n,off,length in iter_unpack('<IIQQ',rom[16:16+count*24])}


def raw_locations(game,rom,scene):
    """Use model metadata, never a filename-to-game-data table in the distribution."""
    files = directory(rom)
    if game == 'mm':
        _, table, count, shapes, nt, _ = unpack_from('<6I',scene,8)
        offsets = {i:p for i,p,_ in iter_unpack('<III',scene[table+16*(count+shapes):])}
        for _,at,size in iter_unpack('<QII',scene[table:table+16*count]):
            tags = at+unpack_from('<I',rom,at+48)[0]
            data = at+unpack_from('<I',rom,at+68)[0]
            for i in range(tags+12,tags+12+36*unpack_from('<I',rom,tags+8)[0],36):
                fmt,rel = unpack_from('<II',rom,i+12)
                yield offsets[i],fmt,data+rel
        return
    for key,(idx,length) in files.items():
        if not key.startswith('@cmb/'):
            continue
        start = files[key[5:]][0]
        count, = unpack_from('<I',rom,idx+8)
        body = idx+16+16*count
        for at,size,first,n in iter_unpack('<4I',rom[idx+16:body]):
            tags,data = unpack_from('<I16xI',rom,start+at+44)
            for j in range(n):
                k = body+(first+j)*64
                name = rom[k:k+64].split(b'\0')[0].decode()
                fmt,rel = unpack_from('<II',rom,start+at+tags+24+36*j)
                yield files[name][0],fmt,start+at+data+rel
    # Auxiliary CTXB textures do not have CMB metadata.
    for key,(start,length) in files.items():
        if key.startswith('@'):
            continue
        end = start+length
        at = start
        while (at := rom.find(b'ctxb',at,end))!=-1:
            origin = at
            at += 4
            if origin+24>end:
                break
            size,version,_,tags,data = unpack_from('<5I',rom,origin+4)
            if version!=1 or size>end-origin or tags+12>size or data>size:
                continue
            count = unpack_from('<I',rom,origin+tags+8)[0]
            if tags+12+36*count>size:
                continue
            for j in range(count):
                w,h,fmt,rel = unpack_from('<HHII',rom,origin+tags+20+36*j)
                if fmt not in FORMATS or not (0<w<=1024 and 0<h<=1024):
                    continue
                src = origin+data+rel
                value = 14695981039346656037
                for x in rom[src:src+w*h*BPP[FORMATS.index(fmt)]//8]:
                    value = ((value^x)*1099511628211)&0xffffffffffffffff
                name = f'@rgba/{fmt:08x}/{w}x{h}/{value:016x}'
                if name in files:
                    yield files[name][0],fmt,src


def hashes(src, rgba, w, h, fmt):
    import numpy as np
    from cityhash import CityHash64
    # Citra's original hash is over a bottom-up, linear buffer. Colour
    # formats 0..4 retain their packed channels. Other formats expand to RGBA.
    if fmt < 5:
        b = BPP[fmt]//8
        pixels = np.frombuffer(src, np.uint8).reshape(h//8,w//8,2,2,2,2,2,2,b)
        linear = pixels.transpose(0,2,4,6,1,3,5,7,8).reshape(h,w,b)
    else:
        linear = np.frombuffer(rgba, np.uint8).reshape(h,w,4)
        if fmt in (8,11):
            linear = linear.copy()
            linear[:,:,:3] = 0
    return CityHash64(linear[::-1].tobytes()), CityHash64(src)


def index(game,rom,scene,entries):
    keys = {p:(k,w,h) for k,(p,w,h) in entries.items() if h}
    result = defaultdict(set)
    seen = set()
    for p,tag,source in raw_locations(game,rom,scene):
        if p in seen or p not in keys or tag not in FORMATS:
            continue
        k,w,h = keys[p]
        fmt = FORMATS.index(tag)
        data = rom[source:source+w*h*BPP[fmt]//8]
        old,new = hashes(data,scene[p:p+4*w*h],w,h,fmt)
        for version,digest in enumerate((old,new)):
            result[(version,digest)].add((k,w,h,fmt))
        seen.add(p)
    return result


def unpack_asset(raw,expected):
    if raw[:4] != b'LzS\x01':
        return raw
    if len(raw)<16 or unpack_from('<II',raw,8)!=(expected,len(raw)-16) or expected>MAX:
        raise ValueError('wrong LzS length')
    # Same ring layout as the two offline importers.
    output,ring,pos = bytearray(),bytearray(4096),16
    while len(output)<expected:
        bits = raw[pos]
        pos += 1
        for i in range(8):
            if len(output)==expected:
                break
            if bits & (1<<i):
                val = raw[pos]
                pos += 1
                ring[(4078+len(output))&4095] = val
                output.append(val)
            else:
                a = raw[pos] | ((raw[pos+1]&240)<<4)
                n = (raw[pos+1]&15)+3
                pos += 2
                for j in range(n):
                    val = ring[(a+j)&4095]
                    ring[(4078+len(output))&4095] = val
                    output.append(val)
    if len(output)!=expected or pos!=len(raw):
        raise ValueError('malformed LzS')
    return output


def source_files(folder,stack):
    if folder.is_dir():
        base = folder.resolve()
        return None, {p.relative_to(folder).as_posix():p for p in folder.rglob('*')
                if p.is_file() and not p.is_symlink() and p.resolve().is_relative_to(base)}
    try:
        archive = stack.enter_context(ZipFile(folder))
    except BadZipFile as exc:
        raise ValueError('Select a ZIP or an extracted folder') from exc
    return archive, {i.filename:i for i in archive.infolist() if not i.is_dir()}


def convert(game,rom,scene,entries,source,dest,stack,max_size):
    from PIL import Image
    import zmod
    archive,members = source_files(source,stack)
    def read(name,limit=MAX):
        f = members[name]
        if isinstance(f,Path):
            zmod.check(f.stat().st_size<=limit,'input too large')
            return f.read_bytes()
        zmod.check(f.file_size<=limit,'ZIP member too large')
        return archive.read(f)
    roots = [n for n in members if PurePosixPath(n).name.lower()=='pack.json']
    zmod.check(len(roots)<=1,'Select a single texture pack at a time')
    config = json.loads(read(roots[0],8<<20).decode('utf-8-sig')) if roots else {}
    zmod.check(isinstance(config,dict) and isinstance(config.get('options',{}),dict)
               and isinstance(config.get('textures',{}),dict),'Invalid pack.json')
    options = config.get('options',{})
    for flag in ('use_new_hash','flip_png_files'):
        zmod.check(flag not in options or isinstance(options[flag],bool),f'Invalid {flag} value')
    versions = [int(bool(options['use_new_hash']))] if 'use_new_hash' in options else [0,1]
    aliases = defaultdict(set)
    for key,names in config.get('textures',{}).items():
        zmod.check(re.fullmatch(r'(?:0[xX])?[0-9a-fA-F]{1,16}',key),'Invalid texture hash')
        for n in names if isinstance(names,list) else [names]:
            zmod.check(isinstance(n,str),'Invalid texture alias')
            aliases[PurePosixPath(n.replace('\\','/')).name.lower()].add(int(key,16))
    targets = {}
    issues = []
    native = {k.lower():k for k in entries if k.startswith('romfs/')}
    lookup = None
    for name in sorted(members):
        f = PurePosixPath(name.replace('\\','/').lower())
        if '..' in f.parts or f.is_absolute() or '__macosx' in f.parts:
            continue
        if f.suffix in ('.ips','.bps','.3gx','.plg','.cia','.elf','.cxi','.3dsx') or f.name in ('code.bin','code.bps','exheader.bin'):
            issues.append((name,'unsupported executable or binary patch'))
            continue
        if 'romfs' in f.parts:
            key = native.get('/'.join(f.parts[f.parts.index('romfs'):]))
            if key:
                targets[key] = name
            else:
                issues.append((name,'unknown or unsupported RomFS path'))
            continue
        if f.suffix not in ('.png','.dds'):
            if f.name not in ('pack.json','readme.txt') and f.suffix in ('.bin','.ktx','.ktx2','.webp','.jpg','.jpeg','.tga','.bmp'):
                issues.append((name,'unsupported patch or texture format'))
            continue
        match = TEX.fullmatch(f.stem)
        names = set(aliases[f.name])
        if match:
            if int(match[5] or 0):
                continue
            names.add(int(match[3],16))
        if not names:
            issues.append((name,'unrecognized texture name'))
            continue
        if lookup is None:
            lookup = index(game,rom,scene,entries)
        found = set()
        for digest in names:
            for v in versions:
                for key,w,h,fmt in lookup.get((v,digest),()):
                    if not match or digest in aliases[f.name] or (int(match[1]),int(match[2]),int(match[4]))==(w,h,fmt):
                        found.add(key)
        if not found:
            issues.append((name,'no matching prepared texture'))
        for key in sorted(found):
            if key in targets and targets[key]!=name:
                issues.append((targets[key],'overridden by '+name))
            targets[key] = name
    # Stage in an isolated sibling, then publish the complete conversion at once.
    zmod.check(not dest.exists() and not dest.name.startswith('.') and len(dest.name)<=160,
               'Choose a new, visible output directory with a short name')
    with TemporaryDirectory(dir=dest.parent) as temp:
        stage = Path(temp)/'converted'
        stage.mkdir()
        writer = None
        parts = count = done = 0
        total = 0
        def close_part():
            if writer:
                writer.seek(8)
                writer.write(pack('<II',count,length))
                writer.close()
        for key,name in targets.items():
            pos,w,h = entries[key]
            try:
                if h:
                    with Image.open(io.BytesIO(read(name)),formats=['PNG','DDS']) as im:
                        zmod.check(max(im.size)<=8192 and im.width*h==im.height*w and im.width>=w,
                                   'incompatible replacement size')
                        scale = max(i for i in (1,2,4,8) if max(w,h)*i<=max_size and w*i<=im.width)
                        img = im.convert('RGBA')
                        if im.format=='DDS' or not options.get('flip_png_files',True):
                            img = img.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                        if img.size!=(w*scale,h*scale):
                            img = img.resize((w*scale,h*scale),Image.Resampling.LANCZOS)
                        data = zmod.levels(img)
                    if scale==1 and data[:w*h*4]==scene[pos:pos+w*h*4]:
                        raise ValueError('unchanged original texture')
                    header = (0,pos,w,h,scale,zmod.signature(scene,pos,w*h*4))
                    path = b''
                else:
                    data = unpack_asset(read(name),w)
                    zmod.check(len(data)==w and data!=rom[pos:pos+w],'unchanged or different unpacked size')
                    path = key[6:].encode()
                    header = (len(path),0,0,0,0,zmod.signature(rom,pos,w))
            except (OSError,ValueError,IndexError,NotImplementedError,BadZipFile,Image.DecompressionBombError) as error:
                issues.append((name,str(error)))
                continue
            if not writer or length+28+len(path)+len(data)>zmod.LIMIT or count>=32768:
                if writer:
                    total += length
                close_part()
                parts += 1
                writer = stack.enter_context((stage/f'{dest.name}-{parts:03d}.zmod').open('wb'))
                writer.write(zmod.MAGIC[game]+bytes(8))
                count = 0
            writer.write(pack('<7I',*header,len(data)))
            writer.write(path)
            writer.write(data)
            length = writer.tell()
            zmod.check(length+total <= 96<<30,'Converted data exceeds the session limit. Try --max-size 1024')
            count += 1
            done += 1
        close_part()
        report = f'{done} replacements, {parts} packs, {len(issues)} notices'
        (stage/'conversion.txt').write_text(report+'\n'+''.join(f'{a}\t{b}\n' for a,b in issues),encoding='utf-8')
        stage.rename(dest)
    print(report)
    if not done:
        raise ValueError('No compatible replacements. See conversion.txt')
