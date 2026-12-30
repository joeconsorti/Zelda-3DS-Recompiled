# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare matched, unpaced PORT_BENCHMARK logs and export frame timings."""
import argparse
import csv
from math import ceil
from pathlib import Path
import re
from statistics import mean, median


def read_run(path):
    lines = path.read_text(errors="replace").splitlines()
    rows = [line.split("CPU_FRAME_US ", 1)[1] for line in lines if "CPU_FRAME_US " in line]
    if len(rows) != 1:
        raise ValueError(f"Expected one CPU timing series in {path}")
    samples = list(map(int, rows[0].split()))
    if not samples or not any(f"Closed normally after {len(samples)} frames" in line for line in lines):
        raise ValueError(f"Incomplete game loop in {path}")
    # Check scene progression, tab transitions and draw totals. Elapsed
    # time and the guest's play-state address are irrelevant to the trace.
    trace = [m[0] for line in lines if (m := re.search(
        r"(?:frame \d+ draws |scene [0-9a-f]+ title |MM page ).*$", line))]
    if not trace:
        raise ValueError(f"No scripted frame markers in {path}")
    return samples, trace


def compare(game, before, after, writer):
    if not before or len(before) != len(after):
        raise ValueError("Use the same number of runs on each build")
    reference = None
    results = []
    for build, files in (("before", before), ("after", after)):
        rows = []
        for i, path in enumerate(files, start=1):
            values, trace = read_run(path)
            if reference is None:
                reference = (len(values), trace)
            if reference != (len(values), trace):
                raise ValueError(f"Gameplay trace mismatch for {path}")
            writer.writerows((game, build, i, j, value)
                             for j, value in enumerate(values, start=1))
            rows.append((mean(values), median(values), sorted(values)[ceil(.95 * len(values)) - 1]))
        results.append(list(map(median, zip(*rows))))
    print(game, len(before), "runs per build,", reference[0], "frames per run")
    for label, old, new in zip(("mean", "median", "p95"), *results):
        print(f"{label} {old / 1000:.3f} ms -> {new / 1000:.3f} ms ({100 * (new / old - 1):+.2f}%)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", choices=("OOT3D", "MM3D"))
    parser.add_argument("--before", nargs="+", required=True, type=Path)
    parser.add_argument("--after", nargs="+", required=True, type=Path)
    parser.add_argument("--csv", required=True, type=Path)
    args = parser.parse_args()
    with args.csv.open("w", newline="") as out:
        writer = csv.writer(out)
        writer.writerow(("game", "build", "run", "frame", "elapsed_us"))
        compare(args.game, args.before, args.after, writer)
