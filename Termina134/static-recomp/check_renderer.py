# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the original submission walk and direct ARM64 hooks against host Vulkan.

Use a new private work directory. No writes are made to the cartridge or to
the Android app's save directory. The generated files contain game data.
"""
from pathlib import Path
import argparse
import hashlib
import os
import re
import subprocess
import tempfile
from cartridge import application, check
from prepare_renderer import prepare as render_pack
from prepare_assets import prepare as make_pack
from thunks import lift
from thumb_lift import translate

ROOT = Path(__file__).resolve().parent
SAMPLES = [20,23,120,300,550,800,960,965,1100,1350,1565,1600,1800,2000,2200,2400,2600,2800,3000]


def run(args, cwd=ROOT, log=None, **settings):
    env={k:v for k,v in os.environ.items() if not k.startswith(('MM_', 'TRACE_', 'VERIFY_'))
         and k not in ('CPLUS_INCLUDE_PATH','ADVANCE')}
    env.update(settings)
    subprocess.run(args, cwd=cwd, env=env, stdout=log, stderr=subprocess.STDOUT, check=True)


def inputs(image, work, saria):
    title, base, size, data=application(image)
    check(title==0x4000000125500 and base==0x100000 and
          hashlib.sha256(data).hexdigest()=='6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d',
          'unexpected US executable revision')
    text,_=lift(data[:size])
    (work/'text.bin').write_bytes(text)
    (work/'thumb.txt').write_text(''.join(f'{p+1} {q}\n' for p,q in translate.table.items()))
    (work/'initial.bin').write_bytes(data)
    make_pack(image,data,work/'pack')
    render_pack(work/'pack',work,saria)


def check_opening(log, gameplay=False, tunnel=False):
    """Check game-originated requests before the synthetic source sweep."""
    text = log.read_text().split('Source probe', 1)[0]
    events = re.findall(r'^Music (start|stop) frame=\d+ slot=\d+ id=(\d+) ', text, re.M)
    expected = [('start','24'), ('stop','24')]
    if gameplay:
        # The producer now retires the finite opening score through
        # the AOT manager before the chase starts.
        expected += [('start','30'), ('stop','30'), ('start','3')]
    check(events[:len(expected)] == expected, f'unexpected music sequence {events[:len(expected)]}')
    pcm = [(int(frame), max(float(left),float(right))) for frame,left,right in
           re.findall(r'^PCM through (\d+) rms=([^,\s]+),([^\s]+)',text,re.M)]
    for start,end in [(190,350)] + ([(1600,2400),(5300,6000)] if gameplay else []):
        check(any(start<=n<=end and v>1e-5 for n,v in pcm), f'silent output in {start}..{end}')
    check(any(540<=n<=650 and v<1e-6 for n,v in pcm), 'file-select fade did not finish')
    if gameplay:
        cues = [int(k) for k in re.findall(r'^Mixer start (\d+) ',text,re.M)]
        for cue in (625,890,1398,889):
            check(cues.count(cue)>=2, f'missing repeated opening cue {cue}')
    if tunnel:
        check('Read scenes/z2_lost_woods_1_info.zsi ' in text and 11 in cues,
              'tunnel approach missing room request or ladder steps')


def read_route(path, start=6660):
    """Use only the successful control history, starting inside the tunnel."""
    when = start
    steps = []
    for n, line in enumerate(path.read_text().splitlines(), 1):
        fields = line.partition('#')[0].split()
        if not fields:
            continue
        check(len(fields)==4, f'expected duration, x, y, hex buttons on line {n}')
        ticks = int(fields[0])
        x,y = map(float,fields[1:3])
        buttons = int(fields[3],16)
        check(0<ticks<=10000 and abs(x)<=1 and abs(y)<=1 and 0<=buttons<=0xfff,
              f'invalid route input on line {n}')
        steps.append((when,x,y,buttons))
        when += ticks
    check(steps and when<=30000,'empty or overlong test route')
    return steps, when


def append_route(folder, steps):
    with (folder/'pad').open('a') as pad, (folder/'stick').open('a') as stick:
        for n,x,y,buttons in steps:
            print(n, f'{buttons:x}', file=pad)
            print(n, x, y, file=stick)


def check_fall(image):
    """At this checkpoint untextured quads have only flat tint colors."""
    frame=image.read_bytes()
    check(len(frame)==400*480*4,'invalid upper/lower GPU readback')
    rgb={frame[i:i+3] for i in range(0,400*240*4,4)}
    check(len(rgb)>256, f'missing mask detail in the fall ({len(rgb)} colors)')
    return len(rgb)


def check_deku_readbacks(folder):
    """Probe the two camera cuts in the fixed opening.route at native resolution."""
    def image(n):
        data=(folder/f'frame-{n}.bin.rgba').read_bytes()
        check(len(data)==400*480*4, f'bad readback at {n}')
        return data

    # Only the eye regions. Hair, torchlight and the petals elsewhere
    # in the frame would make a whole-screen yellow-pixel test pass.
    for n, boxes in [(9796, [(151,100,195,126),(237,100,265,126)]),
                     (9760, [(154,185,199,213),(200,191,234,214)])]:
        frame=image(n)
        for x0,y0,x1,y1 in boxes:
            gold=0
            for y in range(y0,y1):
                for x in range(x0,x1):
                    p=4*(y*400+x)
                    r,g,b=frame[p:p+3]
                    gold+=r>180 and g>100 and b<80
            check(gold>90, f'missing Deku eye at {n} near ({x0},{y0}), gold={gold}')

    spell=image(8491)
    clipped=sum(spell[i]>=205 and spell[i+2]>=190 and spell[i+1]<110
                for i in range(0,400*240*4,4))
    check(clipped<3000, f'opaque magenta band during spell ({clipped} pixels)')
    # Removing the effect altogether also removes the saturated band.
    # The blurred edges still need a visible violet component.
    violet=0
    for y in range(240):
        for x in range(60):
            for side in (x,399-x):
                p=4*(y*400+side)
                r,g,b=spell[p:p+3]
                violet+=min(r,b)>g+14
    check(violet>50, f'missing mist at the edges of the spell ({violet} pixels)')


def check_transformation(log):
    """Only for the recorded opening controls, before synthetic audio tests."""
    text=log.read_text().split('Source probe',1)[0]
    check('Read scenes/z2_openingdan_0_info.zsi ' in text,'missing shaft room')
    music=re.findall(r'^Music (start|stop) frame=\d+ slot=0 id=(\d+) ',text,re.M)
    expected=[('stop','3'),('start','59'),('stop','59'),('start','4'),('stop','4')]
    expected.extend([('start','59'),('stop','59'),('start','4')])
    chase = ('start','3')
    check(chase in music, 'missing chase score')
    start=music.index(chase)+1
    observed=music[start:start+len(expected)]
    check(observed==expected,f'unexpected music through dream transition {observed}')
    starts=[int(i) for i in re.findall(r'^Mixer start (\d+) ',text,re.M)]
    for cue in (449,1087,1088,1089,1772,1408,1409,1407):
        check(cue in starts,f'missing fall or transformation start {cue}')
    declined=re.search(r'^Archive declined frame=(\d+) id=0 caller=1dc74c result=3$',text,re.M)
    check(declined,'missing SDK response to empty music request')
    final=re.findall(r'^Submission (\d+) ',text,re.M)
    check(final and int(final[-1])>int(declined.group(1))+30,'stopped at the dream transition')


def check_deku_progress(log):
    """Require real room loads and the ordered score handoffs on opening.route."""
    text=log.read_text().split('Source probe',1)[0]
    cursor=0
    for event in ('Read scenes/z2_openingdan_1_info.zsi ',
                  'Read scenes/z2_insidetower_1_info.zsi ',
                  'file=stream/005NA_BGM_CLOCK_TOWER.dspadpcm.bcstm',
                  'Read scenes/z2_insidetower_0_info.zsi ',
                  'file=stream/010NA_BGM_OMENYA.dspadpcm.bcstm',
                  'file=stream/005NA_BGM_CLOCK_TOWER.dspadpcm.bcstm',
                  'Read scenes/z2_clocktower_info.zsi 60768 bytes'):
        pos=text.find(event,cursor)
        check(pos>=0, f'missing or out-of-order Deku route event {event}')
        cursor=pos+len(event)


def check_town_entry(log):
    """Require gameplay submissions after the formatter stop, even if the load succeeded."""
    text=log.read_text().split('Source probe',1)[0]
    room=text.partition('Read scenes/z2_clocktower_0_info.zsi 987964 bytes')[2]
    check(room,'South Clock Town room was never read')
    frames=re.findall(r'^Submission (\d+) ',room,re.M)
    check(frames and int(frames[-1])>=17789,'stopped while loading South Clock Town')


def check_first_exit(folder):
    """Look for the outdoor scene on both sides of the establishing shot."""
    for n in (17939,18119):
        data=(folder/f'frame-{n}.bin.rgba').read_bytes()
        check(len(data)==400*480*4, f'incomplete readback at {n}')
        colors={data[i:i+3] for i in range(0,400*240*4,4)}
        check(len(colors)>1024,f'missing outdoor detail at {n}, {len(colors)} colors')


def check_town_controls(log):
    """Compare game requests to mixer starts during the final five presses."""
    text=log.read_text().split('Source probe',1)[0]
    outside=text.partition('Stick 19127 0 -1')[2]
    check(outside and 'Stick 19180 0 0' in outside,'missing outdoor walk')
    walk=outside.split('Stick 19180 0 0',1)[0]
    check('Mixer start 3 ' in walk,'no concrete footstep during the outdoor walk')
    presses=[int(x) for x in re.findall(r'^Button (\d+) mask=1$',outside,re.M) if int(x)>=19535]
    check(presses==list(range(19535,19715,36)), f'wrong spin controls {presses}')
    for n in presses:
        segment=outside.partition(f'Button {n} mask=1\n')[2].partition(f'Button {n+4} mask=0\n')[0]
        check(segment.count(' id=10001aa ')==1 and segment.count('Mixer start 426 ')==1,
              f'missing or repeated Deku attack start at {n}')


def check_town_music(log):
    text=log.read_text().split('Source probe',1)[0]
    town=text.partition('Read scenes/z2_clocktower_0_info.zsi 987964 bytes')[2]
    # Limit this to the scripted walk. A subsequent scene can legitimately
    # stop or replace the score, as can the isolated tests after gameplay.
    events=[(action,int(frame),slot,cue) for action,frame,slot,cue in
            re.findall(r'^Music (start|stop) frame=(\d+) slot=(\d+) id=(\d+) ',town,re.M)
            if int(frame)<19715 and (slot,cue) in [('3','134'),('0','21')]]
    check([(action,slot,cue) for action,_,slot,cue in events]==
          [('start','3','134'),('stop','3','134'),('start','0','21')],
          f'incorrect first-day dawn and town score sequence: {events}')
    dawn,retired,score=(frame for _,frame,_,_ in events)
    check(570<=retired-dawn<=571 and score==retired,
          f'delayed or premature dawn handoff: {events}')


def check_north_entry(log):
    """Require the fairy detour, outdoor controls and normal fountain entry."""
    text=log.read_text().split('Source probe',1)[0]
    for event in ('Read scenes/z2_alley_0_info.zsi 694492 bytes',
                  'Read scenes/z2_backtown_0_info.zsi 1107324 bytes',
                  'Stick 23865 -0.75 -0.68',
                  'Read scenes/z2_yousei_izumi_0_info.zsi 475508 bytes',
                  'slot=0 id=40 '):
        _,found,text=text.partition(event)
        check(found,f'missing North Clock Town event: {event}')


def check_fountain(log):
    """A capture just before the Great Fairy animation isn't a passing run."""
    text=log.read_text().split('Source probe',1)[0]
    frames=[int(n) for n in re.findall(r'^Submission (\d+) ',text,re.M)]
    check([n for n in frames if 25445<=n<=25472]==list(range(25445,25473)),
          'incomplete submissions across the fountain UI change at 25468')


