"""Prepare MM's private archive through the shared Saria packer and mixer."""
from pathlib import Path
import sys
from cartridge import romfs_extent, check

ROOT = Path(__file__).resolve().parent
sys.path[:0] = [str(ROOT / 'offline'), str(ROOT / 'port')]
from assets import pack, decode
from sound import convert, blocks, dsp
from sequences import compile_cues
from joker_streams import stream_index, stream_key, decode_stream
from joker_groups import group_index

SOUND = b'sound/sequence/JokerSound.bcsar'
STREAMS = b'sound/streaming/JokerStreaming.bcsar'

def prepare(source, image, dest, unpack=decode, decoder=dsp):
    seen = set()
    def derive(key, raw):
        if key not in (SOUND, STREAMS):
            return
        check(raw[8:12] == bytes.fromhex('00020302'), 'unexpected CSAR version')
        check({b'INFO', b'FILE'} <= blocks(raw, b'CSAR').keys(), 'missing CSAR sections')
        seen.add(key)
        if key == STREAMS:
            yield b"@audio/streams", stream_index(raw)
        if key == SOUND:
            waves = 0
            for pair in convert(key, raw, decoder):
                yield pair
                waves += 1
            check(waves == 801, 'incomplete MM wave conversion')
            yield b"@audio/groups", group_index(raw)
            yield from compile_cues(raw, image, joker=True)

    with source.open('rb') as src, dest.open('wb') as output:
        stats = pack(src, *romfs_extent(source), output, convert=derive, unpack=unpack, stream=(stream_key, lambda raw: decode_stream(raw, decoder)))
    check(seen == {SOUND, STREAMS}, 'missing MM sound archives')
    return stats
