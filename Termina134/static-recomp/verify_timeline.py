"""Regression checks for the unmodified opening on the pinned USA executable."""
import re

def check_timeline(log, requested):
    def require(ok,why):
        if not ok:raise ValueError(why)
    frames=re.findall(r'^Submission (\d+) pre-presentation, .*uniforms=(\d+)/(\d+).*digest=([a-f0-9]+)$',log,re.M)
    require(len(frames)==requested,'incomplete submission trace')
    for i,(frame,checked,total,digest) in enumerate(frames,1):
        require(int(frame)==i and checked==total, f'noncontiguous or mismatched submission {i}')
    starts=re.findall(r'^Mixer start (\d+) slot=(\d+) group=(\d+) rate=(\S+) gain=(\S+)$',log,re.M)
    expected=[('2019','0','4','1','1'),('2019','1','4','1','1')]
    if requested>=624:
        # Both short sounds must release before the next source is allocated.
        expected.append(('2020','0','4','1','1'))
        counters=re.search(r'^Source refreshes=(\d+) releases=(\d+) missing=(\d+)',log,re.M)
        require(counters and int(counters[2])>=2 and int(counters[3])==0,'voice recycling failed')
    require(starts[:len(expected)]==expected,'opening sound selector, slot, player, rate or gain changed')
    result=re.search(r'^Live mixer starts=(\d+) peak=(\S+)',log,re.M)
    require(result and int(result[1])==len(starts) and 0<float(result[2])<=1,'invalid mixer output')
    require('Checked at the native presentation boundary.' in log,'missing end of run')
    print(f'Timeline passed for {requested} submissions and {len(starts)} mixer starts')
