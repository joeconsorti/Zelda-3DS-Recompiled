// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;
import static org.saria.termina.DekLayout.*;

/** Touch transform mirrors the viewport selection in Device::render. */
final class ScreenMap {
    static int game(int width,int height,float x,float y){
        if(width<=0||height<=0)return -1;
        float scale=Math.min(width/400f,height/240f);
        float u=(x-width*.5f)/scale+200,v=(y-height*.5f)/scale+120;
        return u>=0&&v>=0&&u<400&&v<240?(int)u|((int)v<<16):-1;
    }
    static final int GEAR=1,MASKS=2,ITEMS=3,MAP=4,FILES=5,DETAILS=6,MODAL=7,SONGS=8,OPTIONS=9,SHORT_SONGS=10,NOTEBOOK=11,SCHEDULE=12,GIVE_ITEM=14,GIVE_MASK=15;
    // Dedicated upper-screen reset prompt, separate from stock MODAL.
    static final int RESET=32, RESET_WAIT=33, FILE_PROMPT=34;
    static final int RESET_UP=15, RESET_DOWN=16;
    static final int[] RESET_KEYS={RESET_UP,RESET_DOWN,TouchMap.B,TouchMap.A};
    static int resetCenter(int column){return 9+44*column;}
    static final int RESET_Y=204;
    static int resetButton(float x,float y){
        if(Math.abs(y-RESET_Y)<=17)
            for(int i=0;i<RESET_KEYS.length;i++)
                if(Math.abs(x-resetCenter(i))<=20)return RESET_KEYS[i];
        return -1;
    }
    static int resetCode(int key){
        return key==RESET_UP?10:key==RESET_DOWN?12:key;
    }
    static final int[] SLOT_X={292,293,283,292},SLOT_Y={28,95,146,211};
    // Mirror Device::panelViewport. The DekUI margins are part of the
    // touchable area, including negative X on a 16:9 or folded display.
    static float span(int width,int height,boolean expand){
        return expand&&height>0?Math.max(320f,Math.min(240f*32/9,240f*width/height)):240f*16/9;
    }
    static boolean book(int page){return page==NOTEBOOK||page==SCHEDULE;}
    static boolean filePage(int page){return page==FILES||page==DETAILS||page==FILE_PROMPT;}
    static float fit(int width,int height,boolean expand,int page){
        if(width<=0||height<=0)return 0;
        float span=span(width,height,expand);
        float scale=Math.min(width/span,height/240f);
        return (page>=GEAR&&page<=MAP)||book(page)?scale:scale*Math.min(1f,span/432f);
    }
    // Inventory and tabs are pinned to the left edge. Map content stays
    // centered and its control buttons continue using physical coordinates.
    static float pageX(int page,float x,int width,float scale,float span){
        float local=(x-width*.5f)/scale;
        if(page>=GEAR&&page<=ITEMS)return local+span*.5f-16;
        if(book(page))return local+400-span*.5f;
        return local+200;
    }
    static boolean pauseControls(int page){
        return filePage(page) || page==GEAR || page==MASKS || page==ITEMS || page==MAP ||
               page==NOTEBOOK || page==SCHEDULE || page==GIVE_ITEM || page==GIVE_MASK;
    }
    // Both the map Canvas and the Vulkan sheet use four 136px pitches.
    static final int TAB_WIDTH=544;
    // Mirror InventorySkin in title units. The Give Item prompt keeps
    // the original layout and uses a separate touch transform.
    static final int GEAR_SHIFT=-44, QUEST_SHIFT=150;
    static int tabAt(float pixels,float fromBottom){
        if(pixels<0 || pixels>=TAB_WIDTH || fromBottom<=0 || fromBottom>68)return 0;
        return GEAR+(int)(pixels*4/TAB_WIDTH);
    }
    static int tab(float x,float y){
        return tabAt((x+16)*3,(240-y)*3);
    }
    private static int point(float u,float v){
        return u>=0&&v>=0&&u<320&&v<240?(int)u|((int)v<<16):-1;
    }
    // Four native DekUI prompts use a compact right-hand column. Extend
    // the targets horizontally without stealing the list or scroll track.
    // Same title coordinates as PauseLayout, relative to the right edge.
    static int notebookFooter(int page,float x,float y,float span){
        float left=x+span-400,right=400-x;
        if(left<0 || right<0 || y<652/3f || y>=240)return -1;
        if(left<122){
            if(left>=106 || (left<54)!=(page==NOTEBOOK))return TouchMap.Y;
            return -1;
        }
        float offset=(right-4)/Math.min(1,(span-124)/220);
        if(offset<=46)return TouchMap.B;
        if(offset<=140)return TouchMap.A;
        return offset<=220?TouchMap.X:-1;
    }
    static int menuButton(int page,float x,float y){
        if(x< -16||x>=416||y<0||y>=240)return -1;
        if(page==GIVE_ITEM || page==GIVE_MASK){
            if(y>=207 && x<120)return x<55?TouchMap.A:TouchMap.B;
            return -1;
        }
        if(page==NOTEBOOK || page==SCHEDULE){
            if(x<300 || y<185)return -1;
            if(y<197)return TouchMap.Y;
            if(y<209)return TouchMap.X;
            return y<221?TouchMap.A:TouchMap.B;
        }
        if(x<326)return -1;
        if(page==FILES||page==DETAILS)return y<197?-1:y<219?TouchMap.A:TouchMap.B;
        if(page==OPTIONS&&y>=216)return TouchMap.B;
        return -1;
    }
    // Invert FileLayout's independently anchored legend. File cards use
    // the existing 432-unit inverse and remain clickable in the center.
    static int fileButton(int page,int width,int height,boolean expand,float x,float y){
        if(width<=0||height<=0 || (page!=FILES && page!=DETAILS))return -1;
        float span=span(width,height,expand);
        float unit=Math.min(width/span,height/240f);
        float u=(x-width*.5f)/unit+408-span*.5f,v=(y-height*.5f)/unit+120;
        return u>=348 && u<408?menuButton(page,u,v):-1;
    }
    static int notebookDirection(float dx,float dy){
        // Discrete navigation lets the guest handle category headers, locked
        // rows and scrolling. Drag past the deadzone to hold a direction.
        if(Math.max(Math.abs(dx),Math.abs(dy))<9)return 0;
        if(Math.abs(dx)>Math.abs(dy))return 1<<(dx>0?11:13);
        return 1<<(dy>0?12:10);
    }
    static int pause(int page,float x,float y){
        if(!(x>=-16&&x<416&&y>=0&&y<240))return -1;
        if(page==RESET||page==RESET_WAIT)return -1;
        if(page==FILE_PROMPT)return point((x-FILE_SELECT_4_X)/FILE_SELECT_4_SCALE,
                                          (y-FILE_SELECT_4_Y)/FILE_SELECT_4_SCALE);
        if(page==MODAL)return -1; // routed reset has its own input state
        if(page==0)return -1; // no invisible touch panel during transitions
        if(page==SONGS||page==SHORT_SONGS){
            boolean full=page==SONGS;
            float scale=full?SONG_LIST_SCALE:WITHOUT_SCARECROW_SONG_LIST_SCALE;
            float gap=full?SONG_LIST_ROW_SPACING:WITHOUT_SCARECROW_SONG_LIST_ROW_SPACING;
            float dx=scale*(full?SONG_LIST_COLUMN_SPACING:WITHOUT_SCARECROW_SONG_LIST_COLUMN_SPACING);
            float sx=(full?SONG_LIST_X:WITHOUT_SCARECROW_SONG_LIST_X)+13*scale+dx*.5f;
            float sy=(full?SONG_LIST_Y:WITHOUT_SCARECROW_SONG_LIST_Y)+13*scale;
            int col=Math.round((x-sx)/dx),row=Math.round((y-sy)/gap);
            if(row<0||row>(full?6:5)||col<0||col>1)return -1;
            if(row==6&&Math.abs(x-sx-dx*.5f)>dx*.5f)return -1;
            int slot=Math.min(12,2*row+col);
            return point(slot<10?22+62*(slot%5):84+62*(slot-10),slot<5?107:slot<10?153:199);
        }
        if(page==FILES){
            float v=(y-FILE_SELECT_1_Y)/FILE_SELECT_1_SCALE;
            int row=Math.max(0,Math.min(2,Math.round((v-70)/(52+FILE_SELECT_STONE_SPACING))));
            return point((x-FILE_SELECT_1_X)/FILE_SELECT_1_SCALE,v-FILE_SELECT_STONE_SPACING*row);
        }
        if(page==DETAILS)return point((x-FILE_SELECT_3_X)/FILE_SELECT_3_SCALE,(y-FILE_SELECT_3_Y)/FILE_SELECT_3_SCALE);
        if(page==GIVE_ITEM || page==GIVE_MASK){
            boolean masks=page==GIVE_MASK;
            if(!masks && y>=ITEM_PRESENT_2_Y && y<ITEM_PRESENT_2_Y+56*ITEM_PRESENT_2_SCALE){
                int slot=Math.round(((x-ITEM_PRESENT_2_X)/ITEM_PRESENT_2_SCALE-29)/47);
                if(slot>=0&&slot<4)return point(290,29+47*slot);
            }
            float scale=masks?MASK_PRESENT_1_SCALE:ITEM_PRESENT_1_SCALE;
            return point((x-(masks?MASK_PRESENT_1_X:ITEM_PRESENT_1_X))/scale,
                         (y-(masks?MASK_PRESENT_1_Y:ITEM_PRESENT_1_Y))/scale);
        }
        if(page<GEAR||page>ITEMS)return -1;
        boolean gear=page==GEAR,masks=page==MASKS;
        if(gear){
            float questY=y-QUEST_SHIFT;
            if(questY>=GEAR_1_Y && questY<GEAR_1_Y+56*GEAR_1_SCALE)
                y=questY;
            else{
                y-=GEAR_SHIFT;
                if(y<GEAR_0_Y)return -1;
            }
        }
        if(y>=26&&y<71){
            float base=gear?260+GEAR_1_X+29*GEAR_1_SCALE:INVENTORY_BAR_X+32*INVENTORY_BAR_SCALE;
            int slot=Math.round((x-base)/(gear?47*GEAR_1_SCALE:INVENTORY_BAR_SPACING*INVENTORY_BAR_SCALE));
            if(slot<0||slot>=4)return -1;
            return gear?point(290,29+47*slot):point(SLOT_X[slot],SLOT_Y[slot]);
        }
        float s=gear?GEAR_0_SCALE:INVENTORY_PANEL_SCALE*(masks?INVENTORY_MASKS_SCALE:1);
        float u=(x-(gear?GEAR_0_X:INVENTORY_PANEL_X+(masks?INVENTORY_MASKS_X:0)))/s;
        float v=(y-(gear?GEAR_0_Y:INVENTORY_PANEL_Y+(masks?INVENTORY_MASKS_Y:0)))/s;
        return u<256&&v<200?point(u,v):-1;
    }
}
