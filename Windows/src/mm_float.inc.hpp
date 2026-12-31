// SPDX-License-Identifier: GPL-2.0-or-later
// Emitter members for the frequent scalar MM animation operations. Decode
// register numbers at compile time. Raw moves must preserve every bit,
// including signaling NaNs, subnormals and signed zero.
    static_assert(offsetof(Context,fp)==108 && offsetof(Context,fp_flags)==236);
    enum MathOp : U { Mul, NegMul, Add, Sub, Div, Mac, Msub, Compare, CompareZero, Operations };
    U mathAt[Operations]{};
    template<MathOp op>
    static void math(Context* p,U indices,U a){
        auto& c=*p;
        U d=indices&31,n=(indices>>5)&31,m=indices>>10;
        if constexpr(op==Compare || op==CompareZero){
            float x=fp_read<float>(c,d),y=op==CompareZero?0.0f:fp_read<float>(c,m);
            c.fp_flags=x<y?0x80000000:x==y?0x60000000:x>y?0x20000000:0x30000000;
        }else{
            // With default-NaN disabled the payload of either NaN may be
            // significant. Preserve the reference helper's operand order.
            if(!(c.fp_mode&(1u<<25))){
                phone_helper(p,fp_binary,a,c.fault_pc);
                return;
            }
            float x=fp_read<float>(c,n),y=fp_read<float>(c,m);
            if constexpr(op==Mul)fp_write(c,d,x*y);
            if constexpr(op==NegMul)fp_write(c,d,-(x*y));
            if constexpr(op==Add)fp_write(c,d,x+y);
            if constexpr(op==Sub)fp_write(c,d,x-y);
            if constexpr(op==Div)fp_write(c,d,x/y);
            if constexpr(op==Mac || op==Msub){
                // The guest rounds and normalizes the product before adding.
                volatile float product=fp_normalize(c,x*y);
                fp_write(c,d,fp_read<float>(c,d)+(op==Msub?-product:product));
            }
        }
    }
    void mathHeader(){
        using Fn=void(*)(Context*,U,U);
        constexpr Fn fn[]={math<Mul>,math<NegMul>,math<Add>,math<Sub>,math<Div>,
                           math<Mac>,math<Msub>,math<Compare>,math<CompareZero>};
        static_assert(std::size(fn)==Operations);
        for(U i=0;i<Operations;++i)mathAt[i]=trampoline(reinterpret_cast<uintptr_t>(fn[i]));
    }
    bool scalarFloat(U kind,U a){
        U d=(a>>12)&15,n=(a>>16)&15;
        U fd=d*2+((a>>22)&1),fn=n*2+((a>>7)&1),fm=(a&15)*2+((a>>5)&1);
        auto fp=[](U r){return U(offsetof(Context,fp)+r*4);};
        auto read=[&](U offset){put({0x8b,0x83});word(offset);};
        auto store=[&](U offset){put({0x89,0x83});word(offset);};
        if(kind==coprocessor && a==0xef1fa10){
            read(offsetof(Context,fp_flags));put({0x89,0x43,60});return true;
        }
        if(kind==fp_move && a>>24!=12 && d!=15){
            if(a&0x100000){read(fp(fn));put({0x89,0x43,field(d)});}
            else{put({0x8b,0x43,field(d)});store(fp(fn));}
            return true;
        }
        if(a&256)return false; // double precision stays on the generic path
        if(kind==fp_unary){
            U k=a&0xfbf0ed0;
            if(k!=0xeb00a40 && k!=0xeb00ac0 && k!=0xeb10a40)return false;
            read(fp(fm));
            if(k==0xeb00ac0){put({0x25});word(0x7fffffff);}
            if(k==0xeb10a40){put({0x35});word(0x80000000);}
            store(fp(fd));return true;
        }
        MathOp op;
        if(kind==fp_compare)op=a&65536?CompareZero:Compare;
        else if(kind==fp_binary){
            switch(a&0xfb00e50){
                case 0xe200a00:op=Mul;break;
                case 0xe200a40:op=NegMul;break;
                case 0xe300a00:op=Add;break;
                case 0xe300a40:op=Sub;break;
                case 0xe800a00:op=Div;break;
                case 0xe000a00:op=Mac;break;
                case 0xe000a40:op=Msub;break;
                default:return false;
            }
        }else return false;
        put({0x48,0x89,0xd9,0xba});word(fd|(fn<<5)|(fm<<10));
        put({0x41,0xb8});word(a);
        put({0xe8});to(mathAt[op]);return true;
    }
