# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only checks for a real rewind followed by a fresh file-select session."""
from pathlib import Path
import re
import sys


def require(condition, label):
    if not condition:
        raise SystemExit("Failed rewind check for " + label)


def log_for(folder):
    log = (folder / "live.log").read_text()
    require(re.search(r"Stopped rc=0 .*recoveries=0", log), "clean termination")
    return log


def checksum(record):
    value = 0x1017
    for i, byte in enumerate(record):
        if i not in (0x1a88, 0x1a89):
            value ^= byte
        for _ in range(8):
            value = (value >> 1) ^ (0xa001 if value & 1 else 0)
    return value


def verify(source, rewind, reload_dir, song_list=False):
    require(rewind.resolve() != reload_dir.resolve(), "independent sessions")
    before = source.read_bytes()
    slot = (rewind / "save0.bin").read_bytes()
    require(len(slot) == 0x13618 and slot[:4] == b"MJR\x08", "native format")
    require(slot != before and not slot[0x351e], "new permanent record")
    require(checksum(slot) == int.from_bytes(slot[0x1a88:0x1a8a], "little"), "native CRC")
    marker = bytes([67, 83, 1, 0]) + slot
    for folder in (rewind, reload_dir):
        require((folder / "save0.bin").read_bytes() == slot, "reloading keeps the native record intact")
        require((folder / ".cycle0.v1").read_bytes() == marker, "permanent sidecar equality")
    first, second = log_for(rewind), log_for(reload_dir)
    events = ["Rewind confirmed slot=0", "NA_BGM_OCA_TIME_NORMAL", "Rewind entry slot=0",
              "Rewind permanent slot=0 saved=1", "NA_BGM_YOAKE"]
    if song_list:
        # The public pause-page numbers differ from the internal camera state.
        # Require an actual song list and a return to instrument input.
        pages = re.findall(r'Runtime frame=\d+ .* state=402 page=(\d+) oca=1$', first.split(events[0])[0], re.M)
        require(re.search(r'\b13 (?:13 )*10 (?:10 )*13\b', ' '.join(pages)) and
                re.search(r'Instrument pass=5 panel=[1-9a-f]\w* .* list=[1-9a-f]', first),
                'instrument to song list and back')
        print('PASS instrument, song list, instrument before reset')
    cursor = -1
    for event in events:
        cursor = first.find(event, cursor+1)
        require(cursor >= 0, event)
    require(first.count("Rewind permanent") == 1 and "Rewind permanent" not in second, "no double save")
    # Ignore gameplay before the song. Only the clock following dawn
    # proves the reset completed and the game resumed advancing.
    for name, log in (("rewind", first[cursor:]), ("reload", second)):
        frames = re.findall(r"Runtime frame=(\d+) day=1 time=(4[0-9a-f]{3}) form=(\d+) entrance=([0-9a-f]+) state=402", log)
        require(len(frames) >= 2 and int(frames[-1][1], 16) > int(frames[0][1], 16), name+" playable clock")
        print(name, "last Day 1 gameplay frame, time, form, entrance", *frames[-1])
    print("PASS Song of Time, Day 1, CRC, exact checkpoint and fresh-process reload")


if __name__ == "__main__":
    song_list = sys.argv[1:2] == ['--song-list']
    args = sys.argv[2:] if song_list else sys.argv[1:]
    if len(args) != 3:
        raise SystemExit("usage: check_time_cycle.py [--song-list] SOURCE_SAVE REWIND_DIRECTORY RELOAD_DIRECTORY")
    verify(*map(Path, args), song_list=song_list)
