# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only verification for the paired, private owl and resume replays."""
from pathlib import Path
import sys


def check(condition, label):
    if not condition:
        raise SystemExit("Classic save check failed on " + label)


def verify(suspend, resume):
    check(suspend.resolve() != resume.resolve(), "distinct replay directories")
    before = (suspend / ".cycle0.v1").read_bytes()
    after = (resume / ".cycle0.v1").read_bytes()
    size = 0x13618
    check(len(before) == 4 + 2 * size and before[:4] == b"CS\x01\x00", "slot 0 checkpoint")
    check(after == before[:4+size], "permanent checkpoint retention")
    temporary = before[4+size:]
    permanent = after[4:]
    check(temporary[0x351e] and not permanent[0x351e], "record types")
    check(temporary == (suspend / "save0.bin").read_bytes(), "saved owl contents")
    check(permanent == (resume / "save0.bin").read_bytes(), "permanent slot restoration")
    check("Classic slot 0 verified, title request=1" in (suspend / "live.log").read_text(),
          "verified title handoff")
    log = (resume / "live.log").read_text()
    check("File preview preserved the owl suspension" in log, "preview safety")
    check("Classic slot 0 verified, title request=0" in log, "single use")
    check("Stopped rc=0" in log and "recoveries=0" in log, "clean resume")
    print("PASS owl handoff, file preview, single-use resume and byte-exact permanent slot")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: check_classic_pair.py SUSPEND_DIR RESUME_DIR")
    verify(Path(sys.argv[1]), Path(sys.argv[2]))
