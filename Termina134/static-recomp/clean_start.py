from cartridge import application,Path,check,hashlib
import re,sys,subprocess,tempfile,os
root=Path(__file__).resolve().parent
def load(file,title,digest):
    id,base,size,data=application(Path(file))
    check(id==title and base==0x100000 and hashlib.sha256(data).hexdigest()==digest,'unexpected executable revision')
    return data[:size]
oot=load(sys.argv[1],0x4000000033500,'ef210566e1d9d16879a746dfb063fcbad232f0171d860de906531ecc526cc020')
mm=load(sys.argv[2],0x4000000125500,'6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d')
from verify import verify
verify(oot,mm)
rows=['import,oot_pc,identical_at_same_address,unique_32_byte_candidate']
for addr,name in re.findall(r'\{(0x[\da-f]+),\s*(\w+)\}',(root/'port/bindings.hpp').read_text()):
    i=int(addr,16)-0x100000
    sig=oot[i:i+32]
    check(i>=0 and len(sig)==32,'bad address')
    j=mm.find(sig)
    candidate=hex(j+0x100000) if j>=0 and j%4==0 and mm.find(sig,j+1)<0 else ''
    rows.append(f'{name},{addr},{int(mm[i:i+32]==sig)},{candidate}')
check(len(rows)>100,'missing imports')
(root/'bindings.csv').write_text('\n'.join(rows)+'\n')
from thunks import lift
from thumb_lift import translate
from prepare_assets import prepare

def run(args, cwd, extra=None, capture=False, timeout=180):
    env={k:v for k,v in os.environ.items() if not k.startswith(('TRACE_', 'VERIFY_')) and k!='ADVANCE'}
    env.update(extra or {})
    return subprocess.run(args,cwd=cwd,env=env,text=True,stdout=subprocess.PIPE if capture else None,
                          stderr=subprocess.STDOUT if capture else None,timeout=timeout,check=not capture)

with tempfile.TemporaryDirectory(dir='/dev/shm') as d, tempfile.TemporaryDirectory(dir=root) as exe:
    build=Path(d)
    tool=Path(exe)/'emit'
    binary=Path(exe)/'fresh'
    layout_test=Path(exe)/'test_ui_binding'
    run(['g++','-std=c++20','-O1','test_ui_binding.cpp','-o',layout_test],root)
    run([layout_test],root)
    (build/'test-saves').mkdir()
    (build/'save-probe').mkdir()
    mm,_=lift(mm)
    (build/"thumb.txt").write_text("".join(f"{p+1} {q}\n" for p,q in translate.table.items()))
    (build/'text.bin').write_bytes(mm)
    data=application(Path(sys.argv[2]))[3]
    (build/'initial.bin').write_bytes(data)
    print('Preparing isolated pack and host tools',flush=True)
    cross=['aarch64-linux-gnu-g++','--sysroot='+os.environ['T']+'/..','-std=c++20','-O1',
           '-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-s','-static',
           '-DSARIA_GAME_RECOMP','-DTERMINA_BOOT',f'-DSARIA_ENTRY_COUNT={len(mm)//4}',
           'fresh.cpp','phone/bridge.S','phone/helpers.cpp','offline/assets.cpp','port/files.cpp',
           'port/saves.cpp','port/audio.cpp','port/sources.cpp','-o',binary]
    cc=['g++','-std=c++20','-O1','-DTERMINA_BOOT']
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(max_workers=2) as executor:
        host=executor.submit(run,cross,root)
        compiler=executor.submit(run,cc+['-DTERMINA_OBSERVE','-c','phone/compiler.cpp','-o',build/'compiler.o'],root)
        print('Packed',prepare(Path(sys.argv[2]),data,build/'pack'),flush=True)
        host.result()
        compiler.result()
    run(['qemu-aarch64',binary],build,{'VERIFY_SAVES':'save-probe'})
    run(['qemu-aarch64',binary],build,{'VERIFY_AUDIO':'pack'})
    native_count=int(os.environ.get('NATIVE_SUBMISSIONS',220))
    check(220<=native_count<=1600,'native test expects 220 to 1600 submissions')
    for stage,budget in [('APT',1),('FS',1),('DSP',1),('READY',3),('SAVES',10),('VIEWS',1),('NATIVE',native_count)]:
        flag='TRACE_'+stage
        print('Starting',stage,flush=True)
        run(cc+(['-D'+flag] if stage!='NATIVE' else [])+['offline/emit.cpp',build/'compiler.o','-o',tool],root)
        run([tool,str(len(mm))],build)
        extra={flag:'1'} if stage!='NATIVE' else {}
        if budget>1:extra['ADVANCE']=str(budget)
        result=run(['qemu-aarch64',binary],build,extra,True,timeout=360)
        if result.returncode:
            print(result.stdout[-2500:],flush=True)
            raise RuntimeError(f'{stage} failed ({result.returncode})')
        print('\n'.join(s for s in result.stdout.splitlines() if s.startswith(
            ('Submissions=', 'VBlank=', 'status=', 'Checked ', 'Archive comparison', 'Submission 1 ',
             'Submission 23 ', 'Submission 60 ', 'Mixer delay', 'Sound group','Bound ', 'Live mixer', 'Source refreshes', 'Mixer start', 'Audio trace'))),flush=True)
        if stage in ('VIEWS','NATIVE'):
            digest=re.search('Submission 1 .* digest=([0-9a-f]+)',result.stdout).group(1)
            if stage=='VIEWS':reference=digest
            else:
                check(digest==reference,'reference and native submission disagree')
                from verify_timeline import check_timeline
                check_timeline(result.stdout,budget)
                from audit_native import audit
                # Separate scratch instance. Never mix test starts into live totals.
                probes=run(['qemu-aarch64',binary],build,{'ADVANCE':'23','VERIFY_SOURCES':'1'},True)
                if probes.returncode:
                    print(probes.stdout[-1200:],flush=True)
                    raise RuntimeError('Compiled source sweep failed')
                lines=[line for line in probes.stdout.splitlines() if line.startswith(('Source sweep','SOURCE_PROBE ','No early samples','Extended '))]
                print('\n'.join(lines),flush=True)
                measurements=[line.split(' ',1)[1] for line in probes.stdout.splitlines() if line.startswith('SOURCE_RESULT ')]
                check(len(measurements)==2632,'incomplete cue sample table')
                (root/'source_results.csv').write_text(
                    'index,player,held,archive_volume,base_rest_kind,base_start_sample,peak_first_2048\n'
                    +'\n'.join(measurements)+'\n')
                (root/'source_sweep.log').write_text('\n'.join(lines)+'\n')
                audit(result.stdout+'\n'+'\n'.join(lines))
        print(stage,'passed',flush=True)
