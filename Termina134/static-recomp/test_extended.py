# SPDX-License-Identifier: GPL-2.0-or-later
"""Test the generated code through its exported C ABI, including error paths."""
import ctypes as ct
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
from compile import translate, read_edges

root = Path(__file__).resolve().parent
u = ct.c_uint32
class Context(ct.Structure):
    _fields_ = [('r', u*15), ('flags', u), ('ram', ct.c_void_p), ('base', u),
                ('size', u), ('service', ct.c_void_p), ('opaque', ct.c_void_p),
                ('remaining', ct.c_uint64), ('fault_pc', u), ('fp', u*32), ('fp_flags', u), ('extra',u*7)]

def binary(ops):
    return struct.pack('<'+'I'*len(ops), *ops)

def reject(ops, edges):
    try:
        translate(binary(ops), 0x1000, 0x1000, edges=edges)
    except ValueError:
        return
    raise AssertionError((ops,edges))

def main(d):
    ret = 0xe12fff1e
    cb = [0xe92d4010,0xe12fff32,0xe8bd8010,0xe2800003,0xe1a0f00e,0xe2800005,ret]
    table = [0xe791f100,0xe3a00004,ret,0xe3a00007,ret]
    reject(cb, {})
    reject(cb, {0x1004:('jump',[0x100c])})
    reject(cb, {0x1004:('call',[0x100d])})
    reject(cb, {0x1004:('call',[0x1ffc])})
    reject(cb, {0x1004:('call',[0x100c]),0x1008:('call',[0x100c])})
    path = d/'edges.json'
    path.write_text(json.dumps([dict(site='0x1004',kind='call',targets=['0x100c','0x1014'])]))
    units = []
    def unit(name, ops, edges=None):
        text = translate(binary(ops),0x1000,0x1000,edges=edges)
        # Internal linkage is required for separately translated modules sharing PCs.
        source = d/(name+'.cpp')
        source.write_text(text.replace('saria_run',name).replace('extern "C" Status','extern "C" __attribute__((visibility("default"))) Status'))
        units.append(source)
    unit('callback',cb,read_edges(path))
    unit('jump_table',table,{0x1000:('jump',[0x1004,0x100c])})
    unit('tail_call',[0xe12fff13,0xe2800001,ret],{0x1000:('tail',[0x1004])})
    unit('manual',[0xe92d4010,0xe1a0e00f,0xe1a0f002,0xe8bd8010,0xe2800001,ret],
         {0x1008:('call',[0x1010])})
    for code,limit in [('lo',0x379ff100),('ls',0x979ff100)]:
        program=[0xe3500000+(2 if code=='lo' else 1),limit,ret,0x1014,0x101c,
                 0xe3a0000a,ret,0xe3a0000b,ret]
        unit('bounded_'+code,program)
        reject(program[:4],{})
        reject([0xe3500003,*program[1:]],{})
    unit('extend_ops',[0xe6bf1f30,0xe6bf2fb0,0xe6ff3fb0,0xe6af4070,0xe6bf5070,
                       0xe6ef6470,0xe6ff7870,ret])
    unit('loads',[0xe1d120d1,0xe1d130f2,0xe1c130b4,0xe7914100,ret])
    unit('mul_ops',[0xe0020190,0xe0232190,0xe0854190,0xe0c76190,0xe16f8f10,ret])
    for i in range(4):
        unit(f'shift{i}',[0xe1b02110 | (i<<5),ret])
    unit('rrx',[0xe1b02060,ret])
    lib=d/'test.so'
    subprocess.run([os.environ.get('CXX','g++'),'-O2','-std=c++20','-Wall','-Wextra','-Werror',
                    '-shared','-fPIC','-I',root,*units,'-o',lib],check=True)
    run=ct.CDLL(str(lib))
    mem=(ct.c_ubyte*256)()
    def fresh(*args):
        ctx=Context()
        ctx.ram=ct.addressof(mem)
        ctx.base=0x2000
        ctx.size=256
        ctx.r[13]=0x2100
        ctx.r[14]=0xc000
        ctx.remaining=100
        for i,x in enumerate(args):
            ctx.r[i]=x
        return ctx
    for target,expected in [(0x100c,13),(0x1014,15),(0x1010,None),(0x100d,None)]:
        c=fresh(10,0,target)
        status=run.callback(ct.byref(c))
        if expected:
            assert status==0 and c.r[0]==expected and c.r[13]==0x2100
        else:
            assert status==6 and c.fault_pc==0x1004 and c.r[14]==0xc000
    for code in ('lo','ls'):
        bounded=getattr(run,'bounded_'+code)
        struct.pack_into('<II',mem,12,0x1014,0x101c)
        for i,output in [(0,10),(1,11),(2,2),(0xffffffff,0xffffffff)]:
            c=fresh(i)
            c.base=0x1000
            assert bounded(ct.byref(c))==0 and c.r[0]==output
        mem[12]=0x1c
        c=fresh(0)
        c.base=0x1000
        assert bounded(ct.byref(c))==6 and c.fault_pc==0x1004
    c=fresh(0x1122ab89)
    assert run.extend_ops(ct.byref(c))==0
    assert list(c.r[1:8])==[0x89ab2211,0x221189ab,0xffff89ab,0xffffff89,0xffffab89,0xab,0x1122]
    c=fresh(20,0,0x1010)
    assert run.manual(ct.byref(c))==0 and c.r[0]==21
    c=fresh(4,0,0,0x1004)
    assert run.tail_call(ct.byref(c))==0 and c.r[0]==5
    struct.pack_into('<III',mem,0,0x1004,0x100c,0x1010)
    for i,x in enumerate([4,7,None]):
        c=fresh(i,0x2000)
        status=run.jump_table(ct.byref(c))
        assert (status==0 and c.r[0]==x) if x else status==6
    c=fresh(64,0x2000)
    assert run.jump_table(ct.byref(c))==2
    struct.pack_into('<II',mem,0,0x8123ff00,0x12345678)
    c=fresh(1,0x2000)
    assert run.loads(ct.byref(c))==0
    assert list(c.r[2:5])==[0xffffffff,0xffff8123,0x12348123]
    mask=(1<<32)-1
    values=[0,1,2,0x7fffffff,0x80000000,0xfffffffe,mask,0x82345679]
    count=0
    for v in values:
        signed=v-(1<<32) if v>>31 else v
        for b in values:
            c=fresh(v,b)
            assert run.mul_ops(ct.byref(c))==0
            sv=signed*(b-(1<<32) if b>>31 else b)
            assert list(c.r[2:9])==[v*b&mask,2*v*b&mask,v*b&mask,v*b>>32,sv&mask,(sv>>32)&mask,32-v.bit_length()]
        for old in (0,1):
            c=fresh(v)
            c.flags=old<<29
            assert run.rrx(ct.byref(c))==0 and c.r[2]==(old<<31|v>>1) and (c.flags>>29)&1==v&1
            for amount in [*range(256),256,257,0xffffffe0]:
                n=amount&255
                rot=((v<<32)|v)>>(n%32)&mask
                for k,result in enumerate([v<<n&mask,v>>n,signed>>n&mask,rot]):
                    c=fresh(v,amount)
                    c.flags=old<<29|1<<28
                    assert getattr(run,f'shift{k}')(ct.byref(c))==0
                    carry=old if not n else [v<<n>>32,v>>(n-1),signed>>(n-1),rot>>31][k]&1
                    flags=result&0x80000000 | (int(not result)<<30) | carry<<29 | 1<<28
                    assert (c.r[2],c.flags)==(result,flags),(k,n,v,c.r[2],result,c.flags,flags)
                    count+=1
    print(f'{count} shift/flag cases, 64 multiply vectors, signed transfers, callbacks and jump tables passed')
    if 'ANDROID_NDK_HOME' in os.environ:
        (d/'callback.bin').write_bytes(binary(cb))
        subprocess.run(['bash',root/'android.sh',d/'callback.bin',d/'callback.so','--base','0x1000',
                        '--entry','0x1000','--edges',path],check=True)

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        main(Path(tmp))
