# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare BCSTM music using the same DSP decoder and PCM layout as CWAV."""
from array import array
import struct
import sys
from sound import blocks, check, section, word, dsp

PREFIX = b'sound/streaming/'
PCM = b'@stream/'


def stream_index(raw):
    info = blocks(raw, b'CSAR')[b'INFO'][1]
    sounds, files = word(info, 4), word(info, 52)
    check(word(info, sounds) == 140 and word(info, files) == 137, 'stream table size')
    data = bytearray(b'JOKSTR01')
    for i in range(140):
        entry = sounds + word(info, sounds+8+i*8)
        file, player = struct.unpack_from('<II', section(info, entry, 8))
        check(file < word(info, files) and player >> 24 == 4, 'stream reference')
        ref = files + word(info, files+8+file*8)
        check(word(info, ref) == 0x220d, 'stream file type')
        name = bytes(section(info, ref+word(info, ref+4), min(128, len(info)-ref-word(info, ref+4)))).split(b'\0')[0]
        check(name.startswith(b'stream/') and name.endswith(b'.bcstm') and len(name)<120, 'bad stream name')
        data.extend(struct.pack('<II120s', player & 0xffffff, info[entry+8], name))
    return bytes(data)


def decode_stream(raw, decoder=dsp):
    parts = blocks(memoryview(raw), b'CSTM')
    info, seek, data = (parts[k][1] for k in (b'INFO', b'SEEK', b'DATA'))
    desc, table = word(info, 4), word(info, 20)
    codec, loop, channels, _, rate, start, frames, count, stride, samples, last_bytes, last_samples, padded, seek_bytes, interval = struct.unpack(
        '<4B11I', section(info, desc, 48))
    check(codec == 2 and loop in (0, 1) and (not loop or start < frames)
          and channels in (1, 2, 7, 8) and word(info, table) == channels
          and 1000 <= rate <= 192000 and 0 < frames <= (64*1024*1024-32)//(channels*2)
          and count > 0 and samples == interval == 14336 and stride == 8192
          and 0 < last_samples <= samples and frames == (count-1)*samples + last_samples
          and 0 < last_bytes <= padded <= stride and seek_bytes == 4, 'bad stream parameters')
    base = word(info, desc+52)
    check((count-1)*stride*channels + padded*channels <= len(data)-base, 'short stream')
    check(seek_bytes*count*channels <= len(seek), 'short seek table')
    out = array('h', [0]) * (frames * channels)
    for ch in range(channels):
        record = table + word(info, table+8+ch*8)
        check(word(info, record) == 0x300, 'bad stream channel')
        state = bytes(section(info, record+word(info, record+4), 34))
        for block in range(count):
            final = block+1 == count
            n = last_samples if final else samples
            offset = base + block*stride*channels + ch*(padded if final else stride)
            history = section(seek, (block*channels+ch)*seek_bytes, 4)
            decoded = decoder(section(data, offset, last_bytes if final else stride), state + history, n)
            pos = block*samples*channels + ch
            out[pos:pos+n*channels:channels] = decoded
    if sys.byteorder == 'big':
        out.byteswap()
    # Preserve the two interactive multitrack scores separately from stereo PCM.
    tag = b'SARPCM01' if channels <= 2 else b'JOKMULT1'
    return struct.pack('<8s6I', tag, frames, rate, channels, start, loop, 0) + out.tobytes()


def stream_key(name):
    if name.startswith(PREFIX + b'stream/') and name.endswith(b'.bcstm'):
        return PCM + name[len(PREFIX):]
