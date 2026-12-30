# SPDX-License-Identifier: GPL-2.0-or-later
"""A clean restart must not displace the last failed or interrupted report."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
from types import SimpleNamespace
import os,sys,zipfile
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'src'))
from session_log import SessionLog

def status(path):
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None
        return z.read('session_summary.txt').decode().splitlines()[3]

def check(root,title):
    def start():
        return SessionLog(root,title,[],[],False)
    interrupted=start()
    interrupted.end.set()
    interrupted.worker.join()
    failure=root/(title+'-diagnostics.last-failure.zip')
    prev=root/(title+'-diagnostics.previous.zip')
    for _ in range(3):
        start().finish(True,'normal close')
    assert status(failure)=='Result: In progress or interrupted'
    assert status(prev)=='Result: Completed - normal close'
    start().finish(False,'native error')
    start().finish(True,'normal close')
    assert status(failure)=='Result: Failed - native error'
    assert status(prev)==status(failure)

with TemporaryDirectory() as tmp,patch.dict(os.environ,LOCALAPPDATA=tmp),patch.object(
        sys,'getwindowsversion',return_value=SimpleNamespace(platform_version=(10,0,0)),create=True):
    for game in ['OOT3D','MM3D']:
        check(Path(tmp),game)
print('Retained the latest interrupted and failed session across clean restarts.')
