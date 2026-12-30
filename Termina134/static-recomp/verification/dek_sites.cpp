// SPDX-License-Identifier: GPL-2.0-or-later
#include <fstream>
#include <iostream>
#include <optional>
#include <cstdint>
#include <iomanip>
#include "mm3d/camera_distance.h"
#include "mm3d/camera_response.h"
#include "mm3d/difficulty.h"
#include "mm3d/bottle_healing.h"
#include "mm3d/bomber_approach.h"
#include "mm3d/death_penalties.h"
using namespace MM3D;
using U=std::uint32_t;
#include "../mm_rumble.hpp"
#include "../mm_dek_sites.hpp"
#include "../mm_dek_bindings.hpp"
struct Game {
    std::ifstream f;
    std::optional<U> Read(U pos){
        U x;
        if(pos<0x100000)return {};
        f.clear();f.seekg(pos-0x100000);
        if(!f.read(reinterpret_cast<char*>(&x),4))return {};
        return x;
    }
};
int main(int argc,char** argv){
    if(argc!=2)return 2;
    Game m{std::ifstream(argv[1],std::ios::binary)};
    if(!m.f)return 3;
    bool ok=CameraDistance::Matches(m,CameraDistance::Retail)&&CameraResponse::Matches(m,CameraResponse::Retail);
    bool hits=Difficulty::CodeMatches(m,Difficulty::OriginalPC),spawn=Difficulty::SpawnCodeMatches(m,Difficulty::SpawnPC);
    std::cout<<"Camera="<<ok<<" Health="<<hits<<" Spawn="<<spawn<<" Healing="<<BottleHealing::CodeMatches(m)
        <<" Bombers="<<BomberApproach::CodeMatches(m)<<" Death="<<DeathPenalties::CodeMatches(m)<<'\n';
    using namespace saria::port;
    if(!aimSitesMatch(m) || !priceSitesMatch(m) || !saria::mm::rumbleSitesMatch(m))return 5;
    std::cout<<"Checked 13 first-person, 39 purchase sites and 93 rumble sites\n";
    constexpr U positions[][2]={
        {0x1754d8,actorBounds},
        {0x16f8bc,continueDeath},{0x138504,deathSound},
        {0x1728c8,clockRate},{0x40c7b8,sceneRate},{0x172908,clockCopy},{0x316848,npcRate},
        {0x606ed8,confirmRewind},{0x15d6ec,cycleSave},
        {0x206134,walletDeath},
        {0x43fb7c,owlIntro},
        {0x47b4a0,owlTatl},
        {0x4bfdf4,owlOffer},
        {0x5b416c,questCapture},
        {0x1bdc74,messageLookup},
        {0x5edc0c,titleMatrices},
        {0x5edc48,titleBone},
        {0x5ab494,questBind},
        {0x5ab9bc,questEnd},
        {0x5ab9c0,questLeave},
        {0x5b3864,questSync},
        {0x5ab71c,questMark},
        {0x5ad190,questRefresh},
        {0x5aaf90,questClose},
        {0x5abd6c,scheduleLoad},
        {0x5b2634,scheduleStop},
        {0x5ac218,scheduleAlarm},
        {0x1d801c,songDialog},
        {0x1d7eec,songChoice},
        {0x60441c,songAccept},
        {0x60467c,songJump},
        {0x1fc928,returnIdle},{0x22cebc,returnDone},{0x18b488,returnCue},{0x173998,returnBars},
        {0x18d8f8,recordBegin},
        {0x18ac18,recordPoll},
        {0x18ac64,recordEnd},
        {0x346af0,recordRead},
        {0x346b10,recordLoaded},
        {0x4bfebc,owlTick},
        {0x4bfc04,owlEntry},
        {0x5b2788,scheduleStop}};
    for(auto& [pc,site]:positions){
        auto ins=m.Read(pc);
        if(!ins || dekBinding(pc,*ins)!=site || dekBinding(pc,*ins^1)){
            std::cerr<<"Unexpected instruction at "<<std::hex<<pc<<'\n';
            return 4;
        }
    }
    std::cout<<"Additional retail sites verified="<<std::size(positions)<<"\n";
    if(m.Read(0x11661c)!=0x6b3700 || m.Read(0x1c5080)!=0x6b3700 ||
       m.Read(0x1c5074)!=0xe59f0004 || m.Read(0x1c5078)!=0xe8bd8070)return 6;
    std::cout<<"Verified MessageMgr accessor and both retail literals\n";
    if(m.Read(0x5b8134)!=0xebef4aab || m.Read(0x63a570)!=0x5bbe00 ||
       m.Read(0x18abe8)!=0xe92d4070 || m.Read(0x5bbe2c)!=0x63a570)return 5;
    std::cout<<"Verified retail file-copy poller, caller and owner table\n";
    auto retail=saria::port::dekRetailSites(m);
    std::cout<<"MM3D US retail guards="<<retail<<"\n";
    return !ok || !retail;
}
