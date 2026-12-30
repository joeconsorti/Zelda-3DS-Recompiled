# SPDX-License-Identifier: GPL-2.0-or-later
"""Repeat the CPU test after import. The exact code digests are always checked."""
from pathlib import Path
import sys
sys.path.append(str(Path(sys.executable).parent))
from prepare import check_startup
check_startup(sys.argv[1], Path(sys.argv[2]))
