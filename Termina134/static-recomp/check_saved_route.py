# SPDX-License-Identifier: GPL-2.0-or-later
"""Replay a recorded trip from a private save copy using a prepared direct runner."""
import argparse
import math
import os
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parent
INSTRUMENT = ROOT/'verification/instrument.route'
SOARING = ROOT/'verification/soaring.route'
SWAMP = ROOT/'verification/swamp.route'
FIELD_LENSES = (1709,1710,1711,1736,1737,1738)
EXIT_LENSES = (1566,1567,1568,1569)
ROAD_SAMPLES = (2575,2576,2581,2632,2672,2703,2770,2810,2823,2824,2825,2845,2880)
SWAMP_CHECKPOINTS = (320, 665, 742, 1297, 1353, 1437, 1527, 1621, 1797, 2466, 2554,
                     2911, 2997, 3269, 3320, 3578, 3633, 3667, 3770, 3858, 3878,
                     3940, 3975, 3986)
TRANSFORMATION = ROOT/'verification/transformation.route'
MASKS = {
    TRANSFORMATION: ('nutsmask', 231, 29),
    ROOT/'verification/goron.route': ('goronmask', 231, 78),
    ROOT/'verification/zora.route': ('zoramask', 231, 125),
    ROOT/'verification/fierce-deity.route': ('mask03', 231, 173),
    ROOT/'verification/giant.route': ('mask23', 190, 173),
}


def mask_frames(mask):
    # Start before the first history draw, and continue into normal play.
    # Giant begins its fullscreen feedback immediately on the X press.
    if mask[0] == 'mask23':
        return range(1440, 1651)
    return range(1459, 1651) if mask[2] == 173 else range(775, 932)


def check_motion(gpu, scene, directory, frames):
    """Replay a contiguous interval twice, then compare with no feedback draws."""
    log = directory/'motion.log'
    files = [(directory/f'frame-{n}.bin').absolute() for n in frames]
    env = dict(os.environ, MM_CHECK_MOTION='1', MM_SAVE_CONTROL='1')
    with log.open('w') as out:
        subprocess.run([gpu.absolute(), *files], cwd=scene.absolute().parent, env=env,
                       stdout=out, stderr=subprocess.STDOUT, check=True)
    return motion_report(log, frames, directory/'motion.csv')


def motion_report(log, frames, destination):
    text = log.read_text()
    digests = re.findall(r'^Verified repeat ([0-9a-f]+)$', text, re.M)
    readings = re.findall(r'^Motion .*frame-(\d+)\.bin history=(\d+) changed=(\d+) significant=(\d+)$',
                          text, re.M)
    if len(digests) != len(frames) or [int(r[0]) for r in readings] != list(frames):
        raise RuntimeError('incomplete history comparison')
    active = [int(r[0]) for r in readings if int(r[1])]
    visible = [int(r[0]) for r in readings if int(r[3])]
    if not visible or active != list(range(active[0], active[-1]+1)):
        raise RuntimeError('missing or interrupted history')
    if active[0] == frames[0] or active[-1] == frames[-1]:
        raise RuntimeError('history extends outside the recorded interval')
    if any(int(s) > int(delta) or int(delta) > 400*240 or (int(delta) and not int(h))
           for _, h, delta, s in readings):
        raise RuntimeError('invalid pixel differences')
    with destination.open('w') as out:
        print('frame,feedback_draws,changed_pixels,pixels_over_threshold,repeat_digest', file=out)
        for row, digest in zip(readings, digests):
            print(*row, digest, sep=',', file=out)
    print(f'Feedback {active[0]}..{active[-1]}, {len(visible)} frames with RGB difference >= 8')
    return active, visible


def controls(route, dest):
    # Reach file zero with Start and A, never open the name editor.
    pad = ['35 8', '39 0', '115 8', '119 0', '256 1', '260 0']
    stick, touch = [], []
    n = 320
    touching = False
    for line, raw in enumerate(route.read_text().splitlines(), 1):
        parts = raw.partition('#')[0].split()
        if not parts:
            continue
        if len(parts) not in (4, 6):
            raise ValueError(f'invalid control count on line {line}')
        ticks, x, y, buttons = int(parts[0]), float(parts[1]), float(parts[2]), int(parts[3], 16)
        if not (0 < ticks <= 10000 and abs(x) <= 1 and abs(y) <= 1 and 0 <= buttons <= 0xfff):
            raise ValueError(f'invalid control value on line {line}')
        pad.append(f'{n} {buttons:x}')
        stick.append(f'{n} {x} {y}')
        if len(parts) == 6:
            tx, ty = map(int, parts[4:])
            if not (0 <= tx < 320 and 0 <= ty < 240):
                raise ValueError(f'invalid touch on line {line}')
            touch.append(f'{n} {0x80000000 | (ty << 16) | tx:x}')
            touching = True
        elif touching:
            touch.append(f'{n} 0')
            touching = False
        n += ticks
    if touching:
        touch.append(f'{n} 0')
    if n == 320:
        raise ValueError('empty route')
    for name, rows in [('pad', pad), ('stick', stick), ('touch', touch)]:
        (dest/name).write_text(''.join(row+'\n' for row in rows))
    return n