BOMBERS_FRAMES=(25859,26075,26584,26959,27197,27412,27467,27682,27820,28184,
                28229,28274,28319,28419,29009,29084,29170)


def check_bombers(log, folder):
    """Follow the fixed controller route across the iris and the first catch."""
    text=log.read_text().split('Source probe',1)[0]
    # StepCheck stops before logging the final submission, after capturing it.
    frames=[int(n) for n in re.findall(r'^Submission (\d+) ',text,re.M)]
    check([n for n in frames if 25468<=n<29170]==list(range(25468,29170)),
          'gap or repeated submission between the fountain and first catch')
    for event in ('Music start frame=26526 slot=1 id=36 ',
                  'Music stop frame=27125 slot=0 id=40 ',
                  'Music start frame=27163 slot=0 id=21 ',
                  'Button 27412 mask=0\n','Mixer start 225 ',
                  'Button 27820 mask=1\n','Submission 28251 pre-presentation, views=0 ',
                  'Read scenes/z2_backtown_info.ctxb 262200 bytes',
                  'Stick 28319 -0.83 -0.68\n','Button 28419 mask=1\n','Mixer start 426 ',
                  'Button 28448 mask=1\n','Mixer start 426 ',
                  'Archive cue frame=29037 id=2302 ','Stick 29133 0 1\n',
                  'Vulkan input 29170 '):
        _,found,text=text.partition(event)
        check(found, f'missing or out-of-order Bombers event {event!r}')

    def upper(n):
        data=(folder/f'frame-{n}.bin.rgba').read_bytes()
        check(len(data)==400*480*4,f'incomplete Bombers readback at {n}')
        return data[:400*240*4]

    def pixels(data,x0,y0,x1,y1):
        for y in range(y0,y1):
            for x in range(x0,x1):
                p=4*(y*400+x)
                yield data[p:p+3]

    # A fade or a repeat of the last good frame can still produce valid files.
    ready=upper(27820)
    check(sum(g>115 and g>max(r,b)+40 for r,g,b in pixels(ready,59,195,77,213))>50,
          'missing green Yes cursor at challenge prompt')
    caught=upper(29084)
    # The orange four is surrounded by two lines of white dialogue.
    check(sum(r>140 and r>g+50 and g>b+8 for r,g,b in pixels(caught,207,197,219,212))>23
          and all(sum(min(rgb)>165 for rgb in pixels(caught,68,y,200,y+13))>240
                  for y in (182,199)), 'first catch dialogue or remaining count missing')
    before,after=upper(28319),upper(28419)
    check(sum(abs(a-b)>20 for a,b in zip(before,after))>30000,
          'no visible movement after challenge reload')
    check(len(set(pixels(upper(29170),0,0,400,240)))>1024,
          'missing scene after dismissing catch dialogue')


