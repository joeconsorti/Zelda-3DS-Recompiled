// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.recomp;

import android.app.Activity;
import android.graphics.Bitmap;
import android.view.View;
import android.content.Intent;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.net.Uri;
import android.os.Bundle;
import android.widget.*;
import java.io.*;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;

public final class Main extends Activity {
    static {System.loadLibrary("saria_phone");}
    private static native byte[] compile(byte[] image);
    private static native String execute(byte[] image,byte[] module,String file,long start,long length,int[] screen);
    private static final ExecutorService queue=Executors.newSingleThreadExecutor();
    private TextView log;
    private ImageView preview;
    private Button select,run;
    private File game;

    @Override public void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        game=new File(getNoBackupFilesDir(),"game.cci");
        ScrollView scroll=new ScrollView(this);
        LinearLayout panel=new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        int pad=(int)(24*getResources().getDisplayMetrics().density);
        panel.setPadding(pad,pad*2,pad,pad*2);
        scroll.addView(panel);
        TextView title=new TextView(this);title.setTextSize(25);
        title.setText("SariaUI  /  ARM64 startup test 3");panel.addView(title);
        TextView note=new TextView(this);note.setTextSize(16);
        note.setText("Captures the last top-screen buffer during startup. This test stops after 5 million main-thread instructions. Gameplay is unavailable. Select a US Rev 1 CCI. A private copy and compiled code stay on this device.\n");
        panel.addView(note);
        select=new Button(this);select.setText("Choose game file");
        select.setOnClickListener(v->startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
            .setType("*/*").addCategory(Intent.CATEGORY_OPENABLE),1));
        panel.addView(select);
        run=new Button(this);run.setText("Run installed startup");run.setEnabled(game.exists());
        run.setOnClickListener(v->start(null));panel.addView(run);
        Button copy=new Button(this);
        copy.setText("Copy report");
        copy.setOnClickListener(v->{
            if(log.length()==0)return;
            getSystemService(ClipboardManager.class).setPrimaryClip(
                ClipData.newPlainText("Saria startup test 3",log.getText().toString()));
            Toast.makeText(this,"Report copied",Toast.LENGTH_SHORT).show();
        });
        panel.addView(copy);
        preview=new ImageView(this);
        preview.setContentDescription("Top screen startup capture");
        preview.setScaleType(ImageView.ScaleType.FIT_CENTER);
        preview.setAdjustViewBounds(true);
        preview.setVisibility(View.GONE);
        panel.addView(preview,new LinearLayout.LayoutParams(-1,-2));
        log=new TextView(this);log.setTextIsSelectable(true);log.setTextSize(16);
        panel.addView(log);setContentView(scroll);
    }
    @Override protected void onActivityResult(int id,int result,Intent data) {
        super.onActivityResult(id,result,data);
        if(id==1&&result==RESULT_OK&&data!=null&&data.getData()!=null)start(data.getData());
    }
    private void report(String s){runOnUiThread(()->log.append(s+"\n"));}
    private void start(Uri source) {
        select.setEnabled(false);run.setEnabled(false);log.setText("");
        preview.setVisibility(View.GONE);preview.setImageDrawable(null);
        queue.execute(()->{
            File incoming=new File(getNoBackupFilesDir(),"incoming");
            try {
                if(source!=null) {
                    report("Copying game into private storage…");
                    try(InputStream in=getContentResolver().openInputStream(source);
                        FileOutputStream out=new FileOutputStream(incoming)) {
                        if(in==null)throw new IOException("Cannot open game");
                        byte[] b=new byte[1024*1024];long copied=0;
                        for(int n;(n=in.read(b))!=-1;) {
                            copied+=n;
                            if(copied>536870912L)throw new IOException("File exceeds US Rev 1 cartridge size");
                            out.write(b,0,n);
                        }
                        out.getFD().sync();
                    }
                }
                report("Checking the cartridge and expanding the executable…");
                Cartridge cart=new Cartridge(source==null?game:incoming);
                if(source!=null&&!incoming.renameTo(game))throw new IOException("Could not install game");
                boolean[] fresh={false};
                byte[] code=cart.prepare(getCodeCacheDir(),image->{
                    fresh[0]=true;
                    report("Compiling startup functions to ARM64…");
                    return compile(image);
                });
                report((fresh[0]?"Compiled and verified":"Loaded verified cache")+" • "+(code.length-Cartridge.TEXT)+" native code bytes");
                report("Starting native test…");
                int[] screen=new int[400*240];
                String result=execute(cart.image,code,game.getAbsolutePath(),cart.start,cart.length,screen);
                if(screen[0]!=0){
                    Bitmap frame=Bitmap.createBitmap(screen,400,240,Bitmap.Config.ARGB_8888);
                    runOnUiThread(()->{preview.setImageBitmap(frame);preview.setVisibility(View.VISIBLE);});
                }
                report(result);
            }catch(Exception|OutOfMemoryError ex){report(ex.toString());}
            finally{
                incoming.delete();
                runOnUiThread(()->{select.setEnabled(true);run.setEnabled(game.exists());});
            }
        });
    }
}
