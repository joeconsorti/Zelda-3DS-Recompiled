// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.*;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.util.*;

public final class GameFolders extends Activity {
    private static final int PICK=21,CREATE=22;
    private String target;
    private boolean prior,busy;
    private FolderStore store;
    private TextView status;
    private ListView list;
    private final List<String> names=new ArrayList<>();
    static void open(Activity owner,boolean textures){
        owner.startActivity(new Intent(owner,GameFolders.class).putExtra("textures",textures));
    }
    private int dp(int n){return Math.round(n*getResources().getDisplayMetrics().density);}
    @Override public void onCreate(Bundle state){
        super.onCreate(state);
        try{store=new FolderStore(getFilesDir(),getIntent().getBooleanExtra("textures",false));}
        catch(IOException e){Toast.makeText(this,e.getMessage(),Toast.LENGTH_LONG).show();finish();return;}
        if(state!=null){target=state.getString("target");prior=state.getBoolean("prior");}
        LinearLayout panel=new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(dp(18),dp(12),dp(18),dp(8));
        panel.setBackgroundColor(FolderStore.MM?0xff201831:0xff102723);
        LinearLayout bar=new LinearLayout(this);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        Button back=new Button(this);back.setText("Back");back.setOnClickListener(v->onBackPressed());
        bar.addView(back);
        TextView title=new TextView(this);
        title.setGravity(Gravity.CENTER);title.setTextSize(19);title.setTextColor(0xfff4e4ba);
        title.setText(store.textures?"Textures & mods":"Save files");
        bar.addView(title,new LinearLayout.LayoutParams(0,-2,1));
        if(store.textures){
            Button add=new Button(this);add.setText("Import");add.setOnClickListener(v->{if(!busy)pick(null);});
            bar.addView(add);
        }
        panel.addView(bar);
        status=new TextView(this);status.setPadding(0,dp(8),0,dp(10));
        status.setTextColor(0xffd5e5df);panel.addView(status);
        list=new ListView(this);panel.addView(list,new LinearLayout.LayoutParams(-1,0,1));
        list.setOnItemClickListener((p,v,i,id)->{if(!busy)actions(names.get(i));});
        setContentView(panel);
        refresh(store.textures?"Import .zmod packs from trusted sources. Tap a pack to enable or disable it. Changes apply on next launch. Loose images and ZIPs are storage only.":
            "Choose a slot to import or export. Import replaces only the selected file.");
    }
    @Override protected void onSaveInstanceState(Bundle out){
        super.onSaveInstanceState(out);out.putString("target",target);out.putBoolean("prior",prior);
    }
    @Override public void onBackPressed(){if(!busy)finish();}
    private void refresh(String info){
        names.clear();List<String> rows=new ArrayList<>();
        String[] candidates=store.textures?store.root.list():FolderStore.SLOTS;
        if(candidates!=null)for(String name:candidates){
            try{
                File f=store.resolve(name);
                if((store.textures || name.equals("system.dat"))&&!f.isFile())continue;
                names.add(name);
            }catch(IOException ignored){}
        }
        Collections.sort(names);
        for(String name:names){
            File f=new File(store.root,name);
            rows.add(name+"    ·    "+(f.isFile()?android.text.format.Formatter.formatFileSize(this,f.length()):"Empty"));
        }
        status.setText(store.root.getAbsolutePath()+"\n"+info);
        list.setAdapter(new ArrayAdapter<>(this,android.R.layout.simple_list_item_1,rows));
    }
    private void actions(String name){
        try{
            File f=store.resolve(name);
            if(!f.exists()){pick(name);return;}
            AlertDialog.Builder b=new AlertDialog.Builder(this).setTitle(name)
                .setPositiveButton("Export",(d,w)->export(name,false));
            if(store.textures){
                if(name.endsWith(".zmod") || name.endsWith(".zmod.off")){
                    boolean off=name.endsWith(".off");
                    b.setNeutralButton(off?"Enable":"Disable",(dialog,which)->{
                        try{
                            File dest=store.resolve(off?name.substring(0,name.length()-4):name+".off");
                            if(dest.exists())throw new IOException("A pack with that name already exists");
                            java.nio.file.Files.move(f.toPath(),dest.toPath());
                            refresh("Change applies on next launch");
                        }catch(IOException e){refresh(e.getMessage());}
                    });
                }
                b.setNegativeButton("Remove",(d,w)->new AlertDialog.Builder(this)
                    .setTitle("Remove "+name+"?").setMessage("Only the app’s imported copy will be removed.")
                    .setNegativeButton("Cancel",null).setPositiveButton("Remove",(dialog,which)->
                        refresh(f.delete()?"Removed":"Could not remove this file")).show());
            }else if(!name.equals("system.dat")){
                b.setNegativeButton("Import",(d,w)->pick(name));
                if(store.previous(name).isFile())b.setNeutralButton("Export previous",(d,w)->export(name,true));
            }
            b.show();
        }catch(IOException e){refresh(e.getMessage());}
    }
    private void choose(Intent i,int request){
        try{startActivityForResult(i.addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"),request);}
        catch(ActivityNotFoundException e){refresh("No document picker available");}
    }
    private void pick(String slot){
        target=slot;prior=false;
        choose(new Intent(Intent.ACTION_OPEN_DOCUMENT).putExtra(Intent.EXTRA_ALLOW_MULTIPLE,store.textures),PICK);
    }
    private void export(String name,boolean old){
        target=name;prior=old;
        choose(new Intent(Intent.ACTION_CREATE_DOCUMENT).putExtra(Intent.EXTRA_TITLE,(old?"previous-":"")+name),CREATE);
    }
    private String displayName(Uri uri)throws IOException{
        try(Cursor c=getContentResolver().query(uri,new String[]{OpenableColumns.DISPLAY_NAME},null,null,null)){
            if(c==null||!c.moveToFirst())throw new IOException("Missing filename");
            return c.getString(0);
        }
    }
    @Override protected void onActivityResult(int code,int result,Intent data){
        super.onActivityResult(code,result,data);
        if(result!=RESULT_OK||data==null||(code!=CREATE && code!=PICK))return;
        ArrayList<Uri> uris=new ArrayList<>();
        if(code==PICK && store.textures && data.getClipData()!=null){
            ClipData clip=data.getClipData();
            for(int i=0;i<clip.getItemCount();i++)uris.add(clip.getItemAt(i).getUri());
        }else if(data.getData()!=null)uris.add(data.getData());
        if(uris.isEmpty())return;
        for(Uri u:uris)if(u==null||!"content".equals(u.getScheme())){refresh("Choose a document");return;}
        if(code==CREATE){transfer(uris,true);return;}
        new AlertDialog.Builder(this).setTitle(store.textures?"Import "+uris.size()+" file(s)?":"Import into "+target+"?")
            .setMessage(store.textures?"Files with matching names will be replaced.":"The current file will be backed up before replacement.")
            .setNegativeButton("Cancel",null).setPositiveButton("Import",(d,w)->transfer(uris,false)).show();
    }
    private void transfer(List<Uri> uris,boolean writing){
        busy=true;status.setText(writing?"Exporting…":"Importing…");
        String selected=target;boolean old=prior;
        new Thread(()->{
            int count=0;
            String message;
            try{
                for(Uri u:uris){
                    if(writing){
                        File f=old?store.previous(selected):store.resolve(selected);
                        try(InputStream in=new FileInputStream(f);OutputStream out=getContentResolver().openOutputStream(u,"wt")){
                            FolderStore.copy(in,out,Long.MAX_VALUE);
                        }
                    }else{
                        String name=store.textures?displayName(u):selected;
                        try(InputStream in=getContentResolver().openInputStream(u)){store.put(name,in);}
                    }
                    ++count;
                }
                message=writing?"Export complete":"Imported "+count+" file(s)";
            }catch(IOException|RuntimeException e){message=count+" completed. "+e.getMessage();}
            final String result=message;
            runOnUiThread(()->{busy=false;if(!isDestroyed())refresh(result);});
        },"Game file transfer").start();
    }
}
