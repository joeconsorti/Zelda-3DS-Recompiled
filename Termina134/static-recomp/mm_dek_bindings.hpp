// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm_price_sites.hpp"
#include "vendor/dekui/mm3d/first_person_aim.h"
// The same static sites are compiled on the host and at first launch.
// US retail 1.1 offsets were matched separately to each v2 routine.
namespace saria::port {
enum DekSite : U {
    actorBounds=0xfff16f,
    returnIdle=0xfff16b,returnDone=0xfff16c,returnCue=0xfff16d,returnBars=0xfff16e,
    clockRate=0xfff167,sceneRate=0xfff168,clockCopy=0xfff169,npcRate=0xfff16a,
    confirmRewind=0xfff166,continueDeath=0xfff164,deathSound=0xfff165,
    questCapture=0xfff162,messageLookup=0xfff163,
    titleMatrices=0xfff140,
    titleBone=0xfff141,
    questBind=0xfff142,
    questEnd=0xfff143,
    questLeave=0xfff144,
    questSync=0xfff145,
    questMark=0xfff146,
    questRefresh=0xfff147,
    questClose=0xfff148,
    scheduleLoad=0xfff149,
    scheduleStop=0xfff14a,
    scheduleAlarm=0xfff14b,
    songDialog=0xfff14c,
    songChoice=0xfff14d,
    songAccept=0xfff14e,
    songJump=0xfff14f,
    recordBegin=0xfff150,
    recordPoll=0xfff151,
    recordEnd=0xfff152,
    recordRead=0xfff153,
    recordLoaded=0xfff154,
    owlTick=0xfff155,
    owlEntry=0xfff156,owlOffer=0xfff157,owlIntro=0xfff158,owlTatl=0xfff159,
    walletDeath=0xfff15a,cycleSave=0xfff15b
};
inline constexpr U aimBase=0xfff1c0;
inline bool aimOp(U op){return op>=aimBase && op-aimBase<MM3D::FirstPersonAim::Sites.size();}
template<class M> bool aimSitesMatch(M& m){
    namespace aim=MM3D::FirstPersonAim;
    for(U i=0;i<aim::Sites.size();i++){
        const auto& s=aim::Sites[i];
        if(m.Read(s.retail)!=s.word ||
           aim::Hook([&](U at){return m.Read(at);},s.retail,s.word)!=aim::FirstSVC+i)return false;
    }
    return true;
}
inline U dekBinding(U pc,U op){
    if(pc>=0x21c494 && pc<=0x221bd0){
        const auto& sites=MM3D::FirstPersonAim::Sites;
        for(U i=0;i<sites.size();++i)if(pc==sites[i].retail && op==sites[i].word)return aimBase+i;
    }
    switch(pc){
    case 0x1fc928:return op==0xe1a04000u?returnIdle:0;
    case 0x22cebc:return op==0xe2847801u?returnDone:0;
    case 0x18b488:return op==0xeb01d411u?returnCue:0;
    case 0x1754d8:return op==0xeeb00a48u?actorBounds:0;
    case 0x173998:return op==0xe1d040d1u?returnBars:0;
    case 0x138504:return op==0xe1d01ab0u?deathSound:0;
    case 0x16f8bc:return op==0xeb00841fu?continueDeath:0;
    case 0x1728c8:return op==0xe1d023b2u?clockRate:0;
    case 0x40c7b8:return op==0xe1c063b2u?sceneRate:0;
    case 0x172908:return op==0xe1c90ab2u?clockCopy:0;
    case 0x316848:return op==0xe1a04001u?npcRate:0;
    case 0x606ed8:return op==0xe1c106b6u?confirmRewind:0;
    case 0x15d6ec:return op==0xe1a04000u?cycleSave:0;
    case 0x206134:return op==0xe1c01abcu?walletDeath:0;
    case 0x43fb7c:return op==0xe1a04000u?owlIntro:0;
    case 0x47b4a0:return op==0xe5d002d3u?owlTatl:0;
    case 0x4bfdf4:return op==0xebfc0d62u?owlOffer:0;
    case 0x5b416c:return op==0xe1a04000?questCapture:0;
    case 0x1bdc74:return op==0xe1a05002?messageLookup:0;
    case 0x5edc0c: return op==0xe1a05000u?titleMatrices:0;
    case 0x5edc48: return op==0xe595000cu?titleBone:0;
    case 0x5ab494: return op==0xe1a04000u?questBind:0;
    case 0x5ab9bc: return op==0xe28dd044u?questEnd:0;
    case 0x5ab9c0: return op==0xe1a00004u?questLeave:0;
    case 0x5b3864: return op==0xe1a04000u?questSync:0;
    case 0x5ab71c: return op==0xeb00267au?questMark:0;
    case 0x5ad190: return op==0xe3a000ffu?questRefresh:0;
    case 0x5aaf90: return op==0xeeb00a48u?questClose:0;
    case 0x5abd6c: return op==0xe1a04000u?scheduleLoad:0;
    case 0x5b2634: return op==0xe3a02000u?scheduleStop:0;
    case 0x5ac218: return op==0xca00001du?scheduleAlarm:0;
    case 0x1d801c: return op==0xe59f1180u?songDialog:0;
    case 0x1d7eec: return op==0xe3a00012u?songChoice:0;
    case 0x60441c: return op==0xe1d016b6u?songAccept:0;
    case 0x60467c: return op==0xe5950010u?songJump:0;
    case 0x18d8f8: return op==0xe1a04000u?recordBegin:0;
    case 0x18ac18: return op==0xe5900008u?recordPoll:0;
    case 0x18ac64: return op==0xe1d401b0u?recordEnd:0;
    case 0x346af0: return op==0xe1a00005u?recordRead:0;
    case 0x346b10: return op==0xe59f41bcu?recordLoaded:0;
    case 0x4bfebc: return op==0xe2841f83u?owlTick:0;
    case 0x4bfc04: return op==0xe1a04000u?owlEntry:0;
    case 0x5b2788: return op==0xe3a02000u?scheduleStop:0;
    default:return priceBinding(pc,op);
    }
}
inline bool dekRedirect(U op){
    return op==returnIdle || op==returnCue || op==clockRate || op==aimBase+MM3D::FirstPersonAim::IdleBranch || op==cycleSave || op==continueDeath || (priceOp(op) && priceCall(op-priceBase)) || op==owlOffer || op==owlIntro || op==questEnd || op==questMark || op==questRefresh || op==scheduleAlarm ||
           (op>=songDialog && op<=songJump);
}
}