def prepare(build, save, route, dest):
    if save.stat().st_size != 79384:
        raise ValueError('expected an MM3D save slot')
    dest.mkdir(mode=0o700)
    for name in ('arm64.bin', 'entries.bin', 'initial.bin', 'text.bin', 'thumb.txt', 'pack'):
        source = (build/name).absolute()
        if not source.is_file():
            raise FileNotFoundError(source)
        (dest/name).symlink_to(source)
    (dest/'test-saves').mkdir(mode=0o700)
    (dest/'test-saves/save0.bin').write_bytes(save.read_bytes())
    return controls(route, dest)


def verify(log, end, mask=None):
    text = log.read_text()
    submitted = [int(n) for n in re.findall(r'^Submission (\d+) ', text, re.M)]
    if submitted != list(range(1, end+1)):
        raise RuntimeError('incomplete or duplicated submission history')
    if any(tag in text for tag in ('Step failed', 'Direct submit ', 'Sprite error ')):
        raise RuntimeError('failed sprite, submission or checkpoint')
    if mask:
        item, x, y = mask
        arena = y == 173
        n = 1385 if arena else 700
        room = 'z2_inisie_bs' if arena else 'z2_clocktower'
        expected = [f'Read scenes/{room}_0_info.zsi ',
                    f'Touch {n} sample={0x80000000 | (y << 16) | x:x}',
                    f'Button {n+14} mask=400', f'Button {n+34} mask=2',
                    f'Button {n+70} mask=400']
        if f'Read actors/zelda2_gi_{item}.gar.lzs ' not in text:
            raise RuntimeError(f'missing {item} model')
        for event in expected:
            _, found, text = text.partition(event)
            if not found:
                raise RuntimeError(f'missing transformation input or room {event}')
        return
    required = ['Read scenes/z2_clocktower_0_info.zsi 987964 bytes', 'slot=0 id=21 ']
    if end >= 1621:
        required.extend(['Touch 732 sample=807100db', 'Archive cue frame=1324 id=1912 ',
                         'Music stop frame=1568 slot=0 id=21 ',
                         'Read scenes/z2_00keikoku_0_info.zsi 1101952 bytes',
                         'Music start frame=1606 slot=0 id=2 '])
    if end >= 2554:
        required.extend(['Music start frame=1833 slot=3 id=26 ',
                         'Music stop frame=2050 slot=3 id=26 ',
                         'Read scenes/z2_24kemonomiti_0_info.zsi 887692 bytes',
                         'Music start frame=2540 slot=3 id=26 '])
    if end >= 3320:
        required.extend(['Music stop frame=3180 slot=3 id=26 ',
                         'Music stop frame=3222 slot=0 id=2 ',
                         'Read scenes/z2_20sichitai_0_info.zsi 713712 bytes',
                         'Music start frame=3260 slot=0 id=12 ',
                         'Read actors/zelda2_lotus.gar.lzs 25348 bytes'])
    if end >= 3975:
        required.extend(['Touch 3600 sample=80dc0064', 'Touch 3605 sample=0',
                         'Read actors/zelda2_gi_mask12.gar.lzs 5116 bytes',
                         'Touch 3633 sample=801d00e7', 'Button 3647 mask=400',
                         'Button 3701 mask=400', 'Submission 3878 ',
                         'Mixer start 434 ', 'Mixer start 435 ', 'Mixer start 436 ',
                         'Mixer start 281 '])
    if end >= 4091:
        for press in (3975, 4004, 4033, 4062):
            required.extend([f'Button {press} mask=1\n', 'Mixer start 426 ',
                             'Mixer start 217 ', f'Button {press+4} mask=0\n'])
    for event in required:
        _, found, text = text.partition(event)
        if not found:
            raise RuntimeError(f'missing saved-game event {event}')


