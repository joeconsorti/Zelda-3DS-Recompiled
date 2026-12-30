// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "phone/native.hpp"
namespace saria::win64 {
struct Decision {
    U word{}, kind{~0u}, arg{}, binding{};
    bool observed{};
};
extern thread_local std::vector<Decision> plan;
extern thread_local Decision current;
inline void begin() { current = {}; }
inline void helper(phone::Helper h,U arg) {
    if(h==phone::trap || h==phone::branch || h==phone::reject) return;
#ifdef TERMINA_BOOT
    if(h==phone::host_call && arg==0xffee10) { current.observed=true; return; }
#endif
    current.kind = h==phone::uniform_copy ? phone::host_call : h;
    current.arg = arg;
}
inline void accepted(U i,U word,U binding) {
    current.word=word;
    current.binding=binding;
    plan.at(i)=current;
}
}
