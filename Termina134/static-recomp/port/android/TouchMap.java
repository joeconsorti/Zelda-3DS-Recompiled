// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

// All positions are normalized over a group's available travel. A shoulder
// pair owns exactly one origin, even when dragged by the lower button.
final class TouchMap {
    // Same gesture as SariaFaceDragCamera. Keep the original action held
    // while one face-button pointer also drives the right stick.
    static final class FaceDragCamera {
        private final float[] startX=new float[32],startY=new float[32];
        private int held,owner=-1;
        float x,y,originX,originY;
        void down(int id,float px,float py){
            held|=1<<id;startX[id]=px;startY[id]=py;
        }
        boolean move(int id,float px,float py,float slop,float radius){
            if((held&(1<<id))==0 || (owner!=-1&&owner!=id))return false;
            float dx=px-startX[id],dy=py-startY[id];
            float distance=(float)Math.hypot(dx,dy);
            if(!Float.isFinite(distance)||(owner==-1&&distance<=slop))return false;
            owner=id;originX=startX[id];originY=startY[id];
            float amount=distance<=slop?0:Math.min(1,(distance-slop)/Math.max(1,radius))/distance;
            x=dx*amount;y=dy*amount;
            return true;
        }
        void up(int id){
            held&=~(1<<id);
            if(owner==id)owner=-1;
        }
        void cancel(){held=0;owner=-1;}
    }
    static final int A=0,B=1,X=2,Y=3,L=4,R=5,ZL=6,ZR=7,START=8,SELECT=9,
            STICK=10,PAD=11,SCREEN=12;
    static final int[] GROUP={0,0,0,0,1,2,1,2,3,4,5,6};
    static final int GROUPS=7;
    final float[] x=new float[12],y=new float[12],size=new float[12];
    final float[] nx=new float[GROUPS],ny=new float[GROUPS],gw=new float[GROUPS],gh=new float[GROUPS];
    final boolean portrait;
    final String profile;
    final int width,height;
    final float inset,step,shoulderStep;
    static int defaultSize(boolean portrait){return portrait?70:67;}
    static int defaultGap(boolean portrait){return portrait?104:73;}

