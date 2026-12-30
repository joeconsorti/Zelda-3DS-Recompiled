// SPDX-License-Identifier: GPL-2.0-or-later
#include <unordered_map>
#include "native.hpp"
#include <cstddef>
#include <algorithm>
#include <stdexcept>
#include <cstdio>
namespace saria::phone {
// W0..W14 hold A32 registers. NZCV is live between guest instructions.
// Host calls preserve all guest registers. X18 is reserved by Android.
struct Compiler {
    std::span<const U> text;
    Module mod;
    std::vector<U> todo;
    struct Fix { U index,pc; };
    std::vector<Fix> links;
    U pc{},w{};
    bool whole{},selected_service{};
    GameOptions options{};
    struct Rejected {};
    void require(bool ok) {
        if (!ok) {
            if(whole)throw Rejected{};
            char msg[96];
            std::snprintf(msg,sizeof(msg),"Cannot translate %08x at %08x",w,pc);
            throw std::runtime_error(msg);
        }
    }
    U index(U addr) {
        require(!(addr&3) && (addr-base)/4<text.size());
        return (addr-base)/4;
    }
    void queue(U addr) {
        if(whole)return;
        auto& o=mod.offsets[index(addr)];
        if (o==~0u) { o=~1u; todo.push_back(addr); }
    }
    U pos() const {return U(mod.words.size());}
    void emit(U x) {mod.words.push_back(x);}
    void link(U addr) {
        if(whole)index(addr);
        queue(addr);links.push_back({pos(),addr});emit(0x14000000);
    }
    void imm(U d,U v) {
        emit(0x52800000|((v&65535)<<5)|d);
        if (v>>16) emit(0x72a00000|((v>>16)<<5)|d);
    }
    void call(Helper h,U arg,bool dynamic=false) {
        imm(15,h);
        if (!dynamic) imm(16,arg);
        imm(17,pc);
        emit(0xd63f0340); // blr x26
    }
    U read(U i,U tmp) {
        if(i!=15) return i;
        imm(tmp,pc+8);return tmp;
    }
    // VFPv2 scalar arithmetic uses separate multiply and add rounding. S0-S31
    // live in the thread record, never in registers owned by the host ABI.
    bool scalar(U a) {
        if(a&256)return false;
        U d=(a>>12&15)*2+(a>>22&1),n=(a>>16&15)*2+(a>>7&1),m=(a&15)*2+(a>>5&1);
        auto slot=[](U i){return U(((offsetof(Context,fp)/4+i)<<10)|(19<<5));};
        auto load=[&](U i,U reg){emit(0xbd400000|slot(i)|reg);};
        if((a&0xfe00ed0)==0xe000a10) {
            U reg=a>>12&15;
            if(reg==15)return false;
            emit(((a&0x100000)?0xb9400000:0xb9000000)|slot(n)|reg);
            return true;
        }
        if(options.flat_image && (a&0xfbe0e50)==0xeb40a40){
            // VCMP updates FPSCR, leaving integer flags alone until VMRS.
            static_assert(offsetof(Context,fp_flags)==236);
            load(d,0);
            if(!(a&65536))load(m,1);
            emit(0xd53b420f); // mrs x15,nzcv
            emit((a&65536)?0x1e202008:0x1e212000); // fcmp s0,#0.0 or s1
            emit(0xd53b4210); // mrs x16,nzcv
            emit(0xb900ee70); // str w16,[x19,#236]
            emit(0xd51b420f); // msr nzcv,x15
            return true;
        }
        U kind=a&0xfb00e50;
        if(kind==0xeb00a40) {
            U unary=a&0xfbf0ed0;
            if(unary==0xeb00a40||unary==0xeb00ac0||unary==0xeb10a40||unary==0xeb10ac0) {
                load(m,1);
                emit(unary==0xeb00a40?0x1e204020:unary==0xeb00ac0?0x1e20c020:
                     unary==0xeb10a40?0x1e214020:0x1e21c020);
            }else if(options.flat_image && (unary==0xeb80a40 || unary==0xeb80ac0 ||
                     unary==0xebc0ac0 || unary==0xebd0ac0)){
                load(m,0);
                // SCVTF / UCVTF and saturating conversions toward zero.
                emit(unary==0xeb80ac0?0x5e21d800:unary==0xeb80a40?0x7e21d800:
                     unary==0xebd0ac0?0x5ea1b800:0x7ea1b800);
            }else return false;
        }else {
            if(kind!=0xe000a00&&kind!=0xe000a40&&kind!=0xe100a00&&kind!=0xe100a40&&
               kind!=0xe200a00&&kind!=0xe200a40&&kind!=0xe300a00&&kind!=0xe300a40&&kind!=0xe800a00)
                return false;
            load(n,0);load(m,1);
            if(kind==0xe300a00)emit(0x1e212800);
            else if(kind==0xe300a40)emit(0x1e213800);
            else if(kind==0xe800a00)emit(0x1e211800);
            else {
                emit(0x1e210800);
                if(kind&64)emit(0x1e214000);
                if(!(kind&0x200000)) {
                    load(d,1);
                    if(kind&0x100000)emit(0x1e214021);
                    emit(0x1e202820);
                }
            }
        }
        emit(0xbd000000|slot(d));
        return true;
    }
    void literal(U offset,bool byte,U dest){
        U pointer=options.flat_image?23:17;
        if(!options.flat_image)emit(0xf9402271); // ldr x17,[x19,#64]
        if(offset>>12){
            emit(0x91400011|((offset>>12)<<10)|(pointer<<5));
            pointer=17;
        }
        emit((byte?0x39400000:0xb9400000)|(pointer<<5)|((offset&4095)<<(byte?10:8))|dest);
    }
    bool op(U a) {
        U d=a>>12&15,n=a>>16&15,m=a&15,r=a>>8&15;
        bool s=a>>20&1;
        if ((w&0xff70f000)==0xf550f000 || a==0x320f000) return true;
        if (w==0xf57ff01f) {call(fence,w);return true;}
        require(w>>28!=15);
        if (a>>25==5) {
            U dest=pc+8+((a<<8)>>6);
            if (a&0x800000) dest-=0x4000000;
            if (a&0x1000000) {imm(14,pc+4);queue(pc+4);}
            link(dest);
            return false;
        }
        // ARM jump tables, including the unrolled unsigned division routine.
        // ADD{cond} pc,pc,Rm,LSL #2 reads pc+8 and preserves NZCV.
        if(whole && options.armv6k_extensions && (a&0xffffff0)==0x08ff100){
            require(m<15);
            imm(15,pc+8);
            emit(0x0b0009f0|(m<<16)); // add w16,w15,wm,lsl #2
            call(branch,0,true);return false;
        }
        if(whole && (a&0xff0fff0)==0x080f000) {
            require(n<15&&m<15);
            emit(0x0b000010|(m<<16)|(n<<5)); // ADD pc,rn,rm dispatches a relative table
            call(branch,0,true);return false;
        }
        U bx=a&0xffffff0;
        if (bx==0x12fff10||bx==0x12fff30||bx==0x1a0f000) {
            require(m!=15);
            emit(0x2a0003f0|(m<<16)); // mov w16,wm
            if (bx==0x12fff30) {imm(14,pc+4);queue(pc+4);}
            else if (m!=14) {
                for(U gap=4;gap<=16 && pc>=base+gap;gap+=4) {
                    U prev=text[index(pc-gap)];
                    if ((gap==4&&prev==0xe1a0e00f)||prev==0xe28fe000+gap-4) queue(pc+4);
                }
            }
            call(branch,0,true); return false;
        }
        if (!whole && ((w&0xfffffff0)==0x379ff100||(w&0xfffffff0)==0x979ff100)) {
            U count=0;
            for(U gap=4;gap<=32 && pc>=base+gap;gap+=4) {
                U prev=text[index(pc-gap)];
                if ((prev&0xffffff00)==(0xe3500000|(m<<16))) {
                    count=(prev&255)+((w>>28)==9);break;
                }
            }
            require(count!=0);
            for (U i=0;i<count;++i) queue(text[index(pc+8+i*4)]);
        }
        if (a>>24==15) {
            require(!whole || (a&0xffffff)<128 || (options.hook && w!=text[index(pc)]) || selected_service);
            call(service,a&0xffffff);return true;
        }
        if ((a&0xfff0fff)==0xe1d0f70) {
            require(d<15);
            emit(0xb9400000|((offsetof(Context,tls)/4)<<10)|(19<<5)|d);return true;
        }
        if ((a&0xfff0fff)==0xe070fba||(a&0xfff0fff)==0xe070f9a||(a&0xfff0fff)==0xe070f95) {
            emit(0xd5033bbf);return true;
        }
        if(options.armv6k_extensions && ((a&0xff00fff)==0x1b00f9f ||
           (a&0xff00ff0)==0x1a00f90 || (a&0xff00fff)==0x1d00f9f || (a&0xff00ff0)==0x1c00f90)){
            const U pair=s?d:m;
            require(options.flat_image && n<15 && d<15 && pair<15);
            if((a&0x600000)==0x200000)
                require(!(pair&1) && pair<14 && (s || (d!=pair && d!=pair+1 && d!=n)));
            call(swap_ex,a);
            return true;
        }
        if ((a&0xff00fff)==0x1900f9f||(a&0xff00fff)==0x1f00f9f||
            (a&0xff00ff0)==0x1800f90||(a&0xff00ff0)==0x1e00f90) {
            require(n<15&&d<15&&(s||m<15));call(swap_ex,a);return true;
        }
        if (a>>25>=6 && (r==10||r==11)) {
            if(options.flat_image && a==0xef1fa10){
                emit(0xb940ee6f); // ldr w15,[x19,#236]
                emit(0xd51b420f); // msr nzcv,x15
                return true;
            }
            if(options.flat_image && (a&0xf3f0f00)==0xd1f0a00){
                const U displacement=(a&255)*4;
                const U offset=pc-base+8+((a&0x800000)?displacement:-displacement);
                if(offset<=text.size_bytes()-4){
                    literal(offset,false,15);
                    const U first=2*d+((a>>22)&1);
                    emit(0xb900000f|((offsetof(Context,fp)/4+first)<<10)|(19<<5));
                    if(options.flat_literal_count)++*options.flat_literal_count;
                    return true;
                }
            }
            if(a==0xef1fa10 || (a&0xfff0fff)==0xee10a10) {
                call(coprocessor,a);
                if(whole&&a!=0xef1fa10) {
                    emit(0xb940000f|((offsetof(Context,fp_mode)/4)<<10)|(19<<5));
                    emit(0xd51b440f); // msr fpcr,x15
                }
            }
            else if(whole&&scalar(a))return true;
            else if ((a&0xfe00f7f)==0xe000a10||(a&0xfe00ed0)==0xc400a10) call(fp_move,a);
            else if ((a&0xe000e00)==0xc000a00) call(fp_mem,a);
            else if ((a&0xfbe0e50)==0xeb40a40) call(fp_compare,a);
            else {
                switch(a&0xfb00e50) {
                case 0xe000a00:case 0xe000a40:case 0xe100a00:case 0xe100a40:
                case 0xe200a00:case 0xe200a40:case 0xe300a00:case 0xe300a40:case 0xe800a00:
                    call(fp_binary,a);break;
                default:
                    switch(a&0xfbf0ed0) {
                    case 0xeb00a40:case 0xeb00ac0:case 0xeb10a40:case 0xeb10ac0:case 0xeb70ac0:
                    case 0xeb80a40:case 0xeb80ac0:case 0xebc0ac0:case 0xebd0ac0:call(fp_unary,a);break;
                    default:require(false);
                    }
                }
            }
            return true;
        }
        if ((a&0xfff0fff)==0x10f0000||bx==0x128f000) {call(status_reg,a);return true;}
        if(options.armv6k_extensions && (a&0xff00ff0)==0x6200ff0) {
            // QSUB8 leaves ARM NZCV, GE and Q unchanged. Use temporary
            // vector registers so either input may alias the destination.
            require(n<15 && m<15 && d<15);
            emit(0x1e270000|(n<<5)); // fmov s0,wn
            emit(0x1e270001|(m<<5)); // fmov s1,wm
            emit(0x0e212c00);        // sqsub v0.8b,v0.8b,v1.8b
            emit(0x1e260000|d);      // fmov wd,s0
            return true;
        }
        if ((a&0xfe00030)==0x6e00010||(a&0xff00030)==0x6800010||(a&0xff00ff0)==0x6600ff0||
            (a&0xff00090)==0x1000080||(a&0xff0f090)==0x1600080) {
            require(d<15&&m<15);call(dsp,a);return true;
        }
        if ((a&0xfc000f0)==0x90 && !s) {
            require(m<15&&n<15&&r<15&&d<15);
            emit(0x1b000000|(r<<16)|((a&0x200000?d:31)<<10)|(m<<5)|n);return true;
        }
        if ((a&0xfc000f0)==0x90||(a&0xf8000f0)==0x800090) {
            require(m<15&&n<15&&r<15&&d<15);call(mul_long,a);return true;
        }
        U k=a&0xfff0ff0;
        if(k==0x6bf0f30||k==0x6bf0fb0||k==0x6ff0fb0||k==0x16f0f10) {
            require(d<15&&m<15);
            emit((k==0x16f0f10?0x5ac01000:k==0x6bf0f30?0x5ac00800:0x5ac00400)|(m<<5)|d);
            if(k==0x6ff0fb0) emit(0x13003c00|(d<<5)|d);
            return true;
        }
        k=a&0xff003f0;
        if(whole&&n!=15&&(k==0x6a00070||k==0x6b00070||k==0x6e00070||k==0x6f00070)) {
            require(d<15&&m<15);
            if(a&3072){emit(0x13800000|(m<<16)|((a&3072)<<3)|(m<<5)|16);m=16;}
            emit((a&0x400000?0x53000000:0x13000000)|((s?15:7)<<10)|(m<<5)|16);
            emit(0x0b100000|(n<<5)|d);
            return true;
        }
        k=a&0xfff03f0;
        if(k==0x6af0070||k==0x6bf0070||k==0x6ef0070||k==0x6ff0070) {
            require(d<15&&m<15);
            if(a&3072){emit(0x13800000|(m<<16)|((a&3072)<<3)|(m<<5)|d);m=d;}
            emit((a&0x400000?0x53000000:0x13000000)|((s?15:7)<<10)|(m<<5)|d);return true;
        }
        if (a>>25==4) {
            require(n<15 && !(a&0x400000) && (a&65535) && (s||!(a&32768)));
            call(multi,a);return !(a&32768);
        }
        if(a>>26==1||(!(a>>25)&&(a&0x90)==0x90&&(a&0x60))) {
            require((a>>25)!=3||!(a&16));
            require(d!=15||(s&&a>>26==1&&!(a&0x400000)));
            if (whole && options.flat_literal_count && (a&0xf3f0000)==0x51f0000 && d<15) {
                const bool byte=a&0x400000;
                const U offset=pc-base+8+((a&0x800000)?a&4095:-(a&4095));
                if (offset<=text.size_bytes()-(byte?1:4) && (byte || !(offset&3))) {
                    // Resolve PC-relative addresses at build time, but read
                    // the actual RAM value so modified literals stay visible.
                    static_assert(offsetof(Context,ram)==64);
                    literal(offset,byte,d);
                    ++*options.flat_literal_count;
                    return true;
                }
            }
            if(whole&&options.direct_reads && (a>>25)==2 && s && d<15 &&
               (a&0x1000000) && !(a&0x200000)) {
                direct_load(a,n,d);
            }else call(load_store,a);
            return d!=15;
        }
        require(!(a>>26));
        U code=a>>21&15;
        bool test=code>=8&&code<=11;
        require(test?(s&&d==0):d!=15);
        bool arithmetic=(code>=2&&code<=7)||code==10||code==11;
        if ((!arithmetic&&s)||(!(a&0x2000000)&&((a&16)||((a&0xff0)==96)))) {
            require((a&0x2000000)||!(a&16)||(!(a&128)&&r<15));
            call(alu_shift,a);return true;
        }
        U lhs=read(n,15),rhs=m;
        if(a&0x2000000) {imm(16,std::rotr(a&255,2*r));rhs=16;}
        else {
            rhs=read(m,16);
            U amount=a>>7&31,kind=a>>5&3;
            if(kind||amount) {
                if(kind==3) emit(0x13800000|(rhs<<16)|(amount<<10)|(rhs<<5)|16);
                else if(!amount&&kind==1) imm(16,0);
                else if(!kind) emit(0x53000000|((32-amount)<<16)|((31-amount)<<10)|(rhs<<5)|16);
                else emit((kind==1?0x53007c00:0x13007c00)|((amount?amount:31)<<16)|(rhs<<5)|16);
                rhs=16;
            }
        }
        if(code==3||code==7) std::swap(lhs,rhs);
        if(code==13||code==15) lhs=31;
        constexpr U alu[]={0x0a000000,0x4a000000,0x4b000000,0x4b000000,0x0b000000,0x1a000000,
          0x5a000000,0x5a000000,0,0,0x4b000000,0x0b000000,0x2a000000,0x2a000000,0x0a200000,0x2a200000};
        emit(alu[code]|(U(s)<<29)|(rhs<<16)|(lhs<<5)|(test?31:d));return true;
    }
    // Direct ordinary RAM reads for preindexed LDR/LDRB without writeback.
    // Only the 20-bit page index and 12-bit offset come from the title.
    // Unaligned words, special pages and GPU-owned buffers use host access.
    void direct_load(U a,U n,U d) {
        static_assert(offsetof(Context,read_pages)%8==0);
        const bool byte=a&0x400000;
        if(n==15)imm(15,pc+8+((a&0x800000)?(a&4095):-(a&4095)));
        else emit(((a&0x800000)?0x11000000:0x51000000)|((a&4095)<<10)|(n<<5)|15);
        if(!byte) {
            emit(0x3700012f); // tbnz w15,#0,slow
            emit(0x3708010f); // tbnz w15,#1,slow
        }
        emit(0xf9400000|((offsetof(Context,read_pages)/8)<<10)|(19<<5)|17);
        emit(0x530c7df0); // lsr w16,w15,#12
        emit(0xf8705a31); // ldr x17,[x17,w16,uxtw #3]
        emit(0xb4000091); // cbz x17,slow
        emit(0x12002df0); // and w16,w15,#4095
        emit((byte?0x38704a20:0xb8704a20)|d); // ldr[b] wd,[x17,w16,uxtw]
        U end=pos();emit(0x14000000);
        call(load_store,a);
        mod.words[end]|=pos()-end;
    }

