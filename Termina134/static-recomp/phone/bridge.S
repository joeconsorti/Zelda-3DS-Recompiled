// SPDX-License-Identifier: GPL-2.0-or-later
// AAPCS64 entry. Keep X18 and the caller's frame chain intact.
.text
.macro save_guest
    stp w0,w1,[x19]
    stp w2,w3,[x19,#8]
    stp w4,w5,[x19,#16]
    stp w6,w7,[x19,#24]
    stp w8,w9,[x19,#32]
    stp w10,w11,[x19,#40]
    stp w12,w13,[x19,#48]
    mrs x24,nzcv
    stp w14,w24,[x19,#56]
    str x25,[x19,#96]
.endm
.global phone_enter
.hidden phone_enter
.hidden phone_helper
.type phone_enter,%function
phone_enter:
    stp x29,x30,[sp,#-96]!
    mov x29,sp
    stp x19,x20,[sp,#16]
    stp x21,x22,[sp,#32]
    stp x23,x24,[sp,#48]
    stp x25,x26,[sp,#64]
    stp x27,x28,[sp,#80]
    mov x19,x0
    mov x20,x1
    mov x21,x2
    mov w22,w3
#ifdef SARIA_GAME_RECOMP
#ifdef SARIA_ENTRY_COUNT
    ldr x23,[x19,#64] // base of the offline program image
#else
    mov x23,xzr // separate counter for the weighted scheduler
#endif
    mrs x15,fpcr
    mrs x16,fpsr
    stp x15,x16,[sp,#-16]!
    ldr w15,[x19,#240]
    msr fpcr,x15
    msr fpsr,xzr
#else
    ldr w23,[x19,#56]
#endif
    ldr x25,[x19,#96]
    adr x26,.Lhelper
    mov w16,w4
    mov w17,w4
    b .Lresolve
#ifdef SARIA_GAME_RECOMP
// An ordinary return or register branch needs no host call. Keep w0-w14
// live, check the immutable offset table, and preserve the guest condition
// codes. Use the original path to commit state on pause or invalid target.
.Llive_branch:
    tbnz x25,#63,.Lspill
    mrs x24,nzcv
    sub w27,w16,#256,lsl #12
#ifdef TERMINA_BOOT
    tbnz w16,#0,.Llive_thumb
#endif
    tst w27,#3
    b.ne .Lretry
    lsr w27,w27,#2
    cmp w27,w22
    b.hs .Lretry
    ldr w27,[x20,w27,uxtw #2]
    cmn w27,#1
    b.eq .Lretry
    add x27,x21,w27,uxtw
    msr nzcv,x24
    br x27
#ifdef TERMINA_BOOT
// Only explicitly lifted halfwords have entries. Entries are offsets into
// the same immutable native module as the ARM table, biased by one.
.macro thumb_offset miss
    lsr w15,w16,#12
    cmp w15,#1,lsl #12
    b.hs \miss
    ldr x27,[x19,#360]
    cbz x27,\miss
    ldr x27,[x27,w15,uxtw #3]
    cbz x27,\miss
    ubfx w15,w16,#1,#11
    ldr w27,[x27,w15,uxtw #2]
    cbz w27,\miss
    sub w27,w27,#1
    add x27,x21,w27,uxtw
.endm
.Llive_thumb:
    thumb_offset .Lretry
    msr nzcv,x24
    br x27
#endif
.Lretry:
    mov w15,#0 // thumb_offset clobbers the indirect-branch selector on a miss
    msr nzcv,x24
    b .Lspill
#endif
#ifdef SARIA_ENTRY_COUNT
// SetUniforms is one checked copy of R2 vec4s from RAM at R3 into
// the active draw state at row R1. Keep R1..R14 live across the copy.
// W16 and W17 still hold the service and PC for the checked error path.
.Luniform:
    mrs x24,nzcv
    ldr x27,[x19,#328]
    cbz x27,.Luniform_slow
    cmp w1,#96
    b.hs .Luniform_slow
    mov w15,#96
    sub w15,w15,w1
    cmp w2,w15
    b.hi .Luniform_slow
    // Ordinary offline clients still supply a flat span. The standalone
    // port supplies independently mapped native arenas. Resolve the whole
    // source before the first vector load, including unaligned uploads.
    ldr x15,[x19,#344]
    cbz x15,.Luniform_flat
    lsr w28,w3,#20
    cmp w28,#512
    b.lo .Luniform_region
    // A zero-length upload can point one byte past the final allocation.
    cbnz w2,.Luniform_slow
    mov w28,#0x20000000
    cmp w3,w28
    b.ne .Luniform_slow
    b .Luniform_done
.Luniform_region:
    add x15,x15,x28,lsl #4
    ldr w28,[x15,#8]
    subs w28,w3,w28
    b.lo .Luniform_slow
    ldr w27,[x15,#12]
    subs w27,w27,w28
    b.lo .Luniform_slow
    cmp w27,w2,lsl #4
    b.lo .Luniform_slow
    ldr x15,[x15]
    cbz x15,.Luniform_slow
    add x28,x15,w28,uxtw
    ldr x27,[x19,#328]
    b .Luniform_target
.Luniform_flat:
    sub w28,w3,#256,lsl #12
    ldr w15,[x19,#76]
    cmp w28,w15
    b.hi .Luniform_slow
    sub w15,w15,w28
    cmp w15,w2,lsl #4
    b.lo .Luniform_slow
    add x28,x23,w28,uxtw
.Luniform_target:
    add x27,x27,w1,uxtw #4
    mov w15,w2
    cbz w15,.Luniform_done
.Luniform_copy:
    ldr q0,[x28],#16
    str q0,[x27],#16
    subs w15,w15,#1
    b.ne .Luniform_copy
.Luniform_done:
#ifndef __ANDROID__
    ldr x15,[x19,#336]
    add x15,x15,#1
    str x15,[x19,#336]
#endif
    str wzr,[x19,#252]
    mov w0,wzr
    msr nzcv,x24
    ret
.Luniform_slow:
    msr nzcv,x24
    mov w15,#19
    b .Lspill
#endif
.Lhelper:
#ifdef SARIA_GAME_RECOMP
    cbz w15,.Llive_branch
#ifdef SARIA_ENTRY_COUNT
    tbnz w15,#5,.Luniform
#endif
.Lspill:
#endif
    save_guest
    mov x27,x30
    cbz w15,.Lindirect
    mov x0,x19
    mov w1,w15
    mov w2,w16
    mov w3,w17
    mov w28,w17
#ifdef SARIA_GAME_RECOMP
    // Host imports may call the platform, Vulkan or a nested game routine.
    // Restore the caller FP environment for them and preserve the game's
    // FPSR and FPCR across the call, including a nested phone_enter.
    cmp w1,#19
    b.ne .Lordinary_helper
    ldp x15,x16,[sp]
    mrs x9,fpcr
    mrs x10,fpsr
    stp x9,x10,[sp,#-16]!
    msr fpcr,x15
    msr fpsr,x16
    bl phone_helper
    ldp x15,x16,[sp],#16
    msr fpcr,x15
    msr fpsr,x16
    b .Lhelper_done
.Lordinary_helper:
#endif
    bl phone_helper
#ifdef SARIA_GAME_RECOMP
.Lhelper_done:
#endif
    cmp w0,#7
    b.ne .Lstatus
    ldr w16,[x19,#260]
    mov w17,w28
    str wzr,[x19,#260]
.Lindirect:
#ifdef SARIA_GAME_RECOMP
    tbnz x25,#63,.Lpause
    b .Lresolve
.Lpause:
    str w16,[x19,#104]
    mov w0,#9
    b .Lout
#else
    cmp w16,w23
    b.ne .Lresolve
    mov w0,#0
    b .Lout
#endif
.Lstatus:
    cbnz w0,.Lout
    b .Lresume
#if defined(TERMINA_BOOT) && defined(SARIA_GAME_RECOMP)
.Lthumb:
    thumb_offset .Lunbound_thumb
    b .Lresume
.Lunbound_thumb:
    // Rev 1 UTF-16 reader is an explicit native binding. All other misses
    // retain bad_target for the bounded emergency handler.
    mov w15,#0x3f9
    movk w15,#0x10,lsl #16
    cmp w16,w15
    b.ne .Lbad
    str w16,[x19,#260]
    str w17,[x19,#104]
    mov w0,#7 // branch_request
    b .Lout
#endif
.Lresolve:
#if defined(TERMINA_BOOT) && defined(SARIA_GAME_RECOMP)
    tbnz w16,#0,.Lthumb
#endif
    sub w15,w16,#256,lsl #12
    tst w15,#3
    b.ne .Lbad
    lsr w15,w15,#2
    cmp w15,w22
    b.hs .Lbad
    ldr w15,[x20,w15,uxtw #2]
    cmn w15,#1
    b.eq .Lbad
    add x27,x21,w15,uxtw
.Lresume:
    ldp w0,w1,[x19]
    ldp w2,w3,[x19,#8]
    ldp w4,w5,[x19,#16]
    ldp w6,w7,[x19,#24]
    ldp w8,w9,[x19,#32]
    ldp w10,w11,[x19,#40]
    ldp w12,w13,[x19,#48]
    ldp w14,w24,[x19,#56]
    msr nzcv,x24
    br x27
.Lbad:
    str w16,[x19,#260]
    str w17,[x19,#104]
    mov w0,#6
.Lout:
#ifdef SARIA_GAME_RECOMP
#ifndef SARIA_ENTRY_COUNT
    str x23,[x19,#304]
#endif
    ldp x15,x16,[sp],#16
    msr fpcr,x15
    msr fpsr,x16
#endif
    ldp x19,x20,[sp,#16]
    ldp x21,x22,[sp,#32]
    ldp x23,x24,[sp,#48]
    ldp x25,x26,[sp,#64]
    ldp x27,x28,[sp,#80]
    ldp x29,x30,[sp],#96
    ret
.size phone_enter,.-phone_enter
.section .note.GNU-stack,"",%progbits
