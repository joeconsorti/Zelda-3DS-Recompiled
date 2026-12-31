# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerate MM lettering in a disposable directory and compare every byte.

Use Python 3.12, Pillow 12.2.0, NumPy, SciPy and CairoSVG. Keep editor
fonts outside the source tree. Run PromptInk with JDK 21 in headless mode.
"""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
MM=ROOT/'Termina134/static-recomp'
DEK=MM/'vendor/dekui'
SARIA=ROOT/'sariaui-android'


def compare(target,original):
    if original.read_bytes()!=target.read_bytes():
        raise ValueError(f'{target.name} differs on this host, keep the reference artwork')
    print('Exact match',original.name,flush=True)


def render(nunito,noto):
    from PIL import ImageFont
    sys.path.insert(0,str(DEK/'tools/mm3d'))
    import generate_action_prompts as actions
    import generate_menu_lettering as menu
    import generate_world_map_labels as world
    def font(path,sha):
        if hashlib.sha256(path.read_bytes()).hexdigest()!=sha:
            raise ValueError('Different font input '+path.name)
        return ImageFont.truetype(str(path),512,layout_engine=ImageFont.Layout.BASIC)
    header=font(nunito,'f934d7142fb4784bf828da485b7dcbd90c0c80d514e9d49a5da0ed3a1ae2491d')
    header.set_variation_by_axes([900,100,12,500])
    number=font(noto,'bfb7bb691513f12e734dc346c03a03f784912432d7e3fa8e56efcf906fe86b3d')
    number.set_variation_by_axes([900,100])
    rock=font(DEK/'externals/rocknroll-one/latin.ttf','01d3a1a3d4828a87374afb2558c046c1989587fbb3095994ab07401357b2c80d')
    with tempfile.TemporaryDirectory() as scratch:
        work=Path(scratch)
        src=work/'src/mm3d'
        src.mkdir(parents=True)
        for name,generate,args in (
                ('world_map_labels_en.bin',world.generate,(rock,world.ENGLISH)),
                ('menu_lettering.bin',menu.generate,(header,number)),
                ('action_prompts.bin',actions.generate,(header,))):
            (src/name).write_bytes(generate(*args))
            compare(src/name,DEK/'src/mm3d'/name)
        shutil.copytree(DEK/'tools/mm3d',work/'tools/mm3d')
        shutil.copytree(DEK/'externals/rocknroll-one',work/'externals/rocknroll-one')
        def run(*args):subprocess.run(args,cwd=work,check=True)
        run(sys.executable,'tools/mm3d/generate_press_start.py',SARIA/'src/oot3d/hd_font_thin_data.h')
        compare(src/'press_start.bin',DEK/'src/mm3d/press_start.bin')
        run(sys.executable,'tools/mm3d/generate_counter_art.py',SARIA,src/'saria_counter_art.bin')
        compare(src/'saria_counter_art.bin',DEK/'src/mm3d/saria_counter_art.bin')
        (work/'verification').mkdir()
        shutil.copyfile(MM/'verification/PromptInk.java',work/'verification/PromptInk.java')
        shutil.copytree(DEK/'externals/rocknroll-one',work/'vendor/dekui/externals/rocknroll-one')
        run('java','-Djava.awt.headless=true','verification/PromptInk.java')
        compare(work/'verification/prompt_ink.bin',MM/'verification/prompt_ink.bin')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('nunito',type=Path)
    p.add_argument('noto',type=Path)
    render(**vars(p.parse_args()))
