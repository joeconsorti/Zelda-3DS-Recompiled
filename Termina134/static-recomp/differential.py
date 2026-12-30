# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare an assembled reference running under qemu-arm with its static translation."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parent
assembly = """
.syntax unified
.arch armv6k
.arm
.text
.global exercise
.type exercise, %function
exercise:
    push {r4-r8,lr}
    mov r4,r0
    mov r5,r1
    mov r6,r2
    bl mix
    eor r0,r0,r4
    adds r0,r0,r5
    adc r1,r1,#0
    mla r0,r1,r6,r0
    pop {r4-r8,pc}
mix:
    cmp r4,r5
    movs r7,r4,lsl r6
    adcs r7,r7,r5,rrx
    sbcs r8,r5,r4,ror r6
    eorlt r7,r7,r8,asr #3
    rsbhi r8,r8,#0
    umull r0,r1,r7,r8
    smlal r0,r1,r4,r5
    rev16 r2,r0
    sxtb r3,r1,ror #8
    add r0,r2,r3
    clz r2,r8
    eor r1,r1,r2
    bx lr
.size exercise,.-exercise
.section .note.GNU-stack,"",%progbits
"""
driver = """
#include <stdint.h>
#include <stdio.h>
#ifdef RECOMPILED
#include "runtime.hpp"
#include <stdlib.h>
static uint32_t exercise(uint32_t a, uint32_t b, uint32_t shift) {
    unsigned char ram[128]{};
    saria::Context c{};
    c.r[0]=a; c.r[1]=b; c.r[2]=shift;
    c.base=0x2000; c.size=sizeof(ram); c.ram=ram;
    c.r[13]=0x2080; c.r[14]=0xf000; c.remaining=128;
    if (saria::saria_run(&c)!=saria::ok || c.r[13]!=0x2080) abort();
    return c.r[0];
}
#else
extern uint32_t exercise(uint32_t, uint32_t, uint32_t);
#endif
int main(void) {
    uint32_t seed=12345;
    for (unsigned i=0;i<65536;i++) {
        seed=1664525u*seed+1013904223u;
        uint32_t a=seed;
        seed=1664525u*seed+1013904223u;
        uint32_t result=exercise(a,seed,i);
        if (fwrite(&result,sizeof(result),1,stdout)!=1) return 1;
    }
    return 0;
}
"""
floating = """
.syntax unified
.arch armv6k
.fpu vfp
.arm
.text
.global exercise
.type exercise, %function
exercise:
    vpush {d8-d9}
    vmov s0,r0
    vmov s1,r1
    vcvt.f32.s32 s2,s0
    vcvt.f32.u32 s3,s1
    vadd.f32 s4,s2,s3
    vmul.f32 s5,s4,s2
    vmls.f32 s5,s2,s2
    vabs.f32 s6,s5
    vsqrt.f32 s7,s6
    vcvt.f64.f32 d8,s7
    vcvt.f64.f32 d9,s3
    vadd.f64 d1,d8,d9
    sub sp,sp,#8
    vstr d1,[sp]
    vldr d2,[sp]
    add sp,sp,#8
    vdiv.f64 d3,d2,d9
    vcmp.f64 d8,d9
    vmrs APSR_nzcv,fpscr
    vneglo.f64 d3,d3
    vcvt.f32.f64 s8,d3
    vmov r0,s8
    vmov r1,r2,d1
    eor r0,r0,r1
    eor r0,r0,r2
    vcvt.s32.f32 s9,s7
    vmov r1,s9
    eor r0,r0,r1
    vpop {d8-d9}
    bx lr
.size exercise,.-exercise
.section .note.GNU-stack,"",%progbits
"""

def compare(program,tmp):
    def run(*args):
        return subprocess.check_output(args,cwd=tmp)
    d=Path(tmp)
    (d/'reference.S').write_text(program)
    (d/'driver.c').write_text(driver)
    (d/'driver.cpp').write_text(driver)
    prefix='arm-linux-gnueabihf-'
    run(prefix+'gcc','-c','-marm','reference.S','-o','ref.o')
    run(prefix+'gcc','-O2','-static','-marm','driver.c','ref.o','-o','ref')
    run(prefix+'ld','-Ttext=0x1000','-e','exercise','ref.o','-o','unit.elf')
    run(prefix+'objcopy','-O','binary','-j','.text','unit.elf','unit.bin')
    run('python3',root/'compile.py','unit.bin','unit.cpp','--entry','0x1000','--base','0x1000')
    run(os.environ.get('CXX','g++'),'-std=c++20','-O3','-I',root,'-DRECOMPILED',
        'driver.cpp','unit.cpp','-o','native')
    expected=run('qemu-arm','./ref')
    actual=run('./native')
    if len(expected)!=65536*4 or actual!=expected:
        i=next((i for i,(x,y) in enumerate(zip(actual,expected)) if x!=y),min(len(actual),len(expected)))//4
        raise SystemExit(f'differential mismatch at vector {i}')
    print('65536 independent ARM32 reference comparisons passed')

for kind,program in [('integer',assembly),('floating point',floating)]:
    with tempfile.TemporaryDirectory() as tmp:
        print(kind,flush=True)
        compare(program,tmp)
