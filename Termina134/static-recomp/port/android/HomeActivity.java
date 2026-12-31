// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.app.Activity;
import org.saria.updates.LauncherUpdate;
import android.content.Intent;
import android.content.res.*;
import android.graphics.*;
import android.graphics.drawable.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import static org.saria.termina.Grove.*;
import static android.view.ViewGroup.LayoutParams.*;

public final class HomeActivity extends SettingsActivity {
    private LauncherUpdate updates;
    private Grove forest;
    private boolean opening;
    private TextView startButton;
    private PreparedGame game;
    private final Runnable refresh=new Runnable(){
        @Override public void run(){
            root.removeCallbacks(this);
            String progress=GameInstall.progress;
            root.setKeepScreenOn(progress!=null);
            if(progress==null){
                try{game.recover();}catch(java.io.IOException e){
                    android.util.Log.e("MMImport","Recovery failed",e);
                }
                if(GameInstall.error!=null&&!isFinishing()&&!isDestroyed()){
                    new android.app.AlertDialog.Builder(HomeActivity.this)
                        .setTitle("Game preparation stopped").setMessage(GameInstall.error)
                        .setPositiveButton("Close",null).show();
                    GameInstall.error=null;
                }
            }else {
                long scene=new java.io.File(game.stage,"scene.tmp").length();
                long assets=new java.io.File(game.stage,"pack").length();
                if(scene>0&&!game.canUpgrade())progress="Graphics "+Math.min(99,scene*100/610496264L)+"%";
                else if(assets>0&&!game.canUpgrade())progress="Assets "+Math.min(100,assets*100/1784566064L)+"%";
                root.postDelayed(this,500);
            }
            if(startButton!=null){
                startButton.setEnabled(progress==null);
                startButton.setText(progress!=null?progress:game.ready()?"Start game":"Choose game file");
            }
        }
    };
    @Override void motionChanged(){forest.motion();}
    @Override protected void onCreate(Bundle state){
        super.onCreate(state);
        updates=new LauncherUpdate(this,"MM3D");
        if(state!=null){screen=state.getInt("screen");section=state.getInt("section");}
        game=new PreparedGame(getFilesDir());
        if(GameInstall.progress==null)try{game.recover();}catch(java.io.IOException e){android.util.Log.e("MMImport","Recovery failed",e);}
        if(!GameInstall.graphicsReady&&(game.ready()||game.canUpgrade())&&GameInstall.error==null)GameInstall.begin(this,null);
        options=new Options(this);
        root=new FrameLayout(this);root.setBackgroundColor(INK);
        forest=new Grove(this,options);root.addView(forest,new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));
        root.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->{
            if(r-l>0&&b-t>0&&(w!=r-l||h!=b-t)){
                w=r-l;h=b-t;density=getResources().getDisplayMetrics().density;
                root.post(()->{if(!isDestroyed())show(screen);});
            }
        });
        root.setOnApplyWindowInsetsListener((v,insets)->{
            if(android.os.Build.VERSION.SDK_INT>=28){
                DisplayCutout cut=insets.getDisplayCutout();
                int l=cut==null?0:cut.getSafeInsetLeft(),r=cut==null?0:cut.getSafeInsetRight();
                int t=cut==null?0:cut.getSafeInsetTop(),b=cut==null?0:cut.getSafeInsetBottom();
                if(safe.left!=l||safe.top!=t||safe.right!=r||safe.bottom!=b){
                    safe.set(l,t,r,b);
                    root.post(()->{if(!isDestroyed()&&screen==HOME&&w>0)show(HOME);});
                }
            }
            return insets;
        });
        setContentView(root);immersive();
    }
    private void immersive(){
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN|
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION|View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY|
            View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN|View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION|
            View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }
    @Override public void onWindowFocusChanged(boolean focus){
        super.onWindowFocusChanged(focus);if(focus)immersive();
    }
    @Override protected void onSaveInstanceState(Bundle state){
        state.putInt("screen",screen);state.putInt("section",section);super.onSaveInstanceState(state);
    }
    @Override protected void onResume(){
        super.onResume();opening=false;forest.motion();refresh.run();
    }
    @Override protected void onPause(){
        root.removeCallbacks(refresh);
        super.onPause();
    }
    private static final int SAVE_HISTORY=4160;
    private void saveHistory(){
        try{
            startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE).setType("application/zip")
                .putExtra(Intent.EXTRA_TITLE,"MM3D-Report-"+System.currentTimeMillis()+".zip"),SAVE_HISTORY);
        }catch(android.content.ActivityNotFoundException e){
            Toast.makeText(this,"Android file picker unavailable",Toast.LENGTH_LONG).show();
        }
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(updates.result(request,result,data))return;
        if(request==SAVE_HISTORY && result==RESULT_OK && data!=null && data.getData()!=null){
            android.net.Uri dest=data.getData();
            new Thread(()->{
                String message;
                try(java.io.OutputStream stream=getContentResolver().openOutputStream(dest,"wt")){
                    if(stream==null)throw new java.io.IOException("No document stream");
                    CrashReports.history(getApplicationContext(),stream);
                    message="Recovery report saved";
                }catch(java.io.IOException|RuntimeException e){message="Unable to save report";}
                final String resultText=message;
                runOnUiThread(()->Toast.makeText(getApplicationContext(),resultText,Toast.LENGTH_LONG).show());
            },"Export recovery history").start();
            return;
        }
        if(request==42&&result==RESULT_OK&&data!=null&&data.getData()!=null)
            GameInstall.begin(this,data.getData());
    }
    @Override public void onBackPressed(){
        if(screen==EDITOR)show(SETTINGS);
        else if(screen!=HOME)show(HOME);
        else finish();
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e){
        if(e.getKeyCode()==KeyEvent.KEYCODE_BUTTON_B){
            if(e.getAction()==KeyEvent.ACTION_UP)onBackPressed();
            return true;
        }
        if(screen==HOME&&e.getKeyCode()==KeyEvent.KEYCODE_BUTTON_START){
            if(e.getAction()==KeyEvent.ACTION_UP)play();
            return true;
        }
        if(e.getKeyCode()==KeyEvent.KEYCODE_BUTTON_A){
            View target=getCurrentFocus();
            if(target!=null&&target.isClickable()){
                if(e.getAction()==KeyEvent.ACTION_UP&&!e.isCanceled())target.performClick();
                return true;
            }
        }
        return super.dispatchKeyEvent(e);
    }
    private void randomGame(){
        if(opening)return;
        if(!(game.ready() && GameInstall.graphicsReady && GameInstall.progress==null)){
            Toast.makeText(this,"Finish importing your game first.",Toast.LENGTH_SHORT).show();
            return;
        }
        android.content.SharedPreferences state=getSharedPreferences("randomizer",MODE_PRIVATE);
        EditText field=new EditText(this);
        field.setInputType(android.text.InputType.TYPE_CLASS_NUMBER);
        field.setFilters(new android.text.InputFilter[]{new android.text.InputFilter.LengthFilter(9)});
        field.setText(String.valueOf(state.getInt("seed",1)));
        field.selectAll();
        android.app.AlertDialog dialog=new android.app.AlertDialog.Builder(this)
            .setTitle("Chest randomizer")
            .setMessage("Shuffle optional chest rewards. Enter the same seed to resume your files. Each seed has its own save slots.")
            .setView(field).setNegativeButton("Back",null).setNeutralButton("Roll seed",null)
            .setPositiveButton("Play",null).show();
        dialog.getButton(-3).setOnClickListener(v->{
            field.setText(String.valueOf(1+new java.util.Random().nextInt(999999999)));field.selectAll();
        });
        dialog.getButton(-1).setOnClickListener(v->{
            int seed=0;
            try{seed=Integer.parseInt(field.getText().toString());}catch(NumberFormatException ignored){}
            if(seed<=0){field.setError("Choose a seed from 1 to 999999999");return;}
            java.io.File dir=new java.io.File(getFilesDir(),"random-"+seed);
            if(!dir.isDirectory()&&!dir.mkdir()){field.setError("Could not create save folder");return;}
            state.edit().putInt("seed",seed).apply();
            opening=true;dialog.dismiss();
            startActivity(new Intent(this,GameActivity.class).putExtra("chestSeed",seed));
        });
    }
    private void play(){
        if(opening||GameInstall.progress!=null)return;
        if(game.ready()&&!GameInstall.graphicsReady){
            GameInstall.begin(this,null);
            refresh.run();
            return;
        }
        if(!game.ready()){
            try{
                opening=true;
                startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT)
                    .addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"),42);
            }catch(android.content.ActivityNotFoundException e){
                opening=false;
                Toast.makeText(this,"No document picker available",Toast.LENGTH_LONG).show();
            }
            return;
        }
        opening=true;
        startActivity(new Intent(this,GameActivity.class));
        overridePendingTransition(android.R.anim.fade_in,android.R.anim.fade_out);
    }
    @Override void show(int page){
        screen=page;
        if(root.getChildCount()>1)root.removeViews(1,root.getChildCount()-1);
        forest.panel=page!=HOME;forest.invalidate();
        if(page==EDITOR){editor();return;}
        if(page==HOME)home();else panel();
        View scene=root.getChildAt(1);
        if(options.on("motion")&&android.animation.ValueAnimator.areAnimatorsEnabled()){
            scene.setAlpha(0);scene.setTranslationY(dp(10));
            scene.animate().translationY(0).alpha(1).setDuration(page==HOME?580:230)
                .setInterpolator(new android.view.animation.DecelerateInterpolator()).start();
        }
    }
    private final Rect safe=new Rect();
    private void home(){
        int available=Math.max(1,w-safe.left-safe.right),height=Math.max(1,h-safe.top-safe.bottom);
        boolean tall=height>available;
        int width=Math.max(1,Math.min(dp(390),Math.round(available*(tall?.88f:.475f))));
        int bh=Math.max(dp(44),Math.min(dp(51),height/8));
        int space=Math.min(dp(34),height/19);
        LinearLayout menu=stack(true);
        menu.setPadding(0,Math.min(dp(12),height/32),0,Math.min(dp(8),height/32));
        TextView name=text("Majora’s Mask 3D",42,IVORY,true);
        name.setLetterSpacing(.01f);
        name.setShadowLayer(dp(8),0,dp(2),0xa400100c);
        menu.addView(name,row(width,Math.max(1,Math.min(Math.round(width*.20f),height/6))));
        TextView subtitle=text("RECOMPILED",12,GOLD,false);
        subtitle.setLetterSpacing(.22f);
        menu.addView(subtitle,row(Math.round(width*.85f),Math.max(1,Math.min(dp(24),height/11))));
        menu.addView(new Space(this),row(1,space));
        int bw=Math.min(dp(262),Math.round(width*.83f));
        String progress=GameInstall.progress;
        TextView start=startButton=action(progress!=null?progress:game.ready()?"Start game":"Choose game file",true,this::play);
        start.setEnabled(progress==null);
        menu.addView(start,row(bw,bh));gap(menu,height<dp(400)?5:10);
        LinearLayout options=new LinearLayout(this);
        int half=(bw-dp(6))/2;
        TextView settings=action("Settings",false,()->show(SETTINGS));
        TextView shuffle=action("Randomizer",false,this::randomGame);
        for(TextView b:new TextView[]{settings,shuffle}){
            b.setPadding(dp(3),0,dp(3),0);
            b.setSingleLine();
            b.setAutoSizeTextTypeUniformWithConfiguration(6,15,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        }
        options.addView(settings,row(half,bh));
        options.addView(new Space(this),row(dp(6),1));
        options.addView(shuffle,row(half,bh));
        menu.addView(options,row(bw,bh));
        gap(menu,height<dp(400)?5:10);
        menu.addView(action("Open save folder",false,()->GameFolders.open(this,false)),row(bw,bh));
        gap(menu,height<dp(400)?5:10);
        menu.addView(action("Textures & mods",false,()->GameFolders.open(this,true)),row(bw,bh));
        TextView report=text("Save report",14,GOLD,false);
        report.setFocusable(true);
        report.setOnClickListener(v->saveHistory());
        menu.addView(report,row(bw,dp(48)));
        // Fit against the actual TextPaint (including tracking), inside
        // the padded content area. Status strings may change after layout.
        for(int i=0;i<menu.getChildCount();i++){
            if(!(menu.getChildAt(i) instanceof TextView))continue;
            TextView label=(TextView)menu.getChildAt(i);
            ViewGroup.LayoutParams cell=label.getLayoutParams();
            if(cell.height==WRAP_CONTENT)continue; // multiline install notes
            label.setMaxLines(1);
            label.setHorizontallyScrolling(false);
            int pad=Math.min(dp(10),cell.width/18);
            label.setPadding(pad,0,pad,0);
            int max=label==name?cell.height:Math.round(label.getTextSize());
            label.setAutoSizeTextTypeUniformWithConfiguration(1,Math.max(2,max),1,
                android.util.TypedValue.COMPLEX_UNIT_PX);
        }
        // Keep every action accessible even in compact multi-window mode.
        ScrollView scroll=new ScrollView(this);
        scroll.setVerticalScrollBarEnabled(false);scroll.addView(menu);
        FrameLayout.LayoutParams lp=frame(width,WRAP_CONTENT,Gravity.LEFT|Gravity.TOP);
        lp.leftMargin=safe.left+Math.max(0,Math.round(available*(tall?.5f:.27f))-width/2);
        int pad=Math.min(dp(12),Math.min(height,available)/24);
        int target=Math.min(dp(48),height/5);
        int rightSpace=available-(lp.leftMargin-safe.left+width)-2*pad;
        boolean below=tall || rightSpace<dp(148);
        int bottom=below?Math.max(target+2*pad,Math.min(dp(74),Math.round(height*.074f))):0;
        int room=height-bottom;
        menu.measure(View.MeasureSpec.makeMeasureSpec(width,View.MeasureSpec.EXACTLY),
                     View.MeasureSpec.makeMeasureSpec(0,View.MeasureSpec.UNSPECIFIED));
        int extra=Math.max(0,room-menu.getMeasuredHeight());
        lp.topMargin=safe.top+(tall?extra:extra/2);
        lp.bottomMargin=safe.bottom+bottom;
        root.addView(scroll,lp);
        TextView update=action("",false,()->{});
        update.setMaxLines(1);
        update.setHorizontallyScrolling(false);
        update.setLetterSpacing(0);
        update.setAutoSizeTextTypeUniformWithConfiguration(5,13,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        int span=Math.max(1,Math.min(dp(194),below?available-2*pad:rightSpace));
        FrameLayout.LayoutParams pos=frame(span,Math.max(1,target),Gravity.RIGHT|Gravity.BOTTOM);
        pos.rightMargin=safe.right+pad;
        pos.bottomMargin=safe.bottom+pad;
        updates.attach(update);
        root.addView(update,pos);
    }
}
