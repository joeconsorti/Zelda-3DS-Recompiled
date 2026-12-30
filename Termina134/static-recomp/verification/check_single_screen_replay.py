#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the full MM_DISPLAY_AUDIT stream from verification/check_live.cpp."""
from argparse import ArgumentParser
from collections import Counter, namedtuple
from itertools import groupby
from pathlib import Path
import re
from statistics import median

View = namedtuple('View', 'n owner target flags authored panel play top lower out leaked held startup us')


def check(condition, message):
    if not condition:
        raise ValueError(message)


def intervals(numbers):
    for _, pairs in groupby(enumerate(numbers), lambda p: p[1] - p[0]):
        group = [n for _, n in pairs]
        yield f'{group[0]}-{group[-1]}'


def audit(path, route):
    data = path.read_text(errors='replace')
    stop = re.findall(r'^Stopped rc=0 frames=(\d+) .*recoveries=0$', data, re.M)
    check(len(stop) == 1, 'missing clean, recovery-free stop')
    rows = []
    for line in data.splitlines():
        if line.startswith('View '):
            fields = line.split()[1:]
            rows.append(View(*(int(v, 16 if i in (1, 2, 3) else 10) for i, v in enumerate(fields))))
    count = int(stop[0])
    check(count > 0 and [r.n for r in rows] == list(range(1, count + 1)), 'missing or out-of-order frame')
    raw = [r.n for r in rows if r.panel and not r.authored and not r.held]
    lower = sum(bool(r.lower) for r in rows)
    leaked = sum(bool(r.leaked) for r in rows)
    held = sum(r.held for r in rows)
    print(f'{route} frames={count} held={held} recoveries=0 secondary_in={lower} secondary_out={leaked}')
    print(f'unowned panels={len(raw)}', *intervals(raw))
    times = sorted(r.us for r in rows)
    print(f'host compose + hold (us) median={median(times):g} p95={times[int(len(times)*.95)]}')
    if route == 'baseline':
        check(raw and lower, 'baseline must reproduce the lower panel')
        return
    for r in rows:
        check(not r.lower and not r.leaked, f'secondary draw on frame {r.n}')
        check(not r.panel or r.panel == r.authored, f'unowned panel on frame {r.n}')
        check(r.held or r.out or not r.top, f'upper content disappeared on frame {r.n}')
    pages = Counter(r.authored for r in rows if not r.held and r.authored)
    print('visible page samples', *[f'{n}={pages[n]}' for n in sorted(pages)])
    fast = Counter()
    for n, burst in re.findall(r'^Fast (\d+) (\d+)$', data, re.M):
        n = int(n)
        fast[n] += 1
        check(1 <= n <= count and rows[n-1].held and int(burst) == fast[n] <= 2,
              f'unexpected wait bypass at frame {n}')
    waits = re.findall(r'^Waits (\d+) bypassed (\d+)$', data, re.M)
    if waits:
        check(len(waits) == 1 and int(waits[0][1]) == sum(fast.values()) <= int(waits[0][0]),
              'pacing counts disagree')
        print(f'display waits={waits[0][0]} bypassed={waits[0][1]} visible bypasses=0')
    if route == 'title':
        check(count >= 480 and pages[5], 'file list missing after delayed Start')
        check(all(r.startup and r.top and r.top == r.out and not r.held and not r.panel
                  for r in rows[100:270]), 'title changed while waiting for input')
        return
    check(pages[5] and pages[34], 'file list or file prompt missing')
    first, last = (411, 457) if route == 'empty' else (370, 570)
    check(count >= last and all(r.authored == r.panel == 34 and not r.held and r.out
                                for r in rows[first-1:last]), 'file prompt dropped during handoff')
    check(all(r.top == r.out and not r.panel and not r.held for r in rows[22:36]),
          'startup upper draw count or visibility changed')
    if route == 'empty':
        check('Name accepted' in data and count >= 845, 'new file did not reach the opening')
        return
    check(pages[6] and count >= 665 and rows[664].play, 'saved-file handoff failed')
    check(all(r.top == r.out and not r.panel and not r.held for r in rows[575:580]),
          'loading upper draw count or visibility changed')
    if route == 'menus':
        tests = re.findall(r'^Page (\d+) actual (\d+) expected (\d+)', data, re.M)
        check([int(n) for n, _, _ in tests] == list(range(705, min(1856, count + 1), 50)),
              'missing page checkpoints')
        check(tests and all(a == b and not rows[int(n)-1].held for n, a, b in tests), 'wrong tab')
        print(f'page checkpoints={len(tests)}')
        if waits:
            check(all(fast[n] for n in range(669, 676)), 'first opening stalled')
    if route == 'soaring':
        check(pages[13] and (pages[8] or pages[10]), 'instrument or song list missing')
        check(count >= 1100 and all(r.owner == 0x6f45c0 and r.out and not r.held
                                    for r in rows[1004:1070]), 'destination map hidden')
    if route == 'notebook':
        check(pages[11] and pages[12], 'missing notebook or schedule')


if __name__ == '__main__':
    parser = ArgumentParser(description=__doc__)
    parser.add_argument('route', choices=['baseline', 'menus', 'empty', 'soaring', 'notebook', 'title'])
    parser.add_argument('path', type=Path)
    args = parser.parse_args()
    audit(args.path, args.route)
