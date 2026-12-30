# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise capture checks without game data or Vulkan."""
import contextlib
import io
import math
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest

from check_ui_regression import check_frame, layout
from check_presentation import check_projection, check_field, eye, hud_vertices, lenses


def frame(angle=65, screen=0, flags=2, position=(0,0,0)):
    buf = bytearray(b'MMFRAME2'+struct.pack('<2I',0,1)+bytes(216))
    struct.pack_into('<f',buf,16+4,1/math.tan(math.radians(angle/2)))
    struct.pack_into('<f',buf,16+56,-1)
    struct.pack_into('<4I',buf,16+124,flags,0,1,screen)
    buf.extend(struct.pack('<II3f',0,1,*position)+bytes(44+8))
    return buf


class PresentationTests(unittest.TestCase):
    def test_sprite_capture_changes_are_scoped(self):
        a=frame()
        offset=layout(a)[2]+12
        struct.pack_into('<4f',a,offset,1,1,1,.5)
        b=a.copy()
        struct.pack_into('<4f',b,offset,0,1,6/255,64/255)
        self.assertEqual(check_frame(a,b,[]),1)
        b[offset+16]=1
        with self.assertRaisesRegex(ValueError,'outside sprite'):
            check_frame(a,b,[])
        b[offset+16]=0
        struct.pack_into('<f',b,offset,.5)
        with self.assertRaisesRegex(ValueError,'8-bit modulation'):
            check_frame(a,b,[])
        struct.pack_into('<I',a,16+124,1)
        struct.pack_into('<I',b,16+124,1)
        with self.assertRaisesRegex(ValueError,'outside sprite'):
            check_frame(a,b,[])

    def test_upload_coverage(self):
        a=frame()
        pixels=layout(a)[1]
        struct.pack_into('<I',a,pixels-4,4)
        a[pixels:pixels]=bytes(16)
        b=a.copy()
        b[pixels+4]=1
        self.assertEqual(check_frame(a,b,[(1,1,2)]),0)
        with self.assertRaisesRegex(ValueError,'pending upload'):
            check_frame(a,a,[(1,1,2)])
        with self.assertRaisesRegex(ValueError,'upload extent'):
            check_frame(a,b,[(1,2,2)])
        b[pixels+12]=1
        with self.assertRaisesRegex(ValueError,'outside sprite'):
            check_frame(a,b,[(1,1,2)])

    def test_projection_isolation(self):
        a=frame(angle=45)
        b=frame(angle=65)
        for data in (a,b):
            struct.pack_into('<f',data,32,-.6*struct.unpack_from('<f',data,20)[0])
        self.assertEqual(check_projection(a,b),(1,0))
        b[16+84]=1
        with self.assertRaises(ValueError):
            check_projection(a,b,True)
        with self.assertRaisesRegex(ValueError,'non-gameplay'):
            check_projection(frame(angle=45,screen=1),frame(screen=1))

    def test_jump_catches_one_bad_frame(self):
        with TemporaryDirectory() as path, contextlib.redirect_stdout(io.StringIO()):
            folder=Path(path)
            ids=[1709,1710,1711]
            for n in ids:
                (folder/f'frame-{n}.bin').write_bytes(frame())
            check_field(folder,ids,65)
            (folder/'frame-1710.bin').write_bytes(frame(45))
            with self.assertRaisesRegex(ValueError,'1710'):
                check_field(folder,ids,65)

    def test_excludes_preview_and_orthographic_views(self):
        self.assertFalse(lenses(frame(screen=1)))
        hud=frame()
        struct.pack_into('<f',hud,16+56,0)
        self.assertFalse(lenses(hud))
        with self.assertRaises(ValueError):
            lenses(frame()[:80])

    def test_clock_and_dialogue_can_only_move_top_screen_xy(self):
        self.assertEqual(hud_vertices(frame(),frame(position=(2,3,0))),1)
        for args in ({'screen':1},{'flags':1}):
            with self.assertRaises(ValueError):
                hud_vertices(frame(**args),frame(position=(0,1,0),**args))
        with self.assertRaises(ValueError):
            hud_vertices(frame(),frame(position=(0,0,1)))
        with self.assertRaises(ValueError):
            hud_vertices(frame(),frame(angle=45))

    def test_camera_position_uses_material_and_optional_lighting(self):
        self.assertIsNone(eye(frame()))
        for lights in (0,44):
            flags=0x10000001|((145+lights)<<2)|(0x80000000 if lights else 0)
            capture=frame(flags=flags)[:232]
            capture.extend(struct.pack('<I',144+lights)+bytes(4*(144+lights)))
            struct.pack_into('<12f',capture,236+4*12,1,0,0,9,0,1,0,-4,0,0,1,3)
            self.assertEqual(eye(capture),(9,-4,3))
        with self.assertRaises(ValueError):
            eye(frame(flags=0x10000001))


if __name__=='__main__':
    unittest.main()
