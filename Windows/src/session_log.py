# SPDX-License-Identifier: GPL-2.0-or-later
"""Publish an always-readable shareable ZIP, including during a blocked play()."""
from collections import deque
import ctypes as ct
import os
from pathlib import Path
import shutil
import sys
import tempfile
import threading
import time
import zipfile

BUILDS = {'OOT3D': '160.7', 'MM3D': '57.7'}
HEADER = 'category,reason,first_frame,last_frame,scene,room,caller_hex,target_hex,slots_hex,status,hits\n'

class SessionLog:
    def __init__(self, root, game, changes, rows, interactive):
        self.game, self.changes, self.rows = game, changes, rows
        self.start = time.monotonic()
        self.utc = time.strftime('%Y-%m-%d %H:%M:%S UTC', time.gmtime())
        self.samples = deque(maxlen=100)
        self.steps = []
        self.native = None
        self.end = threading.Event()
        self.status = 'In progress or interrupted'
        self.stall = ''
        self.stage('Starting launcher')
        self.path = Path(root)/(game+'-diagnostics.zip')
        fallback = Path(os.environ['LOCALAPPDATA'])/'Recompiled'/game/'diagnostics'
        try:
            self.begin()
        except OSError:
            self.path = fallback/self.path.name
            try:
                fallback.mkdir(parents=True,exist_ok=True)
                self.begin()
                message = f'Cannot write beside the EXE. The live report is here\n{self.path}'
            except OSError:
                self.path = None
                message = 'Diagnostics unavailable. Extract the game to a writable folder and try again.'
            print(message, file=sys.stderr, flush=True)
            if interactive:
                ct.windll.user32.MessageBoxW(None,message,game+' diagnostics',0x30)
        self.worker = threading.Thread(target=self.watch,daemon=True)
        self.worker.start()

    def begin(self):
        previous = self.path.with_suffix('.previous.zip')
        if self.path.is_file():
            # Preserve the last run even when the next launch exits immediately.
            os.replace(self.path,previous)
            # A clean restart should not displace the last interrupted session.
            pending=None
            try:
                if previous.stat().st_size <= 4*1024*1024:
                    with zipfile.ZipFile(previous) as z, z.open('session_summary.txt') as f:
                        lines=f.read(1024).splitlines()
                    if any(line.startswith((b'Result: In progress',b'Result: Failed')) for line in lines):
                        with tempfile.NamedTemporaryFile(dir=self.path.parent,delete=False) as out:
                            pending=out.name
                            with previous.open('rb') as src:
                                shutil.copyfileobj(src,out)
                        os.replace(pending,self.path.with_suffix('.last-failure.zip'))
                        pending=None
            except (OSError,KeyError,RuntimeError,ValueError,zipfile.BadZipFile,EOFError):
                pass
            finally:
                if pending:
                    Path(pending).unlink(missing_ok=True)
        self.publish()
        print('Live diagnostics:', self.path, flush=True)

    def stage(self, label):
        self.steps.append(f'{time.monotonic()-self.start:8.2f}s  {label}')

    def attach(self, dll):
        for fn in (dll.heartbeat, dll.liveEvents):
            fn.argtypes = [ct.c_void_p,ct.c_size_t]
            fn.restype = None
        self.native = dll

    def watch(self):
        while not self.end.wait(1 if time.monotonic()-self.start < 60 else 3):
            try:
                self.publish()
            except Exception as exc:
                # Keep monitoring if Explorer or a virus scanner locks the ZIP.
                self.stall = 'Snapshot retry after '+type(exc).__name__

    def finish(self, success, detail):
        self.end.set()
        self.worker.join()
        self.status = ('Completed' if success else 'Failed') + (' - '+detail if detail else '')
        try:
            self.publish()
        except OSError as exc:
            print('Could not finalize diagnostics:',type(exc).__name__,file=sys.stderr)

    def publish(self):
        if not self.path:
            return
        elapsed = time.monotonic()-self.start
        steps = self.steps.copy()
        changes = self.changes.copy()
        rows = self.rows.copy()
        native = self.native
        line = steps[-1].strip()
        if native:
            buf = ct.create_string_buffer(1024)
            native.heartbeat(buf,len(buf))
            line = buf.value.decode('ascii','replace')
            if not rows:
                events = ct.create_string_buffer(65536)
                native.liveEvents(events,len(events))
                rows = events.value.decode('ascii','replace').splitlines()
        self.samples.append(f'{elapsed:8.2f}s cpu_seconds={time.process_time():.2f} {line}')
        summary = (f'{self.game} Windows x64 {BUILDS[self.game]}\nStarted {self.utc}\n'
                   f'Windows {sys.getwindowsversion().platform_version}\n'
                   f'Result: {self.status}\nLast update: {self.samples[-1]}\n'
                   f'{self.stall}\nLaunch steps\n'+'\n'.join(steps)+'\n\n'+
                   ''.join(f'{key}: {value}\n' for key,value in changes))
        restore = ['kind,resource,detail']
        restore.extend(f'file,{name},verified' for status,name in changes if status=='regenerated')
        for row in rows:
            cells = row.split(',')
            if len(cells)==11 and cells[0]=='recovered':
                restore.append(f'recovery,{cells[7]},{cells[10]} calls')
        # Replace only a closed, complete archive. A hard kill at any point
        # leaves the previous ZIP intact. No save data or input paths are read.
        pending = None
        try:
            with tempfile.NamedTemporaryFile(dir=self.path.parent,prefix='.session-',suffix='.tmp',delete=False) as f:
                pending = f.name
                with zipfile.ZipFile(f,'w',zipfile.ZIP_DEFLATED) as z:
                    z.writestr('session_summary.txt',summary)
                    z.writestr('progress.txt','Times since launch. Ages are in ms. -1 means no sample yet.\n'+'\n'.join(self.samples)+'\n')
                    z.writestr('fallbacks.csv',HEADER+''.join(row+'\n' for row in rows))
                    z.writestr('runtime_recoveries.csv','\n'.join(restore)+'\n')
            os.replace(pending,self.path)
            pending = None
        finally:
            if pending:
                Path(pending).unlink(missing_ok=True)
