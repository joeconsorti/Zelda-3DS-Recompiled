# SPDX-License-Identifier: GPL-2.0-or-later
"""Read a local plaintext NCSD application partition. Never write the input."""
import hashlib
from pathlib import Path
import struct


def check(condition, message):
    if not condition:
        raise ValueError(message)


def word(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def expand(payload, maximum):
    check(8 <= len(payload) <= maximum, 'invalid compressed size')
    trailer, extra = struct.unpack_from('<II', payload, len(payload)-8)
    header = trailer >> 24
    stop = len(payload) - (trailer & 0xffffff)
    pos = len(payload) - header
    check(header >= 8 and 0 <= stop <= pos and extra <= maximum-len(payload), 'bad BLZ footer')
    data = bytearray(payload) + bytes(extra)
    end = out = len(data)
    while pos > stop:
        pos -= 1
        ctrl = data[pos]
        for bit in range(7,-1,-1):
            if pos == stop:
                break
            if ctrl & (1 << bit):
                check(pos >= stop+2, 'truncated BLZ pair')
                pos -= 2
                pair = data[pos]+256*data[pos+1]
                offset, count = 3+(pair & 4095), 3+(pair >> 12)
                check(out-count >= pos and out+offset <= end, 'invalid BLZ range')
                for _ in range(count):
                    out -= 1
                    data[out] = data[out+offset]
            else:
                pos -= 1
                out -= 1
                check(out >= pos, 'BLZ input overlap')
                data[out] = data[pos]
    check(pos == out == stop, 'incomplete BLZ image')
    return bytes(data)


def application(path):
    with Path(path).open('rb') as f:
        size = f.seek(0,2)
        def read(offset, n):
            check(0 <= offset <= size and 0 < n <= size-offset, 'invalid image extent')
            f.seek(offset)
            buf = f.read(n)
            check(len(buf)==n, 'short read')
            return buf
        card = read(0,512)
        check(card[256:260]==b'NCSD', 'expected a CCI/NCSD image')
        start, length = (word(card,i)*512 for i in (288,292))
        check(start>=512 and length>=2560 and start+length<=size, 'invalid first partition')
        head = read(start,2560)
        check(head[256:260]==b'NCCH' and head[399]&4, 'need a plaintext NCCH application')
        check(head[398]==0 and word(head,384)==1024, 'unsupported section layout')
        ex = head[512:1536]
        check(hashlib.sha256(ex).digest()==head[352:384], 'extended header checksum mismatch')
        seg = [struct.unpack_from('<III',ex,i) for i in (16,32,48)]
        base = seg[0][0]
        limit = sum(pages*4096 for _,pages,_ in seg)
        check(0 < limit <= 32*1024*1024 and base+limit <= 2**32, 'invalid image size')
        expected = base
        for address,pages,used in seg:
            check(address==expected and used<=pages*4096, 'noncontiguous segments')
            expected += pages*4096
        off, extent = (word(head,i)*512 for i in (416,420))
        check(off>=2560 and extent>=512 and off+extent<=length, 'invalid ExeFS extent')
        files=read(start+off,512)
        indices=[j for j in range(10) if files[16*j:16*j+8].rstrip(b'\0')==b'.code']
        check(len(indices)==1,'missing or duplicate .code')
        j=indices[0]
        offset,n=struct.unpack_from('<II',files,16*j+8)
        check(0<n<=limit and 512+offset+n<=extent,'invalid .code length')
        data=read(start+off+512+offset,n)
        check(hashlib.sha256(data).digest()==files[480-32*j:512-32*j],'executable checksum mismatch')
        if ex[13]&1:
            data=expand(data,limit)
        check(len(data)==limit and 0<seg[0][2]<=limit, 'unexpected code padding')
        return int.from_bytes(head[280:288],'little'),base,seg[0][2],data


def romfs_extent(path):
    """Return the offset and length of the logical IVFC level 3 data."""
    with Path(path).open('rb') as f:
        card=f.read(512)
        check(len(card)==512 and card[256:260]==b'NCSD','invalid card')
        base=word(card,288)*512
        f.seek(base)
        head=f.read(512)
        check(len(head)==512 and head[256:260]==b'NCCH' and head[399]&4 and head[398]==0,
              'unsupported application partition')
        offset,extent=(word(head,i)*512 for i in (432,436))
        check(offset+extent<=word(card,292)*512 and base+offset+extent<=f.seek(0,2),
              'invalid RomFS range')
        f.seek(base+offset)
        ivfc=f.read(0x60)
        check(len(ivfc)==0x60 and ivfc[:4]==b'IVFC' and word(ivfc,4)==0x10000,'invalid IVFC')
        power=word(ivfc,0x4c)
        check(9<=power<=20 and word(ivfc,0x54)==0x5c,'unsupported IVFC block layout')
        block=1<<power
        start=(0x60+word(ivfc,8)+block-1)&-block
        length=struct.unpack_from('<Q',ivfc,0x44)[0]
        check(40<=length<=extent-start,'invalid level 3 extent')
        f.seek(base+offset+start)
        header=f.read(40)
        check(len(header)==40 and word(header,0)==40 and word(header,36)<=length,
              'invalid RomFS level 3 header')
        return base+offset+start,length
