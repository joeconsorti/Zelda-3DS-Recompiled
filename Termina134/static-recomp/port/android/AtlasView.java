// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.content.Context;
import android.graphics.*;
import android.os.SystemClock;
import android.view.*;
import java.util.Arrays;
import static java.lang.Math.*;
import static org.saria.termina.TerminaMap.*;

/** Drawn above the Vulkan view. No reads of game memory from the UI thread. */
final class AtlasView extends View {
    interface Commands {void request(int command);}
    private final Commands commands;
    private final Options options;
    private final TerminaMap map=new TerminaMap();
    private final int[] data=new int[COUNT];
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
    private final RectF box=new RectF(),chart=new RectF();
    private final Typeface body;
    final InventoryArt inventory;
    private static final int INK=0xff241814, DARK=0xff170f11, GOLD=0xffe9be77, LIGHT=0xffffefd2,
        DIM=0xffc9ae91, BLUE=0xff83e6ff, MINT=0xffb8edbd;
    private MapArtwork art;
    private Bitmap statue;
    private final RectF owlBounds=new RectF(-17,-13.6f,17,13.6f);
    void setOwl(int[] pixels){
        statue=pixels!=null && pixels.length==20*16?
            Bitmap.createBitmap(pixels,20,16,Bitmap.Config.ARGB_8888):null;
        invalidate();
    }
    private float scale,ox,oy,w,h,side,rail,barUnit;
    private boolean expand,enabled,dragged,pinching,sideClock;
    private float clockSize,radar,downX,downY,lastX,lastY,span;
    private int direction,pinSlot=-1;
    private long repeatAt;
    private String time="",zoomText="",owlCount="";
    private final RectF[] buttons=new RectF[8];
    private final RectF[] captions=new RectF[places.length];
    private int captionCount;
    private static final int BACK_KEY=0,FILTER_KEY=2,STAMP_KEY=3,
        MINUS=4,PLUS=5,PRIMARY=6,SECONDARY=7;
    private final Path heart=new Path();
    private final Path owl=new Path();
    private final Path sparkle=new Path();
    private final Shader red=new LinearGradient(0,-12,0,12,0xffff6553,0xffdd0616,Shader.TileMode.CLAMP);
    private final Shader green=new LinearGradient(0,-5,0,5,0xff86ff45,0xff08bc2c,Shader.TileMode.CLAMP);
    private Shader backdrop;
    private final Shader brass=new LinearGradient(0,0,0,58,0xff91623d,0xff52341f,Shader.TileMode.CLAMP);

