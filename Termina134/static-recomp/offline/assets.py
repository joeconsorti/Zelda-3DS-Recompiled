# SPDX-License-Identifier: GPL-2.0-or-later
"""Turn a local RomFS into a sorted, memory-mappable archive of native assets."""
import argparse
import hashlib
from pathlib import Path
import struct
import tempfile

from cartridge import check, word

MAGIC = b'SARPCK01'
HEADER = struct.Struct('<8sII')
RECORD = struct.Struct('<IIQQ')
MAX_FILE = 64 * 1024 * 1024


def align(n, boundary):
    return (n + boundary - 1) & -boundary


def decode(data):
    if not data.startswith(b'LzS\1'):
        return data
    check(len(data) >= 16, 'short compressed asset')
    size, packed = struct.unpack_from('<II', data, 8)
    check(packed == len(data) - 16 and size <= min(MAX_FILE, packed * 9), 'invalid LzS size')
    ring = bytearray(4096)
    output = bytearray()
    pos = 16
    while len(output) < size:
        check(pos < len(data), 'missing LzS flags')
        flags = data[pos]
        pos += 1
        for bit in range(8):
            if len(output) == size:
                break
            check(pos < len(data), 'short LzS stream')
            if flags & (1 << bit):
                ring[(4078 + len(output)) & 4095] = data[pos]
                output.append(data[pos])
                pos += 1
            else:
                check(pos + 2 <= len(data), 'short LzS reference')
                at = data[pos] | ((data[pos + 1] & 240) << 4)
                count = (data[pos + 1] & 15) + 3
                pos += 2
                check(len(output) + count <= size, 'LzS output overrun')
                for i in range(count):
                    value = ring[(at + i) & 4095]
                    ring[(4078 + len(output)) & 4095] = value
                    output.append(value)
    check(pos == len(data), 'trailing LzS data')
    return output


def pack(source, start, length, out, *, convert=None, stream=None, unpack=decode):
    def read(at, size):
        check(0 <= at <= length and 0 <= size <= min(length - at, MAX_FILE), 'asset range')
        source.seek(start + at)
        data = source.read(size)
        check(len(data) == size, 'short asset read')
        return data

    header = read(0, 40)
    data_start = word(header, 36)
    check(word(header, 0) == 40 and data_start <= length, 'invalid archive header')
    dirs_at, dirs_size = struct.unpack_from('<II', header, 12)
    files_at, files_size = struct.unpack_from('<II', header, 28)
    check(40 <= dirs_at < dirs_at + dirs_size <= files_at <= files_at + files_size <= data_start,
          'invalid asset tables')
    dirs = read(dirs_at, dirs_size)
    files = read(files_at, files_size)

    def entries(table, size):
        pos = 0
        while pos < len(table):
            check(pos + size <= len(table), 'short record')
            n = word(table, pos + size - 4)
            end = pos + size + align(n, 4)
            check(n % 2 == 0 and end <= len(table) and n <= 2048, 'invalid asset name')
            name = table[pos + size:pos + size + n].decode('utf-16le')
            check(name not in {'.', '..'} and not any(c in name for c in '/\\\0'), 'unsafe path')
            yield pos, word(table, pos), name
            pos = end

    parents = {p: (parent, name) for p, parent, name in entries(dirs, 24)}
    check(parents.get(0) == (0, ''), 'missing archive root')
    items = {}
    for pos, parent, name in entries(files, 32):
        check(name, 'empty filename')
        path = [name]
        while parent:
            check(parent in parents and len(path) <= 128, 'invalid parent or directory cycle')
            parent, component = parents[parent]
            check(component, 'empty directory')
            path.append(component)
        key = '/'.join(reversed(path)).encode('utf-8')
        check(len(key) <= 4096 and key not in items, 'duplicate or oversized asset path')
        offset, size = struct.unpack_from('<QQ', files, pos + 8)
        items[key] = (data_start + offset, size)
    generated = {}
    if convert:
        total = 0
        limit = getattr(convert, 'max_derived_bytes', 512*1024**2)
        for key, (offset, size) in items.items():
            if not key.endswith((b'.bcsar', b'.ctxb', b'.zar', b'.cmb', b'.zsi')):
                continue
            for name, data in convert(key, unpack(read(offset, size))):
                check(name not in items and name not in generated, 'duplicate derived asset')
                total += len(data)
                check(len(data) <= MAX_FILE and total <= limit, 'oversized derived assets')
                generated[name] = data
        items.update((name, (0, 0)) for name in generated)
    # Stream large derived assets straight to the output, one at a time.
    # Keep the original RomFS entries addressable by the compiled game.
    streamed = {}
    if stream:
        name_for, decode_stream = stream
        for key, location in items.items():
            name = name_for(key)
            if name:
                check(name not in items and name not in streamed, 'duplicate stream key')
                streamed[name] = location
        items.update(streamed)
    names_at = HEADER.size + RECORD.size * len(items)
    payload = align(names_at + sum(map(len, items)), 16384)
    check(payload <= MAX_FILE, 'oversized directory')
    out.write(HEADER.pack(MAGIC, len(items), payload))
    name_offset = names_at
    records = []
    converted = 0
    for key, (at, size) in sorted(items.items()):
        if key in streamed:
            data = decode_stream(read(at, size))
            check(len(data) <= MAX_FILE, 'oversized decoded stream')
            converted += 1
        elif key in generated:
            data = generated.pop(key)
            converted += 1
        else:
            raw = read(at, size)
            data = unpack(raw)
            converted += data is not raw
        records.append(RECORD.pack(name_offset, len(key), payload, len(data)))
        out.seek(payload)
        out.write(data)
        payload = align(payload + len(data), 16)
        check(payload <= 4 * 1024**3, 'oversized output')
        name_offset += len(key)
    out.seek(HEADER.size)
    out.writelines(records)
    out.writelines(sorted(items))
    out.truncate(payload)
    return len(items), converted


def main():
    from build import read_input
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cartridge', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    _, _, _, rom = read_input(args.cartridge, False)
    check(rom, 'asset packing requires a complete CCI')
    check(not args.output.resolve().is_relative_to(Path(__file__).resolve().parents[2]),
          'keep the archive outside the checkout')
    _, start, length = rom
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        file = Path(tmp) / 'assets.pack'
        with args.cartridge.open('rb') as src, file.open('wb') as dest:
            count, converted = pack(src, int(start), int(length), dest)
        file.chmod(0o600)
        args.output.hardlink_to(file)  # fail if the destination already exists
    with args.output.open('rb') as f:
        digest = hashlib.file_digest(f, 'sha256').hexdigest()
    print(f'Packed {count} files, expanded {converted} LzS assets, SHA-256 {digest}')


if __name__ == '__main__':
    main()
