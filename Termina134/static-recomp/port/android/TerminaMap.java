// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import static java.lang.Math.*;

// Anchors on a 2048 × 1152 grid shared by both versions of the painting. The native owl ID, never
// the drawing order or nearest neighbour, is passed back to the game.
final class TerminaMap {
    // A cycle day begins at 06:00 and includes the following midnight.
    static float cyclePosition(int day,int minute){
        return (1440*(Math.max(1,Math.min(3,day))-1)+Math.floorMod(minute-360,1440))/4320f;
    }
    static final int BROWSE=1, FLY=2, QUESTION=3;
    static final int MODE=0, OWLS=1, AREA=2, MAPS=3, CURSOR=4, CHOICE=5,
        DAY=6, MINUTE=7, HEALTH_MAX=8, HEALTH=9, MAGIC_MAX=10, MAGIC=11,
        FAIRIES=12, HUD=13, SCENE=14, SLOT=15, RESTORED=16, COUNT=17;
    static final int BACK=10, PREVIOUS=11, NEXT=12, CHANGE=13, ACCEPT=14;
    static final int ALL=0, ACTIVE=1, MARKED=2;
    static final String[] regions={"Central Termina","Southern Termina","Northern Termina","Southwest Termina","Great Bay","Ikana"};
    // Restored pixels are packed as disjoint, opaque windows into the 4K image.
    // Two rectangles follow the edge of the snow line without touching Ikana.
    static final class Patch {
        final int bit,x,y,w,h;
        final String asset;
        Patch(int bit,String asset,int x,int y,int w,int h){
            this.bit=bit;this.asset=asset;this.x=x;this.y=y;this.w=w;this.h=h;
        }
    }
    static final Patch[] patches={
        new Patch(1,"termina_swamp",1568,1432,1032,728),
        new Patch(2,"termina_snowhead",1576,88,1224,720),
        new Patch(2,"termina_goron",2800,88,456,488),
        new Patch(4,"termina_bay",48,960,592,520),
        new Patch(8,"termina_ikana",2912,688,928,768)
    };
    static final class Place {
        final int id,region;
        final float x,y,previewX,previewY,previewWidth;
        final String name,detail;
        Place(int id,int region,int x,int y,int u,int v,int span,String name,String detail){
            this.id=id;this.region=region;this.x=x/2048f;this.y=y/1152f;
            previewX=u/2048f;previewY=v/1152f;previewWidth=span/2048f;
            this.name=name;this.detail=detail;
        }
    }
    static final Place[] places={
        new Place(0,4,532,644,496,636,398,"Great Bay Coast","On the beach east of the Marine Research Lab."),
        new Place(1,4,520,878,415,851,390,"Zora Cape","South of the coast, across the water from Zora Hall."),
        new Place(2,2,1067,159,1069,119,488,"Snowhead","A narrow mountain pass leads to the temple."),
        new Place(3,2,1085,353,1095,310,428,"Mountain Village","The mountain crossroads north of Termina Field."),
        new Place(4,0,1064,615,1064,590,465,"Clock Town","At the foot of the Clock Tower in South Clock Town."),
        new Place(5,3,933,704,895,680,494,"Milk Road","The road leading west into Romani Ranch."),
        new Place(6,1,1170,871,1156,888,450,"Woodfall","A crater above the swamp, near Woodfall Temple."),
        new Place(7,1,1050,824,1069,855,382,"Southern Swamp","The landing near the Swamp Tourist Center."),
        new Place(8,5,1594,517,1571,534,461,"Ikana Canyon","The river valley west of Stone Tower."),
        new Place(9,5,1852,564,1831,565,456,"Stone Tower","The high eastern ruins overlooking Ikana Canyon."),
        new Place(-1,3,812,703,815,711,361,"Romani Ranch","At the far end of Milk Road."),
        new Place(-1,2,1550,165,1534,150,374,"Goron Village","East of Mountain Village, beyond the twin islands."),
        new Place(-1,1,954,1051,963,1045,386,"Deku Palace","On the southern edge of the swamp."),
        new Place(-1,4,568,401,553,400,382,"Pirates’ Fortress","Off the northern shore of Great Bay."),
        new Place(-1,0,1249,642,1236,628,320,"Astral Observatory","On the eastern side of Termina Field."),
        new Place(-1,0,926,588,961,609,777,"Termina Field","The roads around Clock Town connect the four regions."),
        new Place(-1,4,388,635,405,634,302,"Marine Research Lab","On the water just west of the coast."),
        new Place(-1,4,167,684,170,684,379,"Great Bay Temple","Offshore, west of the Marine Research Lab."),
        new Place(-1,5,1386,518,1401,497,344,"Ikana Graveyard","The burial grounds on the western approach to Ikana."),
        new Place(-1,1,1318,816,1326,792,339,"Magic Hags’ Potion Shop","In the eastern swamp by the Woods of Mystery."),
    };
    static final int[] home={4,7,3,5,0,8};
    int mode,owls,maps,area,focus,filter,location=-1;
    float zoom=1, cx=.5f, cy=.5f;
    float width=1,height=1;
    final float[] sx=new float[16],sy=new float[16];
    int stamps;
    boolean active(int i){return i>=0 && i<10 && (owls&(1<<i))!=0;}
    boolean visible(int i){
        if(i<0 || i>=places.length+stamps)return false;
        if(i>=places.length)return mode==BROWSE && filter!=ACTIVE;
        if(mode!=BROWSE || filter==ACTIVE)return active(i);
        return filter==ALL && (active(i) || (maps&(1<<places[i].region))!=0);
    }
    // GlobalContext.scene identifies a place, not a precise player position.
    // Leave the location dot off in unlisted interiors and on flight maps in other areas.
    private static int location(int scene){
        switch(scene){
        case 0x37:return 0;
        case 0x38:case 0x33:case 0x4c:return 1;
        case 0x5c:case 0x21:return 2;
        case 0x50:case 0x5a:case 0x2c:return 3;
        case 0x6c:case 0x6d:case 0x6e:case 0x6f:case 0x70:case 0x63:return 4;
        case 0x22:return 5;
        case 0x46:case 0x1b:return 6;
        case 0:case 0x45:case 0x57:return 7;
        case 0x13:case 0x55:return 8;
        case 0x58:case 0x59:case 0x16:case 0x18:return 9;
        case 0x35:case 0x10:return 10;
        case 0x48:case 0x4d:case 0x32:return 11;
        case 0x2b:case 0x3e:return 12;
        case 0x14:case 0x23:case 0x3b:return 13;
        case 0x29:return 14;
        case 0x2d:return 15;
        case 0x2f:return 16;
        case 0x49:return 17;
        case 0x43:return 18;
        case 0x0a:return 19;
        default:return -1;
        }
    }
    int current(){return location;}
    float x(int i){return i<places.length?places[i].x:sx[i-places.length];}
    float y(int i){return i<places.length?places[i].y:sy[i-places.length];}
    boolean update(int[] data){
        int before=mode;
        mode=data[MODE];owls=data[OWLS];maps=data[MAPS];area=data[AREA];
        location=mode==0?-1:location(data[SCENE]);
        boolean start=mode!=0 && (before==0 || (mode==BROWSE)!=(before==BROWSE));
        if(start){
            zoom=1;cx=cy=.5f;
            filter=mode==BROWSE?ALL:ACTIVE;
            focus=mode==BROWSE?current():data[CURSOR];
            if(mode==BROWSE && !visible(focus) && area>=0 && area<home.length)focus=home[area];
        }
        if(mode==QUESTION){
            focus=data[CURSOR];
            if(!active(focus)){focus=-1;return start;}
        }
        if(mode!=0 && (start || focus>=0) && !visible(focus))first();
        return start;
    }
    void first(){
        focus=-1;
        for(int i=0;i<places.length+stamps;i++)if(visible(i)){focus=i;break;}
    }
    void cycleFilter(){
        if(mode!=BROWSE)return;
        filter=(filter+1)%3;
        if(!visible(focus))first();
        reveal();
    }
    void move(float dx,float dy){
        if(focus<0){first();reveal();return;}
        double score=Double.MAX_VALUE;
        int pick=focus;
        for(int i=0;i<places.length+stamps;i++){
            if(i==focus || !visible(i))continue;
            float a=(x(i)-x(focus))*width,b=(y(i)-y(focus))*height;
            float forward=dx*a+dy*b;
            if(forward<.01f)continue;
            double next=(a*a+b*b)/forward;
            if(next<score){score=next;pick=i;}
        }
        focus=pick;reveal();
    }
    void reveal(){
        if(!visible(focus))return;
        cx=clamp(cx,x(focus)-.32f/zoom,x(focus)+.32f/zoom);
        cy=clamp(cy,y(focus)-.32f/zoom,y(focus)+.32f/zoom);
        bound();
    }
    static float clamp(float value,float lo,float hi){return max(lo,min(value,hi));}
    void bound(){
        float pad=.5f/zoom;
        cx=clamp(cx,pad,1-pad);cy=clamp(cy,pad,1-pad);
    }
    float px(float u){return width*(.5f+(u-cx)*zoom);}
    float py(float v){return height*(.5f+(v-cy)*zoom);}
    float u(float px){return cx+(px/width-.5f)/zoom;}
    float v(float py){return cy+(py/height-.5f)/zoom;}
    void magnify(float factor,float px,float py){
        float ax=u(px),ay=v(py);
        zoom=clamp(factor*zoom,1,4);
        cx+=ax-u(px);cy+=ay-v(py);bound();
    }
    void pan(float dx,float dy){
        cx+=dx/(width*zoom);cy+=dy/(height*zoom);bound();
        if(mode==BROWSE && zoom>1)focus=-1;
    }
    int hit(float x,float y,float radius){
        int index=-1;
        for(int i=0;i<places.length+stamps;i++)if(visible(i)){
            float distance=(float)hypot(px(x(i))-x,py(y(i))-y);
            if(distance<radius){radius=distance;index=i;}
        }
        return index;
    }
    boolean stamp(float u,float v){
        if(mode!=BROWSE || !(u>=0 && u<=1 && v>=0 && v<=1))return false;
        for(int i=0;i<stamps;i++)if(hypot(px(u)-px(sx[i]),py(v)-py(sy[i]))<23){
            --stamps;sx[i]=sx[stamps];sy[i]=sy[stamps];focus=-1;return true;
        }
        if(stamps>=sx.length)return false;
        if(filter==ACTIVE)filter=ALL;
        sx[stamps]=u;sy[stamps]=v;focus=places.length+stamps++;
        return true;
    }
}