    TouchMap(int w,int h,boolean inner,int scale,int spacing){
        width=w;height=h;portrait=h>=w;
        profile=(inner?"inner":"cover")+(portrait?"-portrait":"-landscape");
        float small=Math.min(w,h);
        inset=.021f*small;
        float u=small*Math.max(.5f,Math.min(1.55f,scale/100f));
        for(int i=0;i<12;i++)size[i]=u*(i<4?.11f:i<8?.18f:i<10?.08f:i==STICK?.275f:.22f);
        // Keep the two shoulder blocks on their own sides on narrow panels.
        if(portrait)for(int i=L;i<=ZR;i++)size[i]=Math.min(size[i],.225f*small);
        float ratio=spacing>=100?spacing/100f:.665f+.335f*(spacing-25)/75;
        step=size[A]*ratio;
        shoulderStep=size[L]*.55f;
        gw[0]=gh[0]=size[A]+2*step;
        // Each block owns the entire diagonal, including its outer trigger.
        gw[1]=size[L]*1.62f;
        gw[2]=size[R]*1.48f;
        gh[1]=gh[2]=size[L]*.5f+shoulderStep;
        for(int i=START;i<=PAD;i++)gw[GROUP[i]]=gh[GROUP[i]]=size[i];
        reset();
    }
    void reset(){
        if(portrait){
            set(0,.985f,.865f);
            set(1,0,.605f);set(2,1,.605f);
            set(3,.57f,1);set(4,.43f,1);
            set(5,.018f,.79f);set(6,.035f,1);
            return;
        }
        // Keep each thumb cluster anchored to its nearest edge when
        // unfolding. At the reference size the spacing follows the art.
        float h=height;
        float faceX=width-Math.max(.20f*h,inset+gw[0]/2);
        float faceY=Math.min(.588f*h,h-inset-gh[0]/2);
        float top=Math.min(.44f*h,faceY-step-size[A]*.9f);
        float rise=.44f*h-top;
        center(0,faceX,faceY);
        center(1,.165f*h,.484f*h-rise);
        center(2,width-.115f*h,.474f*h-rise);
        center(3,faceX-.043f*h,Math.min(.467f*h,faceY-step-size[A]*.75f));
        center(4,faceX-Math.max(.104f*h,step+size[SELECT]*.65f),faceY-.056f*h);
        center(5,.135f*h,.79f*h);
        center(6,.275f*h,.553f*h-rise*.5f);
    }
    private void center(int group,float cx,float cy){
        set(group,(cx-inset-gw[group]/2)/Math.max(1,width-2*inset-gw[group]),
                (cy-inset-gh[group]/2)/Math.max(1,height-2*inset-gh[group]));
    }
    static float clip(float f){return Math.max(0,Math.min(1,f));}
    void set(int group,float left,float top){
        nx[group]=clip(left);ny[group]=clip(top);
        float cx=inset+gw[group]/2+nx[group]*Math.max(0,width-2*inset-gw[group]);
        float cy=inset+gh[group]/2+ny[group]*Math.max(0,height-2*inset-gh[group]);
        for(int i=0;i<GROUP.length;i++)if(GROUP[i]==group){
            x[i]=cx;y[i]=cy;
            if(i<4){
                x[i]+=i==A?step:i==Y?-step:0;
                y[i]+=i==B?step:i==X?-step:0;
            }else if(i<8){
                float sign=i<ZL?-1:1;
                x[i]+=sign*(i%2==0?-1:1)*(gw[group]-size[i])*.5f;
                y[i]+=sign*shoulderStep*.5f;
            }
        }
    }
    void drag(int group,float startX,float startY,float dx,float dy){
        set(group,startX+dx/Math.max(1,width-2*inset-gw[group]),
                startY+dy/Math.max(1,height-2*inset-gh[group]));
    }
    // Invert Device::render's centered game viewport, including the extra
    // uniform fit it applies to orthographic draws on a narrow display.
    boolean hudPositions(boolean expand,float[] out){
        return hudPositions(expand,out,false);
    }
    int shoulderSlot(int key,float px,boolean swap,int mask){
        int slot=key-(swap?L:ZL);
        if(slot<0||slot>1||(mask&(1<<slot))==0)return -1;
        // The ends of the pill retain the native modifier action.
        return Math.abs(px-x[key])<=size[key]*.25f?slot:-1;
    }
    boolean hudPositions(boolean expand,float[] out,boolean swap){
        if(width<=0||height<=0||(out.length!=12&&out.length!=15&&out.length!=21))return false;
        float span=ScreenMap.span(width,height,expand);
        float scale=Math.min(width/span,height/240f);
        float fit=scale*Math.min(1f,span/400f);
        if(out.length==21)for(int i=0;i<2;++i){
            int key=(swap?L:ZL)+i;
            out[15+3*i]=(x[key]-width*.5f)/fit+200;
            out[16+3*i]=(y[key]-height*.5f)/fit+120;
            out[17+3*i]=size[key]*.48f/fit;
        }
        if(out.length>=15){
            out[12]=(x[PAD]+size[PAD]/3-width*.5f)/fit+200;
            out[13]=(y[PAD]-height*.5f)/fit+120;
            out[14]=Math.min(100,Math.max(6,size[PAD]*.36f/fit));
        }
        for(int i=A;i<=Y;i++){
            float px=x[i]-width*.5f,py=y[i]-height*.5f;
            // The final sprite pass can also draw in the window margins.
            out[3*i]=px/fit+200;
            out[3*i+1]=py/fit+120;
            out[3*i+2]=size[i]/fit;
        }
        return true;
    }
    int hit(float px,float py,boolean dpad){
        int target=SCREEN;
        float best=Float.MAX_VALUE;
        for(int i=0;i<GROUP.length;i++){
            if(!dpad&&i==PAD)continue;
            float dx=Math.abs(px-x[i])/size[i],dy=Math.abs(py-y[i])/size[i];
            if(dx>.57f||dy>(i>=L&&i<=ZR?.272f:.57f))continue;
            float score=dx*dx+dy*dy;
            if(score<best){best=score;target=i;}
        }
        return target;
    }
}
