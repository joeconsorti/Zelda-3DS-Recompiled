// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm3d/difficulty.h"
#include "mm3d/bottle_healing.h"
#include "mm3d/bomber_approach.h"

namespace saria::port {
// Retail US 1.1 functions. The bundled Restoration build moved these by
// different amounts, so validate the individual instruction neighborhoods.
inline constexpr U redPotionPC=0x1e6c70, releasedFairyPC=0x2ac82c, revivalPC=0x21f140;
inline constexpr U bomberRoutine=0x56de74, bomberPC=0x56dea0, approachPC=0x56e290, resetPC=0x56e494;
template<class M> bool dekRetailSites(M& m){
    using namespace MM3D;
    if(!Difficulty::CodeMatches(m,Difficulty::OriginalPC) ||
       !Difficulty::SpawnCodeMatches(m,Difficulty::SpawnPC))return false;
    constexpr U guards[][2]={
        {0x16f8b8,0xe1a00009},{0x16f8bc,0xeb00841f},{0x16f8c0,0xe5970624},
        {0x16f908,0xe8bd9ff0},{0x190940,0xe59f1054},{0x1bfbc0,0xe92d41f0},
        {0x138504,0xe1d01ab0},{0x138cf4,0x68d55c},
        {0x1728c4,0xe5900000},{0x1728c8,0xe1d023b2},{0x1728cc,0xe0811002},
        {0x172904,0xe1c512b0},{0x172908,0xe1c90ab2},{0x17290c,0xe59f0288},{0x172b98,0x66889c},
        {0x40c7b4,0xe5900000},{0x40c7b8,0xe1c063b2},{0x40c7bc,0xe1d702b0},
        {0x316844,0xe92d4fff},{0x316848,0xe1a04001},{0x31684c,0xe1a06002},
        {0x606ecc,0xe3a00016},{0x606ed4,0xe2811c83},{0x606ed8,0xe1c106b6},
        {0x3a9048,0xe3a02e39},{0x3a904c,0xe8830006},{0x3a92c8,0x15d6e4},
        {0x15d6e4,0xe92d43f0},{0x15d6e8,0xe24dd044},{0x15d6ec,0xe1a04000},{0x15d6f0,0xebff340b},
        {0x188114,0xe92d4ff0},{0x188200,0xe5980008},{0x18820c,0xebffbe98},{0x188240,0x13618},
        {0x18d8f4,0xe92d4070},{0x18d99c,0x7887d8},{0x346cd4,0x7751d8},
        {0x206130,0xe3a01001},{0x206134,0xe1c01abc},{0x206138,0xe3a00000},
        {0x43fb78,0xe92d4070},{0x43fb7c,0xe1a04000},{0x43fc50,0xe8bd8070},
        {0x47b4a0,0xe5d002d3},{0x47b70c,0x282},{0x4bff18,0x30e7b8},{0x30e7b8,0xe92d4010},
        {0x58da44,0xe1d021fc},{0x58da94,0x626c5c},{0x626c5c,1},{0x626c80,512},
        {0x5b48f0,0xe284001c},{0x5b4904,0xe584301c},{0x5b4908,0xe1c02002},
        {redPotionPC-8,0xe31a0001},{redPotionPC-4,0x0a000003},{redPotionPC,0xe3a00d05},
        {redPotionPC+4,0xe1c609b2},{redPotionPC+8,0xe3a000d3},{redPotionPC+12,0xe5c90cb8},
        {releasedFairyPC-4,0xe59f116c},{releasedFairyPC,0xe3a000a0},
        {releasedFairyPC+4,0xe1c109b2},{releasedFairyPC+8,0xe2871903},{releasedFairyPC+12,0xe3a000d3},
        {revivalPC-4,0xe5c403bd},{revivalPC,0xe3a000a0},{revivalPC+4,0xe2851903},
        {revivalPC+8,0xe1cb09b2},{revivalPC+12,0xe3a000d3},
        {bomberRoutine,0xe92d4ff0},{bomberPC,0xe1d508fc},{approachPC,0xe3a0100f},
        {approachPC+4,0xe1a00004},{approachPC+8,0xebf6232b},{approachPC+12,0xe3a00002},
        {resetPC,0xeeb00a69},{resetPC+4,0xe3a01000},{0x3f6fe0,bomberRoutine},{0x6717ec,0x0004020f}};
    for(auto& [pc,word]:guards)if(m.Read(pc)!=word)return false;
    return true;
}
template<class M> bool suppressBomber(M& m,U actor){
    return MM3D::BomberApproach::disabled.load() && actor>=0x100000 && actor<=0x3ffff3f4 &&
        !(actor&3) && (m.Read(actor).value_or(0)&65535)==0x20f && m.Read(actor+0xb68)==bomberRoutine;
}
}
