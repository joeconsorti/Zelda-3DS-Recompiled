// SPDX-License-Identifier: GPL-2.0-or-later
#include "platform.hpp"
#include "plus_sites.hpp"
#include "plus_layout.hpp"
#include "pixels.hpp"
#include "oot3d/hd_font.h"
#include "oot3d/pause_prompt_assets.h"
#include "oot3d/android_touch_items.h"
#include "oot3d/dpad_assets.h"
#include "oot3d/world_map_assets.h"
#include "oot3d/dungeon_location_assets.h"
#include "oot3d/boss_title_assets.h"
#include "oot3d/title_prompt_assets.h"
#include "oot3d/shop_hint_assets.h"

namespace saria::port {
void loadPlusLayout(){
    using namespace OOT3D;
    LayoutSettings config;
    AuthoredScreenConfig::LoadMainGameMenus(config);
    AuthoredScreenConfig::LoadTitle(config);
    AuthoredScreenConfig::LoadDPad(config);
    PauseLayoutConfig::Load(config);
    // Match MM3D's 808 x 201 dialogue plate at 720p. OOT's plate has
    // different proportions. Only the background needs a width correction.
    config.setValue("Textboxes/scale",.843f);
    config.setValue("Textboxes/width",1.022f);
    Textboxes::LoadConfig(config);
    ControlSwap::enabled=true; // Keep the in-game instructions in sync with gameplay input.
    auto personal=SariaHud::AndroidDefaults();
    personal[UserHUD::DPad].x+=8.f;
    UserHUD::SetLayout(personal,false);
    HUD::Layout hud{};
    HUD::gameplay_touch_visible=false; // The mobile overlay publishes visibility after startup.
    SariaHud::LoadMinimap(config,personal,hud);
    HUD::MinimapBottomRight(hud[HUD::Minimap]);
    HUD::MinimapBottomRight(hud.outside_minimap);
    UserHUD::LoadAuthoredTitles(config,hud);
    UserHUD::LoadAuthoredNaviText(config,hud);
    HUD::LoadHDNumbers(config,hud);
    auto cluster=SariaHud::ReadButtonCluster(config,hud);
    // Leave the same safe inset for the outer ring as the opposite shortcuts.
    cluster.item_x-=9.f;
    HUDButtons::SetLayout(cluster,false);
    HUD::SetLayout(hud,false);

}

void loadPlusAssets(const Assets& pack){
    using namespace OOT3D;
    // All artwork comes from the same read-only pack as the game. The
    // portable + extractors verify the title-specific formats and sizes.
    auto file=[&](const std::string& path){
        Wide bytes{};
        auto src=saria_asset(&pack,path.c_str(),&bytes);
        return std::span<const unsigned char>{src,size_t(bytes)};
    };
    auto menu=[&](const char* name){return file(std::string("menu/01_US_ENGLISH/")+name+".ctxb");};
    auto publish=[]<class T>(Common::AtomicSharedPtr<const T>& slot,const std::optional<T>& data){
        slot.store(data?std::make_shared<const T>(*data):nullptr);
    };
    auto font=file("message/us/ltn16.qbf");
    HDFont::LoadArtwork(font);
    HDFont::LoadSystemArtwork(file("message/sys8.qbf"));
    // Use the pack's content key for both registration and lookup. The
    // glyph positions and ink come from the same assets as SariaUI+.
    auto registerText=[&](U w,U h,const auto& pixels,const std::vector<HDFont::TextGlyph>& glyphs){
        char key[64];
        const auto hash=textureKey(key,reinterpret_cast<const unsigned char*>(pixels.data()),w,h,0x14016752);
        HDFont::RegisterTextAtlas(w,h,hash,HDFont::MakeTextAtlas(font,w,h,glyphs),
                                  HDFont::MakeTextAtlas(font,w,h,glyphs,true));
    };
    // Startup runs on a native Android worker. Construct the large atlases
    // directly in their published storage, including their decoder outputs.
    const auto prompts=PausePrompts::MakeSharedAssets(file("message/parts.ctxb"),font,menu("menu_cursor00"));
    const auto title=TitlePrompt::MakeAssets(font,1);
    const auto status=FileStatusText::MakeSharedAssets(font);
    if(prompts){
        std::vector<HDFont::TextGlyph> glyphs;
        for(U row=0;row<PausePrompts::Text.size();++row)
            for(U i=0;i<prompts->lengths[row];++i){
                const auto& g=prompts->glyphs[row][i];
                glyphs.push_back({g.code,g.x,row*PausePrompts::TextRowHeight+2});
            }
        registerText(PausePrompts::TextWidth,PausePrompts::TextHeight,prompts->text,glyphs);
    }
    if(title){
        std::vector<HDFont::TextGlyph> glyphs;
        for(U i=0;i<title->length;++i)
            glyphs.push_back({U(TitlePrompt::Labels[UILanguage::Index(1)][i]),title->glyphs[i].x,2});
        registerText(TitlePrompt::Width,TitlePrompt::Height,title->pixels,glyphs);
    }
    if(status){
        std::vector<HDFont::TextGlyph> glyphs;
        for(const auto& g:status->glyphs)glyphs.push_back({g.code,g.x+1,g.y+2});
        registerText(FileStatusText::Width,FileStatusText::Height,status->pixels,glyphs);
    }
    PausePrompts::assets.store(prompts);
    publish(TitlePrompt::assets,title);
    FileStatusText::assets.store(status);
    publish(FileBackground::pixels,FileBackground::MakePixels(menu("common_bg01")));
    QuestChoice::pixels.store(QuestChoice::MakeSharedPixels(file("misc/us/english/ura.ctxb")));
    auto keep=file("actor/zelda_keep.zar");
    publish(FileParticles::pixels,FileParticles::MakePixels(keep));
    publish(ShopHint::pixels,ShopHint::MakePixels(keep));
    publish(LoadingIcon::pixels,LoadingIcon::MakePixels(file("misc/throbber.ctxb")));
    auto archive=[&](std::string root,std::u16string_view name){
        return file(root+std::string(name.begin(),name.end()));
    };
    auto bosses=std::make_shared<BossTitle::Pixels>();
    bool valid=true;
    for(unsigned i=0;i<BossTitle::Archives.size();i++)
        valid&=BossTitle::LoadTitle(*bosses,i,archive("actor/",BossTitle::Archives[i]),1);
    BossTitle::pixels.store(valid?bosses:nullptr);
    auto places=std::make_shared<DungeonLocation::Assets>();
    if(DungeonLocation::LoadPaper(*places,menu("hud_menu_title00"))){
        for(unsigned i=0;i<DungeonLocation::Archives.size();i++)
            DungeonLocation::LoadTitle(*places,i,archive("scene/",DungeonLocation::Archives[i]),1);
        DungeonLocation::assets.store(places);
    }
    const auto items=menu("icon_item_menu00"),top=menu("menu_top_parts00");
    if(DPad::ValidAtlas(items,512,512,0x675b,262144) &&
       DPad::ValidAtlas(top,512,256,0x80336752,262144)){
        auto lookup=[&](bool fromMenu,U x,U y){
            // DPad::MakeTexture addresses the texture from the bottom.
            y=(fromMenu?255u:511u)-y;
            const U offset=(y/8*64+x/8)*64+(DPad::Tiled(x,y)&63);
            return __builtin_bswap32(sample((fromMenu?top:items).data()+72,offset,
                                            fromMenu?0x80336752:0x675b));
        };
        for(U i=0;i<DPad::TextureCount;i++)DPad::textures[i].store(
            std::shared_ptr<const DPad::Pixels>(new DPad::Pixels(DPad::MakeTexture(i==1,lookup))));
        AndroidTouchItems::atlas_ready=true;
    }
    MapFrame::Cutout frameCut;
    WorldMap::Outline outline;
#include "outlines.inc"
    if(WorldMap::Valid(outline))WorldMap::outline.store(std::make_shared<const WorldMap::Outline>(outline));
    auto decode=[](std::uint64_t bits,unsigned x,unsigned y){
        U v=etc(reinterpret_cast<const unsigned char*>(&bits),x,y,false);
        return std::array{uint8_t(v),uint8_t(v>>8),uint8_t(v>>16)};
    };
    WorldMap::paper_image.store(WorldMap::ExtractPaper(menu("menu_map_parts00"),decode));
    const auto frame=file("misc/boss_goma.ctxb");
    if(MapFrame::ValidSource(frame)){
        auto source=std::make_shared<MapFrame::SourcePixels>();
        for(U y=0;y<MapFrame::SourceHeight;y++)for(U x=0;x<MapFrame::SourceWidth;x++){
            const auto at=72+((y/8)*128+x/8)*32+((y%8)/4*2+(x%8)/4)*8;
            (*source)[y*MapFrame::SourceWidth+x]=__builtin_bswap32(etc(frame.data()+at,x%4,y%4,false));
        }
        MapFrame::source_image.store(source);
        MapFrame::cut_image.store(MapFrame::Cut(*source,frameCut));
    }
}
}