    Module game(GameOptions opts) {
        if (text.empty() || text.size()>0x240000)
            throw std::invalid_argument("game image size");
        if(opts.flat_image && (opts.ticks || opts.direct_reads))
            throw std::invalid_argument("flat image requires unit costs and contiguous RAM");
        auto gaps=opts.gaps;
        whole=true;options=opts;
        mod.words.reserve(8*std::min<std::size_t>(text.size(),0x110000));
        mod.offsets.resize(text.size(),~0u);
        std::vector<bool> poll(text.size());
        // Poll at every backward direct target and at most 16 sequential
        // instructions apart. Indirect edges poll in the assembly bridge.
        for(U i=0;i<text.size();++i) {
            U a=text[i];
            if((a&0xe000000)==0xa000000 && a>>28<15) {
                U j=i+2+U(std::int32_t(a<<8)>>8);
                if(j<=i)poll[j]=true;
            }
        }
        auto sites=opts.sites;
        std::vector<U> start(text.size());
        for(U i=0;i<text.size();++i) {
            pc=base+4*i;
            // Neither fallthrough nor direct or indirect branches may run
            // data between executable segments. All such slots stay invalid.
            if (!gaps.empty() && pc==gaps.front().begin) {
                const auto end=gaps.front().end;
                if (end<=pc || (end&3) || end>base+text.size_bytes())
                    throw std::invalid_argument("invalid game segment");
                auto end_index=(end-base)/4;
                std::fill(start.begin()+i,start.begin()+end_index,pos());
                call(reject,0);
                gaps=gaps.subspan(1);
                i=end_index-1;
                continue;
            }
            w=opts.hook?opts.hook(pc,text[i]):text[i];
            selected_service=false;
            if(!sites.empty() && sites.front().pc==pc) {
                w=sites.front().opcode;
                // In addition to synthetic calls, shops suppress two instructions
                // and the orbit camera changes a conditional MOV immediate.
                const bool call=((w>>24)&15)==15 && (w&0xffffff)>=0xfff000;
                selected_service=call;
                if((w>>28)==15 || (!call && w!=0xe320f000 && w!=0x13a08002))
                    throw std::invalid_argument("invalid game service");
                sites=sites.subspan(1);
            }
            start[i]=pos();
            auto mark=links.size();
            try {
                if(i%16==0||poll[i]) {
                    emit(0xb6f800b9); // tbz x25,#63,+20
                    imm(15,trap);imm(16,pc);emit(0xd63f0340);
                }
                // The offline entry computes this count from the unit-cost
                // budget. The scheduled target still needs a separate counter.
                if(!opts.flat_image)emit(0x910006f7); // add x23,x23,#1
                U cost=opts.ticks?opts.ticks(text[i]):1;
                require(cost>0&&cost<=4095);
                emit(0xd1000339|(cost<<10)); // sub x25,x25,#cycles, preserves NZCV
                U cond=w>>28,skip=pos();
                if(cond<14)emit(0x54000000|(cond^1));
                const U binding=opts.native_import?opts.native_import(pc):0;
                if (binding) {
                    require(cond==14 && binding>=0x10000);
                    // A replacement implements the whole function and returns
                    // through the checked LR path, never through its old body.
                    // The offline bridge can copy vec4 rows without spilling
                    // every live register or entering the general dispatcher.
                    static_assert(host_call==19 && uniform_copy==32);
                    static_assert(offsetof(Context,uniform_rows)==328 &&
                                  offsetof(Context,uniform_copies)==336);
                    call(opts.flat_image && binding==opts.uniform_import?uniform_copy:host_call,binding);
                    emit(0x2a0e03f0); // mov w16,w14
                    call(branch,0,true);
                } else if(selected_service && opts.native_site){
                    call(host_call,w&0xffffff);
                } else if(const U site=opts.native_site?opts.native_site(pc,w):0){
                    call(host_call,site);
                } else op(w&0xfffffff);
                if(cond<14)mod.words[skip]|=(pos()-skip)<<5;
                mod.offsets[i]=start[i]*4;
                ++mod.count;
            } catch(const Rejected&) {
                // A literal pool may be adjacent to code. An unexpected fallthrough
                // or direct branch must stop here rather than skipping data.
                links.resize(mark);mod.words.resize(start[i]);
                call(reject,0);
            }
        }
        if(!gaps.empty() || !sites.empty())throw std::invalid_argument("unmatched game service or segment");
        pc=base+U(text.size())*4;
        call(reject,0);
        if(pos()>=0x2000000)throw std::length_error("ARM64 branch range");
        for(auto [i,d]:links)mod.words[i]|=(start[index(d)]-i)&0x3ffffff;
        return std::move(mod);
    }
    Module run(std::span<const U> roots) {
        require(!text.empty()&&text.size()<=0x100000 && !roots.empty());
        mod.offsets.resize(text.size(),~0u);
        for(U entry:roots) queue(entry);
        while(!todo.empty()) {
            pc=todo.back();todo.pop_back();
            while(true) {
                U i=index(pc);
                if(mod.offsets[i]<~1u) {link(pc);break;}
                mod.offsets[i]=pos()*4;++mod.count;
                w=text[i];
                // A finite diagnostic execution budget, preserving NZCV.
                emit(0xb50000b9); // cbnz x25,+20
                imm(15,trap);emit(0x52800010|((pc&65535)<<5));emit(0x72a00010|((pc>>16)<<5));
                emit(0xd63f0340);
                emit(0xd1000739);
                U cond=w>>28, skip=pos();
                if(cond<14) emit(0x54000000|(cond^1));
                bool fall=op(w&0xfffffff);
                if(cond<14) mod.words[skip]|=(pos()-skip)<<5;
                else if(!fall) break;
                pc+=4;
            }
        }
        require(pos()<0x2000000);
        for(auto [i,d]:links) mod.words[i]|=(mod.offsets[index(d)]/4-i)&0x3ffffff;
        return std::move(mod);
    }
};
Module compile(std::span<const U> text,std::span<const U> roots) {
    Compiler c{};c.text=text;return c.run(roots);
}
Module compile_game(std::span<const U> text,GameOptions options) {
    Compiler c{};c.text=text;return c.game(options);
}
std::vector<U> profile(std::span<const U> t) {
    if(t.size()!=3971496/4) throw std::runtime_error("Wrong text size");
    std::vector<U> roots={base,0x43508c,0x4350a8,0x43509c,0x422ce0,0x4350d4,0x43512c,0x447f48,0x41bb70,0x4220c8,0x4220d8,0x4220e4,0x41be2c,0x3ffe10,0x3ffec0,0x40cd9c,0x3ffd8c,0x3ffdd0,0x3fff90,0x41e61c,0x3fd474,0x3fd27c,0x3fd704,0x3fd6e4,0x2a8bdc,0x381434,0x44d958,0x470670,0x401c00,0x415ae4,0x415bb0,0x454064,0x483898,0x4855f8,0x47da78,0x3ffb80,0x3ffadc,0x40cd80,0x3ffab0,0x3ffb7c,0x40987c,0x409840,0x3fc134,0x3fc218,0x3fc0e8,0x409854,0x408728,0x41056c,0x40d4c8,0x416e18,0x41a6bc,0x3f96bc,0x3f9680,0x3fbba8,0x3fe374,0x415b24,0x3fd444,0x418b10,0x415b68,0x3fd420,0x3ffd60,0x4000a0,0x3fffb8,0x434f24,0x44e05c,0x435140,0x4351b8,0x4352f0,0x449238,0x4482f8,0x448308,0x40bd40,0x41089c,0x44841c};
    for(U p=0x4c97b8;p<0x4c99a8;p+=4) roots.push_back(p+t[(p-base)/4]);
    for(U i=1;i<t.size();++i) {
        U w=t[i],pc=base+4*i;
        if((w&0xe000000)!=0xa000000||w>>28==15||pc+8+U(int(w<<8)>>6)!=0x350820)continue;
        for(U j=1;j<=22&&j<=i;++j) {
            U load=t[i-j];
            if((load&0xfffff000)!=0xe59f1000)continue;
            U k=4*(i-j)+8+(load&4095);
            if(!(k&3)&&k/4<t.size()&&!(t[k/4]&3)&&(t[k/4]-base)/4<t.size())roots.push_back(t[k/4]);
            break;
        }
    }
    return roots;
}
}
#include "transfers.inc"
