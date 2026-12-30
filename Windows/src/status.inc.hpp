// SPDX-License-Identifier: GPL-2.0-or-later
    using Bar=void(*)(HWND,int,const wchar_t*,const wchar_t*);
    Bar bar=nullptr;
    int actionBar=-1;
    bool verbose=false;
    void hideBar(){if(bar)bar(window,-1,L"",L"");monitorAt=0;}
    void fps(){
        if(!window||!bar)return;
#ifdef TERMINA_BOOT
        if(atlasOpen){if(monitorAt)hideBar();return;}
#endif
        DWORD now=GetTickCount(),elapsed=now-monitorAt;
        if(monitorAt&&elapsed<500)return;
        DWORD presented=beat.renders.load(),generated=beat.generated.load();
        int flags=(options[desktop::k_meter]?4:0)|(verbose?8:0);
        wchar_t label[128]=L"",line[128]=L"";
        if(flags&4){
            if(monitorAt){
                swprintf(label,128,L"Output %.1f  ·  Game %.1f  ·", (presented-lastDisplay)*1000./elapsed,(frames-lastGame)*1000./elapsed);
                swprintf(line,128,L"Interp %.1f",(generated-lastInterpolated)*1000./elapsed);
                if(verbose)swprintf(line,128,L"Interp %.1f   ·   %ld × %ld   ·   %u Hz",
                    (generated-lastInterpolated)*1000./elapsed,LONG(beat.width),LONG(beat.height),unsigned(beat.refresh));
            }else wcscpy(label,options[desktop::k_interp]?L"Interpolation on":L"Interpolation off");
        }
        bar(window,flags,label,line);
        monitorAt=now;lastDisplay=presented;lastInterpolated=generated;lastGame=frames;
    }
    void toolbar(Platform& app){
        int command=actionBar;actionBar=-1;
        if(command==3){verbose=!verbose;monitorAt=0;return;}
        if(!gpu||!window||command<0||command>2)return;
        if(command==0)return;
        screen.stop();
        if(command==2){
            using Save=void(*)(HWND);
            if(auto save=(Save)GetProcAddress(GetModuleHandleW(nullptr),"saveReport")){
                beat.stage="settings";vibration(0);sound.suspend(true);hideBar();
                save(window);sound.suspend(false);beat.stage="game-loop";
            }
        }else if(command==1){
            options.v[desktop::k_interp]^=1;
            options.save();
        }
        dx=dy=0;suppressButtons=true;monitorAt=0;
        screen.run(*gpu,window,options[desktop::k_interp]);
    }
