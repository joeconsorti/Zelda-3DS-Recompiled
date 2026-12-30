# SPDX-License-Identifier: GPL-2.0-or-later
"""Check a MM_TIME_TEST + MM_MESSAGE_TEST run. Review the matching images separately."""
from pathlib import Path
import re
import sys
from check_time_cycle import log_for, require


def verify(folder):
    log = log_for(folder)
    before, accepted, after = log.partition('Rewind confirmed slot=')
    require(accepted, 'no accepted reset')
    # The shared dialogue window also renders instrument help before this prompt.
    rows = re.findall(r'^Textbox tick=(\d+) layout=([0-9a-f]+) global=([0-9a-f]+) '
                      r'id=1b8a phase=9 y=([\d.-]+) scale=([\d.-]+) ', before, re.M)
    require(rows, 'no visible reset choice')
    require(any(layout == window and float(y) == 0 and float(scale) == .67
                for _, layout, window, y, scale in rows), 'missing authored reset description pose')
    require(re.search(r'^Runtime frame=\d+ .* page=7 ', before, re.M), 'missing routed modal')
    rewind = after.split('Rewind entry slot=', 1)[0]
    pages = re.findall(r'^Runtime frame=\d+ .* page=(\d+) ', rewind, re.M)
    require(len(pages) >= 2, 'insufficient post-confirmation frames')
    require('7' not in pages, 'lost-items grid was still routed after acceptance')
    print('PASS reset confirmation pose, acceptance and', len(pages), 'rewind samples without the panel')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('usage: check_reset_panel.py REPLAY_DIRECTORY')
    verify(Path(sys.argv[1]))
