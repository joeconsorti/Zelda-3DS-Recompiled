// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.content.Context;
import org.citra.citra_emu.overlay.SariaTouchArt;
import android.graphics.*;
import android.util.SparseIntArray;
import android.view.*;
import java.io.*;
import static org.saria.termina.TouchMap.*;

final class TouchControls extends View {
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
    private final Path cross=new Path();
    private boolean menu,gameplay,expand,swap;
    int shoulderMask;
    private int page;
    private boolean tabs;
    int tabRequest;
    private static final int TAB=48;
    private final Paint p=new Paint(Paint.FILTER_BITMAP_FLAG|Paint.ANTI_ALIAS_FLAG);
    private final RectF box=new RectF();

    private final FaceDragCamera face=new FaceDragCamera();
    private final float faceSlop,cameraRadius;
    private final SparseIntArray owners=new SparseIntArray();
    private boolean labeled,enabled,floating,pad;
    private int alpha,drag=-1,dragId;
    private float dx,dy,sx,sy,stickX,stickY;
    TouchMap map;
    int buttons,u=-1,v=-1;
    boolean releasePoint;
    private static final int CAMERA=13,BOOK_PAD=14,SLOT_I=15,SLOT_II=16;
    private float bookX,bookY;
    private boolean stickTap;
    private final Paint ink=new Paint(Paint.ANTI_ALIAS_FLAG);
    private boolean orbit;
    private float originX,originY;
    boolean looking;
    float x,y,rx,ry;

