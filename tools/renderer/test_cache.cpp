// SPDX-License-Identifier: GPL-2.0-or-later
#include "cache.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <openssl/sha.h>
using namespace zelda::renderer;
int main(int argc,char** argv){
    if(argc!=3)return 2;
    std::ifstream in(argv[1],std::ios::binary);
    std::vector<std::uint8_t> data{std::istreambuf_iterator<char>(in),{}};
    assert(data.size()>1024);
    auto hash=[](Bytes src,Digest& result){return SHA256(src.data(),src.size(),result.data())!=nullptr;};
    Digest pin;
    std::ifstream pins(argv[2]);
    std::string hex;pins>>hex;assert(hex.size()==64);
    for(int i=0;i<32;i++)pin[i]=std::stoi(hex.substr(i*2,2),nullptr,16);
    Cache renderer;
    assert(renderer.load(data,pin,hash));
    auto first=renderer.index.data();
    auto last=data.back();
    data.back()^=1;
    assert(!renderer.load(data,pin,hash));
    data.back()=last;
    data.pop_back();
    assert(!renderer.load(data,pin,hash));
    assert(hash(data,pin) && !renderer.load(data,pin,hash));
    assert(renderer.index.data()==first);
    std::printf("Verified %zu entries, %zu states, %zu local shader modules and failed reload preservation\n",
        renderer.index.size(),renderer.states.size(),renderer.modules.size());
}
