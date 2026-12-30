// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "looper.h"
#include <cassert>
struct AChoreographer{};
static thread_local AChoreographer clockSource;
inline AChoreographer* AChoreographer_getInstance(){return &clockSource;}
inline void AChoreographer_postFrameCallback(AChoreographer*,void(*fn)(long,void*),void* data){
    assert(!loop.callback);
    loop.callback=fn;
    loop.data=data;
}
