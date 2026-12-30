// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/plus_memory.hpp"
#include <utility>
#ifdef _WIN32
#include "mouse.h"
#endif
#include "mm3d/form_camera.h"
#include "mm3d/camera_response.h"
#include "mm3d/camera_distance.h"
#include "port/controls.hpp"

namespace saria::port {
// The two Rev 1 VLDRs feed S0 into the projection builder. Keep camera
// animation, the auxiliary lens, and the collision solver in game units.
struct MmCamera {
    static constexpr unsigned native=45,preferred=65,maximum=70;
    float degrees=native;
    // The session samples Android input on the game thread. Feed the
    // secondary pad before the native filter and edge-copy routines.
    MM3D::FormCamera::Hook orbit;
    MM3D::FormCamera::DekuFreeCamera deku;
    // Rev 1 NORMAL1/NORMAL3 rows advertise mode 31 in the mode mask.
    // Also check the free-camera handler before opting in a new setting.
    static bool freeRow(PlusMemory& m,U setting){
        if(!setting || setting>=0x5b || setting==0x50)return false;
        if(playerMode(setting,31))return true;
        if(!MM3D::FormCamera::NormalParams(m,setting))return false;
        const U row=0x667894+setting*12;
        const U modes=m.Read(row+8).value_or(0);
        return (m.Read(row).value_or(0)&0x80000000u) && modes &&
               m.Read(modes+31*8)==0x2003du;
    }
    template<class R> void entry(PlusMemory& m,R& regs){
        orbit.Entry(m,regs);
        if(orbitEnabled)deku.Step(m,regs[4]);
        else deku={};
    }
    template<class R> void radius(PlusMemory& m,R& regs){
        orbit.Radius(m,regs);
        if(!orbitEnabled)return;
        const U cam=regs[4],stack=regs[13];
        auto state=deku.Read(m,cam);
        if(!state || !freeRow(m,state->setting) || !state->grounded ||
           (state->flags&0x2200) || !m.Mapped(stack,4))return;
        // Deku is deliberately skipped by Hook::Radius. Recover a
        // shortened ground orbit before the native collision query.
        auto goal=MM3D::FormCamera::NormalRadius(m,1,state->player,3);
        float old=std::bit_cast<float>(*m.Read(stack));
        if(goal && old>0 && old<*goal)
            m.Write(stack,std::bit_cast<U>(std::min(old+6.f,*goal)));
    }
    MM3D::CameraDistance::FormOffset formOffset;
    MM3D::CameraDistance::GameplayViewHandoff viewHandoff;
    MM3D::CameraDistance::WallRecovery wall;
    // A follow-only row cannot safely be made to index the FREECAMERA
    // handler. Orbit the published view instead, then run the stock wall
    // query. Never feed the scaled/shortened eye back into the next orbit.
    using Vec=MM3D::CameraDistance::Vec;
    struct RoomOrbit {
        U cam{},player{},scene{},tick{};
        float yaw{},pitch{};
        Vec turn(Vec eye,Vec at,float distance,Wide stick,U now){
            if(!tick || now-tick>1){
                yaw=std::atan2(eye[0]-at[0],eye[2]-at[2]);
                pitch=std::atan2(eye[1]-at[1],std::hypot(eye[0]-at[0],eye[2]-at[2]));
            }
            if(now!=tick){
#ifdef _WIN32
                if(desktop::mouse.direct){
                    const float gain=MM3D::CameraResponse::sensitivity.load();
                    yaw=std::remainder(yaw-desktop::mouse.radians(true,gain),6.28318530718f);
                    pitch=std::clamp(pitch+desktop::mouse.radians(false,gain),-.42f,.78f);
                }else
#endif
                {
                yaw-=float(int16_t(stick>>32))*(.072f/156.f);
                pitch=std::clamp(pitch-float(int16_t(stick>>48))*(.045f/156.f),-.42f,.78f);
                }
            }
            tick=now;
            const float reach=distance*std::cos(pitch);
            return {at[0]+reach*std::sin(yaw),at[1]+distance*std::sin(pitch),at[2]+reach*std::cos(yaw)};
        }
    } room;
    static std::optional<Vec> flatter(Vec eye,Vec at,float goal){
        const float dx=eye[0]-at[0],dz=eye[2]-at[2],height=eye[1]-at[1];
        const float flat=std::hypot(dx,dz);
        if(height<1 || flat<1 || std::hypot(flat,height)>=goal-.5f)return {};
        const float reach=std::sqrt(goal*goal-height*height);
        return Vec{at[0]+dx*reach/flat,eye[1],at[2]+dz*reach/flat};
    }
    std::optional<Vec> clearance(PlusMemory& m,U cam,U eyePtr,U atPtr,U frame){
        namespace cd=MM3D::CameraDistance;
        const U game=m.Read(cam+0xa0).value_or(0);
        const U setting=m.Read(cam+0x154).value_or(0)>>16;
        const U mode=m.Read(cam+0x158).value_or(~0u)&65535;
        // The buried flower uses a fixed follow handler on some rows.
        // Apply input at publication even if the row cannot switch to 31.
        const auto target=orbitEnabled && game && cam==game+0x408 ?
            orbit.Target(m,cam,true,true) : std::nullopt;
        const bool flower=target && (*target)[1]==3 && (mode==0 || mode==5 || mode==15) &&
            (m.Read((*target)[0]+0x11db8).value_or(0)&0x100);
        const bool manual=flower || (mode==0 && setting==0x39 && m.Read(0x667894+12*setting)==0x401);
        auto stop=[&]()->std::optional<Vec>{room={};return {};};
        if(!orbitEnabled || !game || cam!=game+0x408 || (!manual && mode!=31) ||
           !MM3D::FormCamera::NormalParams(m,setting) ||
           ((m.Read(game+0x30).value_or(~0u)|m.Read(game+0x34).value_or(~0u))&512) ||
           MM3D::CameraLive::ScriptedCamera(m,0,nullptr,0))return stop();
        if(!target || m.Read((*target)[0]+0xdfc)!=0u ||
           !cd::GameplayDistanceView(m,cam,(*target)[0],0,setting,mode))return stop();
        const auto goal=MM3D::FormCamera::NormalRadius(m,1,(*target)[0],(*target)[1]);
        Vec eye,at;
        if(!goal || !cd::ReadVec(m,eyePtr,eye) || !cd::ReadVec(m,atPtr,at))return stop();
        if(!manual){
            room={};
            // A ceiling can clip an upward ray. Preserve the safe height
            // and retry at full distance. A wall can still shorten this ray.
            return flatter(eye,at,*goal);
        }
        const U scene=m.Read(game+0x148).value_or(~0u)&65535;
        if(room.cam!=cam || room.player!=(*target)[0] || room.scene!=scene || frame-room.tick>1)
            room={cam,(*target)[0],scene};
        if(!room.tick && !orbitInput())return {};
        auto desired=room.turn(eye,at,*goal,secondary,frame);
        // The follow-only camera already tells us the available headroom.
        // Avoid increasing the height just because the radius was restored.
        if(!flower && desired[1]>eye[1] && eye[1]>=at[1]){
            desired[1]=eye[1];
            const float rise=eye[1]-at[1];
            const float reach=std::sqrt(*goal * *goal-rise*rise);
            desired[0]=at[0]+reach*std::sin(room.yaw);
            desired[2]=at[2]+reach*std::cos(room.yaw);
        }
        return desired;
    }
    unsigned publications{},queries{},returns{},responses{};
    bool publish(Memory& ram,Context& cpu,U frame){
        namespace cd=MM3D::CameraDistance;
        PlusMemory m{ram};
        // The compiler stores only r0..r14. DekUI needs a real 16th slot
        // for the continuation. In particular, never alias the NZCV field.
        std::array<U,16> regs{};
        std::copy_n(cpu.r,15,regs.begin());
        const auto stack=regs[13];
        if(!m.Mapped(stack,0x70))return false;
        const bool smooth=cd::smooth_pullback.load();
        if(!smooth)wall={};
        const bool returning=m.Read(stack+0x28)==(stack^0x44495354u) && m.Read(stack+0x2c)==regs[4];
        std::optional<Vec> candidate;
        if(!returning)candidate=clearance(m,regs[4],regs[1],regs[2],frame);
        cd::Publish(m,regs,cpu.fp,cd::Retail,formOffset,viewHandoff,smooth?&wall:nullptr,frame,
                    candidate?&*candidate:nullptr);
        if(regs[15]!=cd::Retail.collision && regs[15]!=cd::Retail.look_at)return false;
        ++publications;
        queries+=regs[15]==cd::Retail.collision;
        returns+=regs[13]>stack;
        std::copy_n(regs.begin(),15,cpu.r);
        cpu.continuation=regs[15];
        return true;
    }
    bool orbitInput()const{
#ifdef _WIN32
        if(desktop::mouse.direct && (desktop::mouse.x||desktop::mouse.y))return true;
#endif
        return secondary!=0;
    }
    Wide secondary{};
    bool orbitEnabled{};
    void pad(PlusMemory& m,U state) const {
        if(state!=0x72a000 || !m.Mapped(state,0x50))return;
        U axes=secondary>>32,held=U(secondary)>>4;
        // Publish connected even when both axes are neutral. The pairing
        // controller checks this byte again on the next input sample.
        m.Write(state+0x14,(m.Read(state+0x14).value_or(0)&0xffffff00u)|1);
        m.Write(state+4,axes);
        m.Write(state+0x48,std::bit_cast<U>(float(int16_t(axes))/156.f));
        m.Write(state+0x4c,std::bit_cast<U>(float(int16_t(axes>>16))/156.f));
        constexpr U mask=0x0f000000;
        U previous=m.Read(state+0x20).value_or(0)&mask;
        U bits[]={held,held&~previous,previous&~held};
        for(U i=0;i<3;++i){
            const U addr=state+8+i*4;
            m.Write(addr,(m.Read(addr).value_or(0)&~mask)|bits[i]);
        }
    }
    U change(PlusMemory& m,U cam,U requested){
        // Route only ordinary walking and untargeted Deku flight through
        // the built-in orbit camera. Leave targeting, L and scripts in charge.
        if(orbitEnabled && requested<=31){
            auto target=orbit.Target(m,cam,true);
            U play=m.Read(cam+0xa0).value_or(0);
            U setting=m.Read(cam+0x154).value_or(0)>>16;
            U active=m.Read(cam+0x158).value_or(~0u)&65535;
            const U formFlags=target && (*target)[1]==3 ? m.Read((*target)[0]+0x11db8).value_or(0):0;
            const bool flying=(formFlags&0x2200) && requested==5;
            const bool flower=(formFlags&0x100) && m.Read((*target)[0]+0xdfc)==0u &&
                (requested==0 || requested==5 || requested==15);
            if(target && play && cam==play+0x408 && (requested==0 || flying || flower) &&
               freeRow(m,setting) && !MM3D::CameraLive::ScriptedCamera(m,0,nullptr,0) &&
               !((m.Read(play+0x30).value_or(~0u)|m.Read(play+0x34).value_or(~0u))&512) &&
               (active==31 || (orbitInput() && (active==0 || (active==5 && flying) || flower))))
                requested=31;
        }
        requested=orbit.RequestedMode(m,cam,requested);
        if(orbitEnabled)deku.Observe(m,cam,m.Read(cam+0x158).value_or(~0u)&65535,requested);
        orbit.ChangeMode(m,cam,requested);
        return requested;
    }
    MM3D::CameraLive::ProjectionHandoff handoff;
    unsigned loads{},adjusted{};
    // The 3DS camera projection is also used by actor simulation. Only
    // adjust a matching perspective matrix after the game finishes its
    // visibility walk. The rendered sky uses a different depth range.
    float focal{},ratio{1.f};
    void observe(Memory& ram,U view,U original){
        const U desired=project(ram,view,original);
        if(desired!=original)setLens(original,desired);
    }
    void setLens(U original,U desired){
        constexpr float rad=3.14159265358979323846f/360.f;
        focal=1.f/std::tan(std::bit_cast<float>(original)*rad);
        ratio=1.f/(focal*std::tan(std::bit_cast<float>(desired)*rad));
    }
    template<class Frame> unsigned present(Frame& frame){
        const float scale=std::exchange(ratio,1.f);
        if(!(scale>0.f && scale<1.f && std::isfinite(focal)))return 0;
        unsigned changed=0;
        for(auto& d:frame.draws){
            auto& p=d.params.projection;
            if(d.screen || p[3][2]!=-1.f || p[3][3]!=0.f ||
               !(std::abs(p[0][1]-focal)<.0005f*focal &&
                 std::abs(p[1][0]+.6f*focal)<.0005f*focal))continue;
            p[0][1]*=scale;
            p[1][0]*=scale;
            ++changed;
        }
        return changed;
    }

