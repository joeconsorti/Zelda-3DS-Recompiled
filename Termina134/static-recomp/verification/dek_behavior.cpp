// SPDX-License-Identifier: GPL-2.0-or-later
// Run without a cartridge. Exercise both sides of the guest-state guards.
#include <cassert>
#include <iostream>
#include <map>
#include "mm3d/camera_response.h"
#include "mm3d/classic_double_time.h"
#include "mm3d/death_penalties.h"
using U=std::uint32_t;
#include "../mm_dek_sites.hpp"
#include "../mm_time.hpp"
struct Memory {
    std::map<U,U> ram;
    std::optional<U> Read(U a) {
        if (auto i=ram.find(a); i!=ram.end()) return i->second;
        return {};
    }
    void Write(U a,U v){ram[a]=v;}
};
int main(){
    using namespace MM3D;
    using namespace Difficulty;
    Memory m;
    constexpr U sp=0x120000, player=0x130000, other=0x150000;
    std::array<U,16> r{};
    r[13]=sp; r[14]=0x220580; r[2]=14; r[4]=8; r[5]=9; r[6]=10;
    m.ram[sp+8]=3;
    auto original=r;
    Spawn(m,r,true);
    assert(m.ram.size()==1 && r[15]==original[14] && !r[0] && r[13]==sp);
    r=original;
    Spawn(m,r,false);
    assert(r[13]==sp-16 && m.ram.size()==5 && m.Read(sp-4)==r[14]);
    for(U i=0;i<3;++i)assert(m.Read(sp-16+4*i)==r[4+i]);
    assert(SuppressDrop(14,0x114,false,true));
    assert(SuppressDrop(14,0xf,false,false,false,true));
    assert(SuppressDrop(14,0x17,false,false,false,false,true));
    assert(SuppressDrop(16,2,false,false,true));
    assert(!SuppressDrop(16,1,false,false,true));
    assert(!SuppressDrop(14,3,false,true,true,true,true));
    assert(ApplyDamage(100,U(-20),3)==40 && ApplyDamage(100,U(-20),10)==0);
    assert(ApplyDamage(100,20,10)==120 && ApplyDamage(100,U(-1),100)==84);
    assert(DefenseDelta(44,U(-6),0,true)==44);
    assert(DefenseDelta(44,U(-6),1u<<31,true)==U(-4));
    assert(DefenseDelta(44,U(-6),1u<<31,false)==U(-3));
    r[7]=sp; r[4]=player; r[8]=player+0x100; r[6]=BottleHealing::HealingBase;
    m.ram[sp+0x13c]=0x0402; m.ram[player]=0;
    auto heal=[&](U slot){BottleHealing::Apply(m,r,slot,4,12,7);return r[0];};
    m.ram[player+0x1fc]=0x23<<16;assert(heal(0)==64);
    m.ram[player+0x1fc]=0x24<<16;assert(heal(0)==192);
    ++r[8];assert(heal(0)==320);
    r[5]=other; r[1]=r[6]; m.ram[other]=16;
    m.ram[other+0x1c]=1;assert(heal(1)==112);
    m.ram[other+0x1c]=2;assert(heal(1)==160);
    r[5]=sp;r[11]=r[6];r[7]=player+0x11e00;assert(heal(2)==112);
    m.ram[sp+0x13c]=0;assert(heal(2)==160);
    using namespace saria::port;
    m.ram[other]=0x04020f;m.ram[other+0xb68]=bomberRoutine;
    BomberApproach::disabled=false;assert(!suppressBomber(m,other));
    BomberApproach::disabled=true;assert(suppressBomber(m,other));
    ++m.ram[other+0xb68];assert(!suppressBomber(m,other));
    --m.ram[other+0xb68];++m.ram[other];assert(!suppressBomber(m,other));
    std::array<U,32> f{};
    r[0]=0;r[1]=2;CameraResponse::Prepare(r,f);assert(r[2]==3);
    CameraResponse::sensitivity=1.25f;CameraResponse::acceleration=.1f;
    r[0]=100;r[1]=0;CameraResponse::Prepare(r,f);
    assert(r[0]==125 && std::bit_cast<float>(f[0])==0.75f);
    assert(ClassicDoubleTime::Next(1,0x4000)->time==0xc000);
    assert(ClassicDoubleTime::Next(2,0)->dawn);
    assert(!ClassicDoubleTime::Next(3,0xc000));
    assert(!ClassicDoubleTime::Next(0,0x4000));
    {
        namespace loss=MM3D::DeathPenalties;
        r[6]=sp;r[0]=sp+0x8600;r[1]=1;
        m.ram[sp+0x13c]=0x0402;
        m.ram[loss::Wallet]=0x030a0015;m.ram[loss::Accumulator]=0x00120002;
        m.ram[loss::Health]=1;m.ram[sp+loss::GameOverOffset]=0xaaaa0000;
        loss::Death(m,r,true);
        assert(m.ram[loss::Wallet]==0x030a0015);
        m.ram[loss::Health]=0;loss::Death(m,r,false);
        assert(m.ram[loss::Wallet]==0x030a0015);
        loss::Death(m,r,true);
        assert(m.ram[loss::Wallet]==0x030a0000 && m.ram[loss::Accumulator]==0x00120000);
        assert(m.ram[sp+loss::GameOverOffset]==0xaaaa0001);
        r[0]=r[9]=sp;r[6]=sp+loss::GameOverOffset;
        loss::RespawnSound sound;
        m.ram[r[6]]=3;m.ram[sp+0x148]=0x12;
        m.ram[loss::Day]=1;m.ram[loss::Time]=0x8000;
        m.ram[loss::Night]=m.ram[loss::TimeOverride]=m.ram[loss::PreviousTime]=0;
        loss::Continue(m,r,false,false,&sound);
        assert(r[15]==loss::NativeRespawn && m.ram[loss::Time]==0x8000);
        loss::Continue(m,r,false,true,&sound);
        assert(r[15]==loss::NativeRespawn && m.ram[loss::Time]==0xc001 && sound.marker==loss::DuskSound);
        m.ram[loss::TimeOverride]=0xffff;r[0]=loss::TimeOverride-0xa0;
        sound.SceneInit(m,r);
        assert(r[1]==0xffff && m.ram[loss::TimeOverride]==loss::DuskSound && sound.marker==0xffff);
        r[0]=sp;m.ram[loss::Time]=0;
        m.ram[loss::TotalDay]=9;m.ram[loss::DayEvent]=0;
        m.ram[loss::DayFlagA&~3u]=0x1000;m.ram[loss::DayFlagB&~3u]=0;
        m.ram[loss::DailyFlags&~3u]=m.ram[(loss::DailyFlags&~3u)+4]=~0u;
        loss::Continue(m,r,false,true,&sound);
        assert(m.ram[loss::Time]==0x4001 && m.ram[loss::Day]==2 && sound.marker==loss::DawnSound);
        assert(m.ram[loss::TotalDay]==10 && m.ram[loss::DayEvent]==0x27b);
        m.ram[sp+0x148]=0x67;loss::Continue(m,r,true);
        assert(r[15]==loss::NativeRespawn && m.ram[r[6]]==3);
        m.ram[sp+0x148]=0x12;m.ram[loss::Day]=3;m.ram[loss::Time]=0x1000;
        loss::Continue(m,r,false,true,&sound);
        assert(r[15]==loss::NativeMoonCrash && r[14]==loss::ContinueReturn);
        assert(m.ram[r[6]]==4 && m.ram[loss::Health]==0x30);
    }
    {
        namespace timer=MM3D::FastTime;
        saria::port::CycleClock clock;
        r[4]=sp;r[0]=other;r[5]=timer::Common;r[9]=timer::Common+0x3600;
        m.ram[sp+0x138]=21;m.ram[sp+0x148]=0x1b;m.ram[sp+0x20f0]=0;
        m.ram[other+0x30]=2<<16;m.ram[sp+0x86b0]=3<<16;
        m.ram[timer::ExtraTimeSpeed]=~0u;
        assert(!clock.update(m,r) && clock.slow && r[2]==2);
        r[0]=r[1]=0x5201;clock.copy(m,r);
        assert(timer::Half(m,timer::Common+0x20)==0x5200 &&
               timer::Half(m,timer::Common+0x36a2)==0x5200);
        U step=std::bit_cast<U>(1.f);m.ram[player]=std::bit_cast<U>(4.625f);
        clock.schedule(m,player,step);
        assert(std::bit_cast<float>(step)==2.f/3);
        step=std::bit_cast<U>(1.f);m.ram[player]=std::bit_cast<U>(4.f);
        clock.schedule(m,player,step);assert(std::bit_cast<float>(m.ram[player])==4.625f);
        timer::enabled=true;r[0]=other;assert(!clock.update(m,r) && r[2]==3);
        timer::stop_in_dungeons=true;assert(clock.update(m,r));
        m.ram[sp+0x148]=0x12;m.ram[sp+0x20f0]=1;m.ram[sp+0x20f4]=player;
        m.ram[player]=0xf4;m.ram[player+0x144]=1;
        assert(!clock.update(m,r) && !clock.slow);
        m.ram[player]=0x1c5;m.ram[timer::Common+0x3518]=0xd600;
        assert(!clock.update(m,r) && !clock.slow);
        std::cout<<"Inverted time, scheduling, fast clock, temple pause and quest exceptions passed\n";
    }
    std::cout<<"Dawn, dusk, final night and guarded wallet penalty passed\n";
    std::cout<<"Drop stack, damage, defense, bottle, approach and camera checks passed\n";
}
