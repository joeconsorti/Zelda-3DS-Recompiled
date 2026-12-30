# SPDX-License-Identifier: GPL-2.0-or-later
"""Convert embedded little-endian CWAV samples at build time."""
from array import array
import struct
import sys

from cartridge import check

MAX_FRAMES = 8 * 1024 * 1024


def section(table, offset, size):
    check(0 <= offset <= len(table) and 0 <= size <= len(table) - offset, 'bad audio offset')
    return table[offset:offset + size]


def word(table, offset):
    return int.from_bytes(section(table, offset, 4), 'little')


def blocks(file, magic):
    check(file[:4] == magic and file[4:6] == b'\xff\xfe', 'invalid sound header')
    size = word(file, 12)
    count = int.from_bytes(section(file, 16, 2), 'little')
    header = int.from_bytes(section(file, 6, 2), 'little')
    check(1 <= count <= 8 and 20 + 12*count <= header <= size <= len(file), 'bad audio header size')
    end = header
    result = {}
    for i in range(count):
        ref = 20 + 12*i
        offset, length = word(file, ref+4), word(file, ref+8)
        if offset == 0xffffffff:
            continue
        check(end <= offset and length >= 8 and offset+length <= size, 'bad sound block')
        block = section(file, offset, length)
        tag = bytes(block[:4])
        check(tag not in result and 8 <= word(block, 4) <= length, 'duplicate or invalid sound block')
        result[tag] = (offset+8, block[8:word(block, 4)])
        end = offset+length
    return result


def dsp(data, state, frames):
    """Decode 14-sample Nintendo DSP ADPCM packets, including partial final packets."""
    coeff = struct.unpack('<16h', section(state, 0, 32))
    prev, older = struct.unpack('<hh', section(state, 34, 4))
    out = array('h')
    pos = 0
    while len(out) < frames:
        count = min(frames-len(out), 14)
        block = section(data, pos, 1+(count+1)//2)
        predictor = block[0] >> 4
        check(predictor < 8, 'invalid DSP predictor')
        shift = block[0] & 15
        a, b = coeff[predictor*2:predictor*2+2]
        for i in range(count):
            byte = block[1+i//2]
            value = (byte & 15) if i % 2 else (byte >> 4)
            if value >= 8:
                value -= 16
            acc = (value << (11+shift)) + prev*a + older*b + 1024
            older, prev = prev, max(-32768, min(32767, acc >> 11))
            out.append(prev)
        pos += 8
    return out


def wave(file, decoder=dsp):
    sections = blocks(file, b'CWAV')
    check(b'INFO' in sections and b'DATA' in sections, 'missing wave block')
    info = sections[b'INFO'][1]
    data = sections[b'DATA'][1]
    codec, loop, rate, start, frames = struct.unpack('<BB2xIII', section(info, 0, 16))
    channels = word(info, 20)
    check(1000 <= rate <= 192000 and 0 < frames <= MAX_FRAMES and channels in (1, 2)
          and loop in (0, 1) and (not loop or start < frames), 'invalid wave parameters')
    pcm = array('h', [0]) * (frames*channels)
    for i in range(channels):
        record = 20 + word(info, 28+i*8)
        offset = word(info, record+4)
        if codec == 0:
            samples = array('h', (s << 8 for s in section(data, offset, frames).cast('b')))
        elif codec == 1:
            samples = array('h')
            samples.frombytes(section(data, offset, frames*2))
            if sys.byteorder == 'big':
                samples.byteswap()
        elif codec == 2:
            state = record + word(info, record+12)
            samples = decoder(data[offset:], info[state:], frames)
        else:
            raise ValueError(f'unsupported wave format {codec}')
        pcm[i::channels] = samples
    if sys.byteorder == 'big':
        pcm.byteswap()
    # Header keeps the samples aligned for the native audio callback.
    return struct.pack('<8s6I', b'SARPCM01', frames, rate, channels, start, loop, 0) + pcm.tobytes()


def convert(name, raw, decoder=dsp):
    if name not in (b'sound/QueenSound.bcsar', b'sound/QueenStream.bcsar', b'sound/sequence/JokerSound.bcsar'):
        return
    archive = blocks(memoryview(raw), b'CSAR')
    check(b'INFO' in archive and b'FILE' in archive, 'missing sound archive blocks')
    at, payload = archive[b'FILE']
    limit = at + len(payload)
    while at < limit:
        at = raw.find(b'CWAV\xff\xfe', at, limit)
        if at < 0:
            break
        size = word(raw, at+12)
        check(at+size <= limit and size >= 44, 'wave extends beyond sound archive')
        yield b'@pcm/'+name+b'/%08x' % at, wave(memoryview(raw)[at:at+size], decoder)
        at += size