    bool configure(Memory& ram,unsigned value){
        degrees=native;
        ratio=1.f;
        if(value<native || value>maximum)return false;
        PlusMemory m{ram};
        if(!MM3D::CameraDistance::Matches(m,MM3D::CameraDistance::Retail))return false;
        if(!MM3D::CameraResponse::Matches(m,MM3D::CameraResponse::Retail))return false;
        if(value!=native && !MM3D::CameraLive::CodeMatches(m,0x18d414))return false;
        degrees=float(value);
        return true;
    }
    static bool playerMode(U setting,U mode){
        // Play can switch modes for as little as one ledge or a single
        // pad hop. Keep the same lens across third-person movement.
        switch(setting){
        case 1:case 2:case 4:case 5:case 12:case 17:case 30:
            break; // normal, water, mounted, Zora and dungeon cameras
        case 0x50:
            // SCENE0 takes over the still-visible walk into the exit,
            // before the next room swaps in its own camera.
            return mode==0;
        default:return false;
        }
        switch(mode){
        case 0:case 1:case 2:case 5: // walk, jump, roll/swim, Deku flight
        case 9:case 10:case 14:case 15: // lock, align, battle, flower
        case 16:case 17:case 18:case 19: // shield, charge, climb
        case 21:case 22:case 23:case 24: // fall, hang, move blocks
        case 25:case 26:case 28:case 31: // flight lock, Goron jump, charge, orbit
            return true;
        default:return false; // dialogue, first-person, aiming, unknown
        }
    }
    static bool gameplay(PlusMemory& m,U view){
        if(view<0x08000000 || view>=0x40000000 || (view&3) ||
           m.Read(MM3D::CameraLive::CameraPointer)!=view ||
           m.Read(view+4)!=0 || m.Read(view+8)!=400 ||
           m.Read(view+12)!=0 || m.Read(view+16)!=240)return false;
        const U ctx=m.Read(0x72f5c0).value_or(0);
        if(ctx<0x100000 || ctx>=0x40000000 || (ctx&3))return false;
        const U play=view-0x1f8;
        if(m.Read(ctx+0x16c)!=play || ((m.Read(play+0x13c).value_or(0)>>8)&255)!=4 ||
           m.Read(play+0xa78).value_or(~0u)>>16)return false;
        const U camera=play+0x408;
        const U player=m.Read(play+0x20dc).value_or(0);
        if(m.Read(camera+0xa0)!=play || player<0x08000000 || player>=0x40000000 ||
           (player&3) || m.Read(camera+0xa4)!=player ||
           (m.Read(player).value_or(0)&0xffffff)!=0x020000)return false;
        const U setting=m.Read(camera+0x154).value_or(0)>>16;
        const U mode=m.Read(camera+0x158).value_or(~0u)&0xffff;
        return playerMode(setting,mode) || (freeRow(m,setting) && playerMode(1,mode));
    }
    static U adjust(U original,float target){
        const float angle=std::bit_cast<float>(original);
        if(!(target>native && target<=maximum) || angle>=maximum)return original;
        // On leaving instrument mode the primary camera inherits the
        // subcamera's 70-degree lens. Preserve the return curve and its
        // endpoint instead of widening 70 again on the first frame back.
        if(angle>native)
            return std::bit_cast<U>(std::lerp(target,float(maximum),(angle-native)/(maximum-native)));
        return MM3D::CameraLive::ProjectionValue(original,target);
    }
    U project(Memory& ram,U view,U original){
        ++loads;
        PlusMemory m{ram};
        if(m.Read(MM3D::CameraLive::CameraPointer)!=view || !view ||
           m.Read(view+4)!=0 || m.Read(view+8)!=400 || m.Read(view+12)!=0 || m.Read(view+16)!=240)return original;
        const bool scripted=MM3D::CameraLive::ScriptedCamera(m,view,&handoff,publications-returns);
        if(!scripted && !gameplay(m,view))return original;
        const U value=adjust(original,scripted?MM3D::CameraLive::desired_cutscene_fov.load():degrees);
        adjusted+=value!=original;
        return value;
    }
};
}
