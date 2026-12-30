// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.graphics.*;
import static java.lang.Math.*;
import static org.saria.termina.ScreenMap.*;

/** The inventory and the atlas share a single set of brushes and tab metrics.
 * Rasterize the Vulkan sheets at session start. Only the live map draws
 * its header and navigation directly to a Canvas. Coordinates are 720p units. */
final class InventoryArt {
    // The sheet uses 720p layout units. Sample at the maximum 6x game
    // resolution (1440p) so live resolution changes never rebuild the UI.
    private static final int W=1024,H=600;
    static final int DENSITY=2, PIXEL_W=W*DENSITY, PIXEL_H=H*DENSITY;
    private static final int GOLD=0xffe9be77, LIGHT=0xffffefd2, DIM=0xffd3b694,
        INK=0xff25161a, BRONZE=0xff9b7047;
    private static final String[] NAMES={"","Gear","Masks","Items","Map"};
    private final Typeface font;
    private final Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF box=new RectF();
    private final Path star=new Path();
    private final Path[] symbols={null,new Path(),new Path(),new Path(),new Path()};
    private final Shader brass=new LinearGradient(0,0,0,78,0xff95633e,0xff50311e,Shader.TileMode.CLAMP);
    private final Shader selected=new LinearGradient(0,4,0,62,0xffb46740,0xff78351f,Shader.TileMode.CLAMP);
    private final Shader idle=new LinearGradient(0,6,0,62,0xff4b3228,0xff31201e,Shader.TileMode.CLAMP);

