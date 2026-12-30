import re,subprocess,pathlib
p=pathlib.Path('thumb_lift.py')
for _ in range(8):
 r=subprocess.run(['bash','run134'],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
 print('\n'.join(l for l in r.stdout.splitlines() if l.startswith(('constructors','status','ValueError','<stdin>')) )[:300],flush=True)
 m=re.search(r'status=6 pc=\w+ svc=0 target=(\w+)',r.stdout)
 if not m:break
 t=int(m[1],16)
 if not t&1 or not (0x100000<t<0x104000 or 0x302000<t<0x305000):break
 s=p.read_text()
 if hex(t-1) in s:break
 p.write_text(s.replace(']\n    code={}',','+hex(t-1)+']\n    code={}'))
