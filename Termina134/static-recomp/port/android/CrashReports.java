// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.app.ActivityManager;
import android.app.Application;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;
import java.io.*;
import java.util.zip.ZipOutputStream;

public final class CrashReports extends Application {
    private static volatile SessionJournal current;
    @Override public void onCreate(){
        super.onCreate();
        Thread.UncaughtExceptionHandler prior=Thread.getDefaultUncaughtExceptionHandler();
        if(prior!=null)Thread.setDefaultUncaughtExceptionHandler((thread,error)->{
            try{
                SessionJournal s=current;
                if(s==null)s=new SessionJournal(getFilesDir(),System.currentTimeMillis());
                s.exception(error);
            }catch(Throwable ignored){
                // Android must still receive the original exception.
            }finally{prior.uncaughtException(thread,error);}
        });
    }
    static SessionJournal begin(Context context){
        SessionJournal s=new SessionJournal(context.getFilesDir(),System.currentTimeMillis());
        current=s;
        return s;
    }
    static void finish(SessionJournal s){
        if(s!=null)s.end();
        if(current==s)current=null;
    }
    // Keep native signal delivery and Android tombstone collection intact.
    // Do not copy process memory, stack contents or microphone data.
    static String exits(Context context){
        if(Build.VERSION.SDK_INT<30)return "Android 11 or newer required for OS exit history.\n";
        StringBuilder text=new StringBuilder();
        try{
            ActivityManager am=context.getSystemService(ActivityManager.class);
            for(ApplicationExitInfo exit:am.getHistoricalProcessExitReasons(context.getPackageName(),0,32)){
                int r=exit.getReason();
                String label=r==ApplicationExitInfo.REASON_CRASH_NATIVE?"native crash":
                    r==ApplicationExitInfo.REASON_CRASH?"Java crash":
                    r==ApplicationExitInfo.REASON_ANR?"ANR":
                    r==ApplicationExitInfo.REASON_LOW_MEMORY?"low memory":
                    r==ApplicationExitInfo.REASON_SIGNALED?"signal":
                    r==ApplicationExitInfo.REASON_USER_REQUESTED?"user requested":"other";
                text.append(exit.getTimestamp()).append(" pid=").append(exit.getPid()).append(" ").append(label)
                    .append(" reason=").append(r).append(" status=").append(exit.getStatus())
                    .append(" pss_kb=").append(exit.getPss()).append('\n');
            }
        }catch(RuntimeException e){return "Android process history unavailable.\n";}
        return text.length()==0?"No OS exit records available.\n":text.toString();
    }
    static void history(Context c,OutputStream out)throws IOException{
        try(ZipOutputStream zip=new ZipOutputStream(new BufferedOutputStream(out))){
            SessionJournal.collect(zip,c.getFilesDir(),0,exits(c));
            FlightReport.text(zip,"report.txt",RecoveryLog.BUILD_LABEL+" launcher export. Historical reports only.\n"+
                c.getSharedPreferences("recovery",MODE_PRIVATE).getString("history",""));
        }
    }
}