def check_boot_recovery(work, emitter, runner, gpu):
    """Omit one AOT slot in an isolated build, keeping the guest image intact."""
    text=(work/'text.bin').read_bytes()
    check(text[44:48]==bytes.fromhex('0020a0e3'),'unexpected boot instruction')
    outputs=[]
    for hole in (False,True):
        folder=work/('boot-gap' if hole else 'boot-control')
        folder.mkdir()
        (folder/'test-saves').mkdir()
        for file in ('initial.bin','thumb.txt','pack'):
            (folder/file).symlink_to(work/file)
        if hole:
            source=folder/'text.bin'
            source.write_bytes(text[:44]+b'\xff'*4+text[48:])
            run([emitter,str(len(text))],folder)
            source.write_bytes(text)
        else:
            for file in ('text.bin','arm64.bin','entries.bin'):
                (folder/file).symlink_to(runner.parent/file)
        log=folder/'boot.log'
        with log.open('w') as stream:
            run(['qemu-aarch64',runner],folder,stream,MM_TEST_CLOCK='1',
                ADVANCE='23',MM_SCENE=str(work/'scene.bin'),MM_FRAMES='1,23')
        lines=log.read_text().splitlines()
        events=[l for l in lines if l.startswith('Emergency JIT pc=')]
        check(events==(['Emergency JIT pc=0010002c slots=1 resume=00100030'] if hole else []),
              'unexpected emergency recovery during boot')
        submissions=[l for l in lines if l.startswith('Submission ')]
        check(len(submissions)==23,'incomplete recovery boot')
        captures=[folder/f'frame-{n}.bin' for n in (1,23)]
        with (folder/'gpu.log').open('w') as stream:
            run([gpu,*captures],work,stream)
        frames=[hashlib.sha256(p.read_bytes()).hexdigest() for p in captures]
        pixels=[hashlib.sha256(Path(str(p)+'.rgba').read_bytes()).hexdigest() for p in captures]
        outputs.append((submissions,frames,pixels))
    check(outputs[0]==outputs[1],'recovery changed the boot submissions or frame data')
    print('23 matching boot submissions, one JIT slot in the forced gap, zero in control')


