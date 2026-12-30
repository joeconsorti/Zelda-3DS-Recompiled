// SPDX-License-Identifier: GPL-2.0-or-later
// Included by compiler.cpp. The authenticated compiler image already has
// branch targets, per-slot timing and predication. Keep their offsets fixed.
// Replace complete six-word helper calls with a BL to a shared native routine
// and a B past the old call. On a miss the routine restores its first two
// words and returns to word 2, preserving the original PC and fault behavior.
namespace saria::phone {
namespace {
struct TransferLinker {
    std::vector<U>& code;
    bool flat;
    U slow[6]{}, branches{};
    U here() const { return static_cast<U>(code.size()); }
    void emit(U word) { code.push_back(word); }
    void guard(U word) {
        slow[branches++]=here();
        emit(word);
    }
    void address(U n,int delta) {
        emit((delta<0 ? 0x5100000fu : 0x1100000fu) |
             (U(delta<0 ? -delta : delta)<<10) | (n<<5)); // w15 = rn +/- offset
    }
    // No guest register or NZCV changes until every check succeeds. Require
    // one ordinary RAM page. A null page routes cached GPU buffers, MMIO,
    // unmapped memory and debugger watchpoints through the host bus.
    void resolve(bool read,U width,U bytes) {
        static_assert(offsetof(Context,permissions)==312 && offsetof(Context,read_pages)==272);
        if (flat) {
            // Build-time Android target. RAM is a contiguous host allocation;
            // check the entire span in 64 bits before touching a single byte.
            static_assert(offsetof(Context,ram)==64 && offsetof(Context,base)==72 &&
                          offsetof(Context,size)==76 && offsetof(Context,exclusive_width)==252);
            if (!read) {
                emit(0xb940fe70); // ldr w16,[x19,#252]
                guard(0x35000010); // cbnz w16,slow
            }
            static_assert(base==0x100000);
            emit(0x514401ef); // sub w15,w15,#256,lsl #12
            emit(0xb9404e70); // ldr w16,[x19,#76]
            emit(0x910001f8|(bytes<<10)); // add x24,x15,#bytes
            emit(0xcb180218); // sub x24,x16,x24
            guard(0xb7f80018); // tbnz x24,#63,slow
            // Ordinary scalar and vector transfers can be unaligned in
            // this mapping. Exclusives and doubleword pairs keep their checks.
            emit(0x8b2f42f1); // add x17,x23,w15,uxtw
            return;
        }
        if (width>=2) guard(0x3700000f); // tbnz w15,#0,slow
        if (width==4) guard(0x3708000f);
        emit(0x530c7df0);               // lsr w16,w15,#12
        emit(0xf9409e71);               // ldr x17,[x19,#312]
        guard(0xb4000011);              // cbz x17,slow (reservation)
        emit(0x38704a31);               // ldrb w17,[x17,w16,uxtw]
        guard(read ? 0x36000011 : 0x36080011); // tbz read/write permission
        emit(0xf9408a71);               // ldr x17,[x19,#272]
        emit(0xf8705a31);               // ldr x17,[x17,w16,uxtw #3]
        guard(0xb4000011);
        emit(0x12002df0);               // and w16,w15,#4095
        if (bytes>width) {
            emit(0x11000218|((bytes-1)<<10)); // add w24,w16,#last byte
            guard(0x37600018);                // tbnz w24,#12,slow
        }
        emit(0x8b304231);               // add x17,x17,w16,uxtw
    }
    bool routine(U helper,U a,bool& returns) {
        const U n=a>>16&15, d=a>>12&15;
        const bool read=a&0x100000, wb=a&0x200000, up=a&0x800000, pre=a&0x1000000;
        if (n==15) return false;
        if (helper==load_store) {
            if (!pre || wb || d==15) return false;
            U width,ins;
            if (a>>26) {
                const bool byte=a&0x400000;
                width=byte?1:4;
                ins=byte?0x39000220:0xb9000220;
                if (read) ins|=0x400000;
                if (a&0x2000000) {
                    // Register indexing, including LSL-scaled array accesses.
                    if ((a&0x70) || (a&15)==15) return false;
                    emit((up?0x0b00000f:0x4b00000f)|((a&15)<<16)|((a>>7&31)<<10)|(n<<5));
                } else address(n,up?int(a&4095):-int(a&4095));
            } else {
                if (!(a&0x400000) || (!read && (a&64))) return false; // exclude doublewords
                const int off=int((a>>4&240)|(a&15));
                address(n,up?off:-off);
                width=(a&32)?2:1;
                ins=!read?0x79000220:!(a&64)?0x79400220:width==2?0x79c00220:0x39c00220;
            }
            resolve(read,width,width);
            emit(ins|d);
        } else if (helper==multi) {
            const U mask=a&65535;
            if (!mask || (mask&(1u<<n)) || (!read && (mask&32768))) return false;
            const int bytes=4*std::popcount(mask);
            address(n,up?4*int(pre):4*int(!pre)-bytes);
            resolve(read,4,bytes);
            U offset=0;
            for (U reg=0;reg<16;++reg) {
                if (!(mask&(1u<<reg))) continue;
                // Load PC into the checked indirect branch ABI, never branch
                // to an address obtained directly from guest memory.
                const U dst=reg==15?16:reg;
                emit((read?0xb9400220:0xb9000220)|(offset++<<10)|dst);
            }
            if (wb) emit((up?0x11000000:0x51000000)|(U(bytes)<<10)|(n<<5)|n);
            returns=mask&32768;
            if (returns) emit(0x5280000f); // w15 = branch
        } else if (helper==fp_mem) {
            const U first=2*d+((a>>22)&1), off=4*(a&255);
            const U count=pre&&!wb?1+((a>>8)&1):a&255;
            if (!count || first+count>32) return false;
            address(n,pre?(up?int(off):-int(off)):0);
            if(flat){
                guard(0x3700000f); // VFP memory transfers must be word-aligned
                guard(0x3708000f);
            }
            resolve(read,4,count*4);
            // Raw VFP moves. Transfer four words at a time when possible.
            for (U i=0;i<count;) {
                const U lanes=count-i>=4?4:count-i>=2?2:1;
                const U mem=(lanes==4?0x3d800220:lanes==2?0xfd000220:0xbd000220) |
                            ((i/lanes)<<10);
                const U fp=(lanes==4?0x3c800260:lanes==2?0xfc000260:0xbc000260) |
                           (U(offsetof(Context,fp)+4*(first+i))<<12);
                emit((read?mem:fp)|0x400000); // ldr/ldur
                emit(read?fp:mem);            // stur/str
                i+=lanes;
            }
            if (wb) emit((up?0x11000000:0x51000000)|(off<<10)|(n<<5)|n);
        } else return false;
        emit(0xd65f03c0); // ret
        for (U k=0;k<branches;++k) code[slow[k]]|=(here()-slow[k])<<5;
        emit(0x5280000f|(helper<<5));
        emit(0x52800010|((a&65535)<<5));
        emit(0x910013de); // add x30,x30,#4
        emit(0xd65f03c0);
        return true;
    }
};
} // namespace

U link_transfers(Module& image, bool flat) {
    auto& code=image.words;
    const auto original=code.size();
    U linked=0;
    struct Routine { U start; bool returns; };
    std::unordered_map<U,Routine> routines;
    for (U i=0;i<image.offsets.size();++i) {
        const U offset=image.offsets[i];
        if (offset==~0u) continue;
        U at=offset/4;
        if (at>=original) continue;
        if (code[at]==0xb6f800b9) at+=5; // scheduler poll
        if(flat){
            if(at+7>original || code[at]!=0xd1000739)continue; // sub x25,x25,#1
            ++at;
        }else{
            if(at+8>original || code[at]!=0x910006f7)continue;
            at+=2; // dispatched count and weighted cycles
        }
        if ((code[at]&0xff000010)==0x54000000) ++at; // guest predicate
        if (at+6>original || code[at+5]!=0xd63f0340) continue;
        const U helper=(code[at]>>5)&65535;
        if (helper!=load_store && helper!=multi && helper!=fp_mem) continue;
        const U pc=base+i*4;
        if (code[at]!=(0x5280000f|(helper<<5)) ||
            (code[at+1]&0xffe0001f)!=0x52800010 || (code[at+2]&0xffe0001f)!=0x72a00010 ||
            code[at+3]!=(0x52800011|((pc&65535)<<5)) ||
            code[at+4]!=(0x72a00011|((pc>>16)<<5))) continue;
        const U arg=((code[at+1]>>5)&65535)|((code[at+2]>>5)<<16);
        auto [it,fresh]=routines.try_emplace((helper<<28)|arg,Routine{U(code.size()),false});
        auto& routine=it->second;
        if (fresh && !TransferLinker{code,flat}.routine(helper,arg,routine.returns))
            routine.start=~0u;
        if (routine.start==~0u) continue;
        if (code.size()>=0x2000000) throw std::length_error("ARM64 transfer branch range");
        code[at]=0x94000000|(routine.start-at);
        code[at+1]=routine.returns?0x14000002:0x14000005;
        ++linked;
    }
    return linked;
}
}
