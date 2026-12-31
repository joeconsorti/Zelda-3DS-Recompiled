// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import android.content.Context;
import org.citra.citra_emu.overlay.SariaTouchArt;
import android.graphics.*;
import android.util.SparseIntArray;
import android.view.*;
import java.io.*;
import static org.saria.port.TouchMap.*;

abstract class TouchOverlay extends View {
    abstract boolean menuHit(int x,int y);
    boolean usingStick(){return owners.indexOfValue(STICK)>=0;}
    static final int[] CODES={KeyEvent.KEYCODE_BUTTON_A,KeyEvent.KEYCODE_BUTTON_B,
        KeyEvent.KEYCODE_BUTTON_X,KeyEvent.KEYCODE_BUTTON_Y,KeyEvent.KEYCODE_BUTTON_L1,
        KeyEvent.KEYCODE_BUTTON_R1,KeyEvent.KEYCODE_BUTTON_L2,KeyEvent.KEYCODE_BUTTON_R2,
        KeyEvent.KEYCODE_BUTTON_START,KeyEvent.KEYCODE_BUTTON_SELECT,KeyEvent.KEYCODE_DPAD_UP,
        KeyEvent.KEYCODE_DPAD_RIGHT,KeyEvent.KEYCODE_DPAD_DOWN,KeyEvent.KEYCODE_DPAD_LEFT};
    private static final String[] NAMES={"A","B","X","Y","L","R","ZL","ZR","Start","Select"};
    private final Options options;
    private final boolean edit;
    private final Bitmap[] normal=new Bitmap[11],pressed=new Bitmap[11];
    private final Bitmap range,cRange,cStick;
    private final SariaTouchArt.Icon[] art=new SariaTouchArt.Icon[145];
    private final SariaTouchArt.Items painter;
    private final Path cross=new Path();
    private boolean menu,pause,save,hidePads,expand,chart;
    private final Paint p=new Paint(Paint.FILTER_BITMAP_FLAG|Paint.ANTI_ALIAS_FLAG);
    private final RectF box=new RectF();

    private final FaceDragCamera face=new FaceDragCamera();
    private final float faceSlop,cameraRadius;
    private final SparseIntArray owners=new SparseIntArray();
    boolean lowerOnly;
    private boolean visible=true,labeled,enabled,floating,pad,dual,swap;
    private int alpha,drag=-1,dragId;
    private float dx,dy,sx,sy,stickX,stickY;
    private Bitmap atlas;
    private long items;
    TouchMap map;
    int buttons,u=-1,v=-1;
    boolean releasePoint;
    private static final int CAMERA=13;
    private long shortcuts;
    private boolean orbit;
    private float originX,originY;
    boolean looking;
    float x,y,rx,ry;

