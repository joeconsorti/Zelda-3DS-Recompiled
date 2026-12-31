// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include "../port/plus_memory.hpp"
#include "../port/controls.hpp"
#include "../mm_aim.hpp"
#include "../mm_rumble.hpp"
using namespace saria;
using namespace saria::port;
int main(){
    Memory ram;
    PlusMemory m{ram};
    Context c{};
    namespace a=MM3D::FirstPersonAim;
    FirstPerson controls;
    const U pad=0x72a000,play=0x320000,player=0x350000,root=0x360000;
    auto step=[&](U i){assert(controls.step(m,c,i,a::Sites[i].retail));};
    c.r[0]=pad;
    m.Write(pad+8,0x01000000);
    step(a::LookStickIdle);assert(c.r[0]==0);
    m.Write(pad+0x40,std::bit_cast<U>(-8.f));
    m.Write(pad+0x58,std::bit_cast<U>(109.f));
    c.r[0]=pad;step(a::LookInputX);assert(std::bit_cast<float>(c.fp[0])==109.f);
    m.Write(pad+0x40,std::bit_cast<U>(-119.f));step(a::LookInputX);
    assert(std::bit_cast<float>(c.fp[0])==-119.f);
    // Simulate an untouched native C-stick record while the host is aiming.
    m.Write(pad+0x40,0);m.Write(pad+8,0);
    controls.sample(1,0);c.r[0]=pad;c.r[1]=pad;
    step(a::LookInputX);assert(std::bit_cast<float>(c.fp[0])==156.f);
    step(a::ZoomInputX);assert(std::bit_cast<float>(c.fp[0])==156.f);
    step(a::ZoomStickIdle);assert(!c.r[0]);
    controls.sample(0,-1);c.r[0]=pad;
    step(a::LookInputY);assert(std::bit_cast<float>(c.fp[0])==156.f);
    step(a::ZoomInputY);assert(std::bit_cast<float>(c.fp[0])==156.f);
    controls.sample(0,0);step(a::LookInputX);assert(c.fp[0]==0);
    step(a::LookStickIdle);assert(c.r[0]);
    a::mouse_enabled=true;a::mouse.Capture(true);
    c.r[4]=player;c.r[0]=c.r[1]=0;
    step(a::StickPitch);step(a::StickYaw);
    a::mouse.Move(12,-6);
    step(a::StickPitch);assert(int(c.r[0])<0);
    step(a::StickYaw);assert(int(c.r[0])<0);
    step(a::StickPitch);step(a::StickYaw);assert(c.r[0]==0);
    a::mouse.Capture(false);a::mouse_enabled=false;
    a::sensitivity=2.f;step(a::PitchGain);assert(std::bit_cast<float>(c.fp[1])==1450.f);
    m.Write(0x72f5c0,root);m.Write(root+0x16c,play);m.Write(play+0x13c,0x402);
    m.Write(play+0x20dc,player);m.Write(play+0x408+0xa0,play);m.Write(play+0x408+0xa4,player);
    MM3D::StickControls::shoulder_fire=true;
    std::array<U,4> sample{0x100,0x100,0,0};
    U shortcut=0;
    controls.shoulder(m,sample,true,shortcut);
    assert(sample[0]==0x100 && sample[1]==0x100);
    m.Write(play+0x408+0x158,3);controls.shoulder(m,sample,true,shortcut);
    assert(sample[0]==2 && sample[1]==2);
    sample={0x100,0,0,0};controls.shoulder(m,sample,true,shortcut);
    assert(sample[0]==2 && !sample[1]);
    sample={0,0,0x100,0};controls.shoulder(m,sample,true,shortcut);assert(sample[2]==2);
    namespace h=MM3D::Rumble;
    h::enabled=true;h::strength=100;
    const int start=mm::rumbleAt(0x346ae0),bomb=mm::rumbleAt(0x2b77ec);
    assert(start>=0 && bomb>=0 && mm::rumbleAt(0x346ae4)<0);
    mm::rumble(start,m,c.r);assert(h::Sample()>0);
    h::Clear();assert(!h::Sample());
    c.r[h::Sites[bomb].first_reg]=player;
    m.Write(player+0x9c,std::bit_cast<U>(1000001.f));mm::rumble(bomb,m,c.r);assert(!h::Sample());
    m.Write(player+0x9c,0);mm::rumble(bomb,m,c.r);assert(h::Sample());
    h::enabled=false;assert(!h::Sample());
    puts("Both sticks, gain, shield, bubble, release, file rumble, bomb distance and mute passed");
}
