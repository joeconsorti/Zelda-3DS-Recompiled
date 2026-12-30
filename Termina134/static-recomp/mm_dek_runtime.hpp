// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mm3d/classic_double_time.h"
#include "mm3d/single_screen_text.h"
#include "mm_dek_bindings.hpp"
#include "mm3d/prices.h"
#include "mm_rumble.hpp"
#include "mm_aim.hpp"
#include "mm_owl_text.hpp"
#include "mm_time.hpp"
#include "mm3d/death_penalties.h"

namespace saria::port {
// Only explicit continuations inside routines that have been matched to US 1.1
// may be translated. Do not apply an offset to arbitrary guest pointers.
inline U dekContinuation(U target,U fallback){
    switch(target){
    case 0x161ae8:return 0x1619a0;
    case 0x192ae0:return 0x192984;
    case 0x5ab324:case 0x5ab328:case 0x5ab84c:case 0x5ad020:return target+0x170;
    case 0x1d82f8:case 0x1d8114:return target-0x230;
    case 0x60451c:case 0x604560:case 0x6045a8:return target+0x15c;
    default:return fallback;
    }
}
struct DekRuntime {
    FirstPerson aim;
    CycleClock clock;
    // Snapshot once per session. Opening settings in a shop must not change
    // the cost between the funds check and the debit.
    MM3D::DeathPenalties::RespawnSound respawn;
    U price=1;
    void purchase(PlusMemory& m,Context& c,U op,U pc){
        U index=op-priceBase;
        std::array<U,16> regs{};
        std::copy_n(c.r,15,regs.begin());
        MM3D::Prices::Execute(m,regs,index,price);
        std::copy_n(regs.begin(),14,c.r);
        if(priceCall(index)){
            c.r[14]=pc+4;
            c.continuation=changeWallet;
        }
    }
    MM3D::ClassicDoubleTime::Hook doubleTime;
    void dispatch(PlusMemory& m,MmHud& hud,Context& c,U op,U pc){
        auto& r=c.r;
        auto& book=hud.book;
        auto& rows=book.row_window;
        switch(op){
        case clockRate:case sceneRate:{
            namespace time=MM3D::FastTime;
            std::array<U,16> regs{};
            std::copy_n(r,15,regs.begin());
            if(op==clockRate){
                c.continuation=clock.update(m,regs)?0x17290c:pc+4;
                r[2]=regs[2];
            }else{
                clock={};
                time::Update(m,regs,time::FirstSVC+1,time::enabled.load(),false);
            }
            break;
        }
        case clockCopy:clock.copy(m,r);break;
        case npcRate:r[4]=r[1];clock.schedule(m,r[2],c.fp[0]);break;
        case deathSound:respawn.SceneInit(m,r);break;
        case continueDeath:{
            using namespace MM3D::DeathPenalties;
            std::array<U,16> regs{};
            std::copy_n(r,15,regs.begin());
            Continue(m,regs,world_ends.load(),advance_six_hours.load(),&respawn);
            const bool moon=regs[15]==NativeMoonCrash;
            r[14]=moon?0x16f908:pc+4;
            c.continuation=moon?0x1bfbc0:0x190940;
            break;
        }
        case titleMatrices:hud.startup.Enter(m,r[0]);r[5]=r[0];break;
        case titleBone:
            hud.startup.Matrix(m,r[5],r[4]);
            if(r[4]==3 && r[5] && hud.startup.skeleton==r[5])hud.titleLogoSubmitted=true;
            r[0]=m.Read(r[5]+12).value_or(0);break;
        case questCapture:
            book.Capture(m,r[0]);r[4]=r[0];break;
        case questBind:
            rows.Bind(m,r,MM3D::NativeNotebook::enabled.load());break;
        case questLeave:
            rows.Leave(m);r[0]=r[4];break;
        case questMark:
            c.continuation=pc+4;
            if(rows.phase!=MM3D::NotebookRows::Hook::BindPhase::Binding || r[13]!=rows.bind_sp){
                r[14]=pc+4;c.continuation=0x5b510c;
            }
            break;
        case questClose:
            c.fp[0]=MM3D::NotebookRows::CloseStartFrame(m,r[0],c.fp[16]);break;
        case questSync:{
            const U lr=r[14];
            if(lr==0x5b1360)r[14]=0x5b11f0;
            const bool synced=MM3D::NotebookRows::Hook::SyncVerticalSelection(m,r);
            r[14]=lr;
            if(!synced && rows.ImmediateScroll(m,r[0],r[2],r[3])){r[2]|=8;r[3]=0;}
            r[4]=r[0];break;
        }
        case scheduleLoad:
            book.schedule_rows.Enter(m,r[0]);r[4]=r[0];break;
        case scheduleStop:r[1]=0;r[2]=0;break;
        case scheduleAlarm:
            c.continuation=book.schedule_rows.PlaceAlarm(r[4],int32_t(r[0]),int32_t(r[5]),true)?pc+4:0x5ac294;
            break;
        case messageLookup:
            if(price>1)MM3D::Prices::Message(m,r[0],r[1],price);
            doubleTime.Message(m,r[0],r[1]);
            if(r[1]==0xc01){
                const U owner=r[0];
                r[0]=owlMessage(m,owner);
#ifndef __ANDROID__
                if(getenv("MM_OWL_TEST"))printf("Owl dialogue expanded=%d\n",r[0]!=owner);
#endif
            }else MM3D::SingleScreenText::Apply(m,r[0],r[1]);
            r[5]=r[2];break;
        case questEnd:case questRefresh:
        case songDialog:case songChoice:case songAccept:case songJump:{
            std::array<U,16> regs{};
            std::copy_n(r,15,regs.begin());
            if(op==questEnd)rows.FinishBind(m,regs,c.fp[0]);
            else if(op==questRefresh)rows.RefreshPage(m,regs,c.fp[0],MM3D::NotebookRows::enabled.load());
            else doubleTime.Handle(m,regs,op-songDialog);
            if(regs[14]!=r[14])regs[14]=dekContinuation(regs[14],r[14]);
            std::copy_n(regs.begin(),15,r);
            c.continuation=dekContinuation(regs[15],pc+4);
            break;
        }
        }
    }
};
}
