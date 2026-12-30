// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.*;
import android.os.SystemClock;
import android.view.View;
import java.io.*;
import java.util.Random;

/** The launch scene has its own clock. No game session runs behind it. */
final class Grove extends View {
    static final int GOLD=0xffffc683,IVORY=0xfffff6da,MINT=0xffefa1c7;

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
    // Paint the static sky once per viewport. Only sparks and hands move.
    private Bitmap sky;
    private float cx,cy,unit;
    private final Path roof=new Path();
    private void peak(Canvas c,float x,float y,float span,float height){
        roof.rewind();roof.moveTo(x-span,y);roof.lineTo(x,y-height);roof.lineTo(x+span,y);
        roof.close();c.drawPath(roof,paint);
    }
    @Override protected void onSizeChanged(int w,int h,int a,int b){
        if(w==0||h==0)return;
        portrait=h>w;
        unit=Math.min(w,h)/400f;
        cx=w*(portrait?.50f:.764f);cy=h*(portrait?.32f:.55f);
        float k=Math.min(1f,1600f/Math.max(w,h));
        sky=Bitmap.createBitmap(Math.max(1,Math.round(w*k)),Math.max(1,Math.round(h*k)),Bitmap.Config.ARGB_8888);
        Canvas c=new Canvas(sky);c.scale(k,k);
        paint.setAlpha(255);
        paint.setShader(new LinearGradient(0,0,0,h,new int[]{0xff0c0b2a,0xff412063,0xffb3486a,0xffffac6b},
            new float[]{0,.4f,.72f,1},Shader.TileMode.CLAMP));
        c.drawRect(0,0,w,h,paint);paint.setShader(null);
        Random r=new Random(331);
        for(int i=0;i<240;i++){
            float x=r.nextFloat()*w,y=r.nextFloat()*h*.76f;
            paint.setColor(IVORY);paint.setAlpha(50+r.nextInt(150));
            c.drawCircle(x,y,unit*(.22f+r.nextFloat()*.5f),paint);
        }
        c.save();c.translate(cx,cy);c.scale(unit,unit);
        float my=portrait?-48:-70;
        paint.setColor(IVORY);
        paint.setShader(new RadialGradient(0,my,180,new int[]{0xffffa869,0x70ff8465,0x00ff8465},
                new float[]{0,.46f,1},Shader.TileMode.CLAMP));
        c.drawCircle(0,my,180,paint);
        paint.setShader(new LinearGradient(0,my-80,0,my+80,0xffffedbc,0xffef7961,Shader.TileMode.CLAMP));
        c.drawCircle(0,my,80,paint);paint.setShader(null);
        paint.setColor(0x1d9b4158);
        for(int i=0;i<23;i++){
            float angle=r.nextFloat()*6.283f,rad=25+r.nextFloat()*39;
            c.drawCircle((float)Math.cos(angle)*rad,my+(float)Math.sin(angle)*rad,1+r.nextFloat()*12,paint);
        }
        c.restore();
        for(int layer=0;layer<3;layer++){
            float line=cy+(50+layer*47)*unit;
            int color=new int[]{0xff592854,0xff311b44,0xff140f2c}[layer];
            for(float x=-30*unit;x<w+50*unit;){
                float span=(12+r.nextInt(22))*unit,y=line+r.nextInt(28)*unit;
                paint.setColor(color);
                c.drawRect(x-span,y-1,x+span,h,paint);
                peak(c,x,y,span+3*unit,(14+r.nextInt(39))*unit);
                paint.setColor(0xbaffac69);
                if(r.nextBoolean())c.drawRect(x-2*unit,y+7*unit,x+2*unit,y+13*unit,paint);
                x+=span*1.45f;
            }
        }
        c.save();c.translate(cx,cy);c.scale(unit,unit);
        paint.setColor(0xff130e2c);c.drawRect(-25,-29,25,h/unit,paint);
        peak(c,0,-27,39,65);c.drawCircle(0,0,46,paint);
        paint.setColor(GOLD);c.drawCircle(0,0,39,paint);
        paint.setColor(0xff311738);c.drawCircle(0,0,36,paint);
        paint.setColor(GOLD);
        for(int i=0;i<12;i++){c.drawRect(-1.2f,-33,1.2f,i%3==0?-26:-29,paint);c.rotate(30);}
        for(int i=-1;i<=1;i++)c.drawRect(i*10-2,60,i*10+2,86,paint);
        c.restore();
        paint.setShader(portrait?
            new LinearGradient(0,h*.27f,0,h*.78f,0x00100924,0xfb100924,Shader.TileMode.CLAMP):
            new LinearGradient(0,0,w*.66f,0,0xf5100924,0x00100924,Shader.TileMode.CLAMP));
        c.drawRect(0,0,w,h,paint);paint.setShader(null);
        crop.set(0,0,w,h);
    }
    @Override protected void onDraw(Canvas c){
        if(sky==null)return;
        int w=getWidth(),h=getHeight();
        float t=animate?(SystemClock.uptimeMillis()-start)*.001f:0;
        paint.setColor(IVORY);c.drawBitmap(sky,null,crop,paint);
        c.save();c.translate(cx,cy);c.scale(unit,unit);
        paint.setColor(GOLD);c.rotate(55+t*1.5f);
        paint.setStrokeWidth(2);c.drawLine(0,4,0,-27,paint);
        c.rotate(-113-t*1.375f);paint.setStrokeWidth(3);
        c.drawLine(0,2,0,-19,paint);c.drawCircle(0,0,3.3f,paint);c.restore();
        paint.setShader(glow);
        for(int i=0;i<motes.length;i+=4){
            float f=motes[i+2],phase=motes[i+3]*6.28f+t*(.4f+f);
            float x=motes[i]*w+unit*12*(float)Math.sin(phase*.55f);
            float drift=(motes[i+1]+t*(.007f+f*.017f))%1;
            float y=(1-drift)*h,r=unit*(1.6f+f*5);
            paint.setAlpha((int)((138+98*Math.sin(phase*1.5))*Math.sin(drift*Math.PI)));
            c.save();c.translate(x,y);c.scale(r,r);c.drawCircle(0,0,1,paint);c.restore();
        }
        paint.setShader(null);paint.setAlpha(255);
        if(panel)c.drawColor(0xb20d0820);
        if(animate&&isShown()&&hasWindowFocus())postInvalidateOnAnimation();
    }
    @Override public void onWindowFocusChanged(boolean focus){super.onWindowFocusChanged(focus);if(focus)invalidate();}

}
