// SPDX-License-Identifier: GPL-2.0-or-later
#include <array>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstdint>
#include "mm3d/prices.h"
using U=std::uint32_t;
#include "../mm_dek_bindings.hpp"

namespace price=MM3D::Prices;
using namespace saria::port;
// Supply only the verified game message archive and the wallet halfword.
struct Store {
    static constexpr U self=0x6b3738,base=0x9800000;
    std::vector<unsigned char> buffer;
    U money=499;
    std::optional<U> Read(U at)const{
        if(at==price::Wallet)return money;
        if(at==self+4)return base;
        if(at==self+8)return base+16;
        if(at==self+12)return buffer.size();
        if(at==self+16)return 20;
        if(at<base || at-base+4>buffer.size())return {};
        U x;std::memcpy(&x,buffer.data()+at-base,4);return x;
    }
    void Write(U at,U x){
        assert(at>=base && at-base+4<=buffer.size());
        std::memcpy(buffer.data()+at-base,&x,4);
    }
};
void messages(const char* file,std::span<const price::MessageEdit> twice,
              std::span<const price::MessageEdit> three){
    std::ifstream f(file,std::ios::binary);
    assert(f);
    Store m;m.buffer.assign(std::istreambuf_iterator<char>(f),{});
    auto orig=m.buffer;
    U count=*m.Read(Store::base+8);
    for(auto edits:{twice,three}){
        U checked=0;
        for(auto& row:edits){
            price::Message(m,Store::self,row.id,edits.data()==twice.data()?2:3);
            for(U i=0;i<count;++i){
                U entry=Store::base+16+20*i;
                if((*m.Read(entry)&65535)!=row.id)continue;
                U off=*m.Read(entry+12);
                if(*m.Read(entry+4)==row.updated && off+row.text.size()<=m.buffer.size() &&
                   !memcmp(m.buffer.data()+off,row.text.data(),row.text.size()))++checked;
                else std::cerr<<"Mismatch "<<std::hex<<row.id<<' ';
                break;
            }
        }
        std::cout<<"Price strings verified "<<checked<<"/"<<edits.size()<<"\n";
        assert(checked==edits.size());
    }
    for(auto& row:twice)price::Message(m,Store::self,row.id,1);
    assert(orig==m.buffer);
}
int main(int argc,char** argv){
    Store m;
    for(U i=0;i<price::Sites.size();++i){
        auto& s=price::Sites[i];const auto& r=retailPrices[i];
        assert(dekBinding(r.pc,r.word)==priceBase+i && !dekBinding(r.pc,r.word^1));
        assert(dekRedirect(priceBase+i)==priceCall(i));
        for(U factor:{1u,2u,3u}){
            std::array<U,16> regs{};
            if(s.kind==price::Kind::Funds){
                U base=s.word>>16&15,dest=s.word>>12&15;
                for(U money:{0u,9u,10u,20u,30u,499u,500u}){
                    regs[base]=price::Wallet-(((s.word>>4)&240)|(s.word&15));
                    m.money=money;
                    price::Execute(m,regs,i,factor);
                    bool cap=factor==3 && money==500 && (s.pc==0x2d7d68 || s.pc==0x2d8038);
                    assert(regs[dest]==(cap?200:money/factor) && money==m.money);
                }
            }else if(s.kind==price::Kind::Fallback){
                price::Execute(m,regs,i,factor);assert(regs[7]==10*factor);
            }else{
                bool prize=s.kind==price::Kind::NetReward;
                regs[0]=prize?90u:U(-200);
                price::Execute(m,regs,i,factor);
                assert(regs[0]==(prize?100-10*factor:s.pc==0x4775cc && factor==3?U(-500):U(-200)*factor));
                assert(regs[15]==price::ChangeRupees);
                regs[0]=50;price::Execute(m,regs,i,factor);assert(regs[0]==50);
            }
        }
    }
    std::cout<<"39 purchase sites, 1x/2x/3x, cap, payout, fallback and credit passed\n";
    if(argc==4){
        messages(argv[1],price::Messages,price::TripleMessages);
        messages(argv[2],price::FrenchMessages,price::FrenchTripleMessages);
        messages(argv[3],price::SpanishMessages,price::SpanishTripleMessages);
    }
}
