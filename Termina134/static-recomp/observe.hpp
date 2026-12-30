// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// These observations run before the original instruction. Gameplay
// uses the indexed rumble events as well as the existing submission sites.
#ifdef TERMINA_DIRECT
#include "mm_rumble_sites.hpp"
#endif
namespace saria::phone {
constexpr U observeEntry=0xffee10;
constexpr bool observeAt(U pc){
    switch(pc){
#ifndef TERMINA_DIRECT
    case 0x140e10:case 0x1259b4:
#endif
    case 0x159e0c:case 0x159ee8:
    case 0x159adc:case 0x159c30:
    case 0x144b70: // draw assembled sprite batch
    case 0x148e8c: // RGBA display downsample, before the SDK updates its queue
    case 0x132380:case 0x156f98:case 0x157080:
    case 0x141a34:case 0x141ad4:
    case 0x1fdefc:case 0x1fdf6c:case 0x1fdd2c:
    case 0x1fdc20:case 0x17bfa4:
    case 0x180aec:case 0x115a30:
        return true;
    }
#ifdef TERMINA_DIRECT
    return mm::rumbleAt(pc)>=0;
#else
    return false;
#endif
}
}
