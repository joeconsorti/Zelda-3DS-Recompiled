// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Exercise the complete room-record exchange, not a synthetic memcpy.
// 418da4 enters Thumb at 1007d2. It must call the original 1ee210 copy
// constructor and preserve r4-r7, the stack and the two padding bytes.
static bool verifyExchange(Boot& host,const phone::Executable& game,Context c){
    constexpr U start=0x0ff00000, records=start+0xc260, stride=0x64;
    auto* mem=host.ram.at(records-16,2*stride+32);
    if(!mem)return false;
    std::array<unsigned char,2*stride+32> prior{},expected{};
    memcpy(prior.data(),mem,prior.size());
    for(U i=0;i<expected.size();++i)mem[i]=expected[i]=static_cast<unsigned char>(i*71+17);
    bool ok=true;
    for(U j=0;j<2;++j){
        for(U i=0;i<stride;++i)if(i!=10 && i!=11)std::swap(expected[16+i],expected[16+i+stride]);
        c.remaining=20000;c.r[0]=start;c.r[13]=start+0x20000;c.r[14]=0xfffffff0;
        for(U r=4;r<12;++r)c.r[r]=0x99880000+r;
        auto status=game.run(&c,0x418d20);
        if(status!=bad_target || c.missing_target!=0xfffffff0 || c.r[13]!=start+0x20000 ||
           memcmp(expected.data(),mem,expected.size())){
            printf("Room exchange failed status=%u pc=%x target=%x sp=%x\n",status,c.fault_pc,c.missing_target,c.r[13]);
            ok=false;break;
        }
        for(U r=4;r<12;++r)if(c.r[r]!=0x99880000+r)ok=false;
    }
    // Resolve generated ARM entry points through the same relocation table.
    std::ifstream table("thumb.txt");
    std::map<U,U> targets;
    for(U a,b;table>>a>>b;)targets[a&~1u]=b;
    auto call=[&](U entry,U r1,U r2,U r3,U result){
        if(!targets.count(entry))return false;
        Context probe=c;probe.remaining=200000;
        probe.r[0]=records;probe.r[1]=r1;probe.r[2]=r2;probe.r[3]=r3;
        probe.r[13]=start+0x20000;probe.r[14]=0xfffffff0;
        auto status=game.run(&probe,targets.at(entry));
        bool pass=status==bad_target && probe.missing_target==0xfffffff0 &&
                  probe.r[13]==start+0x20000 && probe.r[0]==result;
        if(!pass)printf("Helper %x status=%u pc=%x target=%x r0=%x\n",entry,status,probe.fault_pc,probe.missing_target,probe.r[0]);
        return pass;
    };
    auto* dest=mem+16;
    memcpy(dest,"ab",3);memcpy(dest+32,"cdef",5);
    ok&=call(0x100784,records+32,2,0,records) && !memcmp(dest,"abcd",5);
    memcpy(dest+32,u"ab\u263a",8);
    ok&=call(0x10099c,records+32,4,0,records) && !memcmp(dest,dest+32,8);
    ok&=call(0x1009b8,records+32,4,0,0);
    dest[0]='b';
    ok&=call(0x1009b8,records+32,4,0,1);
    memcpy(dest+32,"%d",3);
    ok&=call(0x100800,12,records+32,42,2) && !memcmp(dest,"42",3);
    if(ok)puts("Bounded concat, wide copy, wide comparisons and decimal formatter verified");
    memcpy(mem,prior.data(),prior.size());
    if(ok)puts("Room exchange verified twice through 418da4, Thumb 1007d2 and callback 1ee210");
    return ok;
}
