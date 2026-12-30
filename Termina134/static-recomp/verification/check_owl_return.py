# SPDX-License-Identifier: GPL-2.0-or-later
"""Check two independent ARM sessions against private copies of save slot 0."""
from check_time_cycle import checksum, require, log_for
import re
import sys
from pathlib import Path


def verify(save_dir, resume_dir):
    require(save_dir.resolve() != resume_dir.resolve(), 'independent sessions')
    save = (save_dir/'live.log').read_text()
    resume = log_for(resume_dir)
    snapshot = (save_dir/'save0.bin').read_bytes()
    cycle = (resume_dir/'save0.bin').read_bytes()
    for data in (cycle, snapshot):
        require(len(data) == 0x13618 and data[:4] == b'MJR\x08', 'native slot')
        require(checksum(data) == int.from_bytes(data[0x1a88:0x1a8a], 'little'), 'native CRC')
    require(snapshot[0x351e] and not cycle[0x351e], 'owl flag')
    header = bytes([67,83,1,0])
    require((save_dir/'.cycle0.v1').read_bytes() == header+cycle+snapshot, 'suspended record')
    require((resume_dir/'.cycle0.v1').read_bytes() == header+cycle, 'one-time resume')
    require('Owl dialogue expanded=1' in save and
            'Classic slot 0 verified, title request=1' in save, 'owl save and title')
    events = ['File preview preserved the owl suspension', 'Owl return preflight=1',
              'Owl return entered on idle', 'Owl return dismissed',
              'Classic slot 0 verified, title request=0']
    index = -1
    for event in events:
        index = resume.find(event, index + 1)
        require(index >= 0 and resume.count(event) == 1, event)
        print(event)
    focus = re.search(r'^Owl focus before=([0-9a-f]+) after=([0-9a-f]+) expected=([0-9a-f]+) ', resume, re.M)
    require(focus and focus[2] != '0' and focus[2] == focus[3], 'owl focus at dismissal')
    if 'Textbox tick=' in resume:
        pages = re.findall(r'^Textbox tick=\d+ layout=([0-9a-f]+) global=([0-9a-f]+) id=c01 '
                           r'phase=([45]) y=-5\.40 scale=0\.81 plate=1\.09 indicator=([0-9a-f]+) '
                           r'x=-3\.10 y=43\.60$', resume, re.M)
        require({phase for layout, window, phase, icon in pages
                 if layout == window and icon != '0'} == {'4', '5'}, 'both return page layouts')
        print('Verified native dialogue box and advance marker on both pages')
    after = resume.split('Owl return dismissed',1)[1]
    clocks = re.findall(r'Runtime frame=\d+ day=1 time=([0-9a-f]+) .* state=402 ', after)
    require(len(clocks) > 1 and int(clocks[-1],16)>int(clocks[0],16), 'clock after dismissal')
    print('PASS owl save, title request, preview, single use, notice and return to play')
    print('The initial cycle in this separate owl test is a fixture.')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('usage: check_owl_return.py SUSPEND_DIRECTORY RESUME_DIRECTORY')
    verify(*map(Path, sys.argv[1:]))
