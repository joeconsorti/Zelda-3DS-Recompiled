# SPDX-License-Identifier: GPL-2.0-or-later
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from sound import convert, dsp, wave
from sequences import Controller, stereo_pan


def fixture(magic, sections):
    result = bytearray(64)
    struct.pack_into('<4sHHIIH', result, 0, magic, 0xfeff, 64, 0x02000000, 0, len(sections))
    for i, (tag, data) in enumerate(sections):
        size = len(data)+8
        struct.pack_into('<III', result, 20+12*i, 0x7000+i, len(result), size)
        result.extend(struct.pack('<4sI', tag, size) + data)
    struct.pack_into('<I', result, 12, len(result))
    return result


def check():
    assert [stereo_pan(p, 64) for p in (0, 1, 64, 127)] == [-1, -1, 0, 1]
    assert stereo_pan(0, 90) == -37/63
    assert stereo_pan(96, 32) == 0 and stereo_pan(96, 105) == 1
    pan = Controller(64)
    pan.set(12, 0, 20)
    assert pan.at(12) == 64 and pan.at(22) == 32
    pan.set(22, 100, 4)
    assert pan.at(24) == 66 and pan.at(27) == 100
    pan.set(28, 64, 0)
    assert pan.at(28) == 64
    state = bytearray(44)
    struct.pack_into('<h', state, 0, 2048)
    struct.pack_into('<h', state, 34, 10)
    assert list(dsp(b'\x00\x12\xf0', state, 3)) == [11, 13, 12]
    assert list(dsp(b'\x0f\x78', bytes(44), 2)) == [32767, -32768]
    info = bytearray(76)
    struct.pack_into('<BB2x3I4xI', info, 0, 1, 1, 24000, 1, 3, 2)
    for i in range(2):
        struct.pack_into('<I', info, 28+8*i, 20+i*16)
        struct.pack_into('<I', info, 44+16*i, 6*i)
    sample = fixture(b'CWAV', [(b'INFO', info), (b'DATA', struct.pack('<6h', 1, 2, 3, -1, -2, -3))])
    pcm = wave(memoryview(sample))
    assert struct.unpack('<8s6I6h', pcm) == (b'SARPCM01', 3, 24000, 2, 1, 1, 0, 1, -1, 2, -2, 3, -3)
    archive = fixture(b'CSAR', [(b'INFO', bytes(8)), (b'FILE', sample)])
    assert list(convert(b'sound/QueenSound.bcsar', archive)) == [
        (b'@pcm/sound/QueenSound.bcsar/00000058', pcm)]
    for corrupt in (sample[:-1], bytes(len(sample)), b'CWAV'):
        try:
            wave(memoryview(corrupt))
        except ValueError:
            pass
        else:
            raise AssertionError('invalid wave accepted')
    print('Stereo PCM, ADPCM prediction, clipping, archive offsets and rejection tests passed')


if __name__ == '__main__':
    check()
