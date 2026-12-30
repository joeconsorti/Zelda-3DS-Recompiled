// SPDX-License-Identifier: GPL-2.0-or-later
#include "oot3d/screen_model_hooks.h"
#include <cassert>
#include <cstdio>
using namespace OOT3D;
struct Ram {
    using U=unsigned;
    static constexpr U model=0x8001000,shard=model+0x800;
    std::optional<U> Read(U a){
        if(a==model || a==shard)return 0x4ebd60;
        if(a==HUD::Action+0x78)return model;
        if(a==HUD::Action+0x80)return shard;
        return 0;
    }
};
int main(){
    Ram ram;
    for(float width:{320.f,400.f,512.f,854.f}){
        HUD::nativeSpan=width;
        auto target=ScreenModels::Select(ram,Ram::model,{},{});
        assert(target && target->sx==0 && target->sy==0);
        auto neighbor=ScreenModels::Select(ram,Ram::shard,{},{});
        assert(!neighbor || neighbor->sx>0);
    }
    puts("Target guide hidden, adjacent auxiliary model preserved");
}
