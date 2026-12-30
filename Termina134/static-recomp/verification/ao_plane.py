"""Synthetic flat-ground check of lighting.frag's D16 receiver and contact taps.
Not a replay. Units, pitch, camera height and near plane are test inputs.
"""
import numpy as np

def evaluate(scale, angle, near, bits=16, corrected=True, outer=False, shadow=False):
    h = 240*scale
    y = np.arange(h)
    ray = ((2*y+1)/h-1)*np.tan(np.radians(65/2))
    pitch = np.radians(angle)
    z = 50/np.maximum(.00001, np.sin(pitch)+ray*np.cos(pitch))
    levels = 2**bits-1
    depth = np.round((1-near/z)*levels)/levels
    z = near/np.maximum(1-depth, .000001)
    p = np.stack((ray*z, -z),axis=1)
    d = np.roll(p,-1,axis=0)-p
    u = np.roll(p,1,axis=0)-p
    tol = np.maximum(.18,z*.003)
    dy = 2*z*np.tan(np.radians(65/2))/h
    limit = np.maximum(tol,4*dy)
    ok = (abs(d[:,1])<limit)
    up = (abs(u[:,1])<limit)
    n = np.where((abs(d[:,1])<abs(u[:,1]))[:,None],d,-u)
    n = np.where((abs(d[:,1]+u[:,1])<tol)[:,None],d-u,n)
    n = np.where((ok & ~up)[:,None],d,n)
    n = np.where((~ok & up)[:,None],-u,n)
    n[~ok & ~up] = np.stack((dy,np.zeros(h)),axis=1)[~ok & ~up]
    if corrected:
        slope=(d[:,1]*u[:,1]<0) & (abs(d[:,1]+u[:,1])<np.maximum(np.maximum(tol,1.2*z*z/(levels*near)),.35*np.maximum(abs(d[:,1]),abs(u[:,1]))))
        n[slope]=(d-u)[slope]
    n = np.stack((-n[:,1],n[:,0]),axis=1)
    n /= np.linalg.norm(n,axis=1)[:,None]
    n[(n*p).sum(axis=1)>0]*=-1
    if shadow:
        # Fully shadowed receiver. The same floor should have constant
        # incidence at every row, even with ambient occlusion turned off.
        normal=np.array([-np.cos(pitch),np.sin(pitch)])
        along=np.array([np.sin(pitch),np.cos(pitch)])
        light=np.sqrt(2/3)*normal-np.sqrt(1/3)*along
        loss=.18+.21*np.maximum(0,n@light)
        visible=(z>1)&(z<600)&(y>0)&(y<h-1)
        jumps=np.abs(np.diff(loss))[visible[1:] & visible[:-1]]
        return float(jumps.max())
    def smooth(t):
        t=np.clip(t,0,1)
        return t*t*(3-2*t)
    bias=.12
    def horizon(v,x=0):
        d2=(v*v).sum(axis=1)+x*x
        e=((n*v).sum(axis=1)-bias)/np.sqrt(np.maximum(.01,d2))
        return (v[:,1]>=-.12)*np.maximum(0,e-.10)*(1-smooth((d2-9)/112))
    total=horizon(d)+horizon(u)
    if outer:
        # At the center column the flat floor normal has no X component.
        # Include lateral distance in the horizon falloff for oblique taps.
        radius=np.clip(10/dy,2,24)
        def tap(dx,dy_pixels):
            idx=np.clip(y+dy_pixels,0,h-1)
            return horizon(p[idx]-p,dx*dy[idx])
        def ring(x,y):
            a=np.rint(radius*x).astype(int)
            b=np.rint(radius*y).astype(int)
            return np.stack((tap(a,b),tap(-a,-b),tap(-b,a),tap(b,-a)))
        taps=(ring(.35,.15)+ring(.54,-.38)+ring(.9,-.06))/3
        taps[2]=np.maximum(taps[2],.75*horizon(d))
        taps[3]=np.maximum(taps[3],.75*horizon(u))
        total=taps.sum(axis=0)
    ao=np.minimum(.30,(.27 if outer else .2175)*total)*(1-smooth((z-300)/320))
    ao[[0,-1]]=0
    return round(float(100*ao.max()),2), int((ao>.05).sum()), round(z[ao.argmax()]) if ao.max() else None

if __name__=='__main__':
    from itertools import product
    cases=list(product(range(1,7),[5,15,30],[1,5,10]))
    before=[evaluate(*c,corrected=False) for c in cases]
    after=[evaluate(*c) for c in cases]
    print("D16 flat plane, 54 cases, rows darkened >5%",sum(x[1] for x in before),"->",sum(x[1] for x in after))
    assert all(x[1] for x in before)
    assert not any(x[1] for x in after)
    for near in [1,5,10]:
        for corrected in [False,True]:
            results=[evaluate(*c,corrected=corrected,outer=True) for c in cases if c[2]==near]
            if corrected:assert not any(x[1] for x in results)
            print('Outer + inner',near,corrected,sum(x[1] for x in results),max(x[0] for x in results))
    old=[evaluate(*c,corrected=False,shadow=True) for c in cases]
    new=[evaluate(*c,shadow=True) for c in cases]
    print('Shadow jumps >5 percentage points',sum(x>.05 for x in old),'->',sum(x>.05 for x in new))
    print('Largest corrected shadow step',max(new))

    assert all(x>.05 for x in old)
    assert not any(x>.05 for x in new)