    TouchControls(Context c,boolean editor){
        super(c);
        ink.setTypeface(Typeface.createFromAsset(c.getAssets(),"map/latin.ttf"));
        faceSlop=ViewConfiguration.get(c).getScaledTouchSlop();
        cameraRadius=56f*getResources().getDisplayMetrics().density;
        options=new Options(c);edit=editor;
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
    boolean hudPositions(float[] out){
        if(!enabled||alpha<=0||map==null||!map.hudPositions(expand,out,swap))return false;
        if(out.length>=15&&!pad)out[14]=0; // Tell the HUD the cross is hidden.
        return true;
    }
    boolean labelsVisible(){return labeled;}
    boolean menuVisible(){return menu;}
    boolean menuState(boolean inMenu,boolean inPlay){
        return menuState(inMenu,inPlay,0);
    }
    boolean menuState(boolean inMenu,boolean inPlay,int nextPage){
        boolean withTabs=(nextPage&16)!=0;
        nextPage&=~16;
        boolean reset=menu!=inMenu||page!=nextPage||tabs!=withTabs;
        tabs=withTabs;
        page=nextPage;
        if(reset||gameplay!=inPlay){
            menu=inMenu;gameplay=inPlay;
            if(reset)clear();else invalidate();
        }
        return reset;
    }
    void refresh(){
        swap=options.on("swap");orbit=options.on("orbit");expand=options.on("expand");
        enabled=edit||options.on("touch");labeled=options.on("labels");
        floating=!edit&&options.on("floating");pad=options.on("pad");
        alpha=edit?230:options.number("opacity",50)*255/100;
        if(getWidth()>0&&getHeight()>0)map=options.layout(getWidth(),getHeight());
        clear();
    }
    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH){refresh();}
    void clear(){
        stickTap=false;owners.clear();face.cancel();releasePoint=false;buttons=0;u=v=-1;x=y=rx=ry=0;looking=false;drag=-1;
        if(map!=null){stickX=map.x[STICK];stickY=map.y[STICK];}
        invalidate();
    }
    private float unit(){return ScreenMap.fit(getWidth(),getHeight(),expand,page);}
    private void lower(float a,float b){
        if(!menu)return;
        float scale=unit();
        if(scale<=0)return;
        int point=ScreenMap.pause(page,ScreenMap.pageX(page,a,getWidth(),scale,ScreenMap.span(getWidth(),getHeight(),expand)),(b-getHeight()*.5f)/scale+120);
        if(point>=0){u=point&65535;v=point>>>16;}
    }
    boolean controllerAt(float x,float y,boolean insideChartView){
        if(map==null || !enabled || alpha==0)return false;
        int key=map.hit(x,y,pad);
        if(key!=SCREEN && !(floating && key==STICK))return true;
        return floating && !insideChartView && x<getWidth()*.5f;
    }
    private int hit(float x,float y){
        if(!menu){
            if(!enabled)return SCREEN;
            int key=map.hit(x,y,pad);
            int slot=gameplay&&!labeled&&alpha>0?map.shoulderSlot(key,x,swap,shoulderMask):-1;
            return slot<0?key:SLOT_I+slot;
        }
        // Deliberate touches inside the visible tab bar take precedence over
        // a floating stick or coincident controller artwork.
        if(tabs && ScreenMap.book(page)){
            float scale=unit(),span=ScreenMap.span(getWidth(),getHeight(),expand);
            if(scale>0){
                float px=ScreenMap.pageX(page,x,getWidth(),scale,span);
                float py=120+(y-getHeight()*.5f)/scale;
                if(py>=652/3f && py<240 && px>=400-span && px<400)
                    return ScreenMap.notebookFooter(page,px,py,span);
            }
        }else if(tabs){
            float fit=unit();
            if(fit>0){
                float px=ScreenMap.pageX(page,x,getWidth(),fit,ScreenMap.span(getWidth(),getHeight(),expand));
                float py=120+(y-getHeight()*.5f)/fit;
                if(page==ScreenMap.MAP){
                    float span=ScreenMap.span(getWidth(),getHeight(),expand);
                    px+=(span-432)*.5f;
                    if(py>=652/3f && py<240){
                        float offset=(getWidth()*.5f-x)/fit+span*.5f;
                        if(offset>=0 && offset<100)return offset<49?TouchMap.B:TouchMap.A;
                    }
                }
                int dest=ScreenMap.tab(px,py);
                if(dest!=0)return TAB+dest;
            }
        }
        // Test the actual controller in screen coordinates, even in the margins.
        if(enabled && ScreenMap.pauseControls(page)){
            int key=map.hit(x,y,pad);
            // A hidden floating stick has no fixed hit box over menu tabs.
            if(key!=SCREEN && !(floating && key==STICK))return key;
        }
        if(ScreenMap.filePage(page)){
            int button=ScreenMap.fileButton(page,getWidth(),getHeight(),expand,x,y);
            if(button>=0)return button;
        }
        float scale=unit();
        if(scale<=0)return -1;
        float a=ScreenMap.pageX(page,x,getWidth(),scale,ScreenMap.span(getWidth(),getHeight(),expand)),b=(y-getHeight()*.5f)/scale+120;
        if(b<0||b>=240)return -1;
        if(ScreenMap.book(page)){
            if(Math.abs(x-getWidth()*.5f)>=scale*ScreenMap.span(getWidth(),getHeight(),expand)*.5f)return -1;
            int button=tabs?-1:ScreenMap.menuButton(page,a,b);
            return button<0?SCREEN:button;
        }
        if(a< -16||a>=416)return -1;
        if(page==ScreenMap.RESET_WAIT)return -1;
        if(page==ScreenMap.RESET)return enabled?ScreenMap.resetButton(a,b):-1;
        if(tabs&&b>=211)return -1;
        if(ScreenMap.filePage(page))return SCREEN;
        int nativeButton=ScreenMap.menuButton(page,a,b);
        if(nativeButton!=-1)return nativeButton;
        if(a>=326&&b>=197&&(
                page==ScreenMap.SONGS||page==ScreenMap.SHORT_SONGS))return b<218?A:B;
        return SCREEN;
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
    void sample(MotionEvent e){
        tabRequest=0;
        if(map==null)return;
        if(edit){move(e);return;}
        int a=e.getActionMasked(),index=e.getActionIndex();
        if(a==MotionEvent.ACTION_CANCEL){clear();return;}
        if(a==MotionEvent.ACTION_DOWN||a==MotionEvent.ACTION_POINTER_DOWN){
            float px=e.getX(index),py=e.getY(index);
            int key=hit(px,py);
            if(key>TAB){
                if(owners.indexOfValue(SCREEN)<0)tabRequest=key-TAB;
                key=-1;
            }
            if(key==SCREEN&&(page==ScreenMap.NOTEBOOK||page==ScreenMap.SCHEDULE)&&menu){
                if(owners.indexOfValue(BOOK_PAD)<0){
                    bookX=px;bookY=py;key=BOOK_PAD;
                }else key=-1;
            }
            if(menu && floating && enabled && ScreenMap.pauseControls(page) &&
               !ScreenMap.book(page) && (key==SCREEN || key==-1) &&
               px<getWidth()*.5f && owners.indexOfValue(STICK)<0){
                // A short tap is still delivered to the original file/item.
                // Dragging instead owns the stick and never selects a row.
                stickTap=key==SCREEN;
                key=STICK;
            }
            if(key==SCREEN&&owners.indexOfValue(SCREEN)>=0)key=-1;
            if(!menu&&floating&&enabled&&key==SCREEN&&px<getWidth()*.38f&&py>getHeight()*.28f){
                u=v=-1;lower(px,py);
                if(u<0)key=STICK;
            }
            if(enabled&&!menu&&orbit&&key==SCREEN&&px>=getWidth()*.5f&&owners.indexOfValue(CAMERA)<0){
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
            int owner=owners.get(e.getPointerId(index),-1);
            boolean tap=owner==STICK && stickTap &&
                    Math.hypot(e.getX(index)-stickX,e.getY(index)-stickY)<=faceSlop;
            if(owner==STICK)stickTap=false;
            if(menu&&(owner==SCREEN || tap)){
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
            if(menu&&page==ScreenMap.RESET){
                buttons|=1<<ScreenMap.resetCode(k);
            }else if(k==SLOT_I||k==SLOT_II){
                if(!menu&&gameplay){u=292;v=k==SLOT_I?28:212;}
            }else if(k==BOOK_PAD){
                float scale=unit();
                if(scale>0)buttons|=ScreenMap.notebookDirection((aX-bookX)/scale,(aY-bookY)/scale);
            }else if(k==SCREEN)lower(aX,aY);
            else if(k==CAMERA){
                float ax=aX-originX,ay=aY-originY;
                float radius=Math.max(map.size[STICK]*.36f,(float)Math.hypot(ax,ay));
                looking=true;rx=ax/radius;ry=ay/radius;
            }else if(k==STICK){
                float ax=aX-stickX,ay=aY-stickY;
                if(stickTap && Math.hypot(ax,ay)<=faceSlop)continue;
                stickTap=false;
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
    private void prompt(Canvas c,float x,float y,String label,int code){
        ink.setTextAlign(Paint.Align.CENTER);
        ink.setTextSize(9.25f);
        ink.setFakeBoldText(true);
        ink.setColor(0xff160f18);
        c.drawText(label,x+1,y+1,ink);
        ink.setColor((buttons&(1<<code))!=0?0xffffbe4b:0xfffff5de);
        c.drawText(label,x,y,ink);
        ink.setFakeBoldText(false);
    }
    private static final String[] RESET_LABELS={"▲","▼","B","A"};
    private void menuPrompts(Canvas c){
        if(page==ScreenMap.RESET_WAIT)return;
        if(page==ScreenMap.RESET){
            if(!enabled)return;
            c.save();
            c.translate(getWidth()*.5f,getHeight()*.5f);c.scale(unit(),unit());c.translate(-200,-120);
            int y=ScreenMap.RESET_Y;
            for(int i=0;i<RESET_LABELS.length;i++){
                int x=ScreenMap.resetCenter(i);
                ink.setColor(0xb0201927);
                c.drawRoundRect(x-18,y-13,x+18,y+13,6,6,ink);
                prompt(c,x,y+3,RESET_LABELS[i],ScreenMap.resetCode(ScreenMap.RESET_KEYS[i]));
            }
            c.restore();
            return;
        }
    }
    @Override protected void onDraw(Canvas c){
        if(map==null)return;
        if(!edit&&menu)menuPrompts(c);
        if(!enabled||(menu&&!ScreenMap.pauseControls(page)))return;
        if(looking){
            float size=map.size[STICK];
            p.setAlpha(alpha);
            square(originX,originY,size*.25f);
            c.drawBitmap(cRange,null,box,p);
            square(originX+rx*size*.25f,originY+ry*size*.25f,size*.25f);
            c.drawBitmap(cStick,null,box,p);
        }
        for(int i=0;i<=PAD;i++){
            if(i==PAD&&!pad)continue;
            float cx=map.x[i],cy=map.y[i],s=map.size[i];
            boolean down=edit?GROUP[i]==drag:(buttons&(1<<i))!=0;
            p.setStyle(Paint.Style.FILL);p.setAlpha(alpha);
            square(cx,cy,s/2);
            if(i==STICK){
                boolean bookDrag=floating && owners.indexOfValue(BOOK_PAD)>=0;
                down=bookDrag || owners.indexOfValue(STICK)>=0;
                if(floating&&!down)continue;
                float ox=bookDrag?bookX:stickX,oy=bookDrag?bookY:stickY;
                square(ox,oy,s/2);c.drawBitmap(range,null,box,p);
                square(ox+x*s*.5f,oy+y*s*.5f,s*.5f);
            }else if(i==PAD){
                SariaTouchArt.dpad(c,p,cross,cx,cy,s,(buttons&1024)!=0,(buttons&2048)!=0,
                        (buttons&4096)!=0,(buttons&8192)!=0,alpha);
                p.setStyle(Paint.Style.FILL);
                continue;
            }else if(i<=ZR){
                SariaTouchArt.button(c,p,cx,cy,s,i>=L,down,alpha);
                p.setStyle(Paint.Style.FILL);
                if(edit||(i<L&&(menu||labeled||!gameplay))){
                    ink.setTextAlign(Paint.Align.CENTER);ink.setTextSize(s*(i>=L?.18f:.4f));
                    ink.setColor(Color.WHITE);ink.setAlpha(Math.min(255,alpha*2));
                    c.drawText(NAMES[i],cx,cy-(ink.ascent()+ink.descent())*.5f,ink);
                }
                continue;
            }
            c.drawBitmap(down?pressed[i]:normal[i],null,box,p);
        }
    }
}