    AtlasView(Context c,Options o,Commands out){
        super(c);options=o;commands=out;body=Typeface.createFromAsset(c.getAssets(),"map/latin.ttf");
        inventory=new InventoryArt(body);
        for(int i=0;i<buttons.length;i++)buttons[i]=new RectF();
        for(int i=0;i<captions.length;i++)captions[i]=new RectF();
        heart.moveTo(0,11);heart.cubicTo(-20,-2,-9,-16,0,-7);heart.cubicTo(9,-16,20,-2,0,11);heart.close();
        owl.moveTo(0,14);owl.quadTo(-11,10,-10,-1);owl.lineTo(-17,-11);owl.quadTo(-7,-12,0,-6);
        owl.quadTo(7,-12,17,-11);owl.lineTo(10,-1);owl.quadTo(11,10,0,14);owl.close();
        sparkle.moveTo(0,-10);sparkle.lineTo(3,-3);sparkle.lineTo(9,0);sparkle.lineTo(3,3);
        sparkle.lineTo(0,10);sparkle.lineTo(-3,3);sparkle.lineTo(-9,0);sparkle.lineTo(-3,-3);sparkle.close();
        refresh();
        // Decode once while the game boots, never synchronously on pause.
        new Thread(()->{
            MapArtwork image=MapArtwork.load(c.getApplicationContext());
            if(image!=null)post(()->setArt(image));
        },"Termina map").start();
    }
    boolean ready(){return enabled && art!=null;}
    private void setArt(MapArtwork image){
        art=image;layoutChart();invalidate();
    }
    void refresh(){
        expand=options.on("expand");enabled=options.on("atlas");
        radar=options.number("mapSize",100)*.00435f;
        sideClock=options.on("sideClock");
        clockSize=options.number("clockSize",50)/50f;
        layoutChart();invalidate();
    }
    boolean open(){return map.mode!=0;}
    boolean update(int[] incoming){
        boolean was=open();
        if(!ready())incoming[MODE]=0;
        if(!Arrays.equals(data,incoming)){
            if(incoming[MODE]!=0 && pinSlot!=incoming[SLOT])loadPins(incoming[SLOT]);
            boolean start=map.update(incoming);
            if(start || was!=open()){direction=0;dragged=pinching=false;}
            if(data[MINUTE]!=incoming[MINUTE] || time.isEmpty()){
                int min=incoming[MINUTE],hour=(min/60+11)%12+1;
                time=hour+":"+(min%60<10?"0":"")+(min%60);
            }
            if(start || data[OWLS]!=incoming[OWLS])owlCount=Integer.bitCount(map.owls)+" / 10";
            System.arraycopy(incoming,0,data,0,COUNT);
            if(start || was!=open()){layoutChart();setClickable(open());}
            if(open() || was || data[HUD]!=0 || drewHud)invalidate();
        }
        return was!=open();
    }
    private boolean drewHud;
    @Override protected void onSizeChanged(int x,int y,int lastW,int lastH){layoutChart();}
    private void layoutChart(){
        if(getWidth()<=0 || getHeight()<=0)return;
        float gameSpan=ScreenMap.span(getWidth(),getHeight(),expand);
        scale=min(getWidth()/gameSpan,getHeight()/240f);
        ox=(getWidth()-gameSpan*scale)/2;oy=(getHeight()-240*scale)/2;
        float unit=min(1,gameSpan/400f);
        // The map itself can shrink on compact displays. The shared bars
        // stay in the same 720-high coordinate system as InventorySkin.
        barUnit=unit;
        scale*=unit/3;
        w=3*gameSpan/unit;h=720/unit;
        if(!open())return;
        float mid=min(w,1550),start=(w-mid)/2;
        side=min(254,mid*.231f);rail=mid>=1210?155:74;
        float avail=mid-side-rail-53;
        float aspect=art.getWidth()/(float)art.getHeight();
        float mw=min(avail,(h-(map.mode==BROWSE?188:158))*aspect),mh=mw/aspect;
        float l=start+rail+24+(avail-mw)*.5f,t=(h-mh)*.5f;
        chart.set(l,t,l+mw,t+mh);map.width=mw;map.height=mh;
        backdrop=new RadialGradient(w/2,h/2,w*.56f,0xff67432b,0xff1d1214,Shader.TileMode.CLAMP);
        float nav=map.mode==BROWSE?barUnit:1;
        buttons[BACK_KEY].set(w-154/nav,h-68/nav,w-10/nav,h);

        buttons[FILTER_KEY].set(start+10,h/2-153,start+rail+4,h/2-91);
        buttons[STAMP_KEY].set(start+10,h/2-87,start+rail+4,h/2-25);
        buttons[PLUS].set(start+10,h/2+7,start+rail+4,h/2+69);
        buttons[MINUS].set(start+10,h/2+105,start+rail+4,h/2+167);
        float right=w-start-18;
        buttons[PRIMARY].set(right-side+12,h/2+101,right-12,h/2+157);
        buttons[SECONDARY].set(right-side+12,h/2+163,right-12,h/2+219);
        zoomText="×"+Math.round(10*map.zoom)/10f;
    }
    private void fill(int color){paint.setStyle(Paint.Style.FILL);paint.setColor(color);paint.setShader(null);}
    private void stroke(int color,float weight){
        fill(color);paint.setStyle(Paint.Style.STROKE);paint.setStrokeJoin(Paint.Join.ROUND);paint.setStrokeWidth(weight);
    }
    private void rect(Canvas c,float l,float t,float r,float b,float radius){
        box.set(l,t,r,b);c.drawRoundRect(box,radius,radius,paint);
    }
    private void label(Canvas c,String text,float x,float y,float size,float maxWidth,int color){
        fill(color);paint.setTypeface(body);paint.setTextAlign(Paint.Align.CENTER);
        paint.setTextSize(size);
        float tw=paint.measureText(text);
        if(tw>maxWidth)paint.setTextSize(size*maxWidth/tw);
        c.drawText(text,x,y-(paint.ascent()+paint.descent())*.5f,paint);
    }
    private void button(Canvas c,int i,String s,boolean selected){
        RectF b=buttons[i];
        fill(selected?0xff995032:0x99442d25);c.drawRoundRect(b,9,9,paint);
        stroke(selected?GOLD:0x88896347,selected?2.2f:1.2f);c.drawRoundRect(b,9,9,paint);
        label(c,s,b.centerX(),b.centerY(),s.length()==1?32:18,b.width()-12,selected?LIGHT:DIM);
    }
    @Override protected void onDraw(Canvas c){
        if(scale<=0)return;
        drewHud=data[HUD]!=0;
        if(!open()&&!drewHud)return;
        c.save();c.translate(ox,oy);c.scale(scale,scale);c.clipRect(0,0,w,h);
        if(open())drawMap(c);else drawHud(c);
        c.restore();
    }
    private void drawMap(Canvas c){
        fill(DARK);c.drawColor(DARK);paint.setShader(backdrop);c.drawRect(0,0,w,h,paint);
        if(map.mode==BROWSE){
            c.save();c.scale(1/barUnit,1/barUnit);
            inventory.mapBars(c,w*barUnit,720,data[DAY],data[MINUTE],time);
            c.restore();
        }else{
            fill(INK);paint.setShader(brass);c.drawRect(0,0,w,59,paint);
            stroke(GOLD,1.4f);c.drawLine(0,59,w,59,paint);
            for(int i=-1;i<=1;i+=2){
                float x=w/2+i*164;
                stroke(GOLD,1.4f);c.drawLine(x,30,x+i*90,30,paint);c.save();c.translate(x,30);fill(GOLD);c.drawPath(sparkle,paint);c.restore();
            }
            label(c,"Song of Soaring",w/2,29,31,292,LIGHT);
            label(c,"Day "+data[DAY]+"    "+time,w-102,29,20,168,LIGHT);
        }

        fill(0x80000000);rect(c,chart.left-12,chart.top-7,chart.right+12,chart.bottom+18,5);
        fill(0xffd2aa6b);rect(c,chart.left-10,chart.top-10,chart.right+10,chart.bottom+10,4);
        stroke(0xff785229,2);rect(c,chart.left-5,chart.top-5,chart.right+5,chart.bottom+5,2);
        c.save();c.clipRect(chart);c.translate(chart.left,chart.top);
        float mw=map.width,mh=map.height;
        fill(-1);box.set(map.px(0),map.py(0),map.px(1),map.py(1));
        art.draw(c,null,box,paint,data[RESTORED]);
        for(int i=0;i<places.length+map.stamps;i++)if(i!=map.focus && map.visible(i))marker(c,i,false);
        if(map.visible(map.focus))marker(c,map.focus,true);
        captionCount=0;
        if(map.visible(map.focus) && map.focus<places.length)caption(c,map.focus,true);
        for(int i=0;i<places.length;i++)if(i!=map.focus && map.visible(i) &&
            (places[i].id>=0 || map.zoom>=2.3f))caption(c,i,false);
        if(map.mode==BROWSE && map.filter!=ACTIVE && map.focus<0){
            float x=mw/2,y=mh/2;
            stroke(0x90ffffff,1.5f);c.drawCircle(x,y,6,paint);
            c.drawLine(x-11,y,x+11,y,paint);c.drawLine(x,y-11,x,y+11,paint);
        }
        c.restore();
        if(map.mode==BROWSE){
            String filter=map.filter==ALL?"All":map.filter==ACTIVE?"Owls":"Pins";
            button(c,FILTER_KEY,rail>90?"X   "+filter:filter,true);
            button(c,STAMP_KEY,rail>90?"Y   Pin":"Pin",false);
        }
        if(map.mode!=QUESTION){
            button(c,PLUS,"+",false);button(c,MINUS,"-",false);
        }
        if(map.mode!=QUESTION)label(c,zoomText,buttons[PLUS].centerX(),h/2+86,18,64,LIGHT);
        details(c);
        if(map.mode==BROWSE){
            c.save();c.scale(1/barUnit,1/barUnit);
            float l=ScreenMap.TAB_WIDTH,r=w*barUnit;
            fill(0xff1e1212);c.drawRect(l,652,r,720,paint);
            fill(0xff8f6239);c.drawRect(l,652,r,653,paint);
            if(r<1180){
                label(c,"X   Filter      Y   Pin",(l+r-130)*.5f,670,17,r-l-142,DIM);
                label(c,"ZL / ZR   Zoom     R stick   Pan",(l+r-130)*.5f,702,17,r-l-142,DIM);
            }else label(c,"X   Filter     Y   Pin     ZL / ZR   Zoom     R stick   Pan",
                (l+r-135)*.5f,687,17,r-l-170,DIM);
            label(c,"B   Back",r-82,687,21,125,LIGHT);
            c.restore();
            if(map.current()>=0)label(c,"Current area   •   "+places[map.current()].name,
                buttons[PRIMARY].centerX(),h-68/barUnit-30,16,side-10,MINT);
        }else{
            fill(0xb4100809);c.drawRect(0,h-61,w,h,paint);
            label(c,map.mode==QUESTION?"Confirm your destination":"Choose an active owl      •      ZL / ZR   Zoom",w/2+70,h-31,18,w-510,DIM);
            label(c,"B   Back",w-82,h-31,21,125,LIGHT);
        }
    }
    private void marker(Canvas c,int i,boolean focus){
        float x=map.px(map.x(i)),y=map.py(map.y(i));
        if(x<0||y<0||x>map.width||y>map.height)return;
        c.save();c.translate(x,y);
        // Keep adjacent Swamp and Woodfall targets separate at overview scale.
        float iconScale=min(1,map.width*map.zoom/910);
        c.scale(iconScale,iconScale);
        if(focus){
            stroke(INK,6);c.drawCircle(0,0,22,paint);
            stroke(GOLD,3);c.drawCircle(0,0,22,paint);
            for(int k=0;k<4;k++){c.drawLine(0,-19,0,-29,paint);c.rotate(90);}
        }
        if(map.active(i)){
            if(statue!=null){
                fill(Color.WHITE);
                c.drawBitmap(statue,null,owlBounds,paint);
            }else{
                stroke(0xff123552,5);c.drawPath(owl,paint);fill(BLUE);c.drawPath(owl,paint);
                fill(0xff1d5b93);c.drawCircle(-4,0,3,paint);c.drawCircle(4,0,3,paint);
                fill(LIGHT);c.drawCircle(-4,-1,1.5f,paint);c.drawCircle(4,-1,1.5f,paint);
            }
        }else if(i>=places.length){
            stroke(INK,4);c.drawPath(sparkle,paint);fill(0xffff7b52);c.drawPath(sparkle,paint);
        }else{
            fill(INK);c.drawCircle(0,0,7,paint);fill(GOLD);c.drawCircle(0,0,4,paint);
        }
        if(map.current()==i){
            c.translate(0,-21);fill(0xff092c22);c.drawCircle(0,0,8,paint);
            fill(MINT);c.drawCircle(0,0,5,paint);
        }
        c.restore();
    }
    // Give the selected label first choice. Never lay a name over another
    // destination or its hit target, even between pinch-zoom steps.
    private void caption(Canvas c,int i,boolean focus){
        float x=map.px(map.x(i)),y=map.py(map.y(i));
        if(x<0||y<0||x>map.width||y>map.height)return;
        String name=places[i].name;
        float size=focus?17:15;
        paint.setTypeface(body);paint.setTextSize(size);
        float half= min(92,paint.measureText(name)*.5f+9);
        RectF b=captions[captionCount];
        for(int candidate=0;candidate<12;candidate++){
            // Leave room between the southern destinations for both names.
            int side=i==7 && candidate==0?3:i==7 && candidate==3?0:candidate;
            float lift=focus?42:32;
            float tx=side==2?x+lift+half:side==3?x-lift-half:TerminaMap.clamp(x,half+2,map.width-half-2);
            float ty=side==0?y+lift:side==1?y-lift:y;
            // In the crowded center, let a label slide along its baseline
            // while keeping the pin directly above or below its own text.
            if(side>=8){
                tx=x+((side&1)==0?-1:1)*half*.70f;
                ty=y+(side<10?lift:-lift);
            }else if(side>=4){
                tx=x+((side&1)==0?1:-1)*(half+9);
                ty=y+(side<6?1:-1)*(lift-4);
            }
            b.set(tx-half,ty-13,tx+half,ty+13);
            if(b.left<1||b.top<1||b.right>=map.width||b.bottom>=map.height)continue;
            boolean clear=true;
            for(int j=0;j<captionCount && clear;j++)if(RectF.intersects(b,captions[j]))clear=false;
            for(int j=0;j<places.length+map.stamps && clear;j++)if(i!=j && map.visible(j)){
                float dx=abs(map.px(map.x(j))-tx),dy=abs(map.py(map.y(j))-ty);
                float r=(map.focus==j?29:map.active(j)?19:9)*min(1,map.width*map.zoom/910);
                if(dx<half+r && dy<13+r)clear=false;
            }
            if(!clear)continue;
            captionCount++;
            if(side>=2 && side<8){
                float bx=tx+(tx>x?-half:half);
                float by=TerminaMap.clamp(y,ty-6,ty+6);
                float dx=bx-x,dy=by-y;
                float length=(float)hypot(dx,dy);
                float begin=(focus?24:map.active(i)?17:8)*min(1,map.width*map.zoom/910);
                float ax=x+begin*dx/length,ay=y+begin*dy/length;
                stroke(INK,3);c.drawLine(ax,ay,bx,by,paint);
                stroke(GOLD,1.3f);c.drawLine(ax,ay,bx,by,paint);
            }
            fill(focus?0xef281919:0xb21d1612);c.drawRoundRect(b,7,7,paint);
            if(focus){stroke(GOLD,1);c.drawRoundRect(b,7,7,paint);}
            label(c,name,tx,ty,size,half*2-12,focus?LIGHT:0xffefe7db);
            return;
        }
    }
    private void details(Canvas c){
        RectF yes=buttons[PRIMARY];
        float x=yes.centerX(),y=h*.5f,l=x-side/2,r=x+side/2;
        int i=map.focus;boolean place=i>=0&&i<places.length,stamp=i>=places.length;
        boolean confirm=map.mode==QUESTION;
        fill(0xf834211a);rect(c,l,y-220,r,y+228,12);
        stroke(GOLD,1.7f);rect(c,l+5,y-215,r-5,y+223,9);
        c.save();c.translate(x,y-216);fill(GOLD);c.drawPath(sparkle,paint);c.restore();
        label(c,place?places[i].name:stamp?"Pinned place":map.filter==MARKED?"No pins":"Termina",
            x,y-182,23,side-25,LIGHT);
        label(c,place?regions[places[i].region]:"World map",x,y-153,16,side-30,GOLD);
        if(i>=0){
            float u=(place?places[i].previewX:map.x(i))*art.getWidth();
            float v=(place?places[i].previewY:map.y(i))*art.getHeight();
            float a=art.getWidth()*(place?places[i].previewWidth*.5f:.09f),b=a*96/(side-36);
            u=TerminaMap.clamp(u,a,art.getWidth()-a);v=TerminaMap.clamp(v,b,art.getHeight()-b);
            Rect crop=new Rect((int)(u-a),(int)(v-b),(int)(u+a),(int)(v+b));
            box.set(l+18,y-132,r-18,y-36);fill(-1);art.draw(c,crop,box,paint,data[RESTORED]);
            stroke(GOLD,1);c.drawRect(box,paint);
        }
        String state=map.active(i)?"Owl statue active":place&&places[i].id>=0?"Owl statue inactive":
            stamp?"Personal pin":i>=0?"Landmark":map.mode==BROWSE?"Explore the map":"No active owls";
        label(c,state,x,y-13,17,side-27,map.active(i)?BLUE:GOLD);
        String note=confirm?"Fly here?":i<0 && map.mode==FLY?"Press B to return.":place?places[i].detail:stamp?"Remove this pin with Y.":"Place a pin with Y or a long press.";
        float noteSize=min(16,(side-34)/12);
        paint.setTextSize(noteSize);
        int line=0;
        while(!note.isEmpty() && line<4){
            int end=paint.breakText(note,true,side-34,null);
            if(end<note.length() && note.lastIndexOf(' ',end)>0)end=note.lastIndexOf(' ',end);
            if(end==0)break;
            label(c,note.substring(0,end),x,y+12+line*17,noteSize,side-34,LIGHT);
            note=note.substring(end).trim();line++;
        }
        if(confirm){
            button(c,PRIMARY,data[CHOICE]<0?"…":"A   Fly",data[CHOICE]==0);
            button(c,SECONDARY,"B   Cancel",data[CHOICE]==1);
        }else{
            if(i>=0)button(c,PRIMARY,map.mode==FLY?"A   Fly here":stamp?"Y   Remove pin":"A   Inspect",true);
            if(map.mode==BROWSE && place){
                int area=places[i].region;
                int dungeon=area==1?0:area==2?1:area==4?2:area==5?3:-1;
                int fairies=dungeon<0?255:(data[FAIRIES]>>>(8*dungeon))&255;
                if(fairies<=15)label(c,"Stray fairies   "+fairies+" / 15",x,y+80,15,side-25,MINT);
            }
            String footer=map.mode==BROWSE && map.filter==MARKED?"Pins   "+map.stamps+" / "+map.sx.length:"Active owls   "+owlCount;
            label(c,footer,x,y+188,16,side-32,DIM);
        }
    }