def verify_instrument(log, flight=False):
    """Check both input paths, the original game's song decision and audible voices."""
    text = log.read_text()
    presses = [777, 788, 799, 810, 821, 832, 1133, 1149, 1165, 1181, 1197, 1213]
    keys = [5, 11, 14]*4
    if flight:
        presses, keys = presses[:6], keys[:6]
    starts = re.findall(r'^Instrument start frame=(\d+) playback=0 program=0 note=(\d+) '
                        r'pitch=(\S+) gain=(\S+)', text, re.M)
    if [(int(f), int(n)) for f,n,_,_ in starts] != list(zip(presses, keys)):
        raise RuntimeError('unexpected live key sequence')
    levels = {(int(f), int(live)):float(v) for f,live,v in
              re.findall(r'^Instrument PCM frame=(\d+) live=(\d) rms=(\S+)', text, re.M)}
    # The sixth note sustains until the original sequencer takes over.
    held = {i for j,press in enumerate(presses)
            for i in range(press, press+(16 if j%6 == 5 else 7 if j<6 else 12))}
    if {i for i,live in levels if live} != held:
        raise RuntimeError('instrument release or sustain mismatch')
    for f,n,pitch,gain in starts:
        if not (math.isclose(float(pitch), 2**(int(n)/12), rel_tol=1e-5) and 0<float(gain)<=4):
            raise RuntimeError(f'incorrect pitch or gain at {f}')
        if not any(levels.get((i,1),0)>1e-6 for i in range(int(f),int(f)+6)):
            raise RuntimeError(f'silent live note at {f}')
    for first in ((848,) if flight else (848, 1229)):
        if f'Instrument arrangement frame={first} id=2621 preset=0\n' not in text:
            raise RuntimeError(f'missing Song of Soaring arrangement at {first}')
        reply = {}
        for f,step,note in re.findall(r'^Instrument reply frame=(\d+) step=(\d+) note=(\d+)', text, re.M):
            if first<=int(f)<first+100 and int(step):
                reply.setdefault(int(step),int(note))
        if list(reply.items()) != list(enumerate(keys[:6],1)):
            raise RuntimeError(f'incorrect song playback at {first}: {reply}')
        if not any(levels.get((i,0),0)>1e-6 for i in range(first,first+90)):
            raise RuntimeError(f'silent arrangement at {first}')
    if flight:
        for event in ('Button 1006 mask=80', 'Button 1030 mask=1', 'Button 1070 mask=1',
                      'Music stop frame=1077 slot=0 id=21 ', 'Music start frame=1077 slot=0 id=85 ',
                      'Music stop frame=1282 slot=0 id=85 ', 'Read scenes/z2_20sichitai_0_info.zsi ',
                      'Music start frame=1320 slot=0 id=12 '):
            _, found, text = text.partition(event)
            if not found:
                raise RuntimeError(f'missing flight event {event}')


