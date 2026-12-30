// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "platform.hpp"
namespace saria::port {
inline bool Platform::updateDelay(){
    decltype(roomState) room{};
    const U reverb=effects[0].settings;
    if(!jokerSound && reverb && ram.get(reverb)==0x4ec3c0){
        auto* parameters=ram.at(reverb+4,8*sizeof(U));
        if(!parameters)return false;
        std::memcpy(room.data(),parameters,8*sizeof(U));
        // 0x2d3b30 copies the three delay lengths to the effect object,
        // then rewrites its pointer. Capture the values, even on updates
        // that keep the pointer unchanged. The callback never reads RAM.
        if(room[5]){
            auto* lengths=ram.at(room[5],3*sizeof(U));
            if(!lengths)return false;
            std::memcpy(room.data()+8,lengths,3*sizeof(U));
        }
    }
    if(room!=roomState){
        auto value=[&](U i){return std::bit_cast<float>(room[i]);};
        ReverbSettings settings{room[0],room[1],room[2],value(3),value(4),value(6),value(7)};
        if(room[5])std::copy_n(room.data()+8,3,settings.lines.begin());
        if(!audio.mixer.setReverb(settings)){
            reason="invalid sound reverb or full audio queue";
            return false;
        }
        roomState=room;
    }
    // The US title updates the 18 presets in place even when the same
    // effect object stays installed. Its settings follow the vtable word.
    decltype(delayState) state{};
    const U effect=effects[1].settings;
    if(effect && ram.get(effect)==(jokerSound?0x63b050u:0x4ec3b0u)){
        state={ram.get(effect+4),ram.get(effect+8),ram.get(effect+12),1};
    }
    if(state==delayState)return true;
    bool queued=state[3]?audio.mixer.setTitleDelay(state[0],std::bit_cast<float>(state[1]),
                                                  std::bit_cast<float>(state[2])):
                         audio.mixer.setDelay(0,0,0);
    if(!queued){
        reason="invalid sound delay or full audio queue";
        return false;
    }
    delayState=state;
    return true;
}

}
