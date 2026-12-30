// SPDX-License-Identifier: GPL-2.0-or-later
// Members of Emitter. Keep the general helpers for dynamic shifts, carry
// arithmetic, writeback, branch loads, and pair/exclusive transfers.
    U flagsAt{},helperAt{},accessAt[2][5]{};
    U trampoline(uintptr_t fn){
        auto at=pos();
        put({0x48,0xb8});word(U(fn));word(U(fn>>32));put({0xff,0xe0});
        return at;
    }
    void common(){
        helperAt=trampoline(reinterpret_cast<uintptr_t>(&invoke));
        // After SUB the caller complements CF to represent ARM no-borrow.
        // Keep SF/ZF via LAHF and fold OF/CF into bits 28 and 29.
        flagsAt=pos();
        put({0x0f,0x90,0xc2, 0x0f,0x92,0xc1, 0x9f, 0x0f,0xb6,0xc4,
             0x25,0xc0,0,0,0, 0xc1,0xe0,24,
             0x0f,0xb6,0xd2, 0xc1,0xe2,28, 0x09,0xd0,
             0x0f,0xb6,0xc9, 0xc1,0xe1,29, 0x09,0xc8, 0x89,0x43,60,0xc3});
    }
    void checkedCall(U at){
        put({0xe8});to(at);
        put({0x85,0xc0,0x0f,0x85});to(leave);
    }
    static unsigned char field(U i){return static_cast<unsigned char>(4*i);}
    void load(U i,U pc){
        if(i==15)imm(pc+8);
        else put({0x8b,0x43,field(i)});
    }
    // Only validated slots arrive here. For normal memory the access is
    // still range checked, including unaligned and cross-bucket values.
    template<unsigned width,bool read,bool sign=false>
    static Status scalar(Context* c,U address,U* value){
        if(c->access){
            if(!c->access(c->opaque,address,*value,width,read))return bad_memory;
        }else{
            auto p=memorySpan(*c,address,width);
            if(!p)return bad_memory;
            if constexpr(read){
                U v=0;
                std::memcpy(&v,p,width);
                *value=v;
            }else{
                if(c->exclusive_width && Wide(address)<Wide(c->exclusive_addr)+c->exclusive_width &&
                   Wide(c->exclusive_addr)<Wide(address)+width)c->exclusive_width=0;
                std::memcpy(p,value,width);
            }
        }
        if constexpr(sign)*value=width==1?U(int8_t(*value)):U(int16_t(*value));
        return ok;
    }
    template<unsigned width,bool read,bool sign=false>
    void access(){
        auto& at=accessAt[read][sign?width+2:width/2];
        if(!at){
            // Place a shared helper stub out of the instruction stream.
            put({0xeb,12});
            at=trampoline(reinterpret_cast<uintptr_t>(&scalar<width,read,sign>));
        }
        checkedCall(at);
    }
    bool transferOp(U a,U pc){
        U d=a>>12&15,n=a>>16&15;
        if(!(a&0x1000000)||(a&0x200000)||d==15)return false;
        bool read=a&0x100000,up=a&0x800000;
        bool regular=a>>26;
        if(regular?(a&0x2000000):(!(a&0x400000)||(!read&&(a&64))))return false;
        U delta=regular?a&4095:((a>>4&240)|(a&15));
        if(!up)delta=-delta;
        // RCX = context, EDX = effective guest address, R8 = register.
        if(n==15){put({0xba});word(pc+8+delta);}
        else{
            put({0x8b,0x53,field(n)});
            if(delta){put({0x81,0xc2});word(delta);}
        }
        put({0x48,0x89,0xd9,0x4c,0x8d,0x43,field(d)});
        if(regular&&!(a&0x400000))read?access<4,true>():access<4,false>();
        else if(!regular&&(a&64)){
            if(a&32)access<2,true,true>();else access<1,true,true>();
        }else if(!regular&&(a&32))read?access<2,true>():access<2,false>();
        else read?access<1,true>():access<1,false>();
        return true;
    }
    bool arithmetic(U a,U pc){
        U d=a>>12&15,n=a>>16&15,m=a&15,op=a>>21&15;
        bool flags=a&0x100000,constant=a&0x2000000;
        if((op>=5&&op<=7)||op==9||op==8||d==15)return false;
        if(flags&&op!=2&&op!=3&&op!=4&&op!=10&&op!=11)return false;
        if(!constant&&((a&16)||(a&0xff0)==96))return false;
        U rhs=std::rotr(a&255,2*((a>>8)&15));
        if(constant)imm(rhs);
        else{
            load(m,pc);
            U kind=a>>5&3,amount=a>>7&31;
            if(kind==1&&!amount)imm(0);
            else if(amount||kind){
                constexpr unsigned char shift[]={0xe0,0xe8,0xf8,0xc8};
                put({0xc1,shift[kind],static_cast<unsigned char>(amount?amount:31)});
            }
        }
        // EAX holds the shifted right operand. Read the left operand before
        // updating a destination that may alias either input.
        if(op==14||op==15)put({0xf7,0xd0});
        if(op!=13&&op!=15){
            bool reverse=op==3;
            bool sub=op==2||op==10||reverse;
            if(sub&&!reverse)put({0x89,0xc2}); // edx = rhs
            if(sub&&!reverse){
                load(n,pc);put({0x29,0xd0});
            }else{
                unsigned char code=sub?0x2b:(op==0||op==14)?0x23:op==1?0x33:op==12?0x0b:0x03;
                if(n==15){put({0xba});word(pc+8);put({code,0xc2});}
                else put({code,0x43,field(n)});
            }
            if(flags&&sub)put({0xf5}); // CMC
        }
        if(op!=10&&op!=11)put({0x89,0x43,field(d)});
        if(flags){put({0xe8});to(flagsAt);}
        return true;
    }
