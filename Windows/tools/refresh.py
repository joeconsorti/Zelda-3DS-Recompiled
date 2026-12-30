# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerate Windows adaptations from the live Android source on every build."""
from pathlib import Path
import filecmp
import shutil
import subprocess
import sys
import tempfile

tools=Path(__file__).resolve().parent

def refresh(source, work):
    # Transform in isolation. Give unchanged sources their previous timestamps
    # so the MinGW dependency files can still skip unaffected translation units.
    with tempfile.TemporaryDirectory(dir=work) as temp:
        stage=Path(temp)
        tree=stage/'tree'
        tree.mkdir()
        for depth in range(5):
            for path in source.glob('*/'*depth+'*'):
                if path.suffix in ('.cpp','.hpp','.h','.inc','.inl') and path.is_file():
                    target=tree/path.relative_to(source)
                    target.parent.mkdir(exist_ok=True,parents=True)
                    shutil.copyfile(path,target)
        for script,dest in [('bridge.py',stage/'compiler.cpp'),('adapt.py',tree)]:
            subprocess.run([sys.executable,'-B',tools/script,source,dest],check=True)
        paths=set()
        for f in stage.rglob('*'):
            if not f.is_file(): continue
            rel=f.relative_to(stage)
            paths.add(str(rel))
            dest=work/rel
            if dest.exists() and filecmp.cmp(f,dest,shallow=False): continue
            dest.parent.mkdir(parents=True,exist_ok=True)
            f.replace(dest)
        inventory=work/'windows-inputs.txt'
        if inventory.exists():
            for old in set(inventory.read_text().splitlines())-paths:
                path=work/old
                if not path.resolve().is_relative_to((work/'tree').resolve()):
                    raise RuntimeError('Review retired generated input '+old)
                # Keep the old generated file outside the compiler search path.
                if path.is_file():
                    retired=work/'retired'/old
                    retired.parent.mkdir(parents=True,exist_ok=True)
                    path.replace(retired)
        inventory.write_text('\n'.join(sorted(paths))+'\n')

if __name__=='__main__':
    refresh(Path(sys.argv[1]).resolve(),Path.cwd())
