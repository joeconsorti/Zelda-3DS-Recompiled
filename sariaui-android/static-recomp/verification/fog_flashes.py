#!/usr/bin/env python3
"""Flag transient fog changes from a device report. Samples are screen-fixed."""
import csv
import io
import sys
import zipfile
from collections import deque


def scan(rows):
    window = deque(maxlen=3)
    for row in rows:
        window.append(row)
        if len(window) != 3:
            continue
        a, b, c = window
        if len({r['scene'] for r in window}) != 1:
            continue
        if not 0 < int(c['us']) - int(a['us']) <= 100000:
            continue
        drops = spikes = missing = stable = 0
        for key in b:
            if not key.startswith('p'):
                continue
            x, y, z = (int(r[key]) for r in window)
            if not x or not z:
                continue
            if not y:
                missing += min(x & 255, z & 255) >= 20
                continue
            depths = [(v >> 8) & 0x7fffff for v in (x, y, z)]
            if max(depths) - min(depths) > max(4, min(depths) * .025):
                continue
            stable += 1
            x, y, z = x & 255, y & 255, z & 255
            drops += min(x, z) - y >= 20
            spikes += y - max(x, z) >= 20
        if drops or spikes or missing:
            yield b['us'], b['frame'], b['interpolated'], stable, drops, spikes, missing


if __name__ == '__main__':
    with zipfile.ZipFile(sys.argv[1]) as report, report.open('fog.csv') as data:
        writer = csv.writer(sys.stdout)
        writer.writerow(['us','frame','interpolated','stable_depth','drops','spikes','missing_samples'])
        writer.writerows(scan(csv.DictReader(io.TextIOWrapper(data))))
