// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

public final class ScreenMapTest {
    public static void main(String[] args){
        for(int p:new int[]{ScreenMap.ITEMS,ScreenMap.MASKS,ScreenMap.GEAR,ScreenMap.MAP,
                ScreenMap.NOTEBOOK,ScreenMap.SCHEDULE,ScreenMap.GIVE_ITEM,ScreenMap.GIVE_MASK,
                ScreenMap.FILES,ScreenMap.DETAILS,ScreenMap.FILE_PROMPT})
            assert ScreenMap.pauseControls(p);
        for(int p:new int[]{ScreenMap.RESET,ScreenMap.RESET_WAIT,ScreenMap.MODAL})
            assert !ScreenMap.pauseControls(p);
        for(int width:new int[]{960,1280,1680,2560,1365})for(int height:new int[]{720,1080}){
            for(int page:new int[]{ScreenMap.GEAR,ScreenMap.MASKS,ScreenMap.ITEMS}){
                float scale=ScreenMap.fit(width,height,true,page);
                for(int x:new int[]{1,44,105,145}){
                    float span=ScreenMap.span(width,height,true);
                    float local=ScreenMap.pageX(page,(width-span*scale)/2+(x+16)*scale,width,scale,span);
                    assert Math.abs(local-x)<.001f;
                    assert ScreenMap.tab(local,232)==ScreenMap.tab(x,232);
                }
            }
        }
        int[] codes={10,12,1,0};
        for(int i=0;i<codes.length;++i){
            int button=ScreenMap.resetButton(ScreenMap.resetCenter(i),ScreenMap.RESET_Y);
            assert ScreenMap.resetCode(button)==codes[i];
        }
        assert ScreenMap.resetButton(31,204)==-1;
        assert ScreenMap.resetButton(141,180)==-1;
        assert ScreenMap.pause(ScreenMap.RESET,141,204)==-1;
        assert ScreenMap.pause(ScreenMap.RESET_WAIT,141,204)==-1;
        for(int p:new int[]{ScreenMap.FILES,ScreenMap.DETAILS}){
            assert ScreenMap.menuButton(p,380,216)==TouchMap.A;
            assert ScreenMap.menuButton(p,380,228)==TouchMap.B;
            assert ScreenMap.menuButton(p,240,190)==-1;
        }
        for(int p:new int[]{ScreenMap.GIVE_ITEM,ScreenMap.GIVE_MASK}){
            assert ScreenMap.menuButton(p,22,216)==TouchMap.A;
            assert ScreenMap.menuButton(p,84,216)==TouchMap.B;
            assert ScreenMap.pause(p,51,122)>=0;
            assert ScreenMap.pause(p,390,205)==-1;
        }
        assert ScreenMap.pause(ScreenMap.GIVE_ITEM,22,179)==(290|(29<<16));
        assert ScreenMap.notebookDirection(8,-8)==0;
        assert ScreenMap.notebookDirection(0,14)==1<<12;
        assert ScreenMap.notebookDirection(-3,-24)==1<<10;
        assert ScreenMap.notebookDirection(13,2)==1<<11;
        assert ScreenMap.notebookDirection(-16,-2)==1<<13;
        for(int p:new int[]{ScreenMap.NOTEBOOK,ScreenMap.SCHEDULE}){
            assert ScreenMap.menuButton(p,380,191)==TouchMap.Y;
            assert ScreenMap.menuButton(p,380,202)==TouchMap.X;
            assert ScreenMap.menuButton(p,380,214)==TouchMap.A;
            assert ScreenMap.menuButton(p,380,227)==TouchMap.B;
            assert ScreenMap.menuButton(p,200,212)==-1;
        }
        for(int[] panel:new int[][]{{1600,1200},{1280,720},{1920,1080},{2560,1440},{3840,2160},{2400,1080},{2400,900},{900,1800}}){
            int w=panel[0],h=panel[1];
            for(boolean expand:new boolean[]{false,true}){
                float spanFile=ScreenMap.span(w,h,expand);
                float unit=Math.min(w/spanFile,h/240f);
                float edge=(w+spanFile*unit)/2;
                for(int p:new int[]{ScreenMap.FILES,ScreenMap.DETAILS}){
                    assert ScreenMap.fileButton(p,w,h,expand,edge-12*unit,h*.5f+96*unit)==TouchMap.A;
                    assert ScreenMap.fileButton(p,w,h,expand,edge-12*unit,h*.5f+110*unit)==TouchMap.B;
                    assert ScreenMap.fileButton(p,w,h,expand,edge+unit,h*.5f+110*unit)==-1;
                    assert ScreenMap.fileButton(p,w,h,expand,w*.5f,h*.5f+110*unit)==-1;
                }
                for(int page:new int[]{ScreenMap.MASKS,ScreenMap.ITEMS,ScreenMap.NOTEBOOK,ScreenMap.SCHEDULE,ScreenMap.MAP,ScreenMap.FILES,ScreenMap.MODAL,ScreenMap.RESET,ScreenMap.RESET_WAIT}){
                    float scale=ScreenMap.fit(w,h,expand,page);
                    float selected=expand?Math.max(320,Math.min(240f*32/9,240f*w/h)):240f*16/9;
                    boolean panelPage=page>=ScreenMap.GEAR&&page<=ScreenMap.MAP||ScreenMap.book(page);
                    float span=panelPage?selected:Math.max(432,selected);
                    float expected=Math.min(w/selected,h/240f)*(panelPage?1:Math.min(1,selected/432));
                    if(ScreenMap.book(page)){
                        for(float left:new float[]{27,80,114}){
                            boolean change=left>106 || (left<54)!=(page==ScreenMap.NOTEBOOK);
                            assert ScreenMap.notebookFooter(page,left+400-selected,227,selected)==(change?TouchMap.Y:-1);
                        }
                        float k=Math.min(1,(selected-124)/220);
                        assert ScreenMap.notebookFooter(page,396-175*k,228,selected)==TouchMap.X;
                        assert ScreenMap.notebookFooter(page,396-80*k,228,selected)==TouchMap.A;
                        assert ScreenMap.notebookFooter(page,396-18*k,228,selected)==TouchMap.B;
                        float x=(w+selected*scale)/2-20*scale;
                        assert ScreenMap.menuButton(page,ScreenMap.pageX(page,x,w,scale,selected),214)==TouchMap.A;
                    }
                    assert Math.abs(scale-expected)<.0001f;
                    assert scale>0&&scale*(panelPage?span:432)<=w+.001f&&scale*240<=h+.001f;
                }
            }
        }
        for(int[] panel:new int[][]{{1248,1972},{1848,2448},{1080,2400},{1800,1800}})
            for(int flip=0;flip<2;flip++){
                int w=panel[flip],h=panel[1-flip];
                float fit=Math.min(w/400f,h/240f);
                for(int u:new int[]{0,40,200,359,399})for(int v:new int[]{0,120,239}){
                    int point=ScreenMap.game(w,h,w/2f+(u-199.5f)*fit,h/2f+(v-119.5f)*fit);
                    assert point==(u|(v<<16));
                }
                assert ScreenMap.game(w,h,w/2f-200*fit-1,h/2f)==-1;
                assert ScreenMap.game(w,h,w/2f,h/2f+120*fit+1)==-1;
            }
        for(int page:new int[]{ScreenMap.MASKS,ScreenMap.ITEMS}){
            for(int j=0;j<4;j++){
                int count=page==ScreenMap.MASKS?6:5;
                for(int i=0;i<count;i++){
                    int x=page==ScreenMap.MASKS?25+i*42:32+i*48,y=28+j*48;
                    boolean masks=page==ScreenMap.MASKS;
                    float s=masks?.5529f:.57f;
                    assert ScreenMap.pause(page,s*(x+.5f)-(masks?10.9f:12.7f),84.4f+s*(y+.5f))==(x|y<<16);
                }
                assert ScreenMap.pause(page,3.3f+j*37.73f,53)==(ScreenMap.SLOT_X[j]|ScreenMap.SLOT_Y[j]<<16);
            }
            assert ScreenMap.pause(page,300,125)==-1;
        }
        assert ScreenMap.tab(0,225)==ScreenMap.GEAR;
        assert ScreenMap.tab(55,225)==ScreenMap.MASKS;
        assert ScreenMap.tab(107,225)==ScreenMap.ITEMS;
        assert ScreenMap.tab(145,225)==ScreenMap.MAP;
        for(int i=0;i<4;i++){
            assert ScreenMap.tabAt(136*i,68)==ScreenMap.GEAR+i;
            assert ScreenMap.tabAt(136*i+135.9f,1)==ScreenMap.GEAR+i;
        }
        assert ScreenMap.tabAt(-1,1)==0 && ScreenMap.tabAt(544,1)==0;
        assert ScreenMap.tabAt(1,69)==0 && ScreenMap.tabAt(1,0)==0;
        assert ScreenMap.tab(103,199)==0 && ScreenMap.tab(241,220)==0;
        for(int i=0;i<4;i++){
            float x=17.51f+i*27.73f;
            for(float y:new float[]{181,193.72f,206})
                assert ScreenMap.pause(ScreenMap.GEAR,x,y)==(290|(29+47*i)<<16);
            assert ScreenMap.pause(ScreenMap.GEAR,x,53)!= (290|(29+47*i)<<16);
            assert ScreenMap.pause(ScreenMap.GEAR,x,166)==-1;
            assert ScreenMap.pause(ScreenMap.GEAR,x,215)==-1;
        }
        for(int x:new int[]{28,33,99,145,230,238})for(int y:new int[]{29,36,77,116,168})
            assert ScreenMap.pause(ScreenMap.GEAR,-11.3f+(x+.5f)*.55f,40.6f+(y+.5f)*.55f)==(x|y<<16);
        assert ScreenMap.pause(ScreenMap.MAP,120,98)==-1;
        for(int i=0;i<3;++i){
            int y=70+52*i;
            assert ScreenMap.pause(ScreenMap.FILES,79.2f+160.5f*.75f,30.6f+(y+.5f+11.7f*i)*.75f)==(160|y<<16);
        }
        assert ScreenMap.pause(ScreenMap.DETAILS,325f,130.1f)==(160|88<<16);
        assert ScreenMap.pause(0,200,177)==-1;
        assert ScreenMap.pause(ScreenMap.MODAL,200,177)==-1;
        for(int y:new int[]{70,177}){
            int hit=ScreenMap.pause(ScreenMap.FILE_PROMPT,DekLayout.FILE_SELECT_4_X+160.5f*DekLayout.FILE_SELECT_4_SCALE,
                                     DekLayout.FILE_SELECT_4_Y+(y+.5f)*DekLayout.FILE_SELECT_4_SCALE);
            assert hit==(160|y<<16);
        }
        assert ScreenMap.pause(ScreenMap.MODAL,38,177)==-1;
        assert ScreenMap.pause(ScreenMap.SONGS,6,30)==(22|107<<16);
        assert ScreenMap.pause(ScreenMap.SHORT_SONGS,48,39)==(84|107<<16);
        assert ScreenMap.pause(ScreenMap.SONGS,26,203)==(208|199<<16);
        assert ScreenMap.pause(ScreenMap.SHORT_SONGS,26,224)==-1;
        System.out.println("PASS native file plate, action, grid, slots, tabs, popup and letterbox bounds");
    }
}
