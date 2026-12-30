// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the loading gate separately from the private MM_MASK_STORY replay.
#include "../phone/runner.hpp"
#include "../joker_audio.hpp"
#include <cassert>
#include <memory>
using namespace saria;

int main(){
    auto host=std::make_unique<port::Platform>();
    JokerAudio audio;
    constexpr U pending=JokerAudio::pendingScore, id=0x01000004;
    assert(host->ram.put(pending,~0u));
    assert(audio.prepared(*host) && !audio.playPreload(*host,0));

    // Bad IDs and an unavailable asset must leave the no-request gate open.
    for(U bad:{4u,0x0100ffffu,id}){
        assert(!audio.preload(*host,bad));
        assert(host->ram.get(pending)==~0u && audio.prepared(*host));
    }
    assert(host->rejectedAudio==3 && !audio.streamStarts);

    // Stand in for a decoded score. No callback consumes it in this test.
    audio.scores[4].music.notes.emplace_back();
    assert(audio.preload(*host,id));
    assert(!audio.preload(*host,id));
    assert(audio.prepared(*host) && audio.prepared(*host));
    assert(!audio.streamStarts && host->ram.get(pending)==id);
    assert(audio.playPreload(*host,580));
    assert(host->ram.get(pending)==~0u && audio.prepared(*host));
    assert(!audio.playPreload(*host,581) && audio.streamStarts==1);
    assert(audio.playing[0]==id && host->ram.get(JokerAudio::streamPlayer+0x504)==id);
}
