// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../offline/assets.hpp"
#include <cstdint>

namespace saria::port {
// The asset directory and payloads are sorted in the same order. Keep
// the directory, cue controls and PCM pages available across a pause.
// Use absolute addresses since the APK entry can begin partway into a
// host page. Never include a partial page adjacent to the retained data.
template<class Drop>
void coldPackPages(const Assets& pack,Wide page,Drop drop){
    if(!page || !pack.data)return;
    const auto address=reinterpret_cast<uintptr_t>(pack.data);
    auto range=[&](Wide begin,Wide end){
        const Wide first=begin+(page-(address+begin)%page)%page;
        if(first>=end)return;
        const Wide bytes=(end-first)/page*page;
        if(bytes)drop(pack.data+first,bytes);
    };
    range(pack.lowerBoundOffset("@geo/"),pack.lowerBoundOffset("@pcm/"));
    range(pack.lowerBoundOffset("@rgba/"),pack.bytes);
}
}
