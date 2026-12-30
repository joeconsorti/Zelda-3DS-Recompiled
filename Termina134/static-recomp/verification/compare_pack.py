# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerate the archive and verify all writes without duplicating the 1.8GB file."""
import os
from pathlib import Path
import sys
from cartridge import application
from prepare_assets import prepare
class Compare:
    def __init__(self,path):
        self.file=path.open('rb')
        self.count=0
    def open(self,mode):
        if mode!='wb':raise ValueError(mode)
        return self
    def __enter__(self):return self
    def __exit__(self,*args):self.file.close()
    def seek(self,pos):return self.file.seek(pos)
    def write(self,data):
        start=self.file.tell()
        if self.file.read(len(data))!=data:raise ValueError(f'archive mismatch at {start}')
        self.count+=1
        if self.count%500==0:print('matched writes',self.count,flush=True)
    def writelines(self,items):
        for data in items:self.write(data)
    def truncate(self,n):
        if self.file.seek(0,2)!=n:raise ValueError('size mismatch')
        print('matched size',n)
if __name__=='__main__':
    source=Path(sys.argv[1])
    print(prepare(source,application(source)[3],Compare(Path(sys.argv[2]))))
