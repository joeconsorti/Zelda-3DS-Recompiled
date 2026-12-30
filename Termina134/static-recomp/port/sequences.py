# SPDX-License-Identifier: GPL-2.0-or-later
"""Resolve QueenSound sequence tracks, instruments and notes during preparation."""
from bisect import bisect_right
from collections import Counter
from functools import lru_cache
import math
import random
import struct

from sound import blocks, word
from cartridge import check


class Unsupported(Exception):
    pass


class Controller:
    """Piecewise linear CSEQ track control, evaluated at note boundaries."""
    def __init__(self, initial):
        self.start = self.end = 0
        self.first = self.last = initial

    def at(self, tick):
        if tick >= self.end:
            return self.last
        return self.first + (self.last-self.first)*(tick-self.start)/(self.end-self.start)

    def set(self, tick, target, duration):
        self.first = self.at(tick)
        self.start, self.end, self.last = tick, tick+duration, target


def stereo_pan(value, balance):
    """Map CSEQ channel pan and the instrument offset to the stereo curve."""
    # 0x40e6e8 centers the controller on 64. 0x30a204 scales it by
    # 1/63 and saturates before the separate bank offset from 0x40e35c.
    channel = max(-63, min(63, value-64))
    return max(-1, min(1, (channel+balance-64)/63))


