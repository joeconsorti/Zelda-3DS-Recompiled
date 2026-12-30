#pragma once
#include "port/bindings.hpp"
#include "mm_dek_bindings.hpp"
namespace saria::port {
constexpr U immediatePlane=0xfff109;
constexpr U circlePad=0xfff10f,cameraMode=0xfff110,orbitEntry=0xfff111,orbitRadius=0xfff112;
constexpr U cameraProjection=0xfff10a;
constexpr U menuPass=0xfff113;
// AOT call sites for the three SDK views. The lower pass is HUD input,
// never a drawable view. Only the main eye owns the output surface.
constexpr U collectHud=0xfff11e,finishMain=0xfff11f,discardEye=0xfff120;
constexpr U changeHP=0xfff116,defense=0xfff117,spawnDrop=0xfff118;
constexpr U potion=0xfff119,fairyRelease=0xfff11a,fairyRevive=0xfff11b;
constexpr U bomberState=0xfff11c,bomberApproach=0xfff11d;
constexpr U cameraResponse=0xfff114,cameraPublish=0xfff115;
constexpr U hudBegin=0xfff10b,hudEnd=0xfff10c,messageBegin=0xfff10d,messageEnd=0xfff10e;
constexpr U prepareStream=0xfff121, streamPrepared=0xfff122, playPreparedStream=0xfff123;
constexpr U startArchiveSound=0xfff106, currentStream=0xfff107, stopStream=0xfff108;
constexpr U loadSoundGroup=0xfff102,releaseSaves=0xfff103,nameApplet=0xfff104,infraredInit=0xfff105;
inline U freshLookup(U pc){
    switch(pc){
    case 0x1d536c:return infraredInit;
    case 0x5d017c:return nameApplet;
#ifdef TERMINA_DIRECT
    case 0x5ea054:return StoreMesh;
#endif
#ifndef TRACE_APT
    case 0x1043d4:return AppStart;
#ifndef TRACE_FS
    case 0x105730:return Mount;
#ifndef TRACE_SAVES
    case 0x12d1f0:return MountSaves;
    case 0x13c120:return CommitSaves;
    case 0x13c20c:return releaseSaves;
#endif
    case 0x124784:return Activate;
    case 0x12f430:return OpenDisplay;
    case 0x12f748:return RegisterDisplay;
    case 0x164d90:return SetSurface;
    case 0x137634:return WaitDisplay;
    case 0x5c6ea0:return StreamResize;
    case 0x5c6ee8:return StreamWrite;
    case 0x151548:return FileOpen;
    case 0x161f78:return FileLength;
    case 0x120e14:return FileRead;
    case 0x1515dc:return FileClose;
    case 0x108a10:return Priority;
#ifndef TRACE_DSP
#ifndef TRACE_READY
    case 0x12fe90:return AppReady;
#endif
    case 0x17bf64:return startArchiveSound;
    case 0x179578:return prepareStream;
    case 0x19189c:return streamPrepared;
    case 0x1b394c:return playPreparedStream;
    case 0x1e0f84:return currentStream;
    case 0x1c0770:return FindSoundSource;
    case 0x1c030c:return RefreshSound;
    case 0x1c0280:return StartSound;
    case 0x1e1078:return StopSoundId;
    case 0x109f14:return UpdateSound;
    case 0x1666bc:return RemoveEffect;
    case 0x193b54:return InstallEffect;
    case 0x1938f0:return EffectCallback;
    case 0x1458c4:return loadSoundGroup;
    case 0x135a6c:return OpenSoundArchive;
#endif
    case 0x15bab8:return PresentFrame;
#ifndef TRACE_VIEWS
    case 0x180aec:return CopyBuffer;
    case 0x115a30:return FinishView;
    case 0x141a34:return SetUniforms;
#endif
    case 0x12f5c4:return PublishBuffer;
    case 0x12f5c8:return PublishBuffer;
    case 0x151b7c:return Sleep;
    case 0x108328:return OpenInput;
    case 0x1c1cb4:return ReadPad;
    case 0x130568:return ReadTouch;
    case 0x122a84:return EnableAcceleration;
    case 0x130850:return ReadAcceleration;
    case 0x114af0:return EnableMotion;
    case 0x114760:return ResetOrientation;
    case 0x121f88:return ReadMotionHistory;
    case 0x1144ec:return ReadOrientation;
    case 0x1219dc:return BeginSettings;
    case 0x121ab0:return EndSettings;
    case 0x12dc84:return ReadSettings;
    case 0x1622b0:return Region;
#endif
#endif
    case 0x1081d4:return InitEvents;
    case 0x182534:return WaitEvents;
    case 0x1bed60:return CreateEvent;
    case 0x11d8a4:return ThreadIdentity;
    case 0x12a17c:return ProcessIdentity;
    default:return 0;
    }
}
}
namespace saria::port {
constexpr U arenaTrace=0xfff100,constructors=0xfff101;
// US 1.1 translations of DekUI MenuPageSwitch's eight guarded sites.
// The converter does not include the UI library. The session checks both tables.
constexpr U menuSite=0xffff90,dashInput=0xfff310,dashSpeed=0xfff311;
constexpr U photoPack=0xfff312,photoTile=0xfff313;
inline U pageBinding(U pc,U word){
    switch(pc){
    case 0x104da4:return word==0xe1a04000?menuSite:0;
    case 0x10fd78:return word==0xe12fff32?menuSite+1:0;
    case 0x1619a4:return word==0xe1a04000?menuSite+2:0;
    case 0x5c2928:return word==0xeaefe1fa?menuSite+3:0;
    case 0x5c25d8:return word==0x1bef584a?menuSite+4:0;
    case 0x5a6164:return word==0xebefc967?menuSite+5:0;
    case 0x5a6060:return word==0xeddf0a32?menuSite+6:0;
    case 0x59747c:return word==0xebf1a414?menuSite+7:0;
    case 0x1f9e90:return word==0xe59f3144?dashInput:0;
    case 0x231e98:return word==0xe5d4020b?dashSpeed:0;
    case 0x120648:return word==0xe0851085?photoPack:0;
    case 0x15be30:return word==0xe1cd43f4?photoTile:0;
    default:return 0;
    }
}
inline bool freshRedirect(U site){
    if(site==photoPack || site==photoTile)return true;
    if(site>=menuSite && site<menuSite+8)return site==menuSite+1 || (site>=menuSite+3 && site!=menuSite+6);
    return dekRedirect(site) || site==cameraPublish || site==spawnDrop || site==bomberApproach;
}
inline U freshSite(U pc,U op){
#ifdef TERMINA_DIRECT
#ifndef TRACE_VIEWS
    if(pc==0x106ec0 && op==0xeb003ada)return collectHud;
    if(pc==0x106fd4 && op==0xeb003a95)return finishMain;
    if(pc==0x1070f8 && op==0xeb003a4c)return discardEye;
#endif
    if(U page=pageBinding(pc,op))return page;
    if(pc>=0x138504 && pc<=0x606ed8)if(U match=dekBinding(pc,op))return match;
    if(pc==0x21e34c && op==0xe0822004)return changeHP;
    if(pc==0x21e33c && op==0xb1a040c1)return defense;
    if(pc==0x22053c && op==0xe92d4070)return spawnDrop;
    if(pc==0x1e6c70 && op==0xe3a00d05)return potion;
    if(pc==0x2ac82c && op==0xe3a000a0)return fairyRelease;
    if(pc==0x21f140 && op==0xe3a000a0)return fairyRevive;
    if(pc==0x56dea0 && op==0xe1d508fc)return bomberState;
    if(pc==0x56e290 && op==0xe3a0100f)return bomberApproach;
    // Stock US Rev 1. Dispatch only on the displaced instruction, never
    // on the corresponding address in a patched executable.
    if(pc==0x11673c && op==0xe2880a01)return circlePad;
    if(pc==0x18b1c4 && op==0xe2804c01)return cameraMode;
    if(pc==0x181ac0 && op==0xeb000a7d)return cameraPublish;
    if((pc==0x46fd94 || pc==0x46fdc0) && op==0xe3a02001)return cameraResponse;
    if(pc==0x46fc30 && op==0xe1a04000)return orbitEntry;
    if(pc==0x4700a0 && op==0xe1a0200d)return orbitRadius;
    // Two primary S0 loads in the Rev 1 lens routine. Leave the
    // auxiliary projection and the camera object itself untouched.
    if((pc==0x18d414 || pc==0x18d428) && op==0xed940a06)return cameraProjection;
    // US Rev 1 layout and MessageWindow draw boundaries. These are
    // different from the corresponding Restoration trampoline sites.
    if(pc==0x1267ec && op==0xe1a04000)return menuPass;
    if(pc==0x1262c8 && op==0xe2842008)return hudBegin;
    if(pc==0x1262d4 && op==0xe5860000)return hudEnd;
    if(pc==0x161b54 && op==0xe2840008)return messageBegin;
    if(pc==0x161b5c && op==0xe28dd008)return messageEnd;
#endif
    if(pc==0x1413a8 && op==0xe58d7000)return immediatePlane;
    // Stream stop after the game has evaluated scene-specific exceptions.
    if(pc==0x1dc140 && op==0xe5a594fc)return stopStream;
#ifdef TERMINA_DIRECT
    // Keep the game's object traversal, visibility checks, and bone animation.
    // Replace the calls where the material, shape, then pose-group are issued.
    if(pc==0x5e6754 && op==0xebed69ad)return SelectMaterial;
    if(pc==0x5e944c && op==0xebed5e6f)return DrawObject;
    if(pc==0x5e9484 && op==0xebed5e61)return EmitMesh;
    if((pc==0x5e5d8c && op==0xebedc34e) || (pc==0x5e5d7c && op==0xebed317f))return DrawUi;
#endif
    if((op>>28)<15){
        const U shared=nativeSite(0,op);
        if(shared==ClockTicks || shared==Sleep)return shared;
    }
    if(pc==0x1f19b8 && op==0xebfde893)return QueueAsset;
    if(pc==0x106608 && op==0xfaffe69d)return arenaTrace;
    if(pc==0x100010 && op==0xfa000272)return constructors;
    return 0;
}
}
