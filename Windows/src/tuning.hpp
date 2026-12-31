// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "port/render/item_rings.hpp"
#include "oot3d/hd_font.h"
#include "oot3d/rumble.h"
#ifdef TERMINA_BOOT
#include "port/reveal_clock.hpp"
#include "mm_hud.hpp"
#include "port/plus_pointer.hpp"
#include "mm_dialogue_options.hpp"
#include "mm_dek_sites.hpp"
#include "mm_roll_run.hpp"
#include "mm_pause.hpp"
#include "mm3d/camera_response.h"
#include "mm3d/classic_saving.h"
#include "mm3d/fast_time.h"
#include "mm3d/prices.h"
#include "mm3d/first_person_aim.h"
#include "mm3d/stick_controls.h"
#include "mm3d/rumble.h"
#include "mm3d/owl_sword.h"
#include "mm3d/death_penalties.h"
#include "mm3d/classic_double_time.h"
#include "mm3d/camera_distance.h"
#include "mm3d/camera_live.h"
#include "mm3d/form_camera.h"
#include "mm3d/bottle_healing.h"
#include "mm3d/bomber_approach.h"
#include "mm3d/owl_intro.h"
#include "mm3d/difficulty.h"
#else
#include "oot3d/dialogue_speed.h"
#include "oot3d/textbox_layout.h"
#include "port/render/hyrule_chart.hpp"
#endif
namespace saria::port {
inline void desktopTuning(Platform& app,const desktop::Options& prefs){
#ifdef TERMINA_BOOT
#include "mm-tuning.inc"
#else
#include "oot-tuning.inc"
#endif
}
inline void desktopPicture(Device& gpu,const desktop::Options& o){
    using namespace desktop;
    gpu.expand=o[k_expand];
    gpu.resolution=o[k_enhanced]?std::max(2,o[k_resolution]):1;
#ifdef TERMINA_BOOT
    gpu.shadowSize=Device::Picture::shadowPixels(o[k_shadowSize]);
#else
    constexpr U sizes[]={256,512,768,1024,1536,2048};
    gpu.shadowSize=sizes[o[k_shadowSize]];
#endif
    gpu.features=(o[k_bloom]&&o[k_glowStrength]?Device::Bloom:0)|
        (o[k_ao]&&o[k_aoStrength]?Device::Ambient:0)|
        (o[k_shadows]&&o[k_shadowStrength]?Device::Shadows:0)|
        (o[k_groundMist]?Device::Mist:0)|(o[k_grass]?Device::Grass:0)|(o[k_fxaa]?Device::FXAA:0);
    auto& p=gpu.picture;
#ifdef TERMINA_BOOT
    const int values[]={o[k_glowStrength],o[k_glowThreshold],o[k_glowRadius],o[k_glowLevel],
                        o[k_aoStrength],o[k_shadowStrength],o[k_fxaaStrength],o[k_wind]};
    p=Device::Picture::fromControls(values);
    gpu.features=p.enabled(gpu.features);
    p.aoOnly=o[k_aoOnly]&&(gpu.features&Device::Ambient);
    if(p.aoOnly)gpu.features&=~(Device::Bloom|Device::FXAA|Device::Shadows|Device::Mist);
#else
    p.ao=o[k_aoStrength]*.01f;
    p.glow=o[k_glowStrength]*.01f;
    p.threshold=o[k_glowThreshold]*.01f;
    p.radius=o[k_glowRadius]*.01f;
    p.level=o[k_glowLevel];
    p.shadow=o[k_shadowStrength]*.01f;
    p.wind=o[k_wind]*.01f;
    p.fxaa=o[k_fxaaStrength]*.01f;
#endif
    p.mistHeight=o[k_mistHeight];
    p.mistCoverage=o[k_mistCoverage];
    p.mistDensity=o[k_mistDensity]*.01f;
    p.mistRange=Device::Picture::mistDistance(fogStep*o[k_mistDistance50]);
}
}
