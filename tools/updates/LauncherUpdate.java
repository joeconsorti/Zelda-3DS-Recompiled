// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.updates;

import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.provider.MediaStore;
import android.widget.TextView;
import android.widget.Toast;
import java.io.*;

/** One check per home activity. Rebuilding the menu only rebinds its label. */
public final class LauncherUpdate {
    private static final String MIME="application/vnd.android.package-archive";
    private static final int SAVE_APK=7918;
    private final Activity home;
    private final String game;
    private TextView button;
    private String label="Checking for updates…";
    private ReleaseFeed next;
    private boolean busy, saved;

    public LauncherUpdate(Activity activity,String title){
        home=activity;
        game=title;
        check();
    }
    public void attach(TextView view){
        button=view;
        button.setText(label);
        button.setOnClickListener(v->click());
    }
    private void show(String text){
        label=text;
        if(button!=null && !home.isDestroyed())button.setText(text);
    }
    private void check(){
        busy=true;
        show("Checking for updates…");
        new Thread(()->{
            try{
                String installed=home.getPackageManager().getPackageInfo(home.getPackageName(),0).versionName;
                ReleaseFeed release=ReleaseFeed.check(game,installed);
                home.runOnUiThread(()->{
                    busy=false;
                    next=release;
                    show(next==null?"Up to date · Recheck":"Download "+next.version);
                });
            }catch(Exception e){
                home.runOnUiThread(()->{busy=false;show("Check failed · Retry");});
            }
        },"Check releases").start();
    }
    private void click(){
        if(busy)return;
        if(saved){
            saved=false;
            show("Check for updates");
            try{home.startActivity(new Intent(DownloadManager.ACTION_VIEW_DOWNLOADS));}
            catch(ActivityNotFoundException e){
                Toast.makeText(home,"Your verified APK is in Downloads",Toast.LENGTH_LONG).show();
            }
        }else if(next==null)check();
        else if(Build.VERSION.SDK_INT>=29)download(null);
        else {
            // Android 9 has no scoped Downloads collection. Let the player
            // select the destination instead of asking for storage access.
            try{
                home.startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT)
                    .addCategory(Intent.CATEGORY_OPENABLE).setType(MIME)
                    .putExtra(Intent.EXTRA_TITLE,next.name),SAVE_APK);
            }catch(ActivityNotFoundException e){
                Toast.makeText(home,"File picker unavailable",Toast.LENGTH_LONG).show();
            }
        }
    }
    public boolean result(int request,int code,Intent data){
        if(request!=SAVE_APK)return false;
        if(!busy && next!=null && code==Activity.RESULT_OK && data!=null && data.getData()!=null)
            download(data.getData());
        return true;
    }
    private void download(Uri destination){
        busy=true;
        show("Downloading…");
        ReleaseFeed chosen=next;
        new Thread(()->{
            File temp=null;
            try{
                temp=File.createTempFile("update-",".part",home.getCacheDir());
                chosen.download(temp,pct->home.runOnUiThread(()->show("Downloading "+pct+"%")));
                publish(temp,chosen.name,destination);
                home.runOnUiThread(()->{
                    next=null;
                    busy=false;
                    saved=destination==null;
                    show(saved?"Verified · Open Downloads":"Check for updates");
                    if(!home.isDestroyed())Toast.makeText(home,"Verified and saved "+chosen.name,Toast.LENGTH_LONG).show();
                });
            }catch(Exception error){
                home.runOnUiThread(()->{
                    next=null;
                    busy=false;
                    show("Download failed · Recheck");
                });
            }finally{
                if(temp!=null)temp.delete();
            }
        },"Download release").start();
    }
    private void publish(File temp,String name,Uri destination) throws IOException {
        ContentResolver resolver=home.getContentResolver();
        boolean scoped=destination==null;
        if(scoped){
            ContentValues v=new ContentValues();
            v.put(MediaStore.MediaColumns.DISPLAY_NAME,name);
            v.put(MediaStore.MediaColumns.MIME_TYPE,MIME);
            v.put(MediaStore.MediaColumns.IS_PENDING,1);
            destination=resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI,v);
            if(destination==null)throw new IOException("Downloads unavailable");
        }
        boolean done=false;
        try{
            try(InputStream in=new FileInputStream(temp);OutputStream out=resolver.openOutputStream(destination,"wt")){
                if(out==null)throw new IOException("Cannot save APK");
                byte[] buf=new byte[65536];
                for(int n;(n=in.read(buf))!=-1;)out.write(buf,0,n);
            }
            if(scoped){
                ContentValues v=new ContentValues();
                v.put(MediaStore.MediaColumns.IS_PENDING,0);
                if(resolver.update(destination,v,null,null)!=1)throw new IOException("Cannot publish APK");
            }
            done=true;
        }finally{
            if(scoped&&!done)resolver.delete(destination,null,null);
        }
    }
}
