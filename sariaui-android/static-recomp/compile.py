# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline A32 to C++ translator. Only the generated code and ABI go into the target."""
import argparse
import json
import heapq
from pathlib import Path
import struct
import vfp

MASK = 0xffffffff
N, Z, C, V = ('bool(c.flags & (1u << %d))' % i for i in (31, 30, 29, 28))
CONDS = [Z, C, N, V, f'({C} && !{Z})', f'({N} == {V})', f'(!{Z} && {N} == {V})']


def lit(v):
    return f'0x{v & MASK:08x}u'


def name(pc):
    return f'fn_{pc:08x}'


def read_edges(path):
    # A list rather than a mapping permits rejecting duplicate source addresses.
    edges = {}
    for record in json.loads(path.read_text()):
        pc = int(record['site'], 0)
        if pc in edges:
            raise ValueError(f'duplicate site {pc:#x}')
        edges[pc] = (record['kind'], tuple(int(x, 0) for x in record['targets']))
    return edges


def translate(data, base, entry, services=(), edges=None, *, chunks=None, chunk_size=2048, shared_tails=False, linked_calls=False, extra_entries=()):
    if not data or len(data) % 4 or base % 4 or base < 0 or base + len(data) > 1 << 32:
        raise ValueError('expected a word-aligned little-endian A32 text image')
    edges = dict(edges or {})
    for site, (kind, targets) in edges.items():
        if kind not in ('call', 'tail', 'jump') or not targets or any(
                t & 3 or not base <= t < base+len(data) for t in (site, *targets)):
            raise ValueError(f'invalid target list at {site:#x}')
    functions, todo, calls = {}, [entry], {}
    for extra in extra_entries:
        if not linked_calls:
            raise ValueError('extra entries require linked_calls')
        heapq.heappush(todo,extra)
    owners, used_edges = {}, set()
    while todo:
        start = heapq.heappop(todo)
        if start in functions:
            continue
        blocks = functions[start] = {}
        calls[start] = set()
        pending = [start]
        while pending:
            pc = pending.pop()
            if pc in blocks:
                continue
            if pc & 3 or not base <= pc < base + len(data):
                raise ValueError(f'branch outside text at {pc:#x}')
            if owners.setdefault(pc, start) != start and not shared_tails:
                raise ValueError(f'overlapping functions at {pc:#x}')
            w, = struct.unpack_from('<I', data, pc-base)
            cond, op = w >> 28, w & 0xfffffff
            rd, rn, rm = (w >> 12) & 15, (w >> 16) & 15, w & 15
            s = bool(w & (1 << 20))
            nxt = (pc + 4) & MASK
            body = []
            fall = True

            def require(valid, why='unsupported instruction'):
                if not valid:
                    raise ValueError(f'{pc:08x}: {w:08x} {why}')

            def reg(i):
                return f'r[{i}]' if i != 15 else lit(pc + 8)

            def check(test, reason):
                body.append(f'if (!({test})) return fail(c, {lit(pc)}, {reason});')

            def indirect(value, allowed):
                # Resolve register calls through a closed set of native functions.
                # Explicit site lists are narrower and always take precedence.
                if linked_calls and pc not in edges and ('tail' in allowed or allowed == ('call',)):
                    is_call = allowed == ('call',)
                    if not is_call and 'call' in allowed:
                        # MOV LR,PC or ADD LR,PC,#n setting the exact continuation.
                        for gap in (4,8,12,16):
                            if pc-base < gap:
                                break
                            prev, = struct.unpack_from('<I', data, pc-base-gap)
                            if (gap==4 and prev==0xe1a0e00f) or prev==0xe28fe000+(gap-4):
                                is_call = True
                                break
                    body.append(f'const U target = {value};')
                    check('depth < 128', 'limit')
                    if is_call:
                        if allowed != ('call',):
                            check(f'r[14] == {lit(nxt)}', 'bad_return')
                        else:
                            body.append(f'r[14] = {lit(nxt)};')
                        body.append(f'if (auto status = invoke(c,target,r[14],depth+1,{lit(pc)}); status != ok) return status;')
                        pending.append(nxt)
                        body.append(f'goto L{nxt:x};')
                    else:
                        body.append(f'return invoke(c,target,expected,depth+1,{lit(pc)});')
                    return
                require(pc in edges, 'missing static target list')
                kind, targets = edges[pc]
                used_edges.add(pc)
                require(kind in allowed, 'target list kind conflicts with instruction')
                body.append(f'const U target = {value};')
                if kind == 'call':
                    check('depth < 128', 'limit')
                    if op & 0xffffff0 != 0x12fff30:
                        check(f'r[14] == {lit(nxt)}', 'bad_return')
                for target in sorted(set(targets)):
                    body.append(f'if (target == {lit(target)}) {{')
                    if kind == 'jump':
                        pending.append(target)
                        body.append(f'goto L{target:x};')
                    else:
                        calls[start].add(target)
                        heapq.heappush(todo, target)
                        if kind == 'call':
                            body.append(f'r[14] = {lit(nxt)};')
                            body.append(f'if (auto status = {name(target)}(c, r[14], depth+1); status != ok) return status;')
                            pending.append(nxt)
                            body.append(f'goto L{nxt:x};')
                        else:
                            check('depth < 128', 'limit')
                            body.append(f'return {name(target)}(c, expected, depth+1);')
                    body.append('}')
                body.append(f'return fail(c, {lit(pc)}, bad_target);')

            if w & 0xff70f000 == 0xf550f000:  # PLD
                op, cond = 0x320f000, 14
            if w == 0xf57ff01f:
                body.append('c.exclusive_width = 0;')
                op, cond = 0x320f000, 14
            require(cond != 15)
            if op in (0x12fff1e, 0x1a0f00e):  # bx lr or mov pc,lr
                check('r[14] == expected', 'bad_return')
                body.append('return ok;')
                fall = False
            elif op & 0xffffff0 in (0x12fff10, 0x12fff30, 0x1a0f000):
                require(rm != 15)
                indirect(reg(rm), ('call',) if op & 0xffffff0 == 0x12fff30 else ('tail', 'jump', 'call'))
                fall = False
            elif w & 0xfffffff0 in (0x379ff100, 0x979ff100) and pc not in edges:
                # CMP Rm,#imm8; LDRLO/LS PC,[PC,Rm,LSL #2]. Only immutable,
                # bounded text tables are resolved here. Check the live table
                # entry before using a label, including when reached by another path.
                require(pc >= base+4 and rm != 15, 'unproven indexed branch')
                # A scheduling gap is common. Treat an earlier CMP only as a
                # size candidate. Require a matching contiguous pointer run for
                # non-adjacent candidates and guard every live index and target.
                count = 0
                for gap in range(4, min(pc-base, 32)+1, 4):
                    compare, = struct.unpack_from('<I', data, pc-base-gap)
                    if compare & 0xffffff00 != (0xe3500000 | (rm << 16)):
                        continue
                    count = (compare & 255) + (cond == 9)
                    if gap > 4:
                        after = pc-base+8+count*4
                        if after+4 <= len(data):
                            following, = struct.unpack_from('<I',data,after)
                            require(following & 3 or not base <= following < base+len(data),
                                    'ambiguous indexed branch extent')
                    break
                require(count and pc+8+4*count <= base+len(data), 'invalid indexed branch extent')
                targets = struct.unpack_from(f'<{count}I', data, pc-base+8)
                check(f'r[{rm}] < {count}u', 'bad_target')
                body.append('U dest{};')
                check(f'transfer(c, {lit(pc+8)} + 4*r[{rm}], dest, 4, true)', 'bad_memory')
                body.append(f'switch (r[{rm}]) {{')
                for index, target in enumerate(targets):
                    require(target % 4 == 0 and base <= target < base+len(data),
                            'invalid indexed branch destination')
                    pending.append(target)
                    body.append(f'case {index}:')
                    check(f'dest == {lit(target)}', 'bad_target')
                    body.append(f'goto L{target:x};')
                body.append(f'default: return fail(c, {lit(pc)}, bad_target); }}')
                fall = False
            elif op == 0x320f000:
                pass
            elif op & 0xfff0fff == 0x10f0000:
                require(rd != 15)
                body.append(f'r[{rd}] = c.flags | c.extra_flags | 0x10u;')
            elif op & 0xffffff0 == 0x128f000:
                require(rm != 15)
                body.append(f'c.flags = r[{rm}] & 0xf0000000u;')
                body.append(f'c.extra_flags = (c.extra_flags & 0xf0000u) | (r[{rm}] & 0x08000000u);')
            elif op & 0xfe00030 == 0x6e00010:
                require(15 not in (rd,rm))
                maximum = (1 << ((op >> 16) & 31))-1
                body.append(f'const auto value = std::int32_t(shift<{2 if op & 64 else 0},true>(r[{rm}],{(op>>7)&31},0).value);')
                body.append(f'r[{rd}] = value < 0 ? 0u : U(value) > {maximum}u ? {maximum}u : U(value);')
                body.append(f'if (r[{rd}] != U(value)) c.extra_flags |= 0x08000000u;')
            elif op & 0xff00030 == 0x6800010:
                require(15 not in (rd,rn,rm))
                mask = 0xffff0000 if op & 64 else 0xffff
                body.append(f'const U v = shift<{2 if op & 64 else 0},true>(r[{rm}],{(op>>7)&31},0).value;')
                body.append(f'r[{rd}] = (r[{rn}] & {lit(mask)}) | (v & ~{lit(mask)});')
            elif op & 0xff00ff0 == 0x6600ff0:
                require(15 not in (rd,rn,rm))
                body += ['U result=0, ge=0;', 'for (U i=0;i<4;++i) {',
                         f'const U a=(r[{rn}]>>(8*i)) & 255u, b=(r[{rm}]>>(8*i)) & 255u;',
                         'result |= ((a-b)&255u) << (8*i);',
                         'ge |= U(a>=b) << (16+i);', '}',
                         'c.extra_flags=(c.extra_flags & ~0xf0000u) | ge;', f'r[{rd}]=result;']
            elif op & 0xff00090 == 0x1000080 or op & 0xff0f090 == 0x1600080:
                rs=(op>>8)&15
                require(15 not in (rs,rd,rn,rm))
                body.append(f'const U product=U(std::int16_t(r[{rm}] >> {16 if op&32 else 0}) * std::int16_t(r[{rs}] >> {16 if op&64 else 0}));')
                if op & 0x600000:
                    body.append(f'r[{rn}]=product;')
                else:
                    body.append(f'const U sum=product+r[{rd}];')
                    body.append(f'if ((~(product ^ r[{rd}]) & (sum ^ product)) >> 31) c.extra_flags |= 0x08000000u;')
                    body.append(f'r[{rn}]=sum;')
            elif op & 0xfff0fff == 0xe1d0f70:
                require(rd != 15)
                check('c.tls != 0', 'invalid_input')
                body.append(f'r[{rd}] = c.tls;')
            elif op & 0xfff0fff in (0xe070fba, 0xe070f9a, 0xe070f95):
                require(rd != 15)
                body.append('std::atomic_thread_fence(std::memory_order_seq_cst);')
            elif op & 0xff00fff in (0x1900f9f,0x1f00f9f) or op & 0xff00ff0 in (0x1800f90,0x1e00f90):
                require(15 not in (rn,rd) and (s or (rm != 15 and rd not in (rn,rm))))
                width = 2 if op & 0x600000 else 4
                value = '0u' if s else reg(rm)
                check(f'exclusive(c,r[{rn}],{width},r[{rd}],{value},{int(s)})', 'bad_memory')
            elif op >> 24 == 15:
                num = op & 0xffffff
                require(num in services, f'undeclared host service {num}')
                check(f'c.service && c.service(c.opaque, {num}u, r)', 'host_failure')
            elif op >> 25 in (6,7) and (op >> 8) & 15 in (10,11):
                vfp.emit(op, reg, require, check, body)
            elif op >> 25 == 5:
                offset = (w & 0xffffff) - ((w & 0x800000) << 1)
                target = (pc + 8 + 4 * offset) & MASK
                if w & (1 << 24):
                    calls[start].add(target)
                    heapq.heappush(todo, target)
                    body += [f'if (depth >= 128) return fail(c, {lit(pc)}, limit);',
                             f'r[14] = {lit(nxt)};',
                             f'if (auto status = {name(target)}(c, r[14], depth+1); status != ok) return status;']
                else:
                    pending.append(target)
                    body.append(f'goto L{target:x};')
                    fall = False
            elif op & 0xfc000f0 == 0x0000090:  # MUL, MLA
                rs = (w >> 8) & 15
                acc = bool(w & (1 << 21))
                require(15 not in (rn, rm, rs, rd) and (acc or rd == 0))
                body.append(f'r[{rn}] = r[{rm}] * r[{rs}]' + (f' + r[{rd}];' if acc else ';'))
                if s:
                    body.append(f'c.flags = nz(r[{rn}]) | (c.flags & 0x30000000u);')
            elif op & 0xf8000f0 == 0x0800090:  # long multiply and accumulate
                rs = (w >> 8) & 15
                require(15 not in (rn, rd, rs, rm) and rn != rd)
                cast = 'std::int64_t(std::int32_t({}))' if w & (1 << 22) else 'Wide({})'
                body.append(f'Wide result = Wide({cast.format(reg(rm))} * {cast.format(reg(rs))});')
                if w & (1 << 21):
                    body.append(f'result += (Wide(r[{rn}]) << 32) | r[{rd}];')
                body += [f'r[{rn}] = U(result >> 32);', f'r[{rd}] = U(result);']
                if s:
                    body.append('c.flags = (U(result >> 32) & 0x80000000u) | (result ? 0u : 0x40000000u) | (c.flags & 0x30000000u);')
            elif op & 0xfff0ff0 in (0x6bf0f30, 0x6bf0fb0, 0x6ff0fb0):
                require(15 not in (rm, rd))
                kind = op & 0xfff0ff0
                if kind == 0x6bf0f30:
                    value = f'__builtin_bswap32(r[{rm}])'
                elif kind == 0x6bf0fb0:
                    value = f'((r[{rm}] & 0x00ff00ffu) << 8) | ((r[{rm}] & 0xff00ff00u) >> 8)'
                else:
                    value = f'U(std::int16_t(__builtin_bswap16(std::uint16_t(r[{rm}]))))'
                body.append(f'r[{rd}] = {value};')
            elif op & 0xfff03f0 in (0x6af0070, 0x6bf0070, 0x6ef0070, 0x6ff0070):
                require(15 not in (rd, rm))
                bits = 16 if op & (1 << 20) else 8
                prefix = 'u' if op & (1 << 22) else ''
                rotate = ((op >> 10) & 3)*8
                value = reg(rm) if not rotate else f'((r[{rm}] >> {rotate}) | (r[{rm}] << {32-rotate}))'
                body.append(f'r[{rd}] = U(std::{prefix}int{bits}_t({value}));')
            elif op & 0xfff0ff0 == 0x16f0f10:
                require(15 not in (rm, rd))
                body.append(f'r[{rd}] = r[{rm}] ? U(__builtin_clz(r[{rm}])) : 32u;')
            elif op >> 26 == 1 or (op >> 25 == 0 and op & 0x90 == 0x90 and op & 0x60):
                pre, up, bit22, wb = [bool(w & (1 << b)) for b in (24, 23, 22, 21)]
                require(pre or not wb)
                update = wb or not pre
                require(not update or (rn != 15 and rn != rd))
                signed = False
                pair = False
                if op >> 26 == 1:
                    width = 1 if bit22 else 4
                    if op & (1 << 25):
                        require(not w & 16 and rm != 15)
                        offset = f'shift<{(w >> 5) & 3},true>(r[{rm}], {(w >> 7) & 31}, (c.flags >> 29) & 1u).value'
                    else:
                        offset = lit(w & 4095)
                else:
                    signed = bool(w & 64)
                    pair = not s and signed
                    if pair:
                        require(rd < 14 and rd % 2 == 0 and not (update and rn == rd+1))
                        s, signed = not (w & 32), False
                    width = 2 if w & 32 else 1
                    if bit22:
                        offset = lit(((w >> 4) & 240) | rm)
                    else:
                        require(not (w & 0xf00) and rm != 15)
                        offset = reg(rm)
                require(rd != 15 or (s and width == 4))
                body.append(f'const U addr = {reg(rn)} {"+" if up else "-"} {offset};')
                if rd == 15:
                    body.append('U dest{};')
                dest = 'dest' if rd == 15 else reg(rd)
                if pair:
                    body.append(f'const U first = {"addr" if pre else reg(rn)};')
                    check('!(first & 3u) && first >= c.base && c.size>=8 && first-c.base<=c.size-8','bad_memory')
                    body.append(f'transfer(c,first,r[{rd}],4,{int(s)});')
                    body.append(f'transfer(c,first+4,r[{rd+1}],4,{int(s)});')
                else:
                    check(f'transfer(c, {"addr" if pre else reg(rn)}, {dest}, {width}, {int(s)})', 'bad_memory')
                if signed:
                    body.append(f'{dest} = U(std::int{width*8}_t({dest}));')
                if update:
                    body.append(f'r[{rn}] = addr;')
                if rd == 15:
                    if rn == 13 and update and pc not in edges:
                        check('dest == expected', 'bad_return')
                        body.append('return ok;')
                    else:
                        indirect('dest', ('jump', 'tail'))
                    fall = False
            elif op >> 25 == 4:
                pre, up, user, wb = [bool(w & (1 << b)) for b in (24, 23, 22, 21)]
                regs = [i for i in range(16) if w & (1 << i)]
                require(regs and rn != 15 and not user and not (wb and rn in regs))
                require(15 not in regs or s)
                delta = len(regs)*4
                low = 4*int(pre) if up else 4*int(not pre)-delta
                body.append(f'const U first = r[{rn}] + {lit(low)};')
                check(f'first >= c.base && c.size >= {delta}u && first - c.base <= c.size - {delta}u', 'bad_memory')
                if 15 in regs:
                    body.append('U dest{};')
                for j, i in enumerate(regs):
                    dst = reg(i) if i != 15 else 'dest'
                    body.append(f'transfer(c, first + {4*j}u, {dst}, 4, {int(s)});')
                if wb:
                    body.append(f'r[{rn}] += {lit(delta if up else -delta)};')
                if 15 in regs:
                    check('dest == expected', 'bad_return')
                    body.append('return ok;')
                    fall = False
            elif op >> 26 == 0:
                opcode = (w >> 21) & 15
                test = 8 <= opcode <= 11
                require((s and rd == 0) if test else rd != 15)
                require(opcode not in (13, 15) or rn == 0)
                a = reg(rn)
                carry = '((c.flags >> 29) & 1u)'
                if op & (1 << 25):
                    rot, v = ((w >> 8) & 15)*2, w & 255
                    val = ((v >> rot) | (v << (32-rot))) & MASK
                    b = lit(val)
                    if rot:
                        carry = str(val >> 31) + 'u'
                else:
                    rs = (w >> 8) & 15
                    variable = bool(w & 16)
                    require(not variable or (not (w & 128) and 15 not in (rs, rn, rm)))
                    amount = reg(rs) if variable else str((w >> 7) & 31)
                    body.append(f'const auto operand = shift<{(w >> 5) & 3},{int(not variable)}>({reg(rm)}, {amount}, {carry});')
                    b, carry = 'operand.value', 'operand.carry'
                if opcode in (2, 3, 4, 5, 6, 7, 10, 11):
                    if opcode in (3, 7):
                        a, b = b, a
                    sub = opcode in (2, 3, 6, 7, 10)
                    cin = '((c.flags >> 29) & 1u)' if opcode in (5, 6, 7) else str(int(sub))
                    expr = f'add(c, {a}, {"~" if sub else ""}{b}, {cin}, {int(s)})'
                    body.append(('' if test else f'r[{rd}] = ') + expr + ';')
                else:
                    expr = {0:f'{a} & {b}', 1:f'{a} ^ {b}', 8:f'{a} & {b}', 9:f'{a} ^ {b}',
                            12:f'{a} | {b}', 13:b, 14:f'{a} & ~{b}', 15:f'~{b}'}[opcode]
                    body.append(f'const U value = {expr};')
                    if s:
                        body.append(f'c.flags = nz(value) | ({carry} << 29) | (c.flags & 0x10000000u);')
                    if not test:
                        body.append(f'r[{rd}] = value;')
            else:
                require(False)
            if cond < 14:
                predicate = ('!' if cond & 1 else '') + CONDS[cond//2]
                body = [f'if ({predicate}) {{', *body, '}']
                fall = True
            if fall:
                pending.append(nxt)
                body.append(f'goto L{nxt:x};')
            blocks[pc] = body

    unused = edges.keys() - used_edges
    if unused:
        raise ValueError(f'unused static target list at {min(unused):#x}')
    # Keep complete C++ functions together and limit the number of guest words
    # per translation unit. Expose only the entry point to the application.
    if chunk_size < 1:
        raise ValueError('chunk size must be positive')
    batch, count = [], 0
    def render(group):
        space = 'namespace generated {' if chunks is not None else 'namespace {'
        result = ['#include "runtime.hpp"', 'namespace saria {', space]
        refs = set(group)
        if linked_calls:
            result.append('Status invoke(Context&, U, U, unsigned, U);')
            if entry in group:
                refs.update(functions)
        for start in group:
            refs.update(calls[start])
        for dest in sorted(refs):
            result.append(f'Status {name(dest)}(Context&, U, unsigned);')
        if linked_calls and entry in group:
            result.extend(['Status invoke(Context& c,U target,U expected,unsigned depth,U pc) {',
                           'using Fn = Status (*)(Context&, U, unsigned);',
                           'struct Entry { U addr; Fn fn; };',
                           'static constexpr Entry entries[] = {'])
            for addr in sorted(functions):
                result.append(f'{{{lit(addr)}, &{name(addr)}}},')
            result.extend(['};', f'U lo=0,hi={len(functions)};',
                           'while (lo<hi) {',
                           '    const U i=lo+(hi-lo)/2;',
                           '    if (entries[i].addr == target) return entries[i].fn(c,expected,depth);',
                           '    if (entries[i].addr < target) lo=i+1; else hi=i;',
                           '}', 'c.missing_target=target;', 'return fail(c,pc,bad_target);', '}'])
        for start in group:
            result.extend(emit_function(start, functions[start]))
        result.append('}')
        if entry in group:
            result.extend(['extern "C" Status saria_run(Context* c) {',
                           'if (!c || (c->size && !c->ram) || Wide(c->base) + c->size > (1ULL<<32)) return invalid_input;',
                           'c->fault_pc = c->missing_target = 0;',
                           'return ' + ('generated::' if chunks is not None else '') +
                           f'{name(entry)}(*c, c->r[14], 0);', '}'])
        if entry in group and linked_calls:
            result.extend(['extern "C" Status saria_start(Context* c, U pc) {',
                           'if (!c || (c->size && !c->ram) || Wide(c->base)+c->size > (1ULL<<32)) return invalid_input;',
                           'c->fault_pc = c->missing_target = 0;',
                           'return ' + ('generated::' if chunks is not None else '') +
                           'invoke(*c,pc,c->r[14],0,pc);', '}'])
        result.append('}')
        return '\n'.join(result) + '\n'

    if chunks is None:
        return render(sorted(functions))
    for start in sorted(functions):
        if batch and count + len(functions[start]) > chunk_size:
            chunks(render(batch))
            batch, count = [], 0
        batch.append(start)
        count += len(functions[start])
    chunks(render(batch))


def emit_function(start, blocks):
    yield f'Status {name(start)}(Context& c, [[maybe_unused]] U expected, [[maybe_unused]] unsigned depth) {{'
    yield '[[maybe_unused]] auto* r = c.r;'
    yield f'goto L{start:x};'
    for pc, lines in sorted(blocks.items()):
        yield f'L{pc:x}: {{'
        yield f'if (!c.remaining) return fail(c, {lit(pc)}, limit);'
        yield '--c.remaining;'
        yield from lines
        yield '}'
    yield '}'


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('text', type=Path)
    parser.add_argument('output', type=Path)
    for key in ('base', 'entry'):
        parser.add_argument('--'+key, type=lambda s:int(s,0), required=True)
    parser.add_argument('--service', action='append', type=lambda s:int(s,0), default=[])
    parser.add_argument('--linked-calls', action='store_true',
                        help='allow unlisted register branches only to compiled functions')
    parser.add_argument('--extra-entry', action='append', type=lambda s:int(s,0), default=[])
    parser.add_argument('--shared-tails', action='store_true',
                        help='clone shared basic blocks under each caller with its own return check')
    parser.add_argument('--edges', type=Path)
    parser.add_argument('--split', type=int, help='target guest words per C++ file in a fresh directory')
    args = parser.parse_args()
    try:
        inputs = (args.text.read_bytes(), args.base, args.entry, args.service,
                  read_edges(args.edges) if args.edges else None)
        if args.split is None:
            args.output.write_text(translate(*inputs, shared_tails=args.shared_tails, linked_calls=args.linked_calls, extra_entries=args.extra_entry))
        else:
            files = []
            def save(unit):
                if not files:
                    args.output.mkdir()
                dest = args.output / f'part{len(files):06d}.cpp'
                dest.write_text(unit)
                files.append(dest)
            translate(*inputs, chunks=save, chunk_size=args.split, shared_tails=args.shared_tails, linked_calls=args.linked_calls, extra_entries=args.extra_entry)
            print(f'Generated {len(files)} translation units')
    except (ValueError, KeyError, TypeError) as exc:
        parser.error(str(exc))