def envelope_table(image, *, joker=False):
    """Bake US Rev 1 instrument curves into mixer units at 48 kHz."""
    # 0x486620 integrates the attack in millisecond steps. The stored
    # attenuation is in tenths of a dB and starts at -90.4 dB.
    sustain = struct.unpack_from('<128h', image, (0x6394dc if joker else 0x4eb7d4)-0x100000)
    attack = struct.unpack_from('<128f', image, (0x6395dc if joker else 0x4eb8d4)-0x100000)
    start, = struct.unpack_from('<f', image, (0x6394d8 if joker else 0x4eb7d0)-0x100000)
    check(-91 < start < -90 and sustain[-1] == 0 and attack[-1] == 0, 'unexpected envelope tables')
    # Sound option 1 selects curve zero throughout this archive. Keep the
    # original float samples, including the endpoint at the opposite ear.
    pan = struct.unpack_from('<257f', image, (0x633754 if joker else 0x4e8874)-0x100000)
    check(all(abs(x*x-(1-i/256)) < 1e-6 for i,x in enumerate(pan)), 'unexpected stereo curve')
    records = bytearray(b'SARENV02') + struct.pack('<257f', *pan)
    points = bytearray()
    for value, factor in enumerate(attack):
        check(0 <= factor < 1 and -904 <= sustain[value] <= 0, 'invalid envelope coefficient')
        offset = len(points)//4
        level = start*10
        while level < -0.03125:
            level *= factor
            check(len(points)//4-offset < 16384, 'invalid attack length')
            points.extend(struct.pack('<f', 1.0 if level >= -0.03125 else 10**(level/200)))
        # 0x309efc computes hold time. 0x309f1c and 0x30a074 use
        # the same three rate ranges for decay and release.
        hold = ((value+1)**2//4)*48
        if value == 127:
            rate = 65535
        elif value == 126:
            rate = 24
        elif value < 50:
            rate = .2*(value*2+1)/128
        else:
            rate = 12/(126-value)
        records.extend(struct.pack('<IIIff', offset, len(points)//4-offset, hold,
                                   10**(sustain[value]/200), 10**(-rate/(200*48))))
    return bytes(records+points)


def compile_cues(raw, image, *, joker=False):
    yield b'@audio/envelopes', envelope_table(image, joker=joker)
    # 0x2cddd4 mirrors the 33 samples of the first quadrant. Pitch
    # and tremolo use separate tables at 0x486864 and 0x2cdd7c.
    def grab(at, size):
        return image[at-0x100000:at-0x100000+size]
    # Reuse the mixer oscillator for MM, whose SDK lacks the OOT byte table.
    quarter = (bytes(round(127*math.sin(math.tau*i/128)) for i in range(33))
               if joker else grab(0x4ebb00, 33))
    check(quarter == bytes(round(127*math.sin(math.tau*i/128)) for i in range(33)),
          'unexpected modulation curve')
    factor, = struct.unpack('<f', struct.pack('<f', 1.0/127.0) if joker else grab(0x2cde8c, 4))
    cycle = [quarter[min(i%64, 64-i%64)]*(1 if i<64 else -1)*factor for i in range(128)]
    yield b'@audio/modulation', (b'SARMOD01' + struct.pack('<128f', *cycle) +
                                grab(0x632410 if joker else 0x4e7530, 4*(12+256+965)))
    data = memoryview(raw)
    parts = blocks(data, b'CSAR')
    info = parts[b'INFO'][0]
    files = parts[b'FILE'][0]

    def u(at):
        return word(data, at)

    def record(table, index):
        t = info+u(info+table*8+4)
        check(index < u(t), 'bad sound table index')
        return t+u(t+8+index*8)

    def file(index):
        return files+u(record(6, index)+16)

    def region(ref, value, *, key_split=False):
        kind = u(ref)
        start = ref+u(ref+4)
        if kind == 0x6000:
            entry = start
        elif kind == 0x6001:
            n = u(start)
            check(n <= 128, 'invalid instrument split')
            i = next((i for i in range(n) if value <= data[start+4+i]), None)
            if i is None:
                raise Unsupported('out of range')
            entry = start+4+((n+3)&~3)+i*8
        elif kind == 0x6002:
            if not data[start] <= value <= data[start+1]:
                # A direct key table defines a limited instrument range.
                # An unmapped key produces no voice but still consumes time.
                if key_split:
                    return None
                raise Unsupported('out of range')
            entry = start+4+(value-data[start])*8
        else:
            raise Unsupported('instrument')
        return start+u(entry+4)

    @lru_cache(maxsize=65536)
    def sample(bank, program, key, velocity):
        instruments = bank+u(bank+12)
        if program >= u(instruments):
            raise Unsupported('program')
        inst = instruments+u(instruments+8+8*program)
        keys = region(inst, key, key_split=True)
        if keys is None:
            return None
        vel = region(keys, velocity)
        waves = bank+u(bank+4)
        check(u(vel) < u(waves), 'bad wave reference')
        wave = waves+4+8*u(vel)
        archive = file(u(record(3, u(wave)&0xffffff)))
        check(data[archive:archive+4] == b'CWAR', 'expected wave archive')
        records = archive+u(archive+24)+8
        index = u(wave+4)
        check(index < u(records), 'invalid wave index')
        pcm = archive+u(archive+36)+8+u(records+8+index*12)
        check(data[pcm:pcm+4] == b'CWAV', 'expected wave')
        if u(vel+4)&31 != 31:
            raise Unsupported('instrument flags')
        tune = struct.unpack_from('<f', data, vel+20)[0]
        check(u(vel+4) == 0x21f, 'unexpected velocity parameters')
        ref = vel+u(vel+28)
        ads = ref+u(ref+4)
        check(vel <= ref <= len(data)-8 and ref <= ads <= len(data)-5, 'invalid envelope reference')
        envelope = bytes(data[ads:ads+5])
        check(max(envelope) <= 127, 'invalid instrument envelope')
        return pcm, data[vel+8], data[vel+12], data[vel+16], tune, envelope

    # US Rev 1 environment players wait on variables written by the game.
    # Prepare the branches here. The mixer selects them on channel events.
    wind, bird, rain, thunder = 1520, 1521, 1522, 1523
    weather = {wind: 3, rain: 1, thunder: 2}
    # Selector byte: upper nibble is the control, lower nibble the number
    # of choices. The runtime never interprets sequence instructions.
    entries = {1415: 6, 1429: 6, 1449: 4, 1469: 4, 1484: 5}
    alternating = {i: 2 for i in (1262, 1279, 1294, 1311, 1388)}
    voices = {1259: 4, 1264: 3, 1265: 3, 1272: 3, 1291: 4, 1296: 3, 1297: 3, 1326: 3}
    # The US voice table aliases these IDs to the same call sequence.
    # Only 1326 declares a second bank for the accompanying chime.
    voices.update({i: 3 for i in range(1323, 1339) if i != 1327})
    voices[1268] = 2
    timer, ocarina, ranch = 376, 1248, 1437
    presets = {**weather, **entries, **alternating, **voices,
               timer: 3, ocarina: 6, ranch: 2}
    # Record source-side note rejections separately from converter failures.
    # 0x4074fc clears four bank slots. 0x403c7c indexes those slots directly.
    # 0x40e20c rejects null, 0x40d854 rejects program >= instrument count.
    count = u(info+u(info+4))
    check(count <= 4096, 'oversized sound table')
    rejected = bytearray(count)
    # The field conductor calls 22 subroutines also stored as standalone
    # sequences. Order is M0, A0..11, S0..4, X0..3. Pin each call site and
    # check both copies produce identical notes and lengths before sharing.
    field, first_section = 1413, 1498
    call_sites = (0x113, 0x17, *range(0xbb, 0x113, 8), 0x11b,
                  *range(0x179, 0x199, 8), 0x199, 0x1ed, 0x1f5, 0x1fd)
    sections = range(first_section, first_section+len(call_sites))

    if joker:
        # OOT cue numbers and control programs do not identify MM sounds.
        check(count == 2632, 'wrong JokerSound revision')
        field = ranch = None
        timer, ocarina = 631, 2021
        wind, bird, rain, thunder = 2614, 2615, 2616, 2617
        sections = ()
        weather = {wind: 3, rain: 1, thunder: 2}
        entries, alternating, voices = {}, {}, {}
        presets = {**weather, timer: 3, ocarina: 16, 2036: 5,
                   **{i: 5 for i in range(2618, 2631)}}

    def is_instrument(index):
        return index == ocarina or (joker and index == 2036)

    # MM stores multiple sound entry points in a single CSEQ. A track
    # can end at the next allocation header without an explicit END.
    # Use actual archive entry points, not a byte search inside operands.
    entry_points = set()
    if joker:
        for idx in range(count):
            descriptor = record(0, idx)
            details = descriptor+u(descriptor+16)
            if u(descriptor+12) == 0x2203:
                entry_points.add((u(descriptor), u(details+16)))

    def compile_one(index, variant=0):
        rng = random.Random(index*4+variant)
        randomized = False
        sound = record(0, index)
        if u(sound+12) != 0x2203:
            raise Unsupported('stream')
        meta = sound+u(sound+16)
        # Player limits come from the player table. Sound option 2 and
        # sequence option 1 have independent low-byte priorities.
        group = u(sound+4) & 255
        check(group < 10 and u(sound+20) & 7 == 7 and u(meta+12) & 3 == 3,
              'missing sequence priorities')
        check(u(sound+28) & 65535 == 0, 'unsupported sound pan mode or curve')
        limit = u(record(5, group))
        player, channel = data[sound+32], data[meta+20]
        check(0 < limit <= 64 and max(player, channel) <= 127, 'invalid player limits')
        policy = group | (limit << 8) | (player << 16) | (channel << 24)
        # MM's request wrapper dispatches bit 31 to RefreshSound. A looped
        # CWAV with a zero gate in this class is sustained until its source
        # stops refreshing. A one-tick release cuts off the attack entirely.
        source_held = joker and bool(u(sound+20+4*u(sound+20).bit_count()) & 0x80000000)
        # INFO stores a mask of sequence channels allocated for this
        # sound. Shared CSEQ code can try to open a channel outside it.
        # In particular sound 82 owns tracks 0 and 1, never track 2.
        track_mask = u(meta+8)
        check(track_mask & 1 and track_mask <= 0xffff, 'invalid allocated track mask')
        bank_table = meta+u(meta+4)
        bank_count = u(bank_table)
        check(1 <= bank_count <= 4, 'invalid sequence bank table')
        banks = []
        for i in range(bank_count):
            if joker and u(bank_table+4+i*4) == 0xffffffff:
                banks.append(None)  # preserve the vacant slot and subsequent bank indices
                continue
            bank_id = u(bank_table+4+i*4)&0xffffff
            bank_file = file(u(record(2, bank_id)))
            check(data[bank_file:bank_file+4] == b'CBNK', 'invalid bank')
            banks.append(bank_file+u(bank_file+24)+8)
        seq = file(u(sound))
        check(data[seq:seq+4] == b'CSEQ', 'bad sequence')
        base = seq+u(seq+24)+8
        end = base+u(seq+28)-8
        tracks = [(base+u(meta+16), 0)]
        tempos = {0: 120}
        division = 48
        notes = []
        # Indices here precede the final time ordering across tracks.
        predecessors = {}
        tied_until = {}
        automation = []
        loops = []
        # Kokiri Forest uses player variable 7 to select an entry point.
        variables = {7: variant} if index in entries else {}
        if index == field or index in sections:
            # The parent sets variable 33 so each part returns at its bar
            # boundary instead of waiting indefinitely for another command.
            variables[33] = 1
            if index == field:
                site = base+call_sites[variant]
                check(data[site] == 0x8a, 'field call site')
                tracks = [(base+int.from_bytes(data[site+1:site+4], 'big'), 0)]
        if index in alternating:
            variables[31] = variant-1
            variables[14] = -1
        elif index in voices:
            variables[31] = -1
        if joker:
            if 2041 <= index < 2614:
                variables.update({31: -1, 14: -1})
            if index in (2050, 2210, 2218, 2242):
                variables[1] = 1
            if 2618 <= index <= 2630:
                variables[7] = variant
        if is_instrument(index):
            # Pitch and modulation change while the tied note is sounding.
            variables.update({5: 0, 6: 0, 7: variant})
        elif index == timer:
            variables[6] = variant
        elif index == ranch:
            variables[0] = variant
        elif not joker and index == 1268:
            # This breath cue branches on zero versus nonzero random output.
            variables[1] = 1
        pauses = []
        if index == bird:
            species, layer = divmod(variant, 4)
            # Controller 4 opens up to three extra tracks. Resolve just
            # one per record so the mixer can run their clocks separately.
            variables.update({1: 1, 2: species, 3: 0, 4: 3, 5: 0})
        initial_tracks = {}
        ambient = index in weather
        strike = index == thunder and variant == 1
        if ambient:
            # Variable 1 is the start gate. Wind profiles select the bank
            # program and the title supplies a pitch range for each profile.
            variables.update({0: 0, 1: 1, 2: variant, 3: 32 if variant == 1 else 0,
                              4: 0, 5: 0, 10: 0, 11: 0})
            if strike:
                # The US thunder script opens these two tracks when the
                # game clears variable 0. Skip its wait-for-trigger loop.
                pair = bytes.fromhex('88010001168802000114')
                check(data[base:end].tobytes().count(pair) == 1, 'unknown thunder trigger')
                tracks = [(base+0x116, 0), (base+0x114, 0)]
                variables[15] = 127
        last_tick = 0
        master = 127
        budget = 60000
        for track, (pc, tick) in enumerate(tracks):
            track_start = tick
            bank = banks[0]
            changes_for_track = []
            automation.append(changes_for_track)
            tied = False
            held = None
            program, transpose, bend, span, wait = 0, 0, 0, 2, True
            volume, pan = Controller(127), Controller(64)
            expression = 127
            send_a = send_b = 0
            mod_depth, mod_speed, mod_target, mod_range, mod_delay = 0, 16, 0, 1, 0
            portamento, previous, glide_time, sweep = False, 60, 0, 0
            overrides = [None]*5
            calls, repeat, visits = [], [], {}
            condition = True

            def take(n=1):
                nonlocal pc
                check(base <= pc and pc+n <= end, 'bad sequence target')
                pc += n
                return int.from_bytes(data[pc-n:pc], 'big')

            def variable():
                value = 0
                for _ in range(4):
                    v = take()
                    value = value*128 + (v&127)
                    if v < 128:
                        return value
                raise Unsupported('variable')

            def signed(value):
                return (value+32768)%65536-32768

            def operand():
                nonlocal randomized
                if mode == 0xa0:
                    randomized = True
                    lo, hi = signed(take(2)), signed(take(2))
                    return rng.randint(min(lo, hi), max(lo, hi))
                if mode == 0xa1:
                    source = take()
                    if source not in variables:
                        raise Unsupported('live variable')
                    return variables[source]
                return variable() if op <= 0x81 else take(2 if op >= 0xe0 else 1)

            while True:
                budget -= 1
                if budget < 0 or len(tracks) > 32 or len(calls) > 16 or tick > 1000000:
                    raise Unsupported('limit')
                # A secondary track falling through ALLOC_TRACK into
                # a different sound must not schedule its tracks with
                # this sound's bank slots. Keep the conductor and shared
                # jump/call targets (including time-zero setup) intact.
                if (joker and track and tick > track_start and pc < end and
                        data[pc] == 0xfe and not calls and not repeat and
                        pc+3-base != u(meta+16) and (u(sound), pc+3-base) in entry_points):
                    break
                visits[pc] = tick
                op = take()
                execute = True
                if op == 0xa2:
                    execute = condition
                    op = take()
                mode = op if op in (0xa0, 0xa1, 0xa3) else None
                if mode:
                    op = take()
                if op < 128:
                    velocity, duration = take(), max(0, operand())
                    if not execute:
                        continue
                    key = max(0, min(127, op+transpose))
                    finish = tick+max(1, duration)
                    if velocity and (volume.at(tick) or volume.at(finish)):
                        # A declined key still consumes its written time.
                        # Never substitute a bank from another cue.
                        if held is not None:
                            # A tied key change retunes the current voice.
                            # In particular a slide across a key split must
                            # keep the original waveform and root pitch.
                            instrument = held[1]
                        elif bank is None or program >= u(bank+u(bank+12)):
                            rejected[index] |= 1 if bank is None else 2
                            instrument = None
                        else:
                            instrument = sample(bank, program, key, velocity)
                        if instrument is None:
                            if wait:
                                tick += duration
                            continue
                        if tied:
                            if held is not None:
                                predecessors[len(notes)] = held[0]
                                tied_until[held[0]] = tick
                            held = (len(notes), instrument)
                        wave, root, gain, balance, tuning, defaults = instrument
                        curve = bytes(d if o is None else o for d,o in zip(defaults, overrides))
                        # 0x30a140 squares the normalized product of track
                        # volume, expression and master volume. Store square
                        # roots of the other factors so the mixer can ramp in
                        # controller space and square once for each sample.
                        level = math.sqrt(data[sound+8]/127 * velocity/127 * gain/127)
                        level *= master/(127**3)
                        pitch = tuning*2**((key-root+bend*span/128)/12)
                        # A zero gate lets a one-shot play to its natural end.
                        # The CWAV INFO byte following the codec is the loop flag.
                        open_gate = duration == 0 and (source_held or not data[wave+u(wave+24)+9])
                        # The player measures the slide in 1/64 semitones.
                        # Bake the changing sample rate and oscillator phase
                        # into coefficients for the native 48 kHz mixer.
                        slide = sweep + (previous-key)*64 if portamento else sweep
                        slide_ticks = (glide_time*glide_time*abs(slide)) >> 11 if glide_time else duration
                        vibrato = 0 if is_instrument(index) else mod_depth/128
                        shaping = (mod_target, vibrato, mod_speed, mod_range, mod_delay, slide, slide_ticks)
                        previous = key
                        notes.append((tick, finish, wave, pitch,
                                      level*expression*volume.at(tick), stereo_pan(pan.at(tick), balance),
                                      level*expression*volume.at(finish), stereo_pan(pan.at(finish), balance),
                                      max(tick, min(finish, volume.end)),
                                      max(tick, min(finish, pan.end)), open_gate, send_b, curve, send_a, shaping,
                                      track, level, balance, bend*span))
                    # These tracks tie their looped instrument across
                    # repeated controller updates. Do not retrigger its attack.
                    if (ambient or is_instrument(index)) and tied and not strike:
                        check(velocity and volume.at(tick), 'silent weather layer')
                        break
                    if wait:
                        tick += duration
                elif op == 0x80:
                    delay = max(0, operand())
                    if index == bird and mode == 0xa0 and execute:
                        # Each call inserts 90..127 ticks plus variable 3.
                        # Keep one tick in the timeline to order adjacent waits.
                        check(data[pc-6:pc+3] == bytes.fromhex('a080005a007fa18003'),
                              'unknown bird rest')
                        pauses.append(tick)
                        delay = 1
                    if execute:
                        tick += delay
                elif op == 0x81:
                    patch = operand()
                    if execute:
                        program = patch
                elif op == 0x88:
                    channel = take()
                    address = base+take(3)
                    if not execute or not (track_mask & (1 << channel)):
                        continue
                    # The conductor opens its default tracks, then redirects
                    # those same channels before any notes have sounded.
                    if index == bird and channel != layer+1:
                        continue
                    if ((index in entries or index == ranch) and not tick) or (index == bird and not track):
                        if channel in initial_tracks:
                            tracks[initial_tracks[channel]] = (address, tick)
                            continue
                        initial_tracks[channel] = len(tracks)
                    tracks.append((address, tick))
                elif op in (0x89, 0x8a):
                    target = base+take(3)
                    if not execute:
                        continue
                    if op == 0x8a:
                        calls.append(pc)
                    elif target in visits and not repeat:
                        loops.append((visits[target], tick))
                        break
                    pc = target
                elif not execute and op in (0xfc, 0xfd, 0xff):
                    continue
                elif op == 0xfb:
                    if execute:
                        overrides = [None]*5
                elif op == 0xfd and calls:
                    pc = calls.pop()
                elif op == 0xfc and repeat:
                    start, count, when = repeat.pop()
                    if count == 0:
                        loops.append((when, tick))
                        break
                    if count > 1:
                        repeat.append((start, count-1, when))
                        pc = start
                elif op in (0xfd, 0xff):
                    break
                elif op in (0xe0, 0xe1, 0xe3, 0xfe):
                    value = operand()
                    if execute and op == 0xe1 and value:
                        tempos[tick] = value
                    elif execute and op == 0xe0:
                        mod_delay = value
                    elif execute and op == 0xe3:
                        sweep = signed(value)
                elif op == 0xf0:
                    action, dest = take(), take()
                    value = signed(operand())
                    if not execute:
                        continue
                    if action == 0x80:
                        variables[dest] = value
                    elif action == 0x86:
                        randomized = True
                        if index in voices and dest == 0:
                            check(value+1 == voices[index], 'voice range changed')
                            variables[dest] = variant
                        else:
                            variables[dest] = rng.randint(min(0, value), max(0, value))
                    elif dest not in variables:
                        raise Unsupported('live variable')
                    elif 0x90 <= action <= 0x95:
                        a = variables[dest]
                        condition = (a == value, a >= value, a > value, a <= value,
                                     a < value, a != value)[action-0x90]
                    else:
                        a = variables[dest]
                        if action == 0x81:
                            a += value
                        elif action == 0x82:
                            a -= value
                        elif action == 0x83:
                            a *= value
                        elif action == 0x84 and value:
                            a = int(a/value)
                        elif action == 0x87:
                            a &= value
                        elif action == 0x85 and -15 <= value <= 15:
                            a = a << value if value >= 0 else a >> -value
                        else:
                            raise Unsupported('calculation')
                        variables[dest] = signed(a)
                elif 0xb0 <= op <= 0xdf:
                    value = operand()&255
                    duration = take(2) if mode == 0xa3 else 0
                    if not execute:
                        continue
                    if duration and op not in (0xc0, 0xc1, 0xd7, 0xd8, 0xd9):
                        raise Unsupported('timed controller')
                    if op == 0xb0:
                        division = value or division
                    elif op == 0xb6:
                        bank = banks[value] if value < len(banks) else None
                    elif op == 0xc0:
                        pan.set(tick, value, duration)
                    elif op == 0xc1:
                        volume.set(tick, value, duration)
                    elif op == 0xc2:
                        master = min(value, 127)
                    elif op == 0xc3:
                        transpose = (value+128)%256-128
                    elif op == 0xc4:
                        bend = (value+128)%256-128
                    elif op == 0xc5:
                        span = value
                    elif op == 0xc7:
                        wait = bool(value)
                    elif op == 0xc8:
                        tied = bool(value)
                        held = None
                    elif op == 0xc9:
                        previous = max(0, min(127, value+transpose))
                        portamento = True
                    elif op == 0xca:
                        mod_depth = value
                    elif op == 0xcb:
                        mod_speed = value
                    elif op == 0xcc:
                        mod_target = value
                    elif op == 0xcd:
                        mod_range = value
                    elif op == 0xce:
                        portamento = bool(value)
                    elif op == 0xcf:
                        glide_time = value
                    elif op in (0xd0, 0xd1, 0xd2, 0xd3, 0xb1):
                        # Banks store attack/decay/sustain/hold/release. The
                        # sequence encodes release separately from hold.
                        slot = {0xd0: 0, 0xd1: 1, 0xd2: 2, 0xb1: 3, 0xd3: 4}[op]
                        overrides[slot] = value if value <= 127 else None
                    elif op == 0xd5:
                        expression = min(127, value)
                    elif op == 0xd7:
                        # US command table at 0x40e540. D7 updates the
                        # surround axis (+0x78), unused in stereo. D8 is
                        # the distinct low-pass control at 0x40e878.
                        continue
                    elif op == 0xd9:
                        send_a = min(127, value)
                    elif op == 0xda:
                        # Effect bus B carries the title's delay. This control
                        # is track-local and the US sequences use instant sends.
                        send_b = min(127, value)
                    elif op == 0xd4:
                        repeat.append((pc, value, tick))
                    if op in (0xc0, 0xc1, 0xc4, 0xc5, 0xca, 0xcb, 0xcc, 0xcd, 0xd5, 0xd9, 0xda):
                        # Track writes can affect several already sounding
                        # notes. At a shared tick only the final state applies.
                        change = (tick, volume.at(tick)*expression, volume.last*expression, volume.end,
                                  pan.at(tick), pan.last, pan.end, bend*span,
                                  mod_target, mod_depth, mod_speed, mod_range, send_a, send_b)
                        if changes_for_track and changes_for_track[-1][0] == tick:
                            changes_for_track[-1] = change
                        else:
                            changes_for_track.append(change)
                else:
                    raise Unsupported(hex(op))
            last_tick = max(last_tick, tick)
            if track == 0:
                conductor_end = tick
        changes = sorted(tempos)
        offsets, speeds = [0], []
        for j, t in enumerate(changes):
            if j:
                offsets.append(offsets[-1]+(t-changes[j-1])*speeds[-1])
            speeds.append(48000*60/(division*tempos[t]))

        def frame(t):
            i = bisect_right(changes, t)-1
            return round(offsets[i]+(t-changes[i])*speeds[i])

        if not notes:
            # Empty and placeholder entries still own a player for their
            # authored time. Never substitute another bank's instrument.
            entry = base+u(meta+16)
            duration = frame(conductor_end)
            kind = 0
            if joker and data[entry] == 0xff:
                kind = 1
            elif joker and index == 552 and not duration and all(
                    data[base+off:base+off+3] == bytes.fromhex('da19fd')
                    for off in (0x82e, 0x83f, 0x85a)):
                kind = 1  # every allocated track returns after the send
            elif joker and index == 1934 and duration == frame(1) and not data[sound+8]:
                kind = 2
            elif joker and index == 0 and rejected[index] == 1:
                kind = 4
            elif not joker and index in (309,310) and data[entry] == 0xff:
                kind = 1  # immediate end
            elif not joker and index in (1190,1191) and duration == frame(1):
                kind = 2  # one tick of rest
            elif not joker and index == 195 and data[sound+8] == 0:
                kind = 3  # muted dummy
            elif not joker and index == 1185 and bank_count == 1 and rejected[index] == 1:
                # NA_SE_SY_DUMMY_28 addresses absent bank 2. Record that
                # distinction explicitly instead of treating it as audible.
                kind = 4
            if not kind or duration > 0xffffffff:
                raise Unsupported('silent')
            rest = struct.pack('<8sIIII', b'SARREST2', policy, duration, kind, 0)
            return rest, False, duration

        loop, stop = max(loops, key=lambda p:p[1], default=(0, 0))
        if ambient:
            loop = stop = 0
            if not strike:
                check(len(notes) == (3 if index == rain else 2), 'weather track count')
        if is_instrument(index):
            # Joker includes finite percussion alongside looping instruments.
            check(len(notes) == 1 and not stop and
                  (data[notes[0][2]+u(notes[0][2]+24)+9] or
                   (joker and (index == 2036 or variant in (4, 6, 9, 11)))),
                  f'unexpected instrument {index} preset {variant} ({len(notes)} notes)')
        if frame(stop) > 0xffffffff:
            raise Unsupported('length')
        # For finite scores the former loop-start word is unused. Keep
        # the last track's end there, including rests and rejected keys.
        tag = b'SARBIR10' if index == bird else b'SARCUE13'
        boundary = frame(loop if stop else last_tick)
        check(boundary <= 0xffffffff, 'sequence duration overflow')
        curves = bytearray()
        result = bytearray(struct.pack('<8sIIII', tag, policy, len(notes),
                                       boundary, frame(stop)))
        ordered = sorted(range(len(notes)), key=notes.__getitem__)
        slots = {idx: slot for slot, idx in enumerate(ordered, 1)}
        for idx in ordered:
            note = notes[idx]
            previous_slot = slots[predecessors[idx]] if idx in predecessors else 0
            check(previous_slot < slots[idx] <= 60000, 'invalid tied note order')
            (t, finish, pcm, pitch, gain, pan, gain2, pan2, gain_end, pan_end, open_gate,
             send, curve, reverb, shaping, track, scale, balance, initial_bend) = note
            finish = tied_until.get(idx, finish)
            start, end_frame = frame(t), frame(finish)
            if end_frame > 0xffffffff:
                raise Unsupported('length')
            sustain = open_gate or is_instrument(index) or (ambient and not strike)
            duration = 0xffffffff if sustain else max(1, end_frame-start)
            result.extend(struct.pack('<III5fII', start, duration,
                                      pcm, gain, max(-1, min(1, pan)), max(.0625, min(16, pitch)),
                                      gain2, max(-1, min(1, pan2)), frame(gain_end)-start,
                                      frame(pan_end)-start))
            result.extend(struct.pack('<I5sBH', send, curve, reverb, previous_slot))
            target, depth, speed, extent, delay, slide, ticks = shaping
            # US 0x40e574 writes delay in 5 ms steps. 0x40e78c maps
            # each speed unit to 0.390625 cycles per second.
            ramp = max(0, frame(t+ticks)-start) if slide else 0
            initial = 2**max(-4., min(4., slide/(64*12))) if ramp else 1.
            factor = initial**(-1/ramp) if ramp else 1.
            result.extend(struct.pack('<IIfffIdd', target, delay*240, depth, speed*.390625,
                                      extent, ramp, initial, factor))
            first = len(curves)//56
            timeline = automation[track]
            cursor = bisect_right(timeline, t, key=lambda row: row[0])
            while cursor < len(timeline) and timeline[cursor][0] < finish:
                (at, vol, target, vend, pos, desired, pend, bend, kind, strength,
                 speed, extent, room, echo) = timeline[cursor]
                cursor += 1
                when = frame(at)
                if when >= end_frame:
                    break
                ratio = 2**max(-4, min(4, (bend-initial_bend)/(128*12)))
                curves.extend(struct.pack('<III5f', when-start, max(0, frame(vend)-when),
                                          max(0, frame(pend)-when), vol*scale, stereo_pan(pos, balance),
                                          target*scale, stereo_pan(desired, balance), ratio))
                # Update the running oscillator without retriggering its
                # delay, phase, envelope or pitch sweep.
                depth = 0 if is_instrument(index) else strength/128
                curves.extend(struct.pack('<I5f', kind, depth, speed*.390625,
                                          extent, room/127, echo/127))
            result.extend(struct.pack('<II', first, len(curves)//56-first))
        result.extend(curves)
        if index == bird:
            check(len(tracks) == 2 and pauses and frame(1) == 500 and
                  loop < stop and pauses[-1] < stop, 'invalid bird layer')
            for pause in pauses:
                result.extend(struct.pack('<I', frame(pause)))
        return bytes(result), randomized, frame(conductor_end)

    skipped = Counter()
    rests = []
    # Bake the CSAR player and the game's sound parameter bit 23.
    # 0x488334 requests optional field 31, the last packed parameter.
    sources = bytearray()
    for index in range(count):
        at = record(0, index)
        group = u(at+4) & 255
        flags = u(at+20)
        check(group < 10 and flags >> 31, 'missing CSAR source parameters')
        user = u(at+20+4*flags.bit_count())
        check(flags & (1 << 8), 'missing positional sound policy')
        spatial = at+u(at+24+4*(flags & 255).bit_count())
        mask, decay, curve, doppler = struct.unpack_from('<IfBB', data, spatial)
        check(mask <= 31 and 0 <= decay <= 1 and curve in (1, 2) and not doppler,
              'unsupported sound distance parameters')
        sources.extend(struct.pack('<BBBxf', group | ((user >> 16) & 0x80), mask, curve, decay))
    yield b'@audio/sources', bytes(sources)
    selectors = bytearray(count)
    for flag, options in ((0x10, entries), (0x20, alternating), (0x30, voices)):
        for i, n in options.items():
            selectors[i] = flag | n
    if not joker:
        selectors[ranch] = 0x42  # variable 0 selects the intro
    selectors[timer] = 0x53  # variable 6 selects urgency
    selectors[ocarina] = 0x66
    for index in range(count):
        try:
            path = b'@cue/%04x' % index
            if index == bird:
                # The final two tracks of species 17 are empty. Species 12
                # replaces channel 1 twice and never opens channel 4.
                for species in range(18):
                    if joker and species == 3:
                        # No audible layer. Verify before excluding it.
                        for i in range(4):
                            try:
                                compile_one(index, 4*species+i)
                            except Unsupported as error:
                                if str(error) == 'silent':
                                    continue
                                raise
                            raise ValueError('unexpected active bird channel')
                        continue
                    for layer in range({12: 3, 17: 2}.get(species, 4)):
                        variant = 4*species+layer
                        song, _, _ = compile_one(index, variant)
                        yield path+(b'/%d' % variant if variant else b''), song
                continue
            if index == field:
                score = bytearray(b'SARFLD01')
                for part, section in enumerate(sections):
                    embedded, _, length = compile_one(field, part)
                    separate, _, duration = compile_one(section)
                    check(length == duration and length and embedded == separate,
                          'field section mismatch')
                    score.extend(struct.pack('<II', section, length))
                yield path, bytes(score)
                continue
            encoded, randomized, _ = compile_one(index)
            if encoded.startswith(b'SARREST2'):
                rests.append(index)
            yield path, encoded
            if index in presets:
                for variant in range(1, presets[index]):
                    other, _, _ = compile_one(index, variant)
                    yield path+b'/%d' % variant, other
            elif randomized:
                for variant in range(1, 4):
                    # Every sampled branch must convert. Only byte-identical
                    # variations may use the base record.
                    other, _, _ = compile_one(index, variant)
                    if encoded != other:
                        yield path+b'/%d' % variant, other
        except Unsupported as e:
            skipped[str(e)] += 1
    if joker:
        selectors[2036] = 0x65
        selectors[ocarina] = 0x60  # four-bit instrument index
        selectors[2618:2631] = bytes([0x15])*13
    yield b'@audio/selectors', bytes(selectors)
    check(not skipped, f'unconverted audio sequences: {dict(skipped)}')
    yield b'@audio/rejections', bytes(rejected)
    # All six instruments use a single keyboard region. Bake the note
    # ratios once. Live bend remains independent of the written note.
    yield b'@audio/ocarina', struct.pack('<64f', *(2**(n/12) for n in range(64)))
    print('Silent and placeholder sequences:', len(rests) if joker else rests)
    print('Source bank or program declined a note:', [i for i, reason in enumerate(rejected) if reason])
    print('Sequence conversion:', count-sum(skipped.values()), 'of', count, dict(skipped))