    private void drawHud(Canvas c){
        int bits=data[HUD],capacity=data[HEALTH_MAX],life=data[HEALTH];
        if((bits&1)!=0){
            int total=min(20,capacity/16);
            for(int i=0;i<total;i++){
                c.save();c.translate(39+32*(i%10),35+32*(i/10));c.scale(1.18f,1.18f);
                stroke(0x8a150a0e,6);c.drawPath(heart,paint);fill(0xff541b25);c.drawPath(heart,paint);
                int value=clampLife(life-16*i);
                if(value>0){
                    c.save();
                    // Damage clears NE, SE, SW, NW. Only clip the red fill and highlight.
                    if(value<=8)c.clipRect(-14,-14,0,value<=4?0:14);
                    else if(value<=12)c.clipOutRect(0,-14,14,0);
                    fill(-1);paint.setShader(red);c.drawPath(heart,paint);
                    fill(0xbbffffff);c.drawCircle(-5,-5,2.3f,paint);c.restore();
                }
                stroke(0xfff8f3e8,2.5f);c.drawPath(heart,paint);c.restore();
            }
            int max=data[MAGIC_MAX];
            if(max==48 || max==96){
                c.save();c.translate(25,total>10?101:69);
                float width=max==96?315:157;
                fill(0x99321c16);rect(c,-3,-11,width+3,16,7);
                fill(LIGHT);rect(c,-2,-12,width+2,12,6);
                fill(0xff13231c);rect(c,1,-9,width-1,9,4);
                fill(-1);paint.setShader(green);
                rect(c,4,-6,4+(width-8)*TerminaMap.clamp(data[MAGIC]/(float)max,0,1),6,2);c.restore();
            }
        }
        boolean top=(bits&16)!=0;
        float size=528*radar,topY=top?24:h-24-size;
        if((bits&8)==0)return;
        if(!sideClock){
            // Reserve both ends when the map shares the bottom edge.
            float margin=!top && (bits&4)!=0?600*radar+36:170;
            float k=min(clockSize,(w-2*margin)/438f);
            c.save();c.translate(w/2,h-27*k);c.scale(k,k);
            timeline(c);c.restore();return;
        }
        float k=1+.5f*(clockSize-1),x=w-24-max(69*k,300*radar);
        float y=top?topY+size+23*k:topY-23*k;
        if((bits&4)==0)y=top?25*k:h-25*k;
        c.save();c.translate(x,y);c.scale(k,k);
        fill(0xd6231512);rect(c,-65,-16,65,16,16);
        stroke(GOLD,1.2f);rect(c,-65,-16,65,16,16);
        int t=data[MINUTE];
        fill(GOLD);c.drawCircle(-46,0,7,paint);
        if(t<360 || t>=1080){fill(INK);c.drawCircle(-43,-3,6,paint);}
        else{
            c.save();c.translate(-46,0);stroke(GOLD,1.7f);
            for(int i=0;i<8;i++){c.drawLine(0,-9,0,-11,paint);c.rotate(45);}c.restore();
        }
        label(c,time,-8,-1,19,51,LIGHT);
        for(int i=0;i<3;i++){
            boolean now=i==data[DAY]-1;
            fill(now?0xffffd667:0xff978573);c.drawCircle(29+10*i,0,now?4:2.7f,paint);
        }
        c.restore();
    }
    private static final String[] DAYS={"1st","2nd","3rd"};
    private void timeline(Canvas c){
        int day=max(1,min(3,data[DAY]))-1;
        int minute=data[MINUTE];
        float now=TerminaMap.cyclePosition(day+1,minute)*396-198;
        fill(0x800e080c);rect(c,-205,-10,205,15,9);
        fill(INK);rect(c,-204,-12,204,12,9);
        stroke(0xffffdda1,1.6f);rect(c,-204,-12,204,12,9);
        for(int i=0;i<3;i++){
            float a=-198+i*132;
            fill(i==day?0xffe9ae53:0xffa07b4a);rect(c,a,-7,a+66,7,2);
            fill(i==day?0xff5667a6:0xff3e486c);rect(c,a+66,-7,a+132,7,2);
            stroke(0xc7ffefca,1.2f);
            for(int j=1;j<=3;j++)c.drawLine(a+j*33,3,a+j*33,7,paint);
            fill(i==day?0xff603525:0xff312427);rect(c,a+45,-10,a+87,10,7);
            label(c,DAYS[i],a+66,-1,15,34,i==day?0xffffdf94:LIGHT);
            if(i>0){stroke(GOLD,2);c.drawLine(a,-10,a,10,paint);}
        }
        for(int i=-1;i<=1;i+=2){
            c.save();c.translate(i*205,0);c.rotate(45);
            fill(INK);rect(c,-8,-8,8,8,2);stroke(GOLD,1.7f);rect(c,-8,-8,8,8,2);
            fill(LIGHT);rect(c,-3,-3,3,3,1);c.restore();
        }
        float pos=TerminaMap.clamp(now,-163,163);
        fill(0xef231615);rect(c,pos-47,-51,pos+47,-18,12);
        stroke(GOLD,1.4f);rect(c,pos-47,-51,pos+47,-18,12);
        c.save();c.translate(pos-28,-34);c.scale(.74f,.74f);
        inventory.light(c,0,0,minute>=360 && minute<1080);c.restore();
        label(c,time,pos+10,-35,20,57,LIGHT);
        c.save();c.translate(now,-14);c.rotate(45);
        fill(0xffff5537);rect(c,-6,-6,6,6,1);stroke(0xff391410,2);rect(c,-6,-6,6,6,1);
        fill(0xffffecba);rect(c,-2.4f,-2.4f,2.4f,2.4f,1);c.restore();
    }
    private static int clampLife(int n){return max(0,min(16,n));}