def check_runs(work, tools, saria, tmp, count, menu, gameplay, tunnel=False, steps=(), opening=False, north=False, bombers=False):
    common=['-std=c++20','-O1','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-s']
    host=[os.getenv('HOST_CXX','g++'), *common, '-I'+str(work), '-I'+str(tools/'include'),
          '-I'+str(saria/'src'), '-I'+str(saria/'static-recomp/port/render'), '-I'+str(saria/'static-recomp/port')]
    run(host+['verification/check_winding.cpp','-o',tmp/'check_winding'])
    run([tmp/'check_winding'])
    run(host+['verification/check_ground.cpp','offline/assets.cpp','-o',tmp/'check_ground'])
    run([tmp/'check_ground',work/'scene.bin'])
    for src in ('test_ui_binding.cpp','verification/check_step.cpp','verification/check_view.cpp',
                'verification/check_presentation.cpp',
                'port/tests/scene_effects.cpp'):
        binary=tmp/Path(src).stem
        run(host+[src,'-o',binary])
        run([binary])
    # Exercise forced gaps separately. A normal replay should stay in AOT.
    run(['aarch64-linux-gnu-g++','--sysroot='+str(tools.parent),*common,
         '-DTERMINA_BOOT','-DSARIA_GAME_RECOMP','-DSARIA_ENTRY_COUNT=5','-static',
         'verification/check_emergency.cpp','phone/bridge.S','phone/compiler.cpp',
         'phone/helpers.cpp','-o',tmp/'check_emergency'])
    with (work/'emergency.log').open('w') as log:
        run(['qemu-aarch64',tmp/'check_emergency'],work,log)
    run(host+['verify_gpu.cpp','port/render/device.cpp','port/render/effects.cpp','offline/assets.cpp',
              '-L'+str(tools/'lib/x86_64-linux-gnu'),'-l:libvulkan.so.1','-o',tmp/'gpu'])
    length=(work/'text.bin').stat().st_size
    captures=[i for i in SAMPLES if i<=count]
    if count>=330:
        captures=sorted(set(captures).union(range(280,331)))
    captures=sorted(set(captures+[count]))
    failures=[]
    for name,direct in [('reference',False),('direct',True)]:
        path=work/name
        path.mkdir()
        (path/'test-saves').mkdir()
        for file in ('text.bin','thumb.txt','initial.bin','pack'):
            (path/file).symlink_to(work/file)
        flags=['-DTERMINA_BOOT']+(['-DTERMINA_DIRECT'] if direct else [])
        run(host+flags+['-DTERMINA_OBSERVE','offline/emit.cpp','phone/compiler.cpp','-o',tmp/'emit'])
        run([tmp/'emit',str(length)], path)
        run(['aarch64-linux-gnu-g++','--sysroot='+str(tools.parent),*common,*flags,'-Os','-static',
             '-DTERMINA_NATIVE_SCENE','-DSARIA_GAME_RECOMP',f'-DSARIA_ENTRY_COUNT={length//4}',
             '-I'+str(work),'-I'+str(saria/'src'),'fresh.cpp','phone/bridge.S','phone/helpers.cpp','offline/assets.cpp',
             'port/files.cpp','port/saves.cpp','port/audio.cpp','port/sources.cpp','-o',path/'runner'])
        if direct:
            run(['qemu-aarch64',path/'runner'],path,MM_CHECK_FORMAT='1')
            if north:
                check_boot_recovery(work,tmp/'emit',path/'runner',tmp/'gpu')
            if opening:
                # Separate process. The probe advances the day and mixes
                # an entire fanfare without advancing the game clock.
                with (path/'dawn.log').open('w') as log:
                    run(['qemu-aarch64',path/'runner'],path,log,ADVANCE='23',
                        MM_TEST_CLOCK='1',MM_SCENE=str(work/'scene.bin'),MM_CHECK_DAWN='1')
        def replay(dst,frames,end,**opts):
            # Preserve the rendered evidence for a failed audio or save check.
            try:
                with (dst/'runner.log').open('w') as log:
                    run(['qemu-aarch64',path/'runner'],dst,log,ADVANCE=str(end),MM_TEST_CLOCK='1',
                        MM_SCENE=str(work/'scene.bin'),MM_FRAMES=','.join(map(str,frames)),**opts)
            except subprocess.CalledProcessError:
                failures.append(str(dst/'runner.log'))
            files=[dst/f'frame-{n}.bin' for n in frames]
            with (dst/'vulkan.log').open('w') as log:
                run([tmp/'gpu',*files],work,log)
        replay(path,captures,count)
        if menu or gameplay:
            dst=work/(name+'-menu')
            dst.mkdir()
            for file in ('text.bin','thumb.txt','initial.bin','pack','arm64.bin','entries.bin'):
                (dst/file).symlink_to(path/file)
            (dst/'test-saves').mkdir()
            stop=gameplay if direct and gameplay else 660
            inputs=[(35,8),(115,8),(256,1),(350,1),(450,1),(550,1),(620,1),(750,1)]
            # End repeated dialogue advances before taking control. This
            # separates the transition replay from the rolling stress test.
            steering = direct and tunnel
            inputs.extend((n,1) for n in range(3850,6050 if steering else stop,24))
            (dst/'pad').write_text(''.join(f'{n} {key:x}\n{n+4} 0\n' for n,key in inputs))
            (dst/'touch').write_text('433 80b000a0\n439 0\n505 80b000a0\n511 0\n')
            if steering:
                (dst/'stick').write_text('6382 0.2 -1\n6467 -0.33 -1\n6521 0.1 -1\n6581 0.06 -1\n')
            else:
                (dst/'stick').write_text('6200 0 -1\n7600 0 0\n7850 0 -1\n9900 0 0\n')
            menu_frames=[150,190,250,350,475,660]
            route=[1509,1600,1900,3100,4200,5100,5800,6000,*range(6200,stop,200)]
            if steering:
                route.extend([6050,6382,6467,6521,6581,6642,6660])
                if steps:
                    append_route(dst, steps)
                    if opening:
                        route.extend([6881,7008,7453,7688,7973,8369,8441,*range(8477,8492),
                                      *range(8728,8737),*range(9270,9281),9550,9760,9796,9868,9976,
                                      11875,12904,13048,13953,14078,14193,14357,15596,16136,
                                      17645,17754,17849,17939,18119,18479,19127,19195,19451,19535])
            if direct and north:
                route.extend([21419,23708,24061,24723,25348,25445,25468])
                if bombers:
                    route.extend(BOMBERS_FRAMES)
            frames=sorted(set(menu_frames+[n for n in route if n<=stop]+[stop]))
            replay(dst,frames,stop,MM_TEST_PAD='pad',MM_TEST_NAME='Test',MM_TEST_TOUCH='touch',
                   MM_TEST_STICK='stick',MM_EXPECT_MENU_AUDIO='1',MM_TRACE_MIX='1',
                   MM_CHECK_SCORES='1',MM_EXPECT_POST='1',MM_CHECK_TRANSITION='1',
                   MM_CHECK_BANKS='1')
            check_opening(dst/'runner.log', stop>660, steering)
            if direct and opening:
                check_transformation(dst/'runner.log')
                check_deku_readbacks(dst)
                check_deku_progress(dst/'runner.log')
                if stop>=17789:
                    check_town_entry(dst/'runner.log')
                if stop>=18119:
                    check_first_exit(dst)
                if stop>=19715:
                    check_town_controls(dst/'runner.log')
                    check_town_music(dst/'runner.log')
                if north:
                    check_north_entry(dst/'runner.log')
                    check_fountain(dst/'runner.log')
                    if bombers:
                        check_bombers(dst/'runner.log',dst)
                print('Colors during mask fall:',check_fall(dst/'frame-7453.bin.rgba'))
            check((dst/'test-saves/save0.bin').stat().st_size==79384,'wrong save length')
    if menu or gameplay:
        for n in menu_frames:
            key=f'frame-{n}.bin.rgba'
            lhs=(work/'reference-menu'/key).read_bytes()
            rhs=(work/'direct-menu'/key).read_bytes()
            check(len(lhs)==400*480*4 and lhs==rhs, f'menu mismatch at {n}')
        print(f'{len(menu_frames)} matching menu captures through file creation')
    for n in captures:
        key=f'frame-{n}.bin.rgba'
        lhs=(work/'reference'/key).read_bytes()
        rhs=(work/'direct'/key).read_bytes()
        check(len(lhs)==400*480*4 and lhs==rhs, f'Vulkan output mismatch at {n}')
    print(f'{len(captures)} matching RGBA captures, {count} requested submissions per path')
    check(not failures, 'failed runner checks in '+', '.join(failures))


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image',type=Path)
    parser.add_argument('work',type=Path)
    parser.add_argument('saria',type=Path)
    parser.add_argument('--submissions',type=int,default=330)
    parser.add_argument('--menu',action='store_true')
    parser.add_argument('--gameplay',type=int,default=0,
                        help='continue direct game test to a submission between 6400 and 12200')
    parser.add_argument('--tunnel',action='store_true',
                        help='steer toward the first room exchange instead of testing repeated rolls')
    parser.add_argument('--route',type=Path,help='replay recorded controls after submission 6660')
    parser.add_argument('--town',action='store_true',
                        help='follow the opening controls through South Clock Town walking and spins')
    parser.add_argument('--north',action='store_true',
                        help='extend --town through the Laundry Pool and North Clock Town')
    parser.add_argument('--bombers',action='store_true',
                        help='extend --north through the Great Fairy, balloon and first Bomber catch')
    args=parser.parse_args()
    if args.bombers:
        args.north=True
    if args.north:
        args.town=True
    if args.town:
        check(not args.route,'--town already uses verification/opening.route')
        args.route=ROOT/'verification/opening.route'
    steps=()
    if args.route:
        check(not args.gameplay,'--route determines the replay length')
        steps,args.gameplay=read_route(args.route)
        if args.town:
            check(args.gameplay==17734,'unexpected end of the tower route')
            outside,args.gameplay=read_route(ROOT/'verification/south-town.route',args.gameplay)
            steps.extend(outside)
            if args.north:
                check(args.gameplay==19715,'unexpected end of the South Clock Town route')
                north,args.gameplay=read_route(ROOT/'verification/north-town.route',args.gameplay)
                steps.extend(north)
                if args.gameplay==25445:
                    # Release A as in the original run and cross the first
                    # failed UI submission before reporting this test passed.
                    steps.append((25445,0,0,0))
                    args.gameplay=25472
                if args.bombers:
                    check(args.gameplay==25472,'unexpected end of the fountain route')
                    challenge,args.gameplay=read_route(ROOT/'verification/bombers.route',args.gameplay)
                    check(args.gameplay==BOMBERS_FRAMES[-1],'unexpected end of the Bombers route')
                    steps.extend(challenge)
        args.tunnel=True
    if args.tunnel and not args.gameplay:
        args.gameplay=6660
    check(not args.tunnel or args.gameplay>=6642,'tunnel playback requires at least 6642 submissions')
    check(not args.gameplay or steps or 6400<=args.gameplay<=12200, 'invalid gameplay length')
    check(220<=args.submissions<=3000,'select 220 to 3000 submissions')
    work=args.work.resolve()
    work.mkdir(mode=0o700)
    inputs(args.image.resolve(), work, args.saria.resolve())
    with tempfile.TemporaryDirectory(dir=work) as temp:
        check_runs(work,Path(os.environ['T']).resolve(),args.saria.resolve(),Path(temp),args.submissions,args.menu,args.gameplay,args.tunnel,steps,
                   bool(args.route and args.route.resolve()==ROOT/'verification/opening.route'),args.north,args.bombers)
