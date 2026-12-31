// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import static org.saria.termina.TerminaMap.*;
import java.io.IOException;
import java.io.InputStream;

/** Immutable bitmaps decoded on the loader thread. Previews use the very same layers. */
final class MapArtwork {
    private final Bitmap base;
    private final Bitmap[] layers=new Bitmap[patches.length];
    int getWidth(){return base.getWidth();}
    int getHeight(){return base.getHeight();}
    private static Bitmap read(Context context,String name,int w,int h) throws IOException {
        try(InputStream in=context.getAssets().open("map/"+name+".png")){
            Bitmap image=BitmapFactory.decodeStream(in);
            if(image==null || image.getWidth()!=w || image.getHeight()!=h)
                throw new IOException("Invalid map bitmap "+name);
            image.setDensity(Bitmap.DENSITY_NONE);
            image.prepareToDraw();
            return image;
        }
    }
    private MapArtwork(Context context) throws IOException {
        base=read(context,"termina",3840,2160);
        for(int i=0;i<patches.length;i++){
            Patch p=patches[i];
            layers[i]=read(context,p.asset,p.w,p.h);
        }
    }
    static MapArtwork load(Context context){
        try{return new MapArtwork(context);}
        catch(IOException error){
            android.util.Log.e("Termina","Cannot read packaged world map",error);
            return null;
        }
    }
    void draw(Canvas c,Rect src,RectF dst,Paint paint,int restored){
        // One transform for every source pixel, even at fractional zoom.
        int w=src==null?getWidth():src.width(),h=src==null?getHeight():src.height();
        c.save();
        c.clipRect(dst);
        c.translate(dst.left,dst.top);
        c.scale(dst.width()/w,dst.height()/h);
        if(src!=null)c.translate(-src.left,-src.top);
        c.drawBitmap(base,0,0,paint);
        for(int i=0;i<patches.length;i++){
            Patch p=patches[i];
            if((restored&p.bit)!=0 && (src==null || src.intersects(p.x,p.y,p.x+p.w,p.y+p.h)))
                c.drawBitmap(layers[i],p.x,p.y,paint);
        }
        c.restore();
    }
}
