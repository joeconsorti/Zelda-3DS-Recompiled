# SPDX-License-Identifier: GPL-2.0-or-later
"""Generated fixtures only. Run from the repository root with Python 3.10+."""
import io
import json
from contextlib import ExitStack
from pathlib import Path
from struct import unpack_from
from tempfile import TemporaryDirectory
from unittest import TestCase, main, mock
from zipfile import ZipFile

from cityhash import CityHash64
from PIL import Image
import emulator
import zmod
from test_mods import fixture


class EmulationFormats(TestCase):
    def test_morton_order(self):
        # Hand-written 8x8 Morton interleave and OpenGL bottom-up row order.
        raw = bytes(range(256))
        indices = (0, 1, 4, 5, 16, 17, 20, 21)
        linear = b''.join(raw[4*(x+2*y):4*(x+2*y)+4]
                          for y in reversed(indices) for x in indices)
        self.assertEqual(emulator.hashes(raw, None, 8, 8, 0),
                         (CityHash64(linear), CityHash64(raw)))

    def test_packs(self):
        for game in ('mm','oot'):
            for version in (0,1):
                with self.subTest(game=game,version=version), TemporaryDirectory() as tmp, ExitStack() as stack:
                    root=Path(tmp)
                    rom,scene=fixture(game)
                    keys=zmod.catalog(game,rom,scene)
                    key=next(k for k in keys if k.startswith('textures/'))
                    path=root/'sample.zip'
                    image=Image.new('RGBA',(16,16),(1,2,3,255))
                    image.putpixel((0,0),(5,4,3,255))
                    png=io.BytesIO()
                    image.save(png,'PNG')
                    alias='materials/roof.png'
                    entry=alias if version else 'tex1_8x8_000000000000CAFE_12_mip0.png'
                    config={'options':{'use_new_hash':bool(version),'flip_png_files':not version}}
                    if version:
                        config['textures']={'CAFE':[alias]}
                    with ZipFile(path,'w') as z:
                        z.writestr('load/textures/title/pack.json',json.dumps(config))
                        z.writestr('load/textures/title/'+entry,png.getvalue())
                        z.writestr('load/textures/title/tex1_8x8_CAFE_12_mip1.png',png.getvalue())
                        z.writestr('mods/title/romfs/LAYOUT/test.ctxb',b'Z'*64)
                        z.writestr('mods/title/code.ips',b'PATCH')
                        z.writestr('../escape',b'')

                    table={(version,0xcafe):{(key,8,8,12)}}
                    with mock.patch.object(emulator,'index',return_value=table), mock.patch.object(zmod,'LIMIT',1500):
                        emulator.convert(game,rom,scene,keys,path,root/'out',stack,1024)
                    parts=sorted((root/'out').glob('*.zmod'))
                    self.assertEqual(len(parts),2)
                    first=parts[0].read_bytes()
                    self.assertEqual(first[:8],zmod.MAGIC[game])
                    self.assertEqual(unpack_from('<II',first,8),(1,len(first)))
                    self.assertEqual(unpack_from('<I',first,32)[0],2)
                    self.assertEqual(first[44:48],bytes((1,2,3,255) if version else (5,4,3,255)))
                    self.assertEqual(parts[1].read_bytes()[44:],b'layout/test.ctxb'+b'Z'*64)
                    self.assertIn('code.ips',(root/'out/conversion.txt').read_text())
                    self.assertFalse((root/'escape').exists())

    def test_empty_conversion(self):
        with TemporaryDirectory() as tmp, ExitStack() as stack:
            root=Path(tmp)
            source=root/'test'
            source.mkdir()
            (source/'code.ips').write_bytes(b'PATCH')
            with self.assertRaisesRegex(ValueError,'No compatible'):
                emulator.convert('mm',b'',b'',{},source,root/'out',stack,2048)
            self.assertFalse(list(root.rglob('*.zmod')))


if __name__=='__main__':
    main()
