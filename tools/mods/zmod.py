# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a data-only overlay against a private, prepared game directory."""
import argparse
from contextlib import ExitStack
from fnmatch import fnmatchcase
import mmap
import os
from pathlib import Path
from struct import error as StructError, iter_unpack, pack, unpack_from
from tempfile import NamedTemporaryFile

MAGIC = {'oot': b'ZMOD1OOT', 'mm': b'ZMOD1MM3'}
ALLOWED = ('.gmsg', '.ctxb', '.zsi', '.zar', '.gar', '.lzs', '.ptxb', '.qly')
LIMIT = 1 << 30


def check(ok, msg):
    if not ok:
        raise ValueError(msg)


def signature(data, pos, size):
    """Cheap import mismatch check, not an authentication mechanism."""
    result = 2166136261
    for byte in data[pos:pos+min(64, size)]:
        result = ((result ^ byte) * 16777619) & 0xffffffff
    return result


def catalog(game, rom, scene):
    check(rom[:8] == b'SARPCK01', 'Expected a local import')
    count, start = unpack_from('<II', rom, 8)
    check(16+count*24 <= start <= len(rom), 'Invalid pack directory')
    entries = {}
    for k, n, offset, size in iter_unpack('<IIQQ', rom[16:16+count*24]):
        check(k+n <= start and start <= offset <= len(rom)-size, 'Invalid asset')
        key = rom[k:k+n].decode()
        if game == 'oot' and key.startswith('@rgba/'):
            w, h = map(int, key.split('/')[2].split('x'))
            check(0 < w <= 1024 and 0 < h <= 1024 and w*h*4 == size, 'Unexpected texture size')
            entries[f'textures/{offset:08x}_{w}x{h}.png'] = offset, w, h
        elif not key.startswith('@') and key.endswith(ALLOWED) and 0 < size <= 64 << 20:
            entries['romfs/'+key] = offset, size, 0
    if game == 'mm':
        end, table, models, shapes, count, size = unpack_from('<6I', scene, 8)
        first = table+(models+shapes)*16
        check(scene[:8] == b'MM10GPU1' and len(rom) == size and
              first+count*12 == end == len(scene), 'Incompatible scene and asset pack')
        for info, offset, words in iter_unpack('<III', scene[first:]):
            w, h = unpack_from('<HH', rom, info+8)
            check(0 < w <= 1024 and 0 < h <= 1024 and w*h <= words and offset+words*4 <= table, 'Invalid image record')
            entries[f'textures/{offset:08x}_{w}x{h}.png'] = offset, w, h
    return entries


def texture(file, w, h):
    from PIL import Image
    with Image.open(file, formats=['PNG']) as img:
        scale = img.width // w
        check(scale in (1, 2, 4, 8) and img.size == (w*scale, h*scale)
              and max(img.size) <= 2048, f'{file}: use 1x, 2x, 4x or 8x, max 2048 per axis')
        # Pillow resizes RGBA in premultiplied space to avoid transparent fringes.
        base = img.convert('RGBA')
        return scale, levels(base)


def levels(base):
    from PIL import Image
    pixels = bytearray(base.tobytes())
    for level in range(1, 4):
        size = (base.width >> level, base.height >> level)
        if min(size):
            pixels.extend(base.resize(size, Image.Resampling.LANCZOS).tobytes())
    return pixels


