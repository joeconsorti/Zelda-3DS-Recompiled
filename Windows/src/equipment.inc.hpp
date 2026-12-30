// SPDX-License-Identifier: GPL-2.0-or-later
    void equipment(Platform& app){
        namespace Items=OOT3D::AndroidTouchItems;
        auto& data=finger.slots;
        if(!finger.showing||options[desktop::k_dual]){
            Items::requested_controls=0;
            return;
        }
        if(!data.loaded){
            data.loaded=true;
            Wide bytes=0;
            auto image=[&](const char* path,U height,U format){
                const auto* file=saria_asset(&app.assets,path,&bytes);
                if(!file||bytes!=72+512*height*(format==0x675b?1:2))return (const unsigned char*)nullptr;
                char key[64];textureKey(key,file+72,512,height,format);
                const auto* src=saria_asset(&app.assets,key,&bytes);
                return bytes==512*height*4?src:nullptr;
            };
            auto pixel=[](const unsigned char* rgba,U x,U y){
                const auto* c=rgba+4*(512*y+x);
                return U(c[3])<<24|U(c[0])<<16|U(c[1])<<8|c[2];
            };
            auto atlas=image("menu/01_US_ENGLISH/icon_item_menu00.ctxb",512,0x675b);
            if(!atlas)return;
            data.pixels.resize(512*560);
            for(U y=0;y<512;y++)for(U x=0;x<512;x++)data.pixels[512*y+x]=pixel(atlas,x,y);
            auto songs=image("menu/01_US_ENGLISH/menu_okarina_parts00.ctxb",256,0x675b);
            OOT3D::DPad::CopySongStones([&](U sx,U sy,U x,U y){
                return songs?pixel(songs,sx,sy):data.pixels[512*y+336+x];
            },[&](U x,U y,U argb){data.pixels[512*y+x]=argb;});
            if(auto top=image("menu/01_US_ENGLISH/menu_top_parts00.ctxb",256,0x80336752))
                for(U y=0;y<48;y++)for(U x=0;x<48;x++)data.pixels[512*(512+y)+x]=pixel(top,x+176,y);
            static_assert(Items::AmmoItems.size()<=16);
            for(auto item:Items::AmmoItems)data.counted[data.count++]=item.item;
            Items::atlas_ready=true;
            data.light=options[desktop::k_font]!=1;
        }
        if(data.pixels.empty())return;
        if(data.light!=(options[desktop::k_font]==1)){
            data.light=!data.light;
            auto& art=PauseArt::get(data.light);
            for(U n=0;n<10;n++){
                auto digit=art.glyphs['0'+n];data.left[n]=digit.left;data.advance[n]=digit.advance;
                for(U y=0;y<64;y++)for(U x=0;x<64;x++)
                    data.digits[n][y*64+x]=(*art.sheet)[(digit.y+y)*PauseArt::width+digit.x+x]&0xff000000;
            }
        }
        Items::requested_controls=(options[desktop::k_pad]?Items::DpadControl:0)|
            (options[desktop::k_labels]?0:Items::All);
        data.items=options[desktop::k_labels]?0:Items::snapshot.load();
        data.directions=options[desktop::k_pad]?Items::dpad_snapshot.load():0;
    }
