// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.content.Context;
import android.net.Uri;
import android.util.Log;
import java.io.*;
import java.nio.file.Files;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;

final class GameInstall {
    private static final ExecutorService worker=Executors.newSingleThreadExecutor();
    private static native boolean convert(String stage,String modules,String library);
    static volatile String progress;
    static volatile String error;
    private static String report(File folder,String name,String fallback)throws IOException{
        File f=new File(folder,name);
        return f.isFile() && f.length()<=1024
            ? new String(Files.readAllBytes(f.toPath()),java.nio.charset.StandardCharsets.UTF_8) : fallback;
    }
    static synchronized void begin(Context context,Uri uri){
        if(progress!=null)return;
        Context app=context.getApplicationContext();
        boolean upgrade=uri==null;
        progress=upgrade?"Updating game code…":"Reading game…";
        error=null;
        worker.execute(()->{
            PreparedGame game=new PreparedGame(app.getFilesDir());
            try {
                game.reset();
                File source=new File(game.stage,"source.cci");
                if(upgrade)game.stageUpgrade();
                else try(InputStream in=app.getContentResolver().openInputStream(uri)){
                    copy(in,source,2147483648L,2570000000L);
                }
                if(!upgrade)progress="Preparing game…";
                File modules=new File(app.getCodeCacheDir(),"python314.zip");
                try(InputStream in=app.getAssets().open("python314.zip")){
                    copy(in,modules,67108864L,upgrade?85000000L:2500000000L);
                }
                System.loadLibrary("mmimport");
                if(!convert(game.stage.getPath(),modules.getPath(),app.getApplicationInfo().nativeLibraryDir)){
                    String step=report(game.stage,"step.txt","Starting importer");
                    String detail=report(game.stage,"failure.txt","Native importer unavailable");
                    if(step.equals("Checking cartridge"))
                        detail+="\nSelect a decrypted US Rev 1 .cci or .3ds file.";
                    throw new IOException(step+"\n"+detail);
                }
                if(upgrade)game.publishUpgrade();
                else {
                    Files.delete(source.toPath());
                    game.publish();
                }
            } catch(Exception | LinkageError failure){
                Log.e("MMImport","Game preparation failed",failure);
                error=failure instanceof IOException && failure.getMessage()!=null
                    ? failure.getMessage() : progress+"\n"+failure.getClass().getSimpleName();
            } finally {
                try {game.discard();}catch(IOException failure){Log.w("MMImport","Cleanup failed",failure);}
                progress=null;
            }
        });
    }
    private static void copy(InputStream in,File target,long limit,long reserve)throws IOException{
        if(in==null)throw new IOException("Cannot open selected game");
        try(FileOutputStream out=new FileOutputStream(target)){
            byte[] buffer=new byte[1048576];
            long bytes=0,checkAt=0;
            for(int n;(n=in.read(buffer))!=-1;){
                bytes+=n;
                if(bytes>limit)throw new IOException("File is too large for this game");
                if(bytes>=checkAt){
                    if(target.getUsableSpace()<reserve+33554432L)throw new IOException("Free more space before preparing the game");
                    checkAt=bytes+16777216;
                }
                out.write(buffer,0,n);
            }
        }
    }
}
