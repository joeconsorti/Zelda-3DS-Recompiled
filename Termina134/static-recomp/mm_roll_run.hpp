// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <atomic>
#include <cstdint>

namespace saria::port {
// US Rev 1 MM3D gameplay_options roll-dash sites. Use the native 1.5x
// run path. Never multiply velocity each frame or alter a saved form.
struct RollRun {
    using Word=std::uint32_t;
    inline static std::atomic<bool> enabled{true};
    Word actor{},previous{};
    bool dash{};
    template<class M> void observe(M& m,Word p){
        if(!enabled.load() || !p || !m.Mapped(p,0x11e50)){*this={};return;}
        if(actor!=p){*this={};actor=p;}
        constexpr Word roll=0x20f830,run=0x231e00,idle=0x1fc924;
        const Word action=m.Read(p+0xe14).value_or(0);
        if(!(m.Read(0x7ac234).value_or(0)&1))dash=false;
        else if(action==roll)dash=(m.Read(p+0x11e4c).value_or(~0u)>>16)==0;
        else if(action!=run && !(previous==roll && action==idle))dash=false;
        previous=action;
    }
    Word speedTest(Word p,Word mode)const{
        return dash && enabled.load() && actor==p?4:mode;
    }
};
}
