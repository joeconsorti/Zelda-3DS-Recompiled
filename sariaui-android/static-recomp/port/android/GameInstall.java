// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import android.content.Context;
import android.content.pm.PackageManager;
import android.net.Uri;
import java.io.*;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;

/** Only this worker writes the game directory. Saves live outside it. */
final class GameInstall {
    private static final String UPDATER="org.saria.offlineupdate";
    private static final Uri TRANSFER=Uri.parse("content://org.saria.offlineupdate.game/");
    private static final String INITIAL="ef210566e1d9d16879a746dfb063fcbad232f0171d860de906531ecc526cc020";
    private static final String CODE="f1f9b95d4beb5c71f70b1188c7533aa8bcf6920f19a55eea038c73967cde7290";
    private static final String TABLE="27abcbbf6b10a7814059e7b40d0657892fd442691be53fef3ab11daffd5d821b";
    private static final long PACK=1099150720L;
    private static final ExecutorService worker=Executors.newSingleThreadExecutor();
    private static native boolean convert(String root,String modules,String libs,boolean graphics);
    private static native boolean compile(byte[] image,String path);
    private static native boolean bindRenderer(byte[] data,byte[] digest);
    private static native boolean bind(byte[] image,byte[] table,byte[] code);

    static volatile boolean ready,busy;
    static volatile String message="";
    static final String HELP="Choose a decrypted US Rev 1 .cci or .3ds file. Allow 2.5 GB of free space for setup.";
    private static File game(Context c){return new File(c.getFilesDir(),"oot3d");}
    private static boolean matches(byte[] data,String hex) throws Exception {
        byte[] digest=MessageDigest.getInstance("SHA-256").digest(data);
        for(int i=0;i<digest.length;i++)
            if((digest[i]&255)!=Integer.parseInt(hex.substring(i*2,i*2+2),16))return false;
        return true;
    }
    private static byte[] read(File dir,String name,int size,String hash) throws Exception {
        File f=new File(dir,name);
        if(f.length()!=size)return null;
        byte[] bytes=Files.readAllBytes(f.toPath());
        return matches(bytes,hash)?bytes:null;
    }
    private static void copy(InputStream stream,File dest,long maximum) throws IOException {
        if(stream==null)throw new IOException("Unable to open the selected file.");
        try(InputStream in=stream;FileOutputStream out=new FileOutputStream(dest)){
            byte[] buffer=new byte[256*1024];
            long total=0;
            for(int n;(n=in.read(buffer))!=-1;){
                if((total+=n)>maximum)throw new IOException("Unexpected file size. "+HELP);
                out.write(buffer,0,n);
            }
            out.getFD().sync();
        }
    }
    private static void clear(File dir) throws IOException {
        File[] files=dir.listFiles();
        if(files!=null)for(File f:files){
            if(f.isDirectory()&&!Files.isSymbolicLink(f.toPath()))clear(f);
            else Files.delete(f.toPath());
        }
        Files.deleteIfExists(dir.toPath());
    }
    private static boolean transfer(Context c){
        PackageManager pm=c.getPackageManager();
        android.content.pm.ProviderInfo provider=pm.resolveContentProvider(TRANSFER.getAuthority(),0);
        return provider!=null && UPDATER.equals(provider.packageName) &&
            pm.checkSignatures(c.getPackageName(),UPDATER)==PackageManager.SIGNATURE_MATCH &&
            "ready".equals(c.getContentResolver().getType(TRANSFER));
    }
    private static void prepare(Context c,File stage,Uri uri) throws Exception {
        if(!stage.mkdir())throw new IOException("Cannot create the game folder.");
        if(uri==null){
            message="Bringing over your installed game…";
            for(String name:new String[]{"initial.bin","assets.pack"})
                copy(c.getContentResolver().openInputStream(Uri.withAppendedPath(TRANSFER,name)),
                     new File(stage,name),name.equals("initial.bin")?4567040:PACK);
        }else{
            message="Reading your cartridge…";
            File source=new File(stage,"source.cci");
            copy(c.getContentResolver().openInputStream(uri),source,536870912L);
            File modules=new File(c.getCodeCacheDir(),"python314.zip");
            copy(c.getAssets().open("python314.zip"),modules,64L<<20);
            message="Verifying US Rev 1 and preparing graphics and audio… Keep this screen open.";
            if(!convert(stage.getPath(),modules.getPath(),c.getApplicationInfo().nativeLibraryDir,false))
                throw new IOException("Couldn’t prepare the cartridge. "+HELP);
            Files.delete(source.toPath());
        }
        if(new File(stage,"assets.pack").length()!=PACK)
            throw new IOException("The game data is incomplete. Please retry.");
    }
    private static void load(Context app,File dir) throws Exception {
        byte[] image=read(dir,"initial.bin",4567040,INITIAL);
        if(image==null)throw new IOException("The game executable didn’t verify.");
        graphics(app,dir);
        byte[] table=read(dir,"entries.bin",3971496,TABLE);
        byte[] code=read(dir,"arm64.bin",22098412,CODE);
        if(table==null || code==null){
            message="Compiling the game for ARM64…";
            if(!compile(image,dir.getPath()))throw new IOException("Compilation failed. Check free space.");
            table=read(dir,"entries.bin",3971496,TABLE);
            code=read(dir,"arm64.bin",22098412,CODE);
        }
        if(table==null || code==null || !bind(image,table,code))
            throw new IOException("Android couldn’t load the verified ARM64 program.");
    }
    // Only the installer worker reads or replaces renderer.bin. Verify
    // its exact bytes against the native build before activating it.
    private static boolean attach(File dir)throws IOException{
        File cache=new File(dir,"renderer.bin");
        if(!cache.isFile() || cache.length()<8 || cache.length()>32L*1024*1024)return false;
        byte[] bytes=Files.readAllBytes(cache.toPath());
        try{
            byte[] digest=java.security.MessageDigest.getInstance("SHA-256").digest(bytes);
            return bindRenderer(bytes,digest);
        }catch(java.security.NoSuchAlgorithmException ex){throw new IOException(ex);}
    }
    private static void graphics(Context app,File dir)throws IOException{
        if(attach(dir))return;
        message="Preparing local graphics…";
        File modules=new File(app.getCodeCacheDir(),"python314.zip");
        copy(app.getAssets().open("python314.zip"),modules,64L<<20);
        if(!convert(dir.getPath(),modules.getPath(),app.getApplicationInfo().nativeLibraryDir,true)
                || !attach(dir))
            throw new IOException("Could not verify local graphics. Check free space and retry preparation.");
    }
    static synchronized void start(Context activity,Uri selected){
        if(busy || ready)return;
        Context c=activity.getApplicationContext();
        message="Checking installation…";
        busy=true;
        worker.execute(()->{
            File installed=game(c),stage=new File(c.getFilesDir(),"oot3d.partial");
            File previous=new File(c.getFilesDir(),"oot3d.previous");
            try{
                System.loadLibrary("saria_port");
                clear(stage);
                if(!installed.exists() && previous.exists())Files.move(previous.toPath(),installed.toPath());
                if(selected==null && new File(installed,"assets.pack").length()==PACK){
                    load(c,installed);
                }else{
                    if(selected==null && !transfer(c)){message=HELP;return;}
                    prepare(c,stage,selected);
                    load(c,stage);
                    clear(previous);
                    if(installed.exists())Files.move(installed.toPath(),previous.toPath());
                    Files.move(stage.toPath(),installed.toPath());
                }
                ready=true;
                message="";
                clear(previous);
                if(transfer(c))c.getContentResolver().delete(TRANSFER,null,null);
            }catch(Exception | LinkageError e){
                android.util.Log.e("OotImport","Game installation",e);
                if(!ready)message=e instanceof IOException?e.getMessage():"Setup failed. "+HELP;
            }finally{
                try{clear(stage);}catch(IOException ignored){}
                busy=false;
            }
        });
    }
}
