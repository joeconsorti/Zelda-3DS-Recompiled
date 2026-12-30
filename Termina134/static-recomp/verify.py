import struct,csv
from pathlib import Path
def verify(oot,mm):
    def read(b,p):
        return struct.unpack_from('<I',b,p-0x100000)[0]
    def branch_target(data,p,link):
        insn=read(data,p)
        assert insn>>24==(0xeb if link else 0xea)
        displacement=((insn&0xffffff)^0x800000)-0x800000
        return p+8+4*displacement
    # These two wrappers each call the same service accessor, then
    # tail-call separate IPC methods. The compiler chose different TLS
    # registers, so check the actual request words loaded there.
    wrappers={
        'Priority':(16,12,0x1e0080,0x108a10,0x4236e0,0x114ff0),
        'PublishBuffer':(11,6,0x80082,0x12f5c4,0x466384,0x13f2e8)
    }
    verified=set()
    for row in csv.DictReader(open('matches.csv')):
        name=row['name']
        if name in wrappers:
            n,call,command,expected,first,last=wrappers[name]
            a,b=int(row['oot'],16),int(row['mm'],16)
            assert b==expected and int(row['normalized_words'])==n
            for k in range(n):
                if k!=call:
                    assert read(oot,a+4*k)==read(mm,b+4*k)
            for data,p,getter,callee,off in [(oot,a,0x30dd98,first,12),(mm,b,0x154264,last,8)]:
                assert branch_target(data,p+4*call,True)==getter
                assert read(data,getter)==0xe59f0000 and read(data,getter+4)==0xe12fff1e
                assert branch_target(data,p+4*n,False)==callee
                op=read(data,callee+off)
                assert op&0xffff0000==0xe59f0000
                assert read(data,callee+off+8+(op&4095))==command
            assert f'case {hex(b)}:return {name};' in Path('fresh_bindings.hpp').read_text()
            verified.add(name)
            continue
        if name not in ('CreateEvent','WaitEvents','ThreadIdentity','ProcessIdentity','InitEvents'):continue
        a,b=int(row['oot'],16),int(row['mm'],16)
        if name=='InitEvents':
            for data,p,addr in [(oot,a,0x54ab54),(mm,b,0x6b08a4)]:
                assert read(data,p+56)==addr
                op=read(data,p+32)
                assert op>>24==0xeb
                target=p+40+((op&0xffffff)<<2)
                assert read(data,target+4)==0xef000021
                assert read(data,p+52)==0xe8bd8038
        else:
            svc={'CreateEvent':0x17,'WaitEvents':0x25,'ThreadIdentity':0x27,'ProcessIdentity':0x35}[name]
            length=36 if name=='WaitEvents' else 24
            body=oot[a-0x100000:a-0x100000+length]
            assert body==mm[b-0x100000:b-0x100000+length]
            assert body.endswith(bytes.fromhex('1eff2fe1')) and body.count(struct.pack('<I',0xef000000|svc))==1
            assert mm.count(body)==1
        assert f'case {hex(b)}:return {name};' in Path('fresh_bindings.hpp').read_text()
        verified.add(name)
    assert len(verified)==7
    print('Verified function identities:',sorted(verified),flush=True)
