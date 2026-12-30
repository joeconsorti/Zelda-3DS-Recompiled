# SPDX-License-Identifier: GPL-2.0-or-later
"""Resolve the sound player's group/file references once, when making the pack."""
from sound import word, blocks, section
from cartridge import check
import struct

def group_index(raw):
    archive = memoryview(raw)
    parts = blocks(archive, b'CSAR')
    info, files = parts[b'INFO'][1], parts[b'FILE'][1]
    tables = []
    for i, expected in enumerate((2632, 14, 27, 22, 25, 10, 106)):
        at = word(info, 8*i+4)
        check(word(info, at) == expected, 'changed Joker archive table')
        tables.append([at+word(info, at+8+8*k) for k in range(expected)])
    def file(index):
        check(index < len(tables[6]), 'bad group file id')
        ref = tables[6][index]
        offset, size = word(info, ref+16), word(info, ref+20)
        return offset, section(files, offset, size)
    result = bytearray(b'JOKGRP01')
    embedded = 0
    for k, row in enumerate(tables[4]):
        base, data = file(word(info, row))
        padded = (len(data)+31) & ~31
        check(word(data,12)==padded, "bad group padding")
        data = section(files,base,padded)
        group = blocks(data, b'CGRP')
        refs, extra = group[b'INFO'][1], group[b'INFX'][1]
        def entries(view, tag):
            n = word(view, 0)
            check(0 < n <= 64, 'invalid group member count')
            for j in range(n):
                check(word(view, 4+8*j) == tag, 'wrong group member type')
                yield word(view, 8+8*j)
        ids = []
        for p in entries(refs, 0x7900):
            index = word(refs, p)
            offset, content = file(index)
            check(bytes(content[:4]) in (b'CSEQ', b'CBNK', b'CWAR'), 'bad group resource')
            kind = word(refs, p+4)
            if kind == 0x1f00:
                check(offset == base + group[b'FILE'][0] + word(refs,p+8)
                      and len(content) == word(refs,p+12), 'group and archive disagree')
                embedded += 1
            else:
                check(kind == 0 and word(refs,p+8) == 0xffffffff, 'invalid shared group reference')
            ids.append(index)
        cues = []
        for p in entries(extra, 0x7901):
            item = word(extra, p)
            kind, index = item >> 24, item & 0xffffff
            check(kind in (1,2,3) and index < len(tables[kind-1]), 'invalid group dependency')
            if kind == 1:
                cues.append(item)
        # Fixed-size directory in the immutable pack. Never allocate a second
        # DSP heap, even when the game requested a background load.
        check(len(cues) <= 32, 'too many group cues')
        result.extend(struct.pack('<34I', len(ids), len(cues), *cues, *([0]*(32-len(cues)))))
    check(embedded == 47, 'incomplete embedded sound files')
    return bytes(result)