    TouchOverlay(Context c,boolean editor){this(c,editor,null);}
    TouchOverlay(Context c,boolean editor,int[] counted){
        super(c);

        faceSlop=ViewConfiguration.get(c).getScaledTouchSlop();
        cameraRadius=56f*getResources().getDisplayMetrics().density;
        options=new Options(c);edit=editor;
        painter=new SariaTouchArt.Items(id->art[id],counted,new DialogueCount(options));
        for(int i=START;i<=STICK;i++){
            String key=i==STICK?"stick_main":"button_"+NAMES[i].toLowerCase(java.util.Locale.ROOT);
            normal[i]=load(key);pressed[i]=load(key+"_pressed");
        }
        range=load("stick_main_range");
        cRange=load("stick_c_range");cStick=load("stick_c_pressed");
        refresh();
    }
    private Bitmap load(String name){
        try(InputStream in=getContext().getAssets().open(name+".png")){return BitmapFactory.decodeStream(in);}
        catch(IOException ex){throw new IllegalStateException(name,ex);}
    }
    void setAtlas(int[] pixels){
        if(pixels==null)return;
        atlas=Bitmap.createBitmap(pixels,512,560,Bitmap.Config.ARGB_8888);
        // Match SariaTouchItems. Measure the visible art once including a one-pixel fringe.
        for(int i=0;i<art.length;i++){
            int side=i==144?48:42,x=i%12*42,y=i==144?512:i/12*42,l=side,t=side,r=0,b=0;
            for(int row=0;row<side;row++)for(int col=0;col<side;col++)
                if((pixels[(y+row)*512+x+col]>>>24)>16){
                    l=Math.min(l,col);t=Math.min(t,row);r=Math.max(r,col+1);b=Math.max(b,row+1);
                }
            if(l<r&&t<b)art[i]=new SariaTouchArt.Icon(atlas,new Rect(x+Math.max(0,l-1),y+Math.max(0,t-1),
                                      x+Math.min(side,r+1),y+Math.min(side,b+1)));
        }
    }
    int mask(){
        if(!enabled||!visible||atlas==null||alpha==0)return 0;
        return (pad&&!hidePads?64:0)|(labeled?0:63);
    }
    void menuState(int state){
        boolean inMenu=(state&0x1000000)!=0,hide=(state&0x2000000)!=0;
        boolean inPause=(state&0x4000000)!=0,inSave=(state&0x8000000)!=0;
        boolean inChart=(state&0x10000000)!=0;
        if(menu!=inMenu||hidePads!=hide||pause!=inPause||save!=inSave||chart!=inChart){
            chart=inChart;
            menu=inMenu;hidePads=hide;pause=inPause;save=inSave;clear();
        }
    }
    void items(long value,long directions,int state){
        menuState(state);
        if(items==value&&shortcuts==directions)return;
        items=value;shortcuts=directions;
        if(visible&&(!labeled||pad))invalidate();
    }
    void refresh(){
        orbit=options.on("orbit");expand=options.on("expand");
        dual=options.on("dual");swap=options.on("swap");
        enabled=edit||(!lowerOnly&&options.on("touch"));labeled=options.on("labels");
        floating=!edit&&options.on("floating");pad=options.on("pad");
        alpha=edit?230:options.number("opacity",50)*255/100;
        if(getWidth()>0&&getHeight()>0)map=options.layout(getWidth(),getHeight());
        visible=true;clear();
    }
    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH){refresh();}
    void clear(){
        tracking=false;owners.clear();face.cancel();releasePoint=false;buttons=0;u=v=-1;x=y=rx=ry=0;looking=false;drag=-1;
        if(map!=null){stickX=map.x[STICK];stickY=map.y[STICK];}
        invalidate();
    }
    void controller(){if(visible&&owners.size()==0){visible=false;invalidate();}}
    private int menuPoint(float x,float y){
        if(chart)return ScreenMap.chart(getWidth(),getHeight(),expand,x,y);
        return pause?ScreenMap.pause(getWidth(),getHeight(),expand,hidePads,x,y)
                    :ScreenMap.menu(getWidth(),getHeight(),expand,x,y,save);
    }
    private void lower(float a,float b){
        if(!dual&&!lowerOnly&&menu){
            int point=menuPoint(a,b);
            if(point>=0){u=point&65535;v=point>>>16;}
            return;
        }
        int point=ScreenMap.lower(getWidth(),getHeight(),dual,lowerOnly,a,b);
        if(point>=0){u=point&65535;v=point>>>16;}
    }
    private void move(MotionEvent e){
        int a=e.getActionMasked(),i=e.getActionIndex();
        if(a==MotionEvent.ACTION_DOWN){
            int key=map.hit(e.getX(),e.getY(),pad);
            if(key==SCREEN)return;
            drag=GROUP[key];dragId=e.getPointerId(0);dx=e.getX();dy=e.getY();
            sx=map.nx[drag];sy=map.ny[drag];
        }
        if(drag<0)return;
        int owner=e.findPointerIndex(dragId);
        if(a==MotionEvent.ACTION_CANCEL||owner<0){
            map.set(drag,sx,sy);drag=-1;
        }else{
            map.drag(drag,sx,sy,e.getX(owner)-dx,e.getY(owner)-dy);
            if((a==MotionEvent.ACTION_UP||a==MotionEvent.ACTION_POINTER_UP)&&owner==i){
                options.save(map);drag=-1;
            }
        }
        stickX=map.x[STICK];stickY=map.y[STICK];invalidate();
    }
    private boolean tracking,dragged;
    private float lastX,lastY,distance,unit,origin;
    private boolean chartTouch(MotionEvent e){
        int a=e.getActionMasked();
        if(a==MotionEvent.ACTION_CANCEL){tracking=false;return false;}
        if(a==MotionEvent.ACTION_DOWN){
            float span=expand?Math.max(320f,Math.min(240f*32/9,240f*getWidth()/getHeight())):240f*16/9;
            float pixel=Math.min(getWidth()/span,getHeight()/240f);
            // Keep in sync with hyrule::State and ScreenMap.chart.
            unit=pixel*Math.min(1f,(span-10)/416);
            origin=getHeight()*.5f+1.5f*pixel;
            lastX=(e.getX()-getWidth()*.5f)/unit;
            lastY=(e.getY()-origin)/unit+121.5f;
            tracking=lastX>=-208 && lastX<=96 && lastY>=36 && lastY<=207;
            if(!tracking)return false;
            visible=true;invalidate();
            distance=0;dragged=false;u=v=-1;return true;
        }
        if(!tracking)return false;
        if(a==MotionEvent.ACTION_UP){
            tracking=false;
            if(!dragged && Math.hypot((e.getX()-getWidth()*.5f)/unit-lastX,
                    (e.getY()-origin)/unit+121.5f-lastY)<3){
                lower(e.getX(),e.getY());releasePoint=u>=0;
            }
            return true;
        }
        // Rebase the centroid on every change of fingers, without a jump.
        int skip=a==MotionEvent.ACTION_POINTER_UP?e.getActionIndex():-1;
        int first=skip==0?1:0,second=first+1;
        if(second==skip)second++;
        float px=e.getX(first),py=e.getY(first),d=0;
        if(second<e.getPointerCount()){
            float bx=e.getX(second),by=e.getY(second);
            d=(float)Math.hypot(px-bx,py-by);
            px=(px+bx)*.5f;py=(py+by)*.5f;
        }
        float x=(px-getWidth()*.5f)/unit,y=(py-origin)/unit+121.5f;
        if(a==MotionEvent.ACTION_MOVE){
            if(!dragged && Math.hypot(x-lastX,y-lastY)<3)return true;
            GameActivity.moveChart(lastX,lastY,x,y,distance>unit&&d>unit?d/distance:1);
        }
        dragged=true;lastX=x;lastY=y;distance=d;
        return true;
    }
    void sample(MotionEvent e){
        if(map==null)return;
        if(edit){move(e);return;}
        if(chart&&!dual&&!lowerOnly&&chartTouch(e))return;
        int a=e.getActionMasked(),index=e.getActionIndex();
        if(a==MotionEvent.ACTION_CANCEL){
            clear();
            // Invalidate the last drop target before releasing the contact.
            if(menu&&!dual&&!lowerOnly){u=427;v=0;releasePoint=true;}
            return;
        }
        if(a==MotionEvent.ACTION_DOWN||a==MotionEvent.ACTION_POINTER_DOWN){
            visible=true;
            float px=e.getX(index),py=e.getY(index);
            int key=enabled?map.hit(px,py,pad):SCREEN;
            if(hidePads&&(key==STICK||key==PAD))key=SCREEN;
            if(menu&&!dual&&!lowerOnly&&key!=SCREEN){
                int pos=menuPoint(px,py);
                if(pos>=0&&menuHit(pos&65535,pos>>>16))key=SCREEN;
            }
            if(key==SCREEN&&owners.indexOfValue(SCREEN)>=0)key=-1;
            if(!menu&&floating&&enabled&&key==SCREEN&&px<getWidth()*.38f&&py>getHeight()*.28f){
                u=v=-1;lower(px,py);
                if(u<0)key=STICK;
            }
            if(enabled&&!menu&&orbit&&key==SCREEN&&px>=getWidth()*.5f&&owners.indexOfValue(CAMERA)<0
                    &&ScreenMap.lower(getWidth(),getHeight(),dual,lowerOnly,px,py)<0){
                key=CAMERA;originX=px;originY=py;
            }
            if(key==STICK){
                if(owners.indexOfValue(STICK)>=0)key=SCREEN;
                else if(floating){stickX=px;stickY=py;}
            }
            owners.put(e.getPointerId(index),key);
            if(enabled&&!menu&&orbit&&key>=A&&key<=TouchMap.Y)
                face.down(e.getPointerId(index),px,py);
        }
        if(a==MotionEvent.ACTION_UP||a==MotionEvent.ACTION_POINTER_UP){
            if(menu&&owners.get(e.getPointerId(index),-1)==SCREEN){
                u=v=-1;lower(e.getX(index),e.getY(index));
                if(u>=0&&v>=0)releasePoint=true;
            }
            face.up(e.getPointerId(index));
            owners.delete(e.getPointerId(index));
        }
        buttons=0;if(!releasePoint)u=v=-1;x=y=rx=ry=0;looking=false;
        for(int i=0;i<e.getPointerCount();i++){
            int k=owners.get(e.getPointerId(i),-1);
            if(k<0)continue;
            float aX=e.getX(i),aY=e.getY(i);
            if(k==SCREEN){
                lower(aX,aY);
                // Keep the contact down across the margin. A point beyond
                // the authored canvas has no target and cannot start a tap.
                if(menu&&!dual&&!lowerOnly&&u<0){u=427;v=0;}
            }
            else if(k==CAMERA){
                float ax=aX-originX,ay=aY-originY;
                float radius=Math.max(map.size[STICK]*.36f,(float)Math.hypot(ax,ay));
                looking=true;rx=ax/radius;ry=ay/radius;
            }else if(k==STICK){
                float ax=aX-stickX,ay=aY-stickY;
                float length=Math.max(map.size[k]*.5f,(float)Math.hypot(ax,ay));
                x=ax/length;y=ay/length;
            }else if(k==PAD){
                float ax=aX-map.x[k],ay=aY-map.y[k],slop=map.size[k]*.13f;
                if(Math.abs(ax)>slop)buttons|=1<<(ax>0?11:13);
                if(Math.abs(ay)>slop)buttons|=1<<(ay>0?12:10);
            }else{
                buttons|=1<<k;
                if(k<=TouchMap.Y&&!menu&&orbit&&owners.indexOfValue(CAMERA)<0
                        &&face.move(e.getPointerId(i),aX,aY,faceSlop,cameraRadius)){
                    looking=true;rx=face.x;ry=face.y;
                    originX=face.originX;originY=face.originY;
                }
            }
        }
        invalidate();
    }
    private void square(float cx,float cy,float half){box.set(cx-half,cy-half,cx+half,cy+half);}
    boolean showingControls(){return enabled && visible && alpha!=0 && map!=null;}
    boolean drawAction(Canvas c,int i,float cx,float cy,float size){return false;}
    private void icon(Canvas c,int i,float cx,float cy,float size){
        int action=swap&&i>=L&&i<=ZR?(i<ZL?i+2:i-2):i;
        int slot=i==B?1:i==TouchMap.X?2:i==TouchMap.Y?3:action==ZL?4:action==ZR?5:0;
        painter.drawButton(c,items,slot,cx,cy,size);
    }
    @Override protected void onDraw(Canvas c){
        if(!visible||!enabled||map==null)return;
        if(looking){
            float size=map.size[STICK];
            p.setAlpha(alpha);
            square(originX,originY,size*.25f);
            c.drawBitmap(cRange,null,box,p);
            square(originX+rx*size*.25f,originY+ry*size*.25f,size*.25f);
            c.drawBitmap(cStick,null,box,p);
        }
        for(int i=0;i<=PAD;i++){
            if((i==PAD&&!pad)||(hidePads&&(i==STICK||i==PAD)))continue;
            float cx=map.x[i],cy=map.y[i],s=map.size[i];
            boolean down=edit?GROUP[i]==drag:(buttons&(1<<i))!=0;
            p.setStyle(Paint.Style.FILL);p.setAlpha(alpha);
            square(cx,cy,s/2);
            if(i==STICK){
                down=owners.indexOfValue(STICK)>=0;
                if(floating&&!down)continue;
                square(stickX,stickY,s/2);c.drawBitmap(range,null,box,p);
                square(stickX+x*s*.5f,stickY+y*s*.5f,s*.5f);
            }else if(i==PAD){
                SariaTouchArt.dpad(c,p,cross,cx,cy,s,(buttons&1024)!=0,(buttons&2048)!=0,
                        (buttons&4096)!=0,(buttons&8192)!=0,alpha);
                p.setStyle(Paint.Style.FILL);
                if(shortcuts!=0&&alpha!=0)painter.drawDpad(c,shortcuts,cx,cy,s);
                continue;
            }else if(i<=ZR){
                SariaTouchArt.button(c,p,cx,cy,s,i>=L,down,alpha);
                p.setStyle(Paint.Style.FILL);
                if(!edit && !drawAction(c,i,cx,cy,s) && !labeled)icon(c,i,cx,cy,s);
                continue;
            }
            c.drawBitmap(down?pressed[i]:normal[i],null,box,p);
        }
    }
}
