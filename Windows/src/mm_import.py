# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows MM3D region checks. All converted content comes from the local cartridge."""
from hashlib import sha256
import hashlib
import json
import struct

from cartridge import application, check, romfs_extent
import import_game

USA = 0x0004000000125500
EUROPE = 0x0004000000125600
TITLES = {USA: 'USA', EUROPE: 'Europe'}
US_ROMFS = (645334272, '9d05c3b2ddd40c928a6191fd7538352bbb9dcfa5bc9074d20b67211c3c00dcfc')
TEXT_LENGTH = 5361588
TEXT_SHA = 'de09b4772b55479504c81d80d6923e4067e0d43431584da3765a1e211dc34cdd'
PROFILE = 'mm-region.json'
DERIVED = ('initial.bin', 'pack', 'scene.bin')


def digest(path):
    with path.open('rb') as data:
        return hashlib.file_digest(data, 'sha256').hexdigest()


def check_european_files(source, offset, size):
    """Check the cartridge's own IVFC integrity tree before converting localized files."""
    with source.open('rb') as stream:
        def read(at, count):
            stream.seek(at)
            data = stream.read(count)
            check(len(data) == count, 'Truncated European cartridge.')
            return data

        partition = int.from_bytes(read(288, 4), 'little') * 512
        head = read(partition, 512)
        start, extent, header = (n*512 for n in struct.unpack_from('<III', head, 432))
        start += partition
        check(512 <= header <= 4096 and 0 < size <= 1024**3, 'Unexpected European RomFS size.')
        ivfc = read(start, header)
        check(sha256(ivfc).digest() == head[480:512], 'European RomFS header checksum mismatch.')
        levels = [struct.unpack_from('<QQI', ivfc, i) for i in (12, 36, 60)]
        check(all(power == 12 for _, _, power in levels), 'Unsupported RomFS block layout.')
        master_size, = struct.unpack_from('<I', ivfc, 8)
        check(0 < master_size <= header-96, 'Invalid RomFS master list.')
        expected = ivfc[96:96+master_size]
        hashes = offset + ((size+4095)//4096)*4096
        for level, (relative, length, _) in enumerate(levels):
            # Physical order is data, first-level hashes, second-level hashes.
            pos = offset if level == 2 else hashes + relative
            blocks = (length+4095)//4096
            check(blocks and blocks*32 == len(expected) and
                  pos+blocks*4096 <= start+extent, 'Invalid RomFS level bounds.')
            for i in range(0, blocks, 256):
                batch = read(pos+i*4096, min(256, blocks-i)*4096)
                for j in range(0, len(batch), 4096):
                    idx = (i+j//4096)*32
                    check(sha256(batch[j:j+4096]).digest() == expected[idx:idx+32],
                          f'European game data failed integrity verification at level {level+1}, block {idx//32}.')
            if level < 2:
                expected = read(pos, length)


def inspect(source, report):
    title, base, length, image = application(source)
    fields = f'{title:016X} ({TITLES.get(title, "unknown")}), base {base:08X}, text {length} bytes'
    print('MM3D cartridge', fields, flush=True)
    report.append(('Cartridge', fields))
    check(title in TITLES, f'Expected MM3D USA or Europe. Selected title ID {title:016X}.')
    check(base == 0x100000, f'Unexpected program base {base:08X}. Expected 00100000.')
    check(length == TEXT_LENGTH, f'Unsupported MM3D revision. Text length {length}, expected {TEXT_LENGTH}.')
    image_hash = sha256(image).hexdigest()
    text_hash = sha256(image[:length]).hexdigest()
    report.extend([('Program SHA-256', image_hash), ('Text SHA-256', text_hash)])
    offset, size = romfs_extent(source)
    h = sha256()
    with source.open('rb') as f:
        f.seek(offset)
        remaining = size
        while remaining:
            data = f.read(min(remaining, 1048576))
            check(data, 'Truncated RomFS')
            h.update(data)
            remaining -= len(data)
    report.append(('RomFS', f'{size} bytes, SHA-256 {h.hexdigest()}'))
    if title == EUROPE:
        check_european_files(source, offset, size)
    return title, image, (size, h.hexdigest())


def check_program(image):
    # Both ports compile exactly this instruction range. Regional data
    # following it remains in the user's own image.
    check(len(image) == 5967872, f'Unexpected MM3D program size {len(image)}.')
    check(sha256(image[:TEXT_LENGTH]).hexdigest() == TEXT_SHA,
          'The program differs from the supported MM3D Rev 1 instructions. See the startup report.')


def prepare(source, lib, reference, report):
    title, image, romfs = inspect(source, report)
    check_program(image)
    if title == USA:
        check(sha256(image).hexdigest() == reference['initial.bin'], 'Unsupported US program revision.')
        check(romfs == US_ROMFS, 'US game data differs from the supported Rev 1 release.')
    folder = source.parent
    print('Compiling MM3D', TITLES[title], flush=True)
    import_game.compile_native(folder, image, str(lib))
    archive = folder/'pack'
    count, _ = import_game.pack(source, image, archive, *import_game.decoders(str(lib)))
    summary = import_game.compile_scene(archive, folder, str(lib))
    (folder/'mm_meadow.inc').unlink()
    report.append(('Converted', f'{count} entries, {summary["models"]} models, {summary["textures"]} textures'))
    if title == EUROPE:
        # Localized assets affect the directory size and the offsets stored
        # in the scene index. Keep the compiler pins independent of these.
        check(count > 0 and summary['models'] and summary['textures'], 'Incomplete European data conversion.')
        manifest = {'title': title, 'romfs': romfs,
                    'outputs': {name: digest(folder/name) for name in DERIVED}}
        (folder/PROFILE).write_text(json.dumps(manifest), encoding='ascii')


def checks(folder, reference):
    manifest = folder/PROFILE
    if not manifest.exists():
        return reference
    check(manifest.stat().st_size < 2048, 'Invalid region manifest size.')
    info = json.loads(manifest.read_text(encoding='ascii'))
    check(info['title'] == EUROPE and len(info['romfs'][1]) == 64,
          'Unsupported region manifest.')
    outputs = info['outputs']
    check(set(outputs) == set(DERIVED), 'Invalid regional output list.')
    # No local file can override code, compiler, dispatch or entry table pins.
    initial = folder/'initial.bin'
    check(initial.stat().st_size == 5967872, 'Incorrect European image size.')
    check_program(initial.read_bytes())
    return {**reference, **outputs}

