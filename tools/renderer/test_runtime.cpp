// SPDX-License-Identifier: GPL-2.0-or-later
#include "renderer_runtime.hpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <openssl/sha.h>

extern "C" int installRenderer(const std::uint8_t*,std::size_t);

int main(int argc,char** argv){
    if(argc!=2)return 2;
    using namespace zelda::renderer;
    std::ifstream in(argv[1],std::ios::binary);
    std::vector<std::uint8_t> input{std::istreambuf_iterator<char>(in),{}};
    assert(input.size()>1000);
    auto install=[&]{return installRenderer(input.data(),input.size());};
    input[80]^=1;
    assert(!install() && programs.empty());
    input[80]^=1;
    assert(!installRenderer(input.data(),input.size()-1));
    assert(install());
    Digest pin{};
    auto hash=[](auto bytes,auto& out){return SHA256(bytes.data(),bytes.size(),out.data())!=nullptr;};
    assert(hash(input,pin));
    Cache expected;
    assert(expected.load(input,pin,hash));
    auto matches=[](const auto& x,const auto& y){
        assert(x.size()==y.size());
        if(!x.empty())assert(!std::memcmp(x.data(),y.data(),x.size()*sizeof(x[0])));
    };
    matches(entries,expected.index);matches(states,expected.states);
    matches(keys,expected.keys);matches(interfaces,expected.ui);
    matches(simple,expected.simple);matches(routes,expected.routes);
    matches(lighting,expected.lighting);matches(groups,expected.groups);
    for(std::size_t i=0;i<stages.size();++i)
        assert(stages[i]=="port/material-"+std::to_string(expected.shaders[i])+".frag");
    for(std::size_t i=0;i<desktop.size();++i)
        assert(desktop[i]=="pc/"+std::to_string(i)+".frag");
    for(auto& m:expected.modules){
        assert(lookup(m.name));
        matches(lookup(m.name)->words,m.words);
    }
    auto* first=programs.data();
    assert(install());
    input.back()^=1;
    assert(!install() && programs.data()==first);
    std::printf("Matched %zu entries and %zu modules with stable reload and bad input rejection\n",
                entries.size(),programs.size());
}