    InventoryArt(Typeface face){
        font=face;
        star.moveTo(0,-10);star.lineTo(3,-3);star.lineTo(9,0);star.lineTo(3,3);
        star.lineTo(0,10);star.lineTo(-3,3);star.lineTo(-9,0);star.lineTo(-3,-3);star.close();
        Path g=symbols[GEAR];
        g.moveTo(0,-14);g.quadTo(-7,-10,-12,-10);g.quadTo(-12,7,0,14);
        g.quadTo(12,7,12,-10);g.quadTo(7,-10,0,-14);g.close();
        Path m=symbols[MASKS];
        m.moveTo(-14,-9);m.quadTo(-6,-9,0,-4);m.quadTo(6,-9,14,-9);
        m.lineTo(12,1);m.quadTo(9,7,4,5);m.lineTo(0,10);m.lineTo(-4,5);
        m.quadTo(-9,7,-12,1);m.close();
        m.moveTo(-10,-3);m.quadTo(-6,-4,-3,1);m.quadTo(-8,2,-10,-3);
        m.moveTo(10,-3);m.quadTo(6,-4,3,1);m.quadTo(8,2,10,-3);
        Path bag=symbols[ITEMS];bag.moveTo(-6,-7);bag.lineTo(-6,-10);
        bag.quadTo(-6,-12,-3,-12);bag.lineTo(3,-12);bag.quadTo(6,-12,6,-10);bag.lineTo(6,-7);
        bag.moveTo(-12,-6);bag.lineTo(-12,10);bag.quadTo(-12,12,-9,12);bag.lineTo(9,12);
        bag.quadTo(12,12,12,10);bag.lineTo(12,-6);bag.moveTo(-3,4);bag.lineTo(-13,1);
        bag.lineTo(-13,-7);bag.lineTo(13,-7);bag.lineTo(13,1);bag.lineTo(3,4);
        Path map=symbols[MAP];
        map.moveTo(-13,-9);map.lineTo(-5,-13);map.lineTo(5,-9);map.lineTo(13,-13);
        map.lineTo(13,9);map.lineTo(5,13);map.lineTo(-5,9);map.lineTo(-13,13);map.close();
        map.moveTo(-5,-13);map.lineTo(-5,9);map.moveTo(5,-9);map.lineTo(5,13);
    }
    private void fill(int color){p.setShader(null);p.setColor(color);p.setStyle(Paint.Style.FILL);}
    private void shade(Shader shader){fill(-1);p.setShader(shader);}
    private void stroke(int color,float sw){fill(color);p.setStyle(Paint.Style.STROKE);p.setStrokeJoin(Paint.Join.ROUND);p.setStrokeWidth(sw);}
    private void rect(Canvas c,float x,float y,float w,float h,float r){
        box.set(x,y,x+w,y+h);c.drawRoundRect(box,r,r,p);
    }
    private void text(Canvas c,String s,float x,float y,float size,int color){
        fill(color);p.setTypeface(font);p.setTextAlign(Paint.Align.CENTER);p.setTextSize(size);
        c.drawText(s,x,y-(p.ascent()+p.descent())*.5f,p);
    }
    private void jewel(Canvas c,float x,float y,float scale,int color){
        c.save();c.translate(x,y);c.scale(scale,scale);fill(color);c.drawPath(star,p);c.restore();
    }
    private void icon(Canvas c,int page,float x,float y,float scale,int color){
        c.save();c.translate(x,y);c.scale(scale,scale);stroke(color,1.8f);c.drawPath(symbols[page],p);
        if(page==GEAR)jewel(c,0,0,.58f,color);
        if(page==ITEMS)rect(c,-3,0,6,6,1);
        c.restore();
    }
    private void header(Canvas c,float w,int page){
        shade(brass);c.drawRect(0,0,w,78,p);fill(GOLD);c.drawRect(0,76,w,78,p);
        fill(0xff3e2719);c.drawRect(0,73,w,76,p);
        fill(0x55e9be77);c.drawRect(0,72,w,73,p);
        if(book(page)){
            stroke(0xffffda91,2.3f);rect(c,26,19,31,38,4);
            for(int j=0;j<3;j++)c.drawLine(21,27+11*j,32,27+11*j,p);
            jewel(c,44,37,.91f,GOLD);
        }else icon(c,page,44,38,1.3f,0xffffda91);
        String title=book(page)?"Bombers' Notebook":page==MAP?(w==552?"Map":"Map of Termina"):NAMES[page];
        float size=book(page)?26:page==MAP?30:34;
        p.setTypeface(font);p.setTextSize(size);
        float x=80+p.measureText(title)*.5f;
        text(c,title,x,40,size,0x9030180d);text(c,title,x,38,size,LIGHT);
        float mid=book(page)?550:w==552?390:w*.5f;
        for(int i=-1;i<=1;i+=2){
            stroke(0xc6e9be77,1.4f);c.drawLine(mid+36*i,38,mid+147*i,38,p);
            jewel(c,mid+36*i,38,.58f,GOLD);jewel(c,mid+147*i,38,.3f,GOLD);
        }
        jewel(c,mid,38,1.8f,0xffffdb93);jewel(c,mid,38,.67f,0xff865637);
    }
    void light(Canvas c,float x,float y,boolean day){
        c.save();c.translate(x,y);
        if(day){
            for(int k=0;k<12;k++){stroke(0xffffd88b,2.5f);c.drawLine(0,-11,0,-16,p);c.rotate(30);}
            fill(0xfffb9b3c);c.drawCircle(0,0,9,p);fill(0xffffe59a);c.drawCircle(0,0,6,p);
        }else{
            Path m=new Path();m.moveTo(6,-12);m.cubicTo(-15,-17,-16,16,6,12);
            m.cubicTo(-5,9,-6,-8,6,-12);fill(0xffffe6b0);c.drawPath(m,p);jewel(c,7,-3,.48f,LIGHT);
        }
        c.restore();
    }
    private void tabs(Canvas c,int page){
        fill(0xff1e1212);c.drawRect(0,0,TAB_WIDTH,68,p);
        fill(0xff8f6239);c.drawRect(0,0,TAB_WIDTH,1,p);
        for(int i=1;i<=4;i++){
            float x=(i-.5f)*TAB_WIDTH/4;
            boolean active=page==i;
            float top=active?7:13,y=(top+62)/2;
            shade(active?selected:idle);rect(c,x-62,top,124,62-top,9);
            stroke(active?GOLD:BRONZE,active?2:1);rect(c,x-62,top,124,62-top,9);
            if(active)jewel(c,x,top,.8f,0xffffdb88);
            icon(c,i,x-39,y,.89f,active?0xffffde9c:DIM);
            text(c,NAMES[i],x+16,y,19,active?LIGHT:DIM);
        }
    }
    void mapBars(Canvas c,float w,float h,int day,int minute,String time){
        header(c,w,MAP);text(c,"Day "+day,w-177,38,21,LIGHT);
        light(c,w-107,38,minute>=360&&minute<1080);
        text(c,time,w-48,38,21,LIGHT);
        c.save();c.translate(0,h-68);tabs(c,MAP);c.restore();
    }
    private void slot(Canvas c,float x,float y,float size,float r,int edge,int bg){
        float h=size*.5f;
        fill(0x50301d17);rect(c,x-h-1,y-h+1,size+2,size+2,r);
        fill(bg);rect(c,x-h,y-h,size,size,r);
        stroke(edge,1.4f);rect(c,x-h,y-h,size,size,r);
        stroke(0x3dffffff,1);rect(c,x-h+3,y-h+3,size-6,size-6,max(1,r-2));
    }
    private void frame(Canvas c,float x,float y,float w,float h,int a,int b,int edge){
        fill(0x680c0605);rect(c,x-2,y+2,w+4,h+4,15);
        shade(new LinearGradient(0,y,0,y+h,a,b,Shader.TileMode.CLAMP));rect(c,x,y,w,h,14);
        stroke(edge,2);rect(c,x,y,w,h,14);
        stroke(0x69f3d3a1,1);rect(c,x+4,y+4,w-8,h-8,10);
    }
    private void panel(Canvas c,int page){
        // Frame and slot centres are in presentation pixels. Material UVs,
        // equipped states, ammunition and selection still come from the game.
        c.save();c.clipRect(0,0,462,574);c.translate(0,-78);
        shade(new RadialGradient(222,315,402,0xff714328,0xff281717,Shader.TileMode.CLAMP));
        c.drawRect(0,78,462,652,p);
        stroke(0x12e9be77,1.5f);
        for(int i=0;i<4;i++)c.drawCircle(231,410,180+20*i,p);
        for(int i=0;i<24;i++){
            c.save();c.translate(231,410);c.rotate(i*15);stroke(0x12e9be77,1.5f);
            c.drawLine(0,-183,0,-235,p);c.restore();
        }
        fill(0xffb48250);c.drawRect(460,78,462,652,p);
        boolean gear=page==GEAR;
        c.save();
        if(gear)c.translate(0,3*QUEST_SHIFT);
        frame(c,gear?45:5,85,gear?364:450,100,0xff583623,0xff311e19,0xffc79759);
        for(int i=0;i<4;++i){
            float cx=gear?100.53f+83.19f*i:57.9f+113.19f*i;
            slot(c,cx,132,gear?77:82,gear?10:(i==1||i==2)?41:13,0xffcba166,0xff241619);
        }
        c.restore();
        int trim=page==ITEMS?0xff86b9e8:page==MASKS?0xff72dcc6:0xffedc689;
        if(gear){
            for(int side:new int[]{-1,1}){
                stroke(0xffbf8b51,1.5f);
                c.drawLine(231+side*93,499,231+side*192,499,p);
                jewel(c,231+side*93,499,.8f,GOLD);
                jewel(c,231+side*192,499,.4f,GOLD);
            }
            text(c,"Quest Items",231,501,23,0xb3100809);
            text(c,"Quest Items",231,499,23,LIGHT);
            c.translate(0,3*GEAR_SHIFT);
            frame(c,13,236,435,362,0xffd1ad73,0xff977047,trim);
            stroke(0xff825830,4);
            for(int j=-1;j<=1;j+=2)for(int k=-1;k<=1;k+=2)
                c.drawLine(177.45f+76*j,390,177.45f,390+66*k,p);
            for(int[] xy:new int[][]{{33,29},{180,29},{230,29},{99,36},{53,77},{145,77},{99,116},
                {185,128},{225,128},{28,168},{62,168},{96,168},{130,168},{172,168},{205,168},{238,168}}){
                boolean round=xy[1]>=36&&xy[1]<=116;
                slot(c,14.1f+1.65f*xy[0],253.8f+1.65f*xy[1],xy[1]>=128?51:72,round?36:9,0xffffdd96,0xff5d432e);
            }
            Path heart=new Path();heart.moveTo(353,417);heart.cubicTo(292,373,337,343,353,371);
            heart.cubicTo(369,343,414,373,353,417);fill(0xff624630);c.drawPath(heart,p);
            stroke(0xffffd892,2);c.drawPath(heart,p);
        }else{
            for(int j=-1;j<=1;j+=2){
                stroke(0xffbf8b51,1.3f);c.drawLine(231+j*15,214,231+j*141,214,p);
                jewel(c,231+j*142,214,.4f,GOLD);
                c.drawLine(231+j*14,626,231+j*69,626,p);
            }
            jewel(c,231,214,1.14f,GOLD);jewel(c,231,214,.43f,INK);jewel(c,231,626,.68f,GOLD);
            boolean mask=page==MASKS;
            frame(c,9,238,442,363,mask?0xff216866:0xff304873,mask?0xff123a3a:0xff162840,trim);
            for(int j=0;j<4;++j)for(int i=0;i<(mask?6:5);++i)
                slot(c,mask?56.77f+69.6654f*i:64.62f+82.08f*i,mask?299.64f+79.6176f*j:301.08f+82.08f*j,
                    mask?65:74,10,mask?0xff539d91:0xff6587ad,mask?0xff0e3436:0xff101f36);
        }
        c.restore();
    }
    // Paired strokes give empty sockets a recessed mark. Draw these
    // separately so an occupied slot has only the game's original icon.
    private void questMarks(Canvas c){
        Path tear=new Path(),pendant=new Path(),mail=new Path();
        tear.moveTo(0,-19);tear.cubicTo(-3,-10,-14,0,-14,7);
        tear.cubicTo(-14,23,14,23,14,7);tear.cubicTo(14,0,3,-10,0,-19);
        tear.moveTo(-8,5);tear.quadTo(-9,10,-4,12);
        pendant.moveTo(-14,-18);pendant.lineTo(0,-7);pendant.lineTo(14,-18);
        pendant.moveTo(0,18);pendant.cubicTo(-29,0,-9,-12,0,-2);
        pendant.cubicTo(9,-12,29,0,0,18);
        mail.moveTo(-19,-12);mail.lineTo(0,3);mail.lineTo(19,-12);
        for(int pass=0;pass<2;pass++){
            c.save();c.translate(498,460+(pass==0?2:0));
            stroke(pass==0?0x609c704a:0xff100b0b,2.8f);
            c.drawPath(tear,p);
            c.translate(64,0);c.drawPath(pendant,p);
            c.translate(64,0);rect(c,-19,-12,38,25,3);c.drawPath(mail,p);
            c.translate(64,0);c.rotate(40);
            c.drawCircle(0,-11,8,p);c.drawLine(0,-3,0,20,p);
            c.drawLine(0,11,8,11,p);c.drawLine(0,18,7,18,p);
            c.restore();
        }
    }
    private void keys(Canvas c){
        for(int i=0;i<4;i++){
            float x=19+40*i;
            fill(0xff261716);rect(c,x-15,2,30,29,8);
            stroke(0xffffce79,1.8f);rect(c,x-15,2,30,29,8);
            text(c,new String[]{"I","X","Y","II"}[i],x,16,17,0xffffdc91);
        }
    }
    private void key(Canvas c,String key,float x,boolean round){
        float w=round?25:32;
        fill(0xff39241d);rect(c,x-w/2,20,w,26,round?13:6);
        stroke(GOLD,1);rect(c,x-w/2,20,w,26,round?13:6);
        text(c,key,x,33,15,LIGHT);
    }
    private void prompts(Canvas c){
        key(c,"L",22,false);key(c,"R",59,false);text(c,"Change tab",131,33,16,LIGHT);
        key(c,"A",222,true);text(c,"Choose",277,33,16,LIGHT);
        key(c,"B",348,true);text(c,"Return",404,33,16,LIGHT);
        for(int i=0;i<2;i++){
            float start=472+i*174;
            key(c,"ZR",start+20,false);text(c,"+",start+49,33,15,DIM);
            key(c,i==0?"X":"Y",start+74,true);
            text(c,i==0?"Equip to I":"Equip to II",start+131,33,16,LIGHT);
        }
    }
    // Packed rectangles are consumed in mm_inventory_skin.hpp. This sheet
    // contains only our own chrome. No game sprites are copied into it.
    private void notebook(Canvas c){
        // Both pages share a sheet. Their only static difference is the tab.
        header(c,W,NOTEBOOK);
        // Empty Schedule, under the live localized message.
        frame(c,5,84,450,53,0xff503529,0xff271819,GOLD);
        jewel(c,26,110,.52f,GOLD);jewel(c,434,110,.52f,GOLD);
        for(int active=0;active<2;active++){
            c.save();c.translate(active*400,148);
            fill(0xff1e1212);c.drawRect(0,0,400,68,p);
            fill(BRONZE);c.drawRect(0,0,400,1,p);
            for(int i=0;i<2;i++){
                float x=84+156*i,top=i==active?7:13;
                shade(i==active?selected:idle);rect(c,x-74,top,148,62-top,9);
                stroke(i==active?GOLD:BRONZE,1.6f);rect(c,x-74,top,148,62-top,9);
                if(i==active)jewel(c,x,top,.8f,LIGHT);
                text(c,i==0?"Event Notes":"Schedule",x,(62+top)/2,20,i==active?LIGHT:DIM);
            }
            key(c,"Y",343,true);c.restore();
        }
        // Vertical spine between the event ledger and its live detail card.
        fill(0xff1c1112);c.drawRect(0,226,W,H,p);
        for(int i=0;i<2;i++){
            float x=9+506*i;
            frame(c,x,234,500,356,i==0?0xff413024:0xff3b2822,0xff221719,0xff9c734b);
            for(int j=0;j<2;j++){
                float y=j==0?241:583;
                stroke(0x80d8a86c,1);c.drawLine(x+12,y,x+488,y,p);
                jewel(c,x+250,y,.49f,GOLD);
            }
        }
    }
    void drawSheet(Canvas c,int page){
        c.save();
        c.scale(DENSITY,DENSITY);
        paintSheet(c,page);
        c.restore();
    }
    private void paintSheet(Canvas c,int page){
        if(page==MAP){
            // One field, two rails and the same animated header/footer used
            // by inventory. Room disclosure and markers are live overlays.
            // Keep the region preview outside the floor plan. Both the
            // native rooms and the live markers draw above this grid.
            fill(0xff281917);c.drawRect(0,0,3,574,p);
            shade(new LinearGradient(0,6,0,568,0xff654e3c,0xff48352c,Shader.TileMode.CLAMP));
            rect(c,8,6,446,562,13);
            stroke(0xffbc915b,1.5f);rect(c,8,6,446,562,13);
            stroke(0x80d7ae77,1);rect(c,13,11,436,552,10);
            stroke(0x18ffd589,1);
            for(int i=1;i<16;i++)c.drawLine(14+i*27,14,14+i*27,560,p);
            for(int i=1;i<20;i++)c.drawLine(16,12+i*28,446,12+i*28,p);
            for(int y:new int[]{7,567})jewel(c,231,y,1,GOLD);
            c.save();c.translate(468,0);header(c,552,page);c.restore();
            fill(0xff281917);rect(c,470,242,126,302,15);
            stroke(BRONZE,2);rect(c,470,242,126,302,15);
            for(int y:new int[]{242,544})jewel(c,533,y,.85f,GOLD);
            fill(0xff160e0c);rect(c,620,246,96,56,9);
            stroke(0x88795737,1.5f);rect(c,620,246,96,56,9);
            fill(0xff1e1212);c.drawRect(610,333,1018,401,p);
            fill(BRONZE);c.drawRect(610,333,1018,334,p);
            text(c,"A   Zoom",790,367,19,LIGHT);
            text(c,"B   Back",942,367,19,LIGHT);
            // Reusable title plaque. The live location is typeset separately.
            frame(c,730,247,282,56,0xff503626,0xff241616,0xffd0a264);
            for(int x:new int[]{745,997})jewel(c,x,275,.64f,GOLD);
            // Dungeon number cells in the unused area under the prompts.
            // Match InventorySkin::dungeonLabel. Cache both floor styles.
            for(int i=0;i<=16;i++){
                float x=636+i%8*48,y=428+i/8*40;
                String n=i==16?"/15":Integer.toString(i);
                text(c,n,x,y+2,21,0xff120907);
                text(c,n,x,y,21,LIGHT);
            }
            for(int i=0;i<6;i++){
                float x=642+i*60;
                String level=i<4?(i+1)+"F":"B"+(i-3);
                text(c,level,x,545,23,0xff120907);
                text(c,level,x,543,23,LIGHT);
                text(c,level,x,581,23,INK);
            }
        }else if(book(page))notebook(c);
        else{
            panel(c,page);
            if(page==GEAR)questMarks(c);
            c.save();c.translate(468,0);header(c,552,page);c.restore();
        }
        c.save();c.translate(468,0);
        // Same font, size and intact day label as mapBars. Only the time
        // digits change independently. See InventorySkin::Brush::clock.
        for(int i=0;i<3;i++)text(c,"Day "+(i+1),40+i*80,106,21,LIGHT);
        light(c,260,106,true);light(c,300,106,false);
        for(int i=0;i<=10;i++)text(c,i==10?":":Integer.toString(i),330+i*20,106,21,LIGHT);
        if(book(page)){c.restore();return;}
        c.translate(0,148);tabs(c,page);if(page==MAP){c.restore();return;}
        c.translate(0,80);keys(c);c.restore();
        c.save();c.translate(468,278);c.clipRect(0,0,460,68);prompts(c);c.restore();
        c.save();c.translate(468,350);c.clipRect(0,0,350,68);c.translate(-472,0);prompts(c);c.restore();
    }
}