def build(game, rom, scene, entries, folder, output):
    check(output.suffix == '.zmod' and not output.name.startswith('.'), 'Use a visible .zmod filename')
    check(folder.is_dir(), 'Missing mod folder')
    files = sorted(f for f in folder.rglob('*') if f.is_file() and not f.name.startswith('.'))
    check(0 < len(files) <= 32768, 'Expected 1 to 32768 replacement files')
    targets = set()
    with NamedTemporaryFile(dir=output.parent, delete=False) as dest:
        tmp = Path(dest.name)
    try:
        with tmp.open('wb') as out:
            out.write(MAGIC[game] + pack('<II', len(files), 0))
            for file in files:
                key = file.relative_to(folder).as_posix()
                check(key in entries and file.resolve().is_relative_to(folder.resolve()),
                      f'Unknown or external replacement: {key}')
                pos, w, h = entries[key]
                check((bool(h), pos) not in targets, f'Duplicate target: {key}')
                targets.add((bool(h), pos))
                if h:
                    scale, data = texture(file, w, h)
                    check(scale != 1 or data[:w*h*4] != scene[pos:pos+w*h*4],
                          f'{key}: remove unchanged original images')
                    header = (0, pos, w, h, scale, signature(scene, pos, w*h*4))
                    name = b''
                else:
                    name = key[6:].encode()
                    check(len(name) <= 512 and file.stat().st_size == w,
                          f'{key}: expected exactly {w} bytes of unpacked data')
                    data = file.read_bytes()
                    check(data != rom[pos:pos+w], f'{key}: remove unchanged original files')
                    header = (len(name), 0, 0, 0, 0, signature(rom, pos, w))
                out.write(pack('<7I', *header, len(data)))
                out.write(name)
                out.write(data)
                check(out.tell() <= LIMIT, 'Pack exceeds 1 GiB, split into smaller packs')
            length = out.tell()
            out.seek(12)
            out.write(pack('<I', length))
        os.replace(tmp, output)
    finally:
        tmp.unlink(missing_ok=True)
    print(f'{output}: {len(files)} entries, {length:,} bytes')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', choices=MAGIC)
    parser.add_argument('data', type=Path, help='Local prepared data directory')
    sub = parser.add_subparsers(dest='cmd', required=True)
    ls = sub.add_parser('list')
    ls.add_argument('pattern', nargs='?', default='*')
    preview = sub.add_parser('preview', help='Write private reference PNGs for matching textures')
    preview.add_argument('pattern')
    preview.add_argument('folder', type=Path)
    create = sub.add_parser('build')
    create.add_argument('folder', type=Path)
    create.add_argument('output', type=Path)
    sub.add_parser('names', help='List both Citra/Azahar texture names and their native targets')
    compat = sub.add_parser('import', help='Convert a Citra/Azahar texture pack or LayeredFS mod')
    compat.add_argument('source', type=Path, help='Extracted folder or ZIP')
    compat.add_argument('output', type=Path, help='New destination folder')
    compat.add_argument('--max-size', type=int, default=2048, choices=[1024,2048])
    args = parser.parse_args()
    with ExitStack() as stack:
        def mapped(name):
            file = stack.enter_context((args.data / name).open('rb'))
            return stack.enter_context(mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ))
        rom = mapped('pack' if args.game == 'mm' else 'assets.pack')
        scene = mapped('scene.bin') if args.game == 'mm' else rom
        entries = catalog(args.game, rom, scene)
        if args.cmd == 'names':
            import emulator
            table=emulator.index(args.game,rom,scene,entries)
            for (version,digest),items in sorted(table.items()):
                for key,w,h,fmt in sorted(items):
                    print('new' if version else 'legacy',f'tex1_{w}x{h}_{digest:016X}_{fmt}_mip0.png',key)
            return
        if args.cmd == 'import':
            import emulator
            emulator.convert(args.game,rom,scene,entries,args.source,args.output,stack,args.max_size)
            return
        if args.cmd == 'build':
            build(args.game, rom, scene, entries, args.folder, args.output)
            return
        for key, (offset, w, h) in entries.items():
            if not fnmatchcase(key, args.pattern):
                continue
            if args.cmd == 'list':
                print(key, '' if h else f'{w} bytes')
            elif h:
                from PIL import Image
                dest = args.folder / key
                dest.parent.mkdir(parents=True, exist_ok=True)
                with dest.open('xb') as file:
                    Image.frombytes('RGBA', (w, h), scene[offset:offset+4*w*h]).save(file, 'PNG')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, ImportError, StructError) as error:
        raise SystemExit(str(error))
