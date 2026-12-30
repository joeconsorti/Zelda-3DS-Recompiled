// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import android.graphics.*;
import org.citra.citra_emu.overlay.SariaTouchArt;

/** A 10-glyph window into the native dialogue atlas. No system font metrics. */
final class DialogueCount implements SariaTouchArt.Counter {
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG|Paint.FILTER_BITMAP_FLAG);
    private final Rect source=new Rect();
    private final RectF target=new RectF();
    private final Options options;
    private Bitmap digits;
    private int[] data;
    private boolean light;
    DialogueCount(Options options){this.options=options;}
    @Override public void draw(Canvas c,int count,float x,float y,float size,int alpha){
        boolean thin=options.number("font",2)==1;
        if(digits==null || thin!=light){
            data=GameActivity.countGlyphs(thin);
            digits=Bitmap.createBitmap(640,64,Bitmap.Config.ALPHA_8);
            java.nio.ByteBuffer coverage=java.nio.ByteBuffer.allocateDirect(640*64);
            for(int i=20;i<data.length;i++)coverage.put((byte)data[i]);
            coverage.flip();
            digits.copyPixelsFromBuffer(coverage);
            light=thin;
        }
        float scale=size/34f, width=(count>=100?20:count>=10?14.8f:9.4f)*scale;
        float cx=x+size*.39f-width/2,cy=y+size*.25f;
        int first=count>=100?100:count>=10?10:1;
        float advance=0;
        for(int m=first;m>0;m/=10)advance+=data[2*(count/m%10)+1];
        float k=Math.min(10.4f*scale/64,(width-2*scale)/advance);
        for(int shadow=1;shadow>=0;shadow--){
            float pos=cx-advance*k/2;
            float top=cy-32*k+shadow*.65f*scale;
            paint.setColor(shadow!=0?0xff090c09:count==0?0xffb0b8b6:0xfffff9e9);
            paint.setAlpha(alpha);
            for(int m=first;m>0;m/=10){
                int n=count/m%10;
                float left=pos-data[2*n]*k;
                source.set(64*n,0,64*n+64,64);
                target.set(left,top,left+64*k,top+64*k);
                c.drawBitmap(digits,source,target,paint);
                pos+=data[2*n+1]*k;
            }
        }
    }
}
