# SPDX-License-Identifier: GPL-2.0-or-later
import sys
from importlib.machinery import ExtensionFileLoader, ModuleSpec


class Extensions:
    # Android installs native libraries with a lib prefix. Keep extension
    # code there, separate from both the user's game and writable app files.
    def __init__(self, path):
        self.path = path

    def find_spec(self, name, path, target=None):
        if name in ('_struct', '_ctypes', '_random', '_bisect', '_sha2', '_sha1', '_md5',
                    '_blake2', '_sha3', 'mmap', 'math', 'array', 'binascii', 'zlib', '_bz2', '_lzma',
                    '_posixsubprocess', 'fcntl', 'select', '_json', '_heapq', 'unicodedata'):
            filename = self.path + '/libpy_' + name + '.so'
            spec = ModuleSpec(name, ExtensionFileLoader(name, filename), origin=filename)
            spec.has_location = True
            return spec


def run(folder, libs):
    if not any(isinstance(f, Extensions) for f in sys.meta_path):
        sys.meta_path.append(Extensions(libs))
    from import_game import prepare
    prepare(folder, libs + '/libconvert.so')


def renderer(folder, libs):
    if not any(isinstance(f, Extensions) for f in sys.meta_path):
        sys.meta_path.append(Extensions(libs))
    from local_cache import ensure
    ensure(folder,libs,'oot')