    private void command(int action){commands.request((map.mode<<8)|action);}
    private void zoom(float factor,float x,float y){
        map.magnify(factor,x,y);
        zoomText="×"+Math.round(map.zoom*10)/10f;invalidate();
    }
    private void zoom(float factor){
        int i=map.focus;
        zoom(factor,i<0?map.width/2:map.px(map.x(i)),i<0?map.height/2:map.py(map.y(i)));
        map.reveal();
    }
    private void loadPins(int slot){
        pinSlot=slot;map.stamps=0;
        if(slot<0 || slot>=3)return;
        String key="atlasPins."+slot+".";
        int n=min(map.sx.length,options.prefs.getInt(key+"count",0));
        for(int i=0;i<n;i++){
            long pair=options.prefs.getLong(key+i,-1);
            float x=Float.intBitsToFloat((int)(pair>>32)),y=Float.intBitsToFloat((int)pair);
            if(x>=0&&x<=1&&y>=0&&y<=1){map.sx[map.stamps]=x;map.sy[map.stamps++]=y;}
        }
    }
    private void stamp(float x,float y){
        if(!map.stamp(x,y) || pinSlot<0 || pinSlot>=3)return;
        String key="atlasPins."+pinSlot+".";
        android.content.SharedPreferences.Editor out=options.prefs.edit().putInt(key+"count",map.stamps);
        for(int i=0;i<map.stamps;i++)
            out.putLong(key+i,((long)Float.floatToIntBits(map.sx[i])<<32)|
                    (Float.floatToIntBits(map.sy[i])&0xffffffffL));
        out.apply();
    }
    private void toggleStamp(){
        int i=map.focus;
        if(i>=0)stamp(map.x(i),map.y(i));
        else stamp(map.cx,map.cy);
        invalidate();
    }
    private void select(){
        if(map.mode==QUESTION){if(data[CHOICE]>=0 && map.active(map.focus))command(ACCEPT);return;}
        if(map.focus<0)return;
        if(map.mode==FLY){if(map.active(map.focus))command(places[map.focus].id);return;}
        if(map.focus>=places.length){toggleStamp();return;}
        map.zoom=map.zoom>1.8f?1:2.5f;
        map.cx=map.x(map.focus);map.cy=map.y(map.focus);map.bound();
        zoomText="×"+Math.round(map.zoom*10)/10f;invalidate();
    }
    private void move(int key){
        if(map.mode==QUESTION){
            if((key==4 && data[CHOICE]==1) || (key==2 && data[CHOICE]==0))command(CHANGE);
            return;
        }
        map.move(key==1?1:key==3?-1:0,key==2?1:key==4?-1:0);
        invalidate();
    }
    void axes(float x,float y,float panX,float panY,boolean left,boolean right){
        if(!open())return;
        long now=SystemClock.uptimeMillis();
        int key=abs(x)>.5 && abs(x)>abs(y)?(x>0?1:3):abs(y)>.5?(y>0?2:4):0;
        if(left!=right)key=left?5:6;
        if(key!=0 && (direction!=key || now>=repeatAt)){
            if(key<5)move(key);else if(map.mode!=QUESTION)zoom(key==5?.8f:1.25f);
            repeatAt=now+(key==direction?170:350);
        }
        direction=key;
        if(map.mode!=QUESTION && map.zoom>1 && (abs(panX)>.18f || abs(panY)>.18f)){
            float dt=min(50,now-lastMove)*.46f;
            map.pan(panX*dt,panY*dt);invalidate();
        }
        lastMove=now;
    }
    private long lastMove;
    boolean key(int code,int repeat){
        if(!open())return false;
        if(repeat>0 && (code<KeyEvent.KEYCODE_DPAD_UP || code>KeyEvent.KEYCODE_DPAD_RIGHT))return true;
        switch(code){
        case KeyEvent.KEYCODE_BUTTON_A:select();break;
        case KeyEvent.KEYCODE_BUTTON_B:case KeyEvent.KEYCODE_BACK:case KeyEvent.KEYCODE_BUTTON_START:
            command(BACK);break;
        case KeyEvent.KEYCODE_DPAD_LEFT:move(3);break;
        case KeyEvent.KEYCODE_DPAD_RIGHT:move(1);break;
        case KeyEvent.KEYCODE_DPAD_UP:move(4);break;
        case KeyEvent.KEYCODE_DPAD_DOWN:move(2);break;
        case KeyEvent.KEYCODE_BUTTON_L1:if(map.mode==BROWSE)command(PREVIOUS);break;
        case KeyEvent.KEYCODE_BUTTON_R1:if(map.mode==BROWSE)command(NEXT);break;
        case KeyEvent.KEYCODE_BUTTON_X:map.cycleFilter();break;
        case KeyEvent.KEYCODE_BUTTON_Y:toggleStamp();break;
        case KeyEvent.KEYCODE_BUTTON_L2:if(map.mode!=QUESTION)zoom(.8f);break;
        case KeyEvent.KEYCODE_BUTTON_R2:if(map.mode!=QUESTION)zoom(1.25f);break;
        }
        invalidate();return true;
    }
    boolean inside(float px,float py){
        return px>=ox && py>=oy && px<ox+w*scale && py<oy+h*scale;
    }
    boolean tabAt(float px,float py){
        if(map.mode!=BROWSE || !inside(px,py))return false;
        return ScreenMap.tabAt((px-ox)/scale*barUnit,(h-(py-oy)/scale)*barUnit)!=0;
    }
    private void tap(float x,float y,boolean hold){
        if(buttons[BACK_KEY].contains(x,y)){command(BACK);return;}
        if(map.mode==QUESTION){
            if(buttons[SECONDARY].contains(x,y))command(BACK);
            if(buttons[PRIMARY].contains(x,y)){
                if(data[CHOICE]==0)select();
                else if(data[CHOICE]==1)command(CHANGE);
            }
            return;
        }
        if(buttons[PLUS].contains(x,y)){zoom(1.25f);return;}
        if(buttons[MINUS].contains(x,y)){zoom(.8f);return;}
        if(buttons[PRIMARY].contains(x,y)){select();return;}
        if(map.mode==BROWSE){
            int tab=ScreenMap.tabAt(x*barUnit,(h-y)*barUnit);
            if(tab!=0){
                if(tab!=ScreenMap.MAP && ScreenMap.tabAt(downX*barUnit,(h-downY)*barUnit)==tab)command(16+tab);
                return;
            }
            if(buttons[FILTER_KEY].contains(x,y)){map.cycleFilter();return;}
            if(buttons[STAMP_KEY].contains(x,y)){toggleStamp();return;}
        }
        if(!chart.contains(x,y))return;
        float dx=x-chart.left,dy=y-chart.top;
        if(hold && map.mode==BROWSE){stamp(map.u(dx),map.v(dy));return;}
        int index=map.hit(dx,dy,32);
        if(index<0){if(map.mode==BROWSE)map.focus=-1;return;}
        if(index==map.focus)select();
        else map.focus=index;
    }
    @Override public boolean onTouchEvent(MotionEvent event){
        if(!open())return false;
        float x=(event.getX()-ox)/scale,y=(event.getY()-oy)/scale;
        switch(event.getActionMasked()){
        case MotionEvent.ACTION_DOWN:
            dragged=pinching=false;span=0;downX=lastX=x;downY=lastY=y;break;
        case MotionEvent.ACTION_POINTER_DOWN:
            pinching=true;span=0;break;
        case MotionEvent.ACTION_MOVE:
            if(map.mode==QUESTION || !chart.contains(downX,downY))break;
            if(event.getPointerCount()>1){
                float x2=(event.getX(1)-ox)/scale,y2=(event.getY(1)-oy)/scale;
                float d=(float)hypot(x2-x,y2-y);
                if(span>4 && d>4)zoom(d/span,(x+x2)*.5f-chart.left,(y+y2)*.5f-chart.top);
                span=d;
            }else if(!pinching){
                if(hypot(x-downX,y-downY)>10)dragged=true;
                if(dragged)map.pan(lastX-x,lastY-y);
            }
            lastX=x;lastY=y;break;
        case MotionEvent.ACTION_UP:
            if(!pinching&&!dragged&&hypot(x-downX,y-downY)<15)tap(x,y,event.getEventTime()-event.getDownTime()>450);
            break;
        }
        invalidate();return true;
    }
}
