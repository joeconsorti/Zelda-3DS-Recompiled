"""Check actual Windows launcher layout independently of Android TextView geometry."""
from pathlib import Path
import sys, csv

root=Path(sys.argv[1])
buttons=['Start game','Settings','Open save folder','Open textures folder','Save report']
with (root/'button-bounds.csv').open('w',newline='') as report:
    out=csv.writer(report)
    out.writerow(['Title','Size','Control','Windows X','Windows Y','Windows Width','Windows Height'])
    for game in ('oot','mm'):
        seen={}
        for row in csv.reader((root/f'{game}-bounds.csv').open()):
            w,h,key,i,x,y,a,b=map(int,row)
            assert key==-1 and 0<=i<len(buttons)
            assert 0<=x<x+a<=w and 0<=y<y+b<=h, row
            controls=seen.setdefault((w,h),{})
            assert i not in controls
            for l,t,r,d in controls.values():
                assert x+a<=l or y+b<=t or x>=r or y>=d, row
            controls[i]=(x,y,x+a,y+b)
            out.writerow([game,f'{w}x{h}',buttons[i],x,y,a,b])
        assert len(seen)==8 and all(len(v)==len(buttons) for v in seen.values())
        print(game, 'all five native controls visible at all eight sizes')