def verify_flight_captures(folder, frames):
    for n in frames:
        with (folder/f'frame-{n}.bin').open('rb') as capture:
            header = capture.read(12)
        expected = 0x3c000000 if 1090 <= n < 1240 else 0
        if header[:8] != b'MMFRAME2' or (int.from_bytes(header[8:12], 'little') & 0xffffff00) != expected:
            raise RuntimeError(f'unexpected upper-screen clear at {n}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('runner', type=Path, help='direct ARM64 runner beside its prepared inputs')
    parser.add_argument('scene', type=Path, help='matching scene.bin')
    parser.add_argument('save', type=Path, help='completed save0.bin')
    parser.add_argument('dest', type=Path, help='new private directory for this run')
    parser.add_argument('--route', type=Path, default=SWAMP)
    parser.add_argument('--camera-check',action='store_true',
                        help='sample the field jump or the Goron camera handoff')
    parser.add_argument('--road-check',action='store_true',
                        help='capture the approach to the painted posts through the swamp entrance')
    parser.add_argument('--route-check',action='store_true',
                        help='capture the complete swamp walk including field and road lens samples')
    parser.add_argument('--check-uploads',action='store_true',
                        help='compare referenced UI textures before and after queued uploads at checkpoints')
    parser.add_argument('--fov', type=int, choices=range(45,71), metavar='45..70', help='gameplay lens in degrees (native 45)')
    parser.add_argument('--clock', type=int, choices=range(50,101,5), metavar='50..100', default=100, help='clock size in 5 percent steps')
    parser.add_argument('--dialogue', type=int, choices=range(50,101), metavar='50..100', default=100, help='dialogue size in percent')
    parser.add_argument('--motion-gpu', type=Path, help='verify_gpu executable for a mask route. Use scene.bin beside the shader folders')
    args = parser.parse_args()
    mask = MASKS.get(args.route.resolve())
    if args.route_check and (args.camera_check or args.road_check or args.route.resolve()!=SWAMP):
        parser.error('--route-check requires the complete swamp route')
    if args.road_check and (args.camera_check or args.route.resolve()!=SWAMP):
        parser.error('--road-check requires the regular swamp route')
    if args.camera_check and (args.motion_gpu or args.route.resolve() not in (SWAMP,ROOT/'verification/goron.route')):
        parser.error('--camera-check requires the swamp or Goron route and excludes --motion-gpu')
    if args.motion_gpu and not mask:
        parser.error('--motion-gpu requires a mask route')
    runner = args.runner.absolute()
    original = args.save.read_bytes()
    end = prepare(runner.parent, args.save, args.route, args.dest)
    frames = sorted({*SWAMP_CHECKPOINTS, end})
    instrument = args.route.resolve() == INSTRUMENT
    flight = args.route.resolve() == SOARING
    if instrument:
        frames = [665, 742, 805, 838, 884, 949, 1006, 1074, 1177, 1290, 1387, end]
    if flight:
        frames = [838, 949, 1006, 1030, 1070, *range(1090, 1241, 10), 1330, 1370,
                  1400, 1420, 1440, *range(1445, 1466), 1480, end]
    if mask:
        # A sparse replay blends the wrong previous frames during the close-up.
        frames = list(mask_frames(mask))
    if args.camera_check:
        # Sparse captures compare the game's projection matrices only.
        # Use the ordinary full mask route for motion-history readbacks.
        if mask:
            frames = [665,775,815,847,905,931]
        else:
            end = 1797
            frames = sorted({*SWAMP_CHECKPOINTS,*EXIT_LENSES,*FIELD_LENSES})
    if args.route_check:
        frames = sorted({*frames,*EXIT_LENSES,*FIELD_LENSES,*ROAD_SAMPLES})
    if args.road_check:
        end = 3320
        frames = sorted({*SWAMP_CHECKPOINTS,*ROAD_SAMPLES})
    env = {k:v for k,v in os.environ.items()
           if not k.startswith(('MM_', 'TRACE_', 'VERIFY_')) or k == 'MM_IMAGE'}
    env.update(ADVANCE=str(end), MM_TEST_PAD='pad', MM_TEST_TOUCH='touch', MM_TEST_STICK='stick',
               MM_TEST_CLOCK='1', MM_TRACE_MIX='1', MM_SCENE=str(args.scene.absolute()),
               MM_FRAMES=','.join(str(n) for n in frames if n <= end))
    if args.check_uploads:
        env['MM_CHECK_UPLOADS']='1'
    if mask and mask[2] == 173:
        env['MM_TEST_TWINMOLD'] = '1'
    if args.fov is not None:
        env['MM_FOV'] = str(args.fov)
    if (args.clock,args.dialogue) != (100,100):
        env['MM_HUD'] = f'{args.clock} {args.dialogue}'
    log = args.dest/'runner.log'
    with log.open('w') as out:
        subprocess.run(['qemu-aarch64', runner], cwd=args.dest, env=env,
                       stdout=out, stderr=subprocess.STDOUT, check=True)
    if original != args.save.read_bytes():
        raise RuntimeError('source save changed during test')
    verify(log, end, mask)
    if args.fov is not None:
        counts = re.search(rf'^Camera fov={args.fov} loads=(\d+) adjusted=(\d+)$', log.read_text(), re.M)
        if not counts or int(counts[2]) > int(counts[1]):
            raise RuntimeError('missing or invalid lens counters')
        if end >= 665 and (int(counts[2]) > 0) != (args.fov != 45):
            raise RuntimeError('unexpected gameplay camera activity')
    if (args.clock,args.dialogue) != (100,100):
        hud = re.search(rf'^HUD clock={args.clock} draws=(\d+) dialogue={args.dialogue} draws=(\d+) balanced=1$',
                        log.read_text(), re.M)
        if not hud:
            raise RuntimeError('missing or unbalanced HUD draw scopes')
        if args.clock != 100 and end >= 665 and not int(hud[1]):
            raise RuntimeError('no clock draw was scaled')
        if args.dialogue != 100 and args.route.resolve()==SWAMP and not int(hud[2]):
            raise RuntimeError('no guard dialogue was scaled')
    if instrument or flight:
        verify_instrument(log, flight)
    if flight:
        verify_flight_captures(args.dest, frames)
    for n in frames:
        if n <= end and (args.dest/f'frame-{n}.bin').stat().st_size <= 20:
            raise RuntimeError(f'empty frame at {n}')
    if args.motion_gpu:
        check_motion(args.motion_gpu, args.scene, args.dest, frames)
    if (args.camera_check or args.route_check) and not mask:
        from check_presentation import check_field
        check_field(args.dest, EXIT_LENSES, args.fov or 45, tolerance=1)
        check_field(args.dest, FIELD_LENSES, args.fov or 45)
    print(f'Passed through {end} submissions, source save unchanged')


if __name__ == '__main__':
    main()
