"""Emit one evidence row per OOT import. A hit is not proof of full equivalence."""
from collections import Counter
from pathlib import Path
import csv,re

def audit(log):
    root=Path(__file__).parent
    def counts(tag):
        return {int(pc,16):int(n) for pc,n in re.findall(r'^'+tag+r' ([0-9a-f]+) (\d+)$',log,re.M)}
    boot=counts('TRACE')
    tests=Counter(counts('PROBE'))
    tests.update(counts('SOURCE_PROBE'))
    bindings={}
    for pc,name in re.findall(r'case (0x[\da-f]+):return (\w+);',(root/'fresh_bindings.hpp').read_text()):
        bindings.setdefault(name,[]).append(int(pc,16))
    bindings['QueueAsset']=[0x1f19b8]
    with (root/'matches.csv').open() as src:
        rows=list(csv.DictReader(src))
    assert len(rows)==149 and len({r['oot'] for r in rows})==149
    # Aliases in the OOT table have separate entry points. A single MM
    # binding by name cannot establish that both caller sets are covered.
    names=Counter(r['name'] for r in rows)
    aliases={key for key,count in names.items() if count>1}
    if aliases.intersection(bindings):
        raise ValueError('Require site-specific evidence for '+str(sorted(aliases.intersection(bindings))))
    notes={
      'QueueAsset':'Request submission call site. Synchronous vtable callbacks only.',
      'Mount':'Pack and shader checks. Startup caller only.',
      'OpenSoundArchive':'Sequence and streaming directory validation plus INFO reader. No streamed playback test.',
      'UpdateSound':'Shared source, listener and mixer updates. Scene transitions unverified.',
      'StartSound':'One-shot source. Three live starts across two cue IDs in opening test.',
      'FindSoundSource':'Lookup by owner and cue ID. MM manager argument checked.',
      'RefreshSound':'Held source. Isolated compiled request probes only unless startup_calls is nonzero.',
      'StopSoundId':'Iterator mapped. Empty and mixer-owner cases distinct from active gameplay.',
      'PresentFrame':'Pre-presentation test sink only. No GPU output.',
      'FinishView':'View boundaries and copied transfer order. Screen pixels untested.',
      'CopyBuffer':'Shared staged copy path and readback.',
      'SetUniforms':'Assembly row copies checked against input and separately against original emission.',
      'ReadPad':'Button edges and ordinary release. Menu routing untested.',
      'ReadTouch':'Contact and release. Menu routing untested.',
      'AppStart':'Guarded startup caller.',
      'AppReady':'Transition to ready only.',
      'MountSaves':'Isolated directory only.',
      'CommitSaves':'Startup commit. Save streams tested directly and separately.',
    }
    seen=Counter()
    for row in rows:
        name=row['name']
        addresses=bindings.get(name,[])
        if addresses:
            row['mm']=' '.join(hex(a) for a in addresses)
            n=sum(boot.get(a,0) for a in addresses)
            m=sum(tests.get(a,0) for a in addresses)
            row.update(startup_calls=n,probe_calls=m,note=notes.get(name,''))
            status='startup and probe' if n and m else 'startup' if n else 'probe only' if m else 'bound unexercised'
        elif name in ('DrawIndexed','DrawUi'):
            row.update(mm='0x156f98' if name=='DrawIndexed' else '0x132380',
                       note='Observer only. Original routine still runs.')
            status='observed only'
        else:
            status='candidate' if row['mm'] else 'unresolved'
        row['status']=status
        seen[status]+=1
    fields=['name','oot','mm','status','startup_calls','probe_calls','note','normalized_words','through_first_return','direct_calls']
    with (root/'audit.csv').open('w') as f:
        out=csv.DictWriter(f,fields,lineterminator='\n')
        out.writeheader();out.writerows(rows)
    print('OOT reference sites:',dict(seen))
    for name,addresses in sorted(bindings.items()):
        if name not in {row['name'] for row in rows}:
            print('MM-specific',name,[(hex(a),boot.get(a,0)) for a in addresses])
