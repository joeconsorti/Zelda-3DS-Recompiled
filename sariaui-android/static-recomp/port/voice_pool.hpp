// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
namespace saria::port {
// Called by the owner of the voice table. A stop never steals a voice.
template<class Pool,class Match,class Free,class Before>
auto* selectVoice(Pool& pool,Match match,Free free,Before before,bool steal){
    typename Pool::value_type* available=nullptr;
    for(auto& v:pool){
        if(match(v))return &v;
        if(!available && free(v))available=&v;
    }
    if(available || !steal)return available;
    return &*std::min_element(pool.begin(),pool.end(),before);
}
}
