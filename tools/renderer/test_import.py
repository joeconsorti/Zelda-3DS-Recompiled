# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline tests for atomic import, independent of any private game input."""
import hashlib
from pathlib import Path
import struct
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import local_cache as lc


class ImportTest(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.file=self.root/'renderer.bin'
        self.save=self.root/'save'
        self.save.write_bytes(b'test')
        self.valid=lc.MAGIC+struct.pack('<64sI',b'test',4)+b'data'
        src=SimpleNamespace(GAME='mm',UI='',FILTER=None)
        self.enterContext(patch.dict(sys.modules,renderer_sources=src))
        self.enterContext(patch.dict(lc.EXPECTED,mm=hashlib.sha256(self.valid).hexdigest()))
        self.generate=self.enterContext(patch.object(lc,'generate',return_value={}))
        self.compiler=self.enterContext(patch.object(lc,'Compiler'))
        self.emit=self.enterContext(patch.object(lc,'emit',side_effect=lambda *args:args[-1]('test',b'data')))

    def tearDown(self):
        self.assertEqual(self.save.read_bytes(),b'test')
        self.assertFalse(any(p.is_dir() for p in self.root.iterdir()))

    def load(self):lc.ensure(self.root,self.root,'mm')

    def test_cold_warm_and_repair(self):
        self.load()
        self.assertEqual(self.file.read_bytes(),self.valid)
        self.load()
        self.generate.assert_called_once()
        for broken in (self.valid[:-1],b'',self.valid[:-1]+b'X'):
            self.file.write_bytes(broken)
            self.load()
            self.assertEqual(self.file.read_bytes(),self.valid)
        self.assertEqual(self.generate.call_count,4)

    def test_compiler_error_and_bad_digest(self):
        self.file.write_bytes(b'previous')
        self.compiler.side_effect=RuntimeError
        with self.assertRaises(RuntimeError):self.load()
        self.assertEqual(self.file.read_bytes(),b'previous')
        self.compiler.side_effect=None
        self.emit.side_effect=lambda *args:args[-1]('test',b'fail')
        with self.assertRaises(ValueError):self.load()
        self.assertEqual(self.file.read_bytes(),b'previous')

    def test_wrong_profile_and_interrupted_replace(self):
        with self.assertRaises(ValueError):lc.ensure(self.root,self.root,'oot')
        self.generate.assert_not_called()
        self.file.write_bytes(b'previous')
        with patch.object(lc.os,'replace',side_effect=OSError):
            with self.assertRaises(OSError):self.load()
        self.assertEqual(self.file.read_bytes(),b'previous')


if __name__=='__main__':unittest.main()
