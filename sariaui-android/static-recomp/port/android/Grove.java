// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.*;
import android.os.SystemClock;
import android.view.View;
import java.util.Random;

/** The launch scene has its own clock. No game session runs behind it. */
final class Grove extends View {
    static final int GOLD=0xfff0d199,IVORY=0xfffff6da,MINT=0xff94e5bc;
    private Bitmap forest;
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
    private final float[] motes=new float[54*4];
    private final RectF crop=new RectF();
    private final RadialGradient glow=new RadialGradient(0,0,1,
        new int[]{0xfffffbd2,0x88ffe685,0x00ffde61},new float[]{0,.15f,1},Shader.TileMode.CLAMP);
    private final Options options;
    private final long start=SystemClock.uptimeMillis();
    boolean panel;
    private boolean portrait,animate;
    Grove(Context context,Options options){
        super(context);
        this.options=options;
        Random rng=new Random(171);
        for(int i=0;i<motes.length;i++)motes[i]=rng.nextFloat();
        motion();
    }
    void motion(){
        animate=options.on("motion")&&ValueAnimator.areAnimatorsEnabled();
        invalidate();
    }
    // Render a layered sunrise once per viewport. Only the passing light,
    // drifting sparks and glint are repainted on the animation clock.
    private float cx,cy,unit;
    private final Path path=new Path();
    private void shape(Canvas c,int color,float... xy){
        path.rewind();path.moveTo(xy[0],xy[1]);
        for(int i=2;i<xy.length;i+=2)path.lineTo(xy[i],xy[i+1]);
        path.close();paint.setColor(color);c.drawPath(path,paint);
    }
    private void pine(Canvas c,float x,float y,float size,int ink){
        c.save();c.translate(x,y);c.scale(size,size);
        shape(c,ink,0,-1,-.14f,-.59f,-.07f,-.61f,-.23f,-.32f,-.11f,-.36f,-.30f,0,
            .28f,0,.12f,-.37f,.22f,-.32f,.08f,-.63f,.15f,-.57f);
        c.restore();
    }
    @Override protected void onSizeChanged(int w,int h,int oldW,int oldH){
        if(w<=0||h<=0)return;
        portrait=h>w;
        cx=w*(portrait?.5f:.755f);cy=h*(portrait?.265f:.51f);
        unit=Math.min(w,h)/(portrait?456f:400f);
        float k=Math.min(1f,2048f/Math.max(w,h));
        forest=Bitmap.createBitmap(Math.max(1,Math.round(w*k)),Math.max(1,Math.round(h*k)),Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(forest);c.scale(k,k);
        paint.setShader(new LinearGradient(0,0,0,cy+unit*100,new int[]{
            0xff092439,0xff26716d,0xffa6ce94,0xffffdb89},new float[]{0,.42f,.77f,1},Shader.TileMode.CLAMP));
        c.drawRect(0,0,w,h,paint);paint.setShader(null);
        c.save();c.translate(cx,cy);c.scale(unit,unit);
        Random r=new Random(319);
        float left=-cx/unit,right=(w-cx)/unit,floor=(h-cy)/unit;
        paint.setShader(new RadialGradient(0,-48,184,0xfffff7ba,0x00ffe897,Shader.TileMode.CLAMP));
        c.drawCircle(0,-48,184,paint);paint.setShader(null);
        paint.setColor(0xfffff7cb);c.drawCircle(0,-48,70,paint);
        for(int j=0;j<34;j++){
            float x=left+r.nextFloat()*(right-left),y=-166+r.nextFloat()*145;
            paint.setColor(0x45fff4c4);c.drawOval(x-55,y-1,x+55,y+1,paint);
        }
        int[] depths={0xff78a383,0xff458679,0xff286361,0xff15474a,0xff0a3138};
        for(int layer=0;layer<depths.length;layer++){
            int ink=depths[layer];
            for(float x=left-50;x<right+60;x+=layer<2?24:5){
                float y=14+layer*32+(float)Math.sin(x*.023+layer*3)*19-Math.min(88,Math.abs(x)*.31f);
                paint.setColor(ink);c.drawRect(x-15,y,x+15,floor,paint);
                if(layer<2)shape(c,ink,x-53,y+12,x+11,y-r.nextFloat()*38-8,x+68,y+13);
                else pine(c,x,y+7,10+r.nextFloat()*(12+layer*6),ink);
            }
        }
        for(int side:new int[]{1,-1}){
            c.save();c.scale(side,1);
            for(int j=0;j<8;j++)pine(c,130+j*26,144,136+r.nextFloat()*185,0xff092c31);
            shape(c,0xff081f27,144,212,192,-40,169,-109,126,-137,175,-126,150,-218,218,-232,226,66,270,212);
            for(int j=0;j<24;j++){
                paint.setColor(0xff081f27);
                c.drawCircle(104+r.nextFloat()*150,-205+r.nextFloat()*49,23+r.nextFloat()*34,paint);
            }
            c.restore();
        }
        // Stone steps and a narrow silver blade in the clearing.
        for(int j=0;j<5;j++){
            float x=50+26*j,y=64+14*j;
            paint.setColor(0xff0c282e);c.drawRect(-x,y,x,y+16,paint);
            paint.setColor(0xff568574);c.drawRect(-x,y,x,y+2,paint);
        }
        shape(c,0xff061e25,left,100,-105,122,0,132,115,120,right,93,right,floor,left,floor);
        shape(c,0xff15363b,-35,64,-27,29,24,29,36,64);
        shape(c,0xff89ad8a,-27,29,-16,22,18,22,24,29);
        shape(c,0xff2b5757,0,29,24,29,36,64,0,64);
        paint.setColor(GOLD);c.drawCircle(0,44,3,paint);
        shape(c,0xff092034,-7,-45,7,-45,4,26,-4,26);
        shape(c,0xffdefbf2,-5,-43,0,-43,0,26,-3,26);
        shape(c,0xff518792,0,-43,5,-43,3,26,0,26);
        paint.setColor(0xff192842);c.drawRect(-4,-85,4,-46,paint);
        for(int j=0;j<5;j++)shape(c,0xff559282,-3,-78+6*j,3,-75+6*j,3,-72+6*j,-3,-75+6*j);
        shape(c,0xff192842,-32,-33,-26,-48,0,-56,26,-48,32,-33,18,-41,0,-38,-18,-41);
        shape(c,GOLD,-7,-87,0,-95,7,-87,0,-79);
        shape(c,GOLD,-7,-48,0,-55,7,-48,0,-41);
        shape(c,0xff159e8d,-4,-48,0,-52,4,-48,0,-44);
        c.restore();
        paint.setShader(portrait?
            new LinearGradient(0,h*.30f,0,h*.73f,0x00041a1a,0xfa051a1c,Shader.TileMode.CLAMP):
            new LinearGradient(0,0,w*.64f,0,0xfa04191c,0x0003191a,Shader.TileMode.CLAMP));
        c.drawRect(0,0,w,h,paint);paint.setShader(null);crop.set(0,0,w,h);
    }
    @Override protected void onDraw(Canvas c){
        if(forest==null)return;
        int w=getWidth(),h=getHeight();
        float t=animate?(SystemClock.uptimeMillis()-start)*.001f:0;
        paint.setAlpha(255);c.drawBitmap(forest,null,crop,paint);
        c.save();c.translate(cx,cy);c.scale(unit,unit);
        float shine=(float)Math.pow(Math.max(0,Math.sin(t*1.24)),12);
        c.translate(-4,-23+10*(float)Math.cos(t*1.24));c.rotate(14);
        paint.setColor(Color.WHITE);paint.setAlpha(Math.round(235*shine));
        c.drawOval(-12,-.8f,12,.8f,paint);c.drawOval(-.8f,-16,.8f,16,paint);
        c.restore();
        paint.setShader(glow);
        for(int i=0;i<3;i++){
            float phase=t*.42f+i*2.1f;
            c.save();c.translate(cx+unit*(float)Math.sin(phase)*94,cy-unit*168);
            c.rotate(23+8*(float)Math.sin(phase));c.scale(unit*26,unit*310);
            paint.setAlpha(32);c.drawCircle(0,0,1,paint);c.restore();
        }
        for(int i=0;i<motes.length;i+=4){
            float f=motes[i+2],phase=motes[i+3]*6.28f+t*(.4f+f);
            float x=motes[i]*w+unit*12*(float)Math.sin(phase*.55f);
            float drift=(motes[i+1]+t*(.007f+f*.017f))%1;
            float y=(1-drift)*h,r=unit*(1.6f+f*5);
            paint.setAlpha((int)((138+98*Math.sin(phase*1.5))*Math.sin(drift*Math.PI)));
            c.save();c.translate(x,y);c.scale(r,r);c.drawCircle(0,0,1,paint);c.restore();
        }
        paint.setShader(null);paint.setAlpha(255);
        if(panel)c.drawColor(0xa5011113);
        if(animate&&isShown()&&hasWindowFocus())postInvalidateOnAnimation();
    }
    @Override public void onWindowFocusChanged(boolean focus){super.onWindowFocusChanged(focus);if(focus)invalidate();}

}
