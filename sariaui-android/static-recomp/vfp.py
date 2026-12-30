# SPDX-License-Identifier: GPL-2.0-or-later
"""Emit scalar VFPv2 operations for a native IEEE round-to-nearest host."""
BINARY = {0x0e000a00:'acc + product', 0x0e000a40:'acc - product',
          0x0e100a00:'product - acc', 0x0e100a40:'-acc - product',
          0x0e200a00:'a * b', 0x0e200a40:'-(a * b)', 0x0e300a00:'a + b',
          0x0e300a40:'a - b', 0x0e800a00:'a / b'}
UNARY = {0x0eb00a40:'move', 0x0eb00ac0:'abs', 0x0eb10a40:'neg', 0x0eb10ac0:'sqrt',
         0x0eb70ac0:'resize', 0x0eb80a40:'unsigned', 0x0eb80ac0:'signed',
         0x0ebc0ac0:'to_unsigned', 0x0ebd0ac0:'to_signed'}


def emit(op, reg, require, check, body):
    vd, vn, vm = (op >> 12) & 15, (op >> 16) & 15, op & 15
    d, n, m = (op >> 22) & 1, (op >> 7) & 1, (op >> 5) & 1
    wide, load = bool(op & 256), bool(op & (1 << 20))
    typ = 'double' if wide else 'float'

    def lane(index, extra, double=wide):
        require(not (double and extra), 'D16-D31 unavailable')
        return 2*index+extra

    if op == 0xef1fa10:  # VMRS APSR_nzcv,FPSCR
        body.append('c.flags = c.fp_flags;')
    elif op & 0xfff0fff == 0xee10a10:
        require(vd != 15)
        check(f'!(r[{vd}] & 0x00f79f00u)', 'invalid_input')
        body.append(f'c.fp_mode = r[{vd}] & 0x03000000u;')
        body.append(f'c.fp_flags = r[{vd}] & 0xf0000000u;')
    elif op & 0xfe00f7f == 0xe000a10 or op & 0xfe00ed0 == 0xc400a10:
        pair = op >> 24 == 12
        regs = [vd,vn] if pair else [vd]
        require(15 not in regs and not (pair and load and vd == vn))
        first = lane(vm,m) if pair else lane(vn,n,False)
        require(first+len(regs)<=32)
        for i, index in enumerate(regs):
            fp, cpu = f'c.fp[{first+i}]', reg(index)
            body.append(f'{cpu} = {fp};' if load else f'{fp} = {cpu};')
    elif op & 0xe000e00 == 0xc000a00:
        first = lane(vd,d)
        pre, up, wb = (bool(op & (1<<i)) for i in (24,23,21))
        offset = (op & 255)*4
        if pre and not wb:
            require(vn!=15 or load)
            count = 2 if wide else 1
            addr = f'{reg(vn)} {"+" if up else "-"} {offset}u'
        else:
            require(vn!=15 and ((up and not pre) or (pre and not up and wb)))
            count = op & 255
            require(count and first+count<=32 and not (wide and count%2))
            addr = reg(vn) if up else f'{reg(vn)} - {offset}u'
        body.append(f'const U addr = {addr};')
        check(f'!(addr & 3u) && addr >= c.base && c.size >= {4*count}u && addr-c.base <= c.size-{4*count}u', 'bad_memory')
        body.append(f'for (U j=0; j<{count}; ++j) transfer(c,addr+4*j,c.fp[{first}+j],4,{int(load)});')
        if wb:
            body.append(f'{reg(vn)} {"+" if up else "-"}= {offset}u;')
    elif op & 0xfbe0e50 == 0xeb40a40:
        zero = bool(op & 0x10000)
        require(not zero or (vm==0 and m==0))
        body.append(f'const auto a = fp_read<{typ}>(c,{lane(vd,d)});')
        b = '0' if zero else f'fp_read<{typ}>(c,{lane(vm,m)})'
        body.append(f'const auto b = {b};')
        body.append('c.fp_flags = a < b ? 0x80000000u : a == b ? 0x60000000u : a > b ? 0x20000000u : 0x30000000u;')
    elif op & 0xfb00e50 in BINARY:
        expr = BINARY[op & 0xfb00e50]
        dest = lane(vd,d)
        body.append(f'const auto a = fp_read<{typ}>(c,{lane(vn,n)});')
        body.append(f'const auto b = fp_read<{typ}>(c,{lane(vm,m)});')
        if 'product' in expr:
            # ARM11 multiply-accumulate rounds the intermediate product.
            body.append(f'const auto acc = fp_read<{typ}>(c,{dest});')
            body.append(f'volatile {typ} product = fp_normalize(c,a * b);')
        body.append(f'fp_write<{typ}>(c,{dest},{expr});')
    elif op & 0xfbf0ed0 in UNARY:
        kind = UNARY[op & 0xfbf0ed0]
        dest_wide = not wide if kind=='resize' else wide and not kind.startswith('to_')
        dest = lane(vd,d,dest_wide)
        src = lane(vm,m,wide and kind not in ('signed','unsigned'))
        if kind in ('signed','unsigned'):
            value = f'c.fp[{src}]'
            if kind=='signed':
                value = f'std::int32_t({value})'
            body.append(f'fp_write<{typ}>(c,{dest},{value});')
        elif kind in ('abs','neg','move'):
            high = int(wide)
            if wide:
                body.append(f'c.fp[{dest}] = c.fp[{src}];')
            suffix = {'abs':' & 0x7fffffffu', 'neg':' ^ 0x80000000u', 'move':''}[kind]
            body.append(f'c.fp[{dest+high}] = c.fp[{src+high}]{suffix};')
        else:
            body.append(f'const auto value = fp_read<{typ}>(c,{src});')
            if kind.startswith('to_'):
                body.append(f'c.fp[{dest}] = fp_truncate<{int(kind=="to_signed")}>(value);')
            elif kind=='resize':
                body.append(f'fp_write<{"double" if dest_wide else "float"}>(c,{dest},value);')
            else:
                body.append(f'fp_write<{typ}>(c,{dest},__builtin_sqrt{"f" if not wide else ""}(value));')
    else:
        require(False, 'unsupported VFP operation or status mode')
