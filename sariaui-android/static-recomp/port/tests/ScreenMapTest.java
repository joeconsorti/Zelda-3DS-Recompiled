// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

public final class ScreenMapTest {
    public static void main(String[] args){
        for(int[] panel:new int[][]{{1600,1200},{1280,720},{1920,1080},{2560,1440},{3840,2160},{2400,1080},{2400,900},{900,1800}}){
            int w=panel[0],h=panel[1];
            for(boolean expand:new boolean[]{false,true}){
                float span=expand?Math.max(320f,Math.min(240f*32/9,240f*w/h)):240f*16/9;
                float unit=Math.min(w/span,h/240f);
                for(int u:new int[]{162,264})for(int v:new int[]{120,138,153}){
                    int point=ScreenMap.menu(w,h,expand,w/2f+(u+.5f-120f*16/9)*unit,h/2f+(v-119.5f)*unit,true);
                    assert point==(u|(v<<16));
                }
                assert ScreenMap.menu(w,h,expand,(w-span*unit)/2-1,h/2f,true)==-1;
                assert ScreenMap.menu(w,h,expand,w/2f,(h-240*unit)/2-1,true)==-1;
                for(int u:new int[]{100,213,300})for(int v:new int[]{70,120,191}){
                    int point=ScreenMap.chart(w,h,expand,w/2f+(u+.5f-120f*16/9)*unit,h/2f+(v-119.5f)*unit);
                    assert point==(u|(v<<16));
                }
                for(int v:new int[]{14,225}){
                    float y=h/2f+(v-119.5f)*unit;
                    assert ScreenMap.chart(w,h,expand,w/2f,y)==ScreenMap.pause(w,h,expand,false,w/2f,y);
                }
                float scale=Math.min(w*9f/16,h)/240;
                for(int u:new int[]{0,48,213,379,425})for(int v:new int[]{0,120,239}){
                    int point=ScreenMap.menu(w,h,expand,w/2f+(u+.5f-120f*16/9)*scale,h/2f+(v-119.5f)*scale);
                    assert point==(u|(v<<16));
                }
                assert ScreenMap.menu(w,h,expand,w/2f-214*scale,h/2f)==-1;
                assert ScreenMap.menu(w,h,expand,w/2f,h/2f+121*scale)==-1;
            }
        }
        // Check the authored tap coordinates after changing aspect and
        // output resolution. Internal scene scale never enters this mapping.
        for(int[] aspect:new int[][]{{4,3},{16,9},{21,9},{32,9},{20,9},{16,10},{1,1}}){
            for(int k:new int[]{60,80,120,160}){
                int w=k*aspect[0],h=k*aspect[1];
                float unit=Math.min(w/320f,h/240f),design=240f*16/9;
                float locked=Math.min(w/design,h/240f);
                float inset=(w-design*locked)/2;
                for(boolean inventory:new boolean[]{false,true}){
                    for(int u:new int[]{330,347}){
                        assert ScreenMap.pause(w,h,true,inventory,w+(u+.5f-design)*unit,h/2f-105.5f*unit)==(u|(14<<16));
                        assert ScreenMap.pause(w,h,false,inventory,inset+(u+.5f)*locked,h/2f-105.5f*locked)==(u|(14<<16));
                    }
                    for(int u:new int[]{25,76,126}){
                        assert ScreenMap.pause(w,h,false,inventory,inset+(u+.5f)*locked,h/2f+107.5f*locked)==(u|(227<<16));
                        assert ScreenMap.pause(w,h,true,inventory,(u+.5f)*unit,h/2f+107.5f*unit)==(u|(227<<16));
                    }
                    assert ScreenMap.pause(w,h,false,inventory,inset+12.5f*locked,h/2f)==(12|(120<<16));
                    assert ScreenMap.pause(w,h,false,inventory,inset-1,h/2f)==-1;
                    assert ScreenMap.pause(w,h,false,inventory,w/2f,h/2f-120*locked-1)==-1;
                }
                float grid=Math.min(unit,(w-152*unit)/(design-152));
                for(int u:new int[]{11,54,102,131})for(int v:new int[]{46,120,198,230})
                    assert ScreenMap.pause(w,h,true,(u+.5f)*unit,h/2f+(v-119.5f)*unit)==(u|(v<<16));
                assert ScreenMap.pause(w,h,true,w-(design-398.5f)*grid,h/2f+10.5f*grid)==(398|(130<<16));
                float map=Math.min(unit,w/design);
                assert ScreenMap.pause(w,h,false,27.5f*map,h/2f+10.5f*map)==(27|(130<<16));
                for(int u:new int[]{68,213,355})for(int v:new int[]{63,150,189})
                    assert ScreenMap.pause(w,h,false,w/2f+(u+.5f-design/2)*map,h/2f+(v-119.5f)*map)==(u|(v<<16));
                if(w>h*2){
                    assert ScreenMap.pause(w,h,true,w/2f,h/2f)==-1;
                    assert ScreenMap.pause(w,h,false,w/2f-(design/2-27)*map,h/2f)==-1;
                }
            }
        }
        assert ScreenMap.pause(0,0,true,0,0)==-1;
        for(int[] panel:new int[][]{{1248,1972},{1848,2448},{1080,2400},{1800,1800}})
            for(int flip=0;flip<2;flip++){
                int w=panel[flip],h=panel[1-flip];
                assert ScreenMap.lower(w,h,false,false,w/2f,h/2f)==-1;
                float fit=Math.min(w/400f,h/240f);
                for(int u:new int[]{0,40,200,359,399})for(int v:new int[]{0,120,239}){
                    int point=ScreenMap.game(w,h,w/2f+(u-199.5f)*fit,h/2f+(v-119.5f)*fit);
                    assert point==(u|(v<<16));
                }
                assert ScreenMap.game(w,h,w/2f-200*fit-1,h/2f)==-1;
                assert ScreenMap.game(w,h,w/2f,h/2f+120*fit+1)==-1;
                for(boolean dual:new boolean[]{false,true}){
                    boolean wide=w>h;
                    float units=dual?(wide?720:400):320,lines=dual&&!wide?480:240;
                    float scale=Math.min(w/units,h/lines);
                    float left=(w-scale*units)/2+(dual?(wide?400:40)*scale:0);
                    float top=(h-scale*lines)/2+(dual&&!wide?240*scale:0);
                    for(int u:new int[]{0,28,160,292,319})for(int v:new int[]{0,28,120,212,239}){
                        int point=ScreenMap.lower(w,h,dual,!dual,left+(u+.5f)*scale,top+(v+.5f)*scale);
                        assert point==(u|(v<<16));
                    }
                    assert ScreenMap.lower(w,h,dual,!dual,left-1,top+1)==-1;
                    assert ScreenMap.lower(w,h,dual,!dual,left+1,top+240*scale+1)==-1;
                }
            }
    }
}
