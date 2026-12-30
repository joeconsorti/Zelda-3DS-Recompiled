# SPDX-License-Identifier: GPL-2.0-or-later
"""Private device conversion. Only accept the exact supported retail revision."""
import hashlib
from pathlib import Path

from cartridge import check, application, romfs_extent
from preparation import identity
from assets import pack
from textures import Converter


def prepare(directory, library):
    folder = Path(directory)
    source = folder / 'source.cci'
    title, base, length, image = application(source)
    check((title, base, length) == (0x0004000000033500, 0x100000, 3971496), 'unknown revision')
    check(hashlib.sha256(image).hexdigest() ==
          'ef210566e1d9d16879a746dfb063fcbad232f0171d860de906531ecc526cc020', 'unknown code')
    start, size = romfs_extent(source)
    identity((source, start, size), image)
    (folder / 'initial.bin').write_bytes(image)
    converter = Converter(folder, library or None)
    # Keep several hundred MB of derived mip levels and PCM off the Java/native heaps.
    with source.open('rb') as src, (folder / 'assets.pack').open('wb') as dst, \
            (folder / 'scratch').open('w+b') as spool:
        pack(src, start, size, dst, convert=converter, spool=spool)
    (folder / 'scratch').unlink()
