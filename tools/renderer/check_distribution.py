# SPDX-License-Identifier: GPL-2.0-or-later
"""Fail on known private renderer payloads and private import file names.

Use only with your own local build inputs. Reports contain paths and counts,
never table contents. Passing is a necessary condition, not legal clearance.
"""
from pathlib import Path,PurePosixPath
from zipfile import ZipFile
from io import BytesIO
import argparse
import sys
from split import sections,SPECIALIZED,packed,MAGIC

PRIVATE={'source.cci','initial.bin','renderer.bin','pack','assets.pack','scene.bin',
         'arm64.bin','thumb.txt','entries.bin','text.bin','previous.bin'}
EXT={'.cci','.3ds','.cia','.cxi','.qbf','.zsi','.zar','.cmb','.bcres','.csar','.bcwav'}


def walk(container,prefix='',depth=0):
    if depth>6:raise ValueError('Unexpected archive nesting')
    with ZipFile(container) as z:
        seen=set()
        for f in z.infolist():
            if f.is_dir():continue
            name=PurePosixPath(f.filename.replace('\\','/'))
            if name in seen or name.is_absolute() or '..' in name.parts:raise ValueError('Non-unique or unsafe archive path')
            seen.add(name)
            if f.file_size>512*1024*1024:raise ValueError('Oversized member needs manual review')
            data=z.read(f)
            if data.startswith(b'PK\x03\x04'):
                yield from walk(BytesIO(data),prefix+str(name)+'!',depth+1)
            else:
                yield prefix+str(name),data


def check(package,tables,modules):
    reference=dict(packed(tables))
    if (modules/'scene_groups.inc').exists():reference.update(packed(modules))
    private=[(name,buf) for name,buf in reference.items() if len(buf)>=128]
    programs=[buf for name,buf in sections(modules) if SPECIALIZED.fullmatch(name)]
    if not programs or not private:raise ValueError('Incomplete comparison reference')
    shortest=min(len(b) for _,b in private)
    checked=failures=0
    for path,buf in walk(package):
        checked+=1
        name=PurePosixPath(path.lower().split('!')[-1])
        issues=[]
        if name.name in PRIVATE or name.suffix in EXT or buf.startswith((MAGIC,b'SARPCK01')):
            issues.append('import file')
        if buf[256:260] in (b'NCSD',b'NCCH'):issues.append('cartridge/container header')
        if len(buf)>=shortest:
            issues.extend(key for key,raw in private if raw in buf)
            count=sum(raw in buf for raw in programs)
            if count:issues.append(f'{count} specialized modules')
        if issues:
            failures+=1
            print('REVIEW',path,', '.join(issues))
    print(package.name,checked,'members checked,',failures,'flagged')
    return failures


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tables',type=Path)
    parser.add_argument('modules',type=Path)
    parser.add_argument('packages',type=Path,nargs='+')
    args=parser.parse_args()
    sys.exit(int(bool(sum(check(p,args.tables,args.modules) for p in args.packages))))
