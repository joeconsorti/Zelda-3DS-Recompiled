// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.graphics.Bitmap;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.view.PixelCopy;
import android.view.Surface;
import android.view.SurfaceView;
import java.io.ByteArrayOutputStream;
import java.util.ArrayList;
import java.util.concurrent.atomic.AtomicBoolean;

// Surface copies and JPEG encoding never run on the presentation, mixer or UI thread.
final class FlightCapture {
    private final HandlerThread worker=new HandlerThread("Game surface capture",android.os.Process.THREAD_PRIORITY_BACKGROUND);
    private final Handler handler;
    private final ArrayList<FlightReport.Shot> saved=new ArrayList<>();
    private final AtomicBoolean busy=new AtomicBoolean();
    private long last,follow,priorCue,lastBurst,lastWings;
    private int queued;
    FlightCapture(){worker.start();handler=new Handler(worker.getLooper());}
    void close(){worker.quitSafely();}
    synchronized ArrayList<FlightReport.Shot> snapshot(){return new ArrayList<>(saved);}
    private synchronized void append(FlightReport.Shot shot){
        // Preserve early evidence and rotate the recent set. If the early set
        // predates the first dash, prefer that dash to generic startup stalls.
        if(saved.size()>=24){
            int drop=12;
            if((shot.reason&3)!=0){
                for(int i=0;i<12;i++)if((saved.get(i).reason&3)==0){drop=i;break;}
            }
            saved.remove(drop);
        }
        saved.add(shot);
        busy.set(false);
    }
    void poll(SurfaceView view,int flags){
        long now=SystemClock.uptimeMillis();
        if((flags&64)!=0)queued|=64;
        if((flags&3)!=0){
            if(now-priorCue>450 && now-lastBurst>800)queued|=flags;
            priorCue=now;
        }
        if((flags&16)!=0 && now-lastWings>1200){queued|=16;lastWings=now;}
        if(now-last>2000)queued|=flags&12;
        if(follow!=0 && now>=follow){queued|=32;follow=0;}
        if(queued==0 || busy.get() || (now-last<150 && (queued&64)==0))return;
        Surface surface=view.getHolder().getSurface();
        int width=view.getWidth(),height=view.getHeight();
        if(!surface.isValid() || width<1 || height<1)return;
        final int reason=queued;
        queued=0;last=now;
        if((reason&3)!=0){lastBurst=now;follow=now+220;}
        final double scale=Math.min(1.0,((reason&64)!=0?1280.0:540.0)/Math.max(width,height));
        busy.set(true);
        handler.post(()->{
            long start=System.nanoTime()/1000;
            try{
                Bitmap b=Bitmap.createBitmap(Math.max(1,(int)(width*scale)),Math.max(1,(int)(height*scale)),Bitmap.Config.ARGB_8888);
                PixelCopy.request(surface,b,status->{
                    long end=System.nanoTime()/1000;
                    byte[] jpeg=null;
                    try{
                        if(status==PixelCopy.SUCCESS){
                            ByteArrayOutputStream bytes=new ByteArrayOutputStream();
                            if(b.compress(Bitmap.CompressFormat.JPEG,86,bytes))jpeg=bytes.toByteArray();
                        }
                    }catch(RuntimeException ignored){}finally{
                        b.recycle();
                        append(new FlightReport.Shot(start,end,reason,jpeg==null && status==0?-2:status,jpeg));
                    }
                },handler);
            }catch(RuntimeException e){
                append(new FlightReport.Shot(start,System.nanoTime()/1000,reason,-1,null));
            }
        });
    }
}
