// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

// The host supplies its own SHA-256 implementation and a release pin.
// Validate and copy into aligned native storage during import/startup.
// The draw loop can use the typed tables without parsing or hashing.
namespace zelda::renderer {
using Bytes=std::span<const std::uint8_t>;
using Digest=std::array<std::uint8_t,32>;
struct Entry {
    std::uint32_t offset;
    std::uint16_t program;
    std::uint8_t pipeline;
    std::uint16_t lighting;
};
struct Key { std::uint64_t value; Entry entry; };
struct Interface { std::uint64_t key; std::uint32_t program; std::uint8_t second; };
struct Route { std::uint32_t limit, next; };
struct State {
    std::uint8_t depth,write,compare,blend,source,destination,operation,cull;
    bool operator==(const State&)const=default;
};
static_assert(sizeof(State)==8 && sizeof(Route)==8);
static_assert(sizeof(Entry)==12 && sizeof(Key)==24 && sizeof(Interface)==16);
static_assert(std::endian::native==std::endian::little);

struct Module {
    std::string name;
    std::vector<std::uint32_t> words;
};
struct Cache {
    std::vector<Entry> index;
    std::vector<Key> keys;
    std::vector<State> states;
    std::vector<Interface> ui;
    std::vector<std::uint16_t> shaders;
    std::vector<std::uint8_t> simple;
    std::vector<std::uint32_t> lighting,groups;
    std::vector<Route> routes;
    std::vector<Module> modules;
    const Module* find(std::string_view name)const{
        for(auto& m:modules)if(name==m.name)return &m;
        return nullptr;
    }
    template<class Hash>
    bool load(Bytes data,const Digest& pin,Hash hash){
        if(data.size()<8 || data.size()>32*1024*1024 || std::memcmp(data.data(),"Z3DR\1\0\0\0",8))return false;
        Digest actual{};
        if(!hash(data,actual) || actual!=pin)return false;
        Cache candidate;
        if(!candidate.decode(data.subspan(8)))return false;
        *this=std::move(candidate);
        return true;
    }
private:
    template<class T>
    static bool copy(std::vector<T>& dst,Bytes src){
        static_assert(std::is_trivially_copyable_v<T>);
        if(!dst.empty()||src.empty()||src.size()%sizeof(T))return false;
        dst.resize(src.size()/sizeof(T));
        std::memcpy(dst.data(),src.data(),src.size());
        return true;
    }
    bool decode(Bytes data){
        while(!data.empty()){
            if(data.size()<68 || data[63])return false;
            const std::string_view name(reinterpret_cast<const char*>(data.data()));
            std::uint32_t n;
            std::memcpy(&n,data.data()+64,4);
            data=data.subspan(68);
            if(n>data.size())return false;
            const auto src=data.first(n);
            data=data.subspan(n);
            bool ok=false;
            if(name=="material_index")ok=copy(index,src);
            else if(name=="material_keys")ok=copy(keys,src);
            else if(name=="material_states")ok=copy(states,src);
            else if(name=="material_shaders")ok=copy(shaders,src);
            else if(name=="simple_materials")ok=copy(simple,src);
            else if(name=="ui_materials")ok=copy(ui,src);
            else if(name=="material_routes")ok=copy(routes,src);
            else if(name=="mm_curves")ok=copy(lighting,src);
            else if(name=="scene_groups")ok=copy(groups,src);
            else {
                if(modules.size()>=1024 || !name.ends_with(".frag") || find(name))return false;
                auto& m=modules.emplace_back();
                m.name=name;
                ok=copy(m.words,src) && m.words.size()>=5 && m.words.front()==0x07230203;
            }
            if(!ok)return false;
        }
        if(index.empty()||ui.empty()||keys.empty()||states.empty()||simple.empty()||
            shaders.size()!=states.size() || routes.empty()!=lighting.empty() ||
            (!routes.empty()&&routes.size()!=states.size()) ||
            !find("port/simple.frag") || !find("port/ui-materials.frag"))return false;
        for(auto i:shaders)if(!find("port/material-"+std::to_string(i)+".frag"))return false;
        for(auto i:groups)if(i>1 && !find("pc/"+std::to_string(i-2)+".frag"))return false;
        for(auto r:routes)if(r.next>=routes.size())return false;
        for(auto e:index)if(e.program>=simple.size() || e.pipeline>=states.size())return false;
        return true;
    }
};
}
