# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare two MM_FLYOUT=1 live.log files from the same route and save."""
from collections import Counter
from pathlib import Path
import re
import statistics
import sys


def read(path):
    frames, calls, starts = {}, [], Counter()
    merged = last = 0
    source_calls = []
    for line in Path(path).read_text().splitlines():
        if line.startswith('Fly '):
            row = line.split()
            if len(row) != 21 or int(row[1]) != last+1:
                raise ValueError('incomplete frame trace')
            last = int(row[1])
            frames[last] = (int(row[2]), int(row[5]), tuple(row[12:]))
        elif line.startswith('Audio trace at 1fdc20 ') and ' id=10003f5 ' in line:
            call = re.search(r'after (\d+) .*arg=(\w+)', line)
            calls.append((int(call[1]), call[2]))
        elif line.startswith('Source ') and 'cue=1013 ' in line:
            args = dict(term.split('=', 1) for term in line.split()[1:])
            if args['policy'] != '40000002' or args['held'] != '0':
                raise ValueError('unexpected dash sound policy')
            source_calls.append((int(args['frame']), args['src']))
        elif line.startswith('Mixer start '):
            starts[int(line.split()[2])] += 1
        elif line.startswith('Suppressed '):
            merged += int(line.split('count=')[1])
        elif line.startswith('Stopped '):
            if not line.startswith('Stopped rc=0 ') or not line.endswith('recoveries=0'):
                raise ValueError(line)
            if int(line.split('frames=')[1].split()[0]) != last:
                raise ValueError('missing final sample')
            if source_calls and source_calls != calls:
                raise ValueError('dash source differs from the game request')
            return frames, calls, starts, merged
    raise ValueError('unfinished replay')


def compare(old, new, report=False):
    a, calls, before, _ = read(old)
    b, replay, after, suppressed = read(new)
    if not calls or calls != replay or a.keys() != b.keys():
        raise ValueError('different input coverage or no spatial dashes')
    mismatch = [i for i in a if a[i][2][2:] != b[i][2][2:]]
    draws = [i for i in a if a[i][2][:2] != b[i][2][:2]]
    if mismatch:
        raise ValueError(f'changed lights, wings, HUD or ticks at {mismatch[:5]}')
    if draws:
        print(f'WARNING draw counts differ in {len(draws)} frames ({draws[0]}..{draws[-1]})')
    if not (0 < after[1013] < before[1013] and before[1013] - after[1013] == suppressed):
        raise ValueError(f'unaccounted start difference, {before[1013]} -> {after[1013]}, {suppressed=}')
    print(f'{len(a)} frames with matched wing positions, lights and ticks, {len(calls)} identical dash requests, {suppressed} suppressed')
    for i in sorted(before.keys() | after.keys()):
        if before[i] != after[i]:
            print(f'  cue {i}: {before[i]} -> {after[i]} starts')
    # Compare mixer work during flight including the following audio updates.
    # Emulated thread time is indicative only. No GPU or Android timing here.
    window = sorted({n+j for n, _ in calls for j in range(1, 9) if n+j in a})
    for label, frames in [('before', a), ('after', b)]:
        times = [frames[n][1] for n in window]
        shares = [frames[n][1]/frames[n][0] for n in window if frames[n][0]]
        print(f'  {label} ({len(times)} ticks): median mix {statistics.median(times):.0f} us, '
              f'median CPU share {statistics.median(shares):.2%}')
    if draws and not report:
        raise ValueError('draw count mismatch')


if __name__ == '__main__':
    args = sys.argv[1:]
    report = args[:1] == ['--report']
    compare(*(args[1:] if report else args), report=report)
