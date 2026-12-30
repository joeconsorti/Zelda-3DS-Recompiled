// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../runtime.hpp"

namespace saria::port {
// US Rev 1 SDK routine boundaries. The offline tool pins the full image
// digest before installing these replacements. No probing at runtime.
enum Import : U {
    AppStart=0x10000, Mount, Priority, Fatal,
    Activate,
    OpenDisplay,
    RegisterDisplay,
    BootQueue,
    AssetSize,
    FileOpen,
    FileClose,
    FileLength,
    FileRead,
    BeginSettings,
    EndSettings,
    Region,
    ReadSettings,
    OpenInput,
    EnableMotion,
    ReadMotionHistory,
    ReadOrientation,
    EnableAcceleration,
    ReadAcceleration,
    ResetOrientation,
    PublishBuffer,
    OfflineStart,
    OfflineMode,
    AppReady,
    UpdateSound,
    ReadPad,
    ReadTouch,
    SetSurface,
    WaitDisplay,
    DrawIndexed,
    SetUniforms,
    MountSaves,
    StopAudioGroup,
    InstallEffect,
    EffectCallback,
    RemoveEffect,
    UpdateGroups,
    PoseMesh,
    EmitMesh,
    PlayCue,
    StartNature, SetNature, StopNature,
    SetMusicVariable,
    FindSoundSource, StartSound, RefreshSound, StopSoundId, SoundIdPlaying,
    SetSourceVariable, BeginInstrument, SetInstrument, SetNote, SetVibrato,
    ClockTicks, LocalCalendar, Sleep, ThreadIdentity, HeapCapacity, HeapUsage,
    ResizeHeap, ResizeLinear, InitEvents, SignalEvent,
    FinishView, CopyBuffer, PresentFrame,
    CreateEvent, SetEvent, ClearEvent, WaitEvents, CloseEvent, WaitAddress,
    OpenPool, ClosePool, AllocateFront, AllocateBack, ReleaseBlock, PoolUsage,
    OpenHeap, CloseHeap, AllocateHeap, ReleaseHeap, InstallReverb,
    OpenRegion, ReserveRegion, ReleaseRegion, AcquireLock, ExitApplication,
    SelectFog, ClearFog, StageColor, OpenSoundArchive,
    UpdateMaterialColors, UpdateMaterialMatrix, UpdateProjector, UpdateMaterialImage,
    StreamSeek, StreamRead, StreamLength, StreamResize, StreamWrite, CommitSaves,
    StartRegions, StartArenas, DropReservation, PrepareExit,
    DefaultAllocate, DefaultRelease, InitializeHeap, FinalizeHeap,
    GuardEnter, GuardLeave, DirectEnter, DirectLeave, PoolEnter, PoolLeave, RegionEnter, RegionLeave,
    MusicPlaying, MusicId, StopMusic, PauseMusic, ResumeMusic,
    OpenRomCache, EnableRomCache, TrimRomCache, CloseRomCache,
    CloseDisplay, AcquireDisplay, ReleaseDisplay, SaveDisplay, RestoreDisplay, ShowDisplay,
    DrawObject, DrawUi, ReleaseMesh, QueueAsset, Unmount, ProcessIdentity, SelectMaterial,
    ReadEffectCallback, DisableAcceleration, StoreMesh=0xfff804,
};
struct Binding { U pc; Import function; };
inline constexpr Binding imports[]={
    {0x467068,UpdateMaterialColors}, {0x2dd4c0,UpdateMaterialMatrix},
    {0x4547bc,UpdateProjector}, {0x466f28,UpdateMaterialImage},
    {0x47d68c,SelectFog}, {0x2dd6d0,ClearFog}, {0x31448c,StageColor},
    {0x41652c,StartRegions}, {0x4160ec,StartArenas}, {0x302118,DropReservation},
    {0x301f9c,PrepareExit}, {0x301f34,ExitApplication},
    {0x30198c,OpenRegion}, {0x2ff634,ReserveRegion}, {0x30e404,ReleaseRegion},
    {0x30e288,AcquireLock}, {0x3351e8,AcquireLock},
    {0x30af40,GuardEnter}, {0x2da58c,GuardEnter},
    {0x30aedc,GuardLeave}, {0x2da528,GuardLeave}, {0x2c4464,GuardLeave},
    {0x2e5d60,DirectEnter}, {0x2e5cfc,DirectLeave},
    {0x2ff560,PoolEnter}, {0x2ff508,PoolLeave},
    {0x303ddc,RegionEnter}, {0x303e50,RegionLeave},
    {0x30dd64,CreateEvent}, {0x30dbd4,WaitEvents},
    {0x33de14,DefaultAllocate}, {0x313ce0,DefaultAllocate},
    {0x33ddd4,DefaultRelease}, {0x3525d4,DefaultRelease},
    {0x328428,InitializeHeap}, {0x311284,FinalizeHeap},
    {0x423010,OpenHeap}, {0x465f70,CloseHeap},
    {0x3222dc,AllocateHeap}, {0x31e210,ReleaseHeap},
    {0x3016f0,OpenPool}, {0x477cd0,ClosePool},
    {0x2c36ec,AllocateFront}, {0x2eab8c,AllocateBack},
    {0x2ff4d8,ReleaseBlock}, {0x41a5cc,PoolUsage},
    {0x4538b8,LocalCalendar},
    {0x100064,ThreadIdentity}, {0x30794c,ProcessIdentity},
    {0x416554,HeapCapacity},
    {0x416564,HeapUsage},
    {0x301fc4,ResizeHeap},
    {0x302058,ResizeLinear},
    {0x417c9c,InitEvents},
    {0x310148,SignalEvent},
    {0x30e604,Sleep},
    {0x403a5c,PlayCue},
    {0x485390,SetSourceVariable},
    {0x2cfd74,BeginInstrument},
    {0x2cfd24,SetInstrument},
    {0x2cfcf0,SetNote},
    {0x2cfe00,SetVibrato},
    {0x2bff8c,FindSoundSource},
    {0x452fd4,StartSound},
    {0x453050,RefreshSound},
    {0x48961c,StopSoundId},
    {0x4896d4,SoundIdPlaying},
    {0x356018,SetMusicVariable},
    {0x366684,MusicId}, {0x32c800,MusicPlaying}, {0x3655d0,StopMusic},
    {0x3ff928,PauseMusic}, {0x3ff94c,ResumeMusic},
    {0x47d868,StartNature},
    {0x2d0190,SetNature},
    {0x34bdb8,StopNature},
    {0x454760,StoreMesh}, {0x408cdc,ReleaseMesh},
    {0x466e0c,EmitMesh},
    {0x466f58,PoseMesh},
    {0x2dd070,UpdateGroups},
    {0x485a34,InstallReverb},
    {0x485560,RemoveEffect},
    {0x309d64,EffectCallback}, {0x2e240c,ReadEffectCallback},
    {0x485a14,InstallEffect},
    {0x30b488,StopAudioGroup},
    {0x2fc0c8,MountSaves},
    {0x307c94,SetUniforms},
    {0x313444,DrawIndexed},
    {0x3101dc,WaitDisplay},
    {0x401860,SetSurface},
    {0x44b248,ReadTouch},
    {0x437b98,ReadPad},
    {0x41acc0,OpenSoundArchive},
    {0x31fe84,UpdateSound},
    {0x2d3444,AppReady},
    {0x41bb30,OfflineMode},
    {0x417d2c,OfflineStart},
    {0x453f44,PublishBuffer},
    {0x436690,ResetOrientation},
    {0x2fa45c,ReadAcceleration},
    {0x4370b0,EnableAcceleration}, {0x44a4f8,DisableAcceleration},
    {0x41b6c0,ReadOrientation},
    {0x2fe0f0,ReadMotionHistory},
    {0x423298,EnableMotion},
    {0x41b514,OpenInput},
    {0x435f8c,ReadSettings},
    {0x435fd8,Region},
    {0x44a114,EndSettings},
    {0x44a04c,BeginSettings},
    {0x30ec4c,StreamSeek}, {0x30ecfc,StreamRead}, {0x304714,StreamLength},
    {0x435e60,StreamResize}, {0x435eb4,StreamWrite}, {0x2fbfa8,CommitSaves},
    {0x435a2c,FileRead},
    {0x2eb030,FileLength},
    {0x30d614,FileClose},
    {0x30d580,FileOpen},
    {0x324fd0,AssetSize},
    {0x3027dc,BootQueue},
#ifndef SARIA_VERIFY_VIEWS
    {0x30f4d0,DrawObject}, {0x3fbba8,DrawUi},
    {0x300240,FinishView},
    {0x2df380,CopyBuffer},
    {0x311954,PresentFrame},
#endif
    {0x3018cc,OpenRomCache}, {0x3018b8,EnableRomCache},
    {0x456f74,TrimRomCache}, {0x498f34,CloseRomCache}, {0x498f40,CloseRomCache},
    {0x485abc,CloseDisplay}, {0x485a54,AcquireDisplay}, {0x485a90,ReleaseDisplay},
    {0x2ce734,SaveDisplay}, {0x489e5c,RestoreDisplay}, {0x401924,ShowDisplay},
    {0x401f1c,RegisterDisplay},
    {0x401730,OpenDisplay},
    {0x40218c,Activate},
    {0x416194,AppStart},
    {0x419a0c,Mount}, {0x306e40,QueueAsset}, {0x40a490,Unmount},
    {0x41bd54,Priority},
    {0x3351b4,Fatal},
};
// Some SDK clock reads and yields are inlined into game functions. Only
// bind the specified operation in the pinned input image. Preserve each
// instruction's predicate and continuation in the generated code.
inline U nativeSite(U pc,U word) {
    // The mesh builder calls a material-specific virtual method. Capture
    // its arguments and continue into the statically linked target in r3.
    if(pc==0x452648 && word==0xe12fff33)return SelectMaterial;
#ifdef SARIA_VERIFY_VIEWS
    // In the host comparison build, observe view and copy calls and
    // also run their original routines to obtain an independent reference.
    if(word>>24==0xeb){
        const U target=pc+8+U(int32_t(word<<8)>>6);
        if(target==0x300240)return FinishView;
        if(target==0x2df380)return CopyBuffer;
    }
#endif
    if(word>>28<15)switch(word&0x0fffffff){
    case 0x0f000003:return ExitApplication;
    case 0x0f000028:return ClockTicks;
    case 0x0f00000a:return Sleep;
    case 0x0f000018:return SetEvent;
    case 0x0f000019:return ClearEvent;
    case 0x0f000023:return CloseEvent;
    case 0x0f000022:return WaitAddress;
    }
    return 0;
}
inline U lookup(U pc) {
    for (auto item:imports) if(pc==item.pc)return item.function;
    return 0;
}
}
