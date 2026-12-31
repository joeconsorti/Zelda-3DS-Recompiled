// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.app.Activity;
import android.content.Intent;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.content.res.AssetManager;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Bundle;
import android.os.Build;
import android.os.SystemClock;
import android.view.Display;
import android.view.Gravity;
import android.widget.TextView;
import java.util.Locale;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.WindowManager;
import android.widget.Toast;
import android.widget.FrameLayout;

public final class GameActivity extends SettingsActivity implements SurfaceHolder.Callback {
    static { System.loadLibrary("saria_port"); }
    static native boolean bindRenderer(byte[] data,byte[] digest);
    private static native void configure(long session,int effects,boolean interpolation,int resolution,int shadowLevel,int[] picture);
    private static native void mouseAim(boolean capture,float dx,float dy);
    private static native void orbit(float x,float y);
    private static native void tune(int flags,int[] values);
    private static native String renderReport(long session,boolean force);
    private static native int trace(long session,java.nio.ByteBuffer destination);
    private static native void inventorySheet(long session,int page,int[] pixels);
    private static native int[] mapOwl(long session);
    private static native int shortcuts(long session,int[] state);
    private static native void atlasCommand(long session,int command);
    private final int[] atlasState=new int[TerminaMap.COUNT];
    private AtlasView atlas;
    private android.widget.LinearLayout bar;
    private float rx,ry;
    private android.os.Vibrator motor;
    private float moveZone=.12f,lookZone=.12f,triggerLevel=.35f;
    // Circular dead zone. Preserve diagonals and full stick travel.
    static float axisGain(float x,float y,float zone){
        float length=(float)Math.sqrt(x*x+y*y);
        if(length<=zone)return 0;
        return (Math.min(1,length)-zone)/((1-zone)*length);
    }
    private boolean rumble;
    private static native void hudLayout(long session,float[] points,int size,int opacity,boolean labels,boolean atlas,boolean actions,boolean vanilla);
    private final float[] facePositions=new float[21],publishedPositions=new float[21];
    private static native void menuTab(long session,int page);
    private boolean layoutSent,buttonsSent,labelsSent,atlasSent;
    private int mapSize,mapOpacity;
    private boolean mapHidden;
    private void publishHud(){
        boolean buttons=touch.hudPositions(facePositions);
        boolean labels=touch.labelsVisible();
        boolean worldMap=atlas.ready();
        if(layoutSent&&atlasSent==worldMap&&labelsSent==labels&&buttons==buttonsSent&&(!buttons||java.util.Arrays.equals(facePositions,publishedPositions)))return;
        if(buttons)System.arraycopy(facePositions,0,publishedPositions,0,facePositions.length);
        hudLayout(session,buttons?facePositions:null,mapSize,mapHidden?0:mapOpacity,labels,worldMap,options.on("actionPrompts"),options.number("buttonStyle",1)==2);
        atlasSent=worldMap;
        labelsSent=labels;
        buttonsSent=buttons;
        layoutSent=true;
    }
    private static native void statistics(long session, long[] counts, boolean enabled);
    // Validate the same buffers that native code will execute or use to
    // locate entry points. Only pinned compiler output can be loaded from app storage.
    private static boolean verifyCompiledInput(java.nio.ByteBuffer input, String expected) {
        if (input == null || expected == null || expected.length() != 64) return false;
        try {
            java.security.MessageDigest digest = java.security.MessageDigest.getInstance("SHA-256");
            digest.update(input.asReadOnlyBuffer());
            byte[] actual = digest.digest();
            for (int i = 0; i < actual.length; i++) {
                int hi = Character.digit(expected.charAt(2*i), 16);
                int lo = Character.digit(expected.charAt(2*i+1), 16);
                if (hi < 0 || lo < 0 || (actual[i] & 255) != (hi << 4 | lo)) return false;
            }
            return true;
        } catch (java.security.NoSuchAlgorithmException unavailable) {
            return false;
        }
    }

    private static native void submitName(long session, String name);
    private android.app.Dialog nameDialog;

    // Native view for the host name applet. Keep the 12-column file menu
    // order, with the same positions for focus, touch and controller input.
    private final class NameGrid extends View {
        private final String regular="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.,!'?+/";
        private final String extra="!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~0123456789 A";
        private final android.graphics.Paint paint=new android.graphics.Paint(3);
        private final android.graphics.RectF box=new android.graphics.RectF();
        private final long owner;
        private String value="Link";
        private int selected=0,pressed=-1;
        private boolean caps=true,symbols=false,replace=true;
        private float scale=1,left,top;

        NameGrid(long handle){
            super(GameActivity.this);
            owner=handle;
            paint.setTypeface(android.graphics.Typeface.createFromAsset(getAssets(),"map/latin.ttf"));
            paint.setTextAlign(android.graphics.Paint.Align.CENTER);
            setFocusableInTouchMode(true);
            setContentDescription("Enter your name");
        }
        private String label(int i){
            switch(i){
            case 44:return caps?"abc":"ABC";
            case 45:return symbols?"A-Z":"#+=";
            case 46:return "Del";
            case 47:return "OK";
            case 48:return "Backspace";
            case 49:return "Space";
            case 50:return "Continue";
            default:char c=(symbols?extra:regular).charAt(i);
                return String.valueOf(caps?c:Character.toLowerCase(c));
            }
        }
        private void rect(int i){
            int x=26+(i%12)*34,y=74+(i/12)*34;
            if(i>=48){x=26+(i-48)*136;box.set(x,216,x+132,250);}
            else box.set(x,y,x+32,y+32);
        }
        private void type(char c){
            if(replace)value="";
            replace=false;
            if(value.length()<8){value+=c;if(value.length()==1)caps=false;}
            invalidate();
        }
        private void action(int i){
            if(i==50||i==47){
                if(value.trim().isEmpty()||session!=owner||isFinishing()||nameDialog==null)return;
                submitName(owner,value);
                nameDialog.dismiss();
            }else if(i==44)caps=!caps;
            else if(i==45)symbols=!symbols;
            else if(i==48||i==46){
                value=replace||value.isEmpty()?"":value.substring(0,value.length()-1);
                replace=false;
            }else if(i==49)type(' ');
            else if(i>=0&&i<44)type(label(i).charAt(0));
            invalidate();
        }
        private void text(android.graphics.Canvas c,String s,float x,float y,int size,int color,float width){
            paint.setTextSize(size);
            if(paint.measureText(s)>width)paint.setTextSize(size*width/paint.measureText(s));
            paint.setColor(color);
            paint.setShadowLayer(1,0,1.3f,0xaa000000);
            c.drawText(s,x,y-(paint.descent()+paint.ascent())*.5f,paint);
            paint.clearShadowLayer();
        }
        @Override protected void onDraw(android.graphics.Canvas c){
            c.drawColor(0xff150e17);
            scale=Math.min(getWidth()/456f,getHeight()/266f);
            left=(getWidth()-456*scale)/2;top=(getHeight()-266*scale)/2;
            c.save();c.translate(left,top);c.scale(scale,scale);
            paint.setShader(new android.graphics.LinearGradient(0,0,0,266,0xff3d272b,0xff201319,android.graphics.Shader.TileMode.CLAMP));
            c.drawRect(0,0,456,266,paint);paint.setShader(null);
            int gold=0xffffde93;
            text(c,"Enter your name",228,18,16,gold,385);
            for(int i=0;i<8;i++){
                int x=112+i*29;
                paint.setColor(replace||i==value.length()?gold:0xff8a6853);
                c.drawRect(x,59,x+26,60,paint);
                if(i<value.length())text(c,value.substring(i,i+1),x+13,44,21,0xfffff8de,25);
            }
            paint.setColor(0xff94653f);c.drawRect(24,66,432,67,paint);
            for(int i=0;i<51;i++){
                rect(i);
                if(i==selected||i>=48){
                    paint.setColor(i==selected?gold:0xff895d41);
                    c.drawRoundRect(box,5,5,paint);box.inset(1,1);
                    paint.setColor(i==selected?0xff7a4322:0xff412a29);
                    c.drawRoundRect(box,4,4,paint);
                }
                text(c,label(i),box.centerX(),box.centerY(),i<44?16:i<48?10:13,
                        i==selected?0xfffff571:0xfff4e6ce,box.width()-4);
            }
            c.restore();
        }
        @Override public boolean onTouchEvent(android.view.MotionEvent e){
            int hit=-1;
            for(int i=0;i<51;i++){
                rect(i);
                if(box.contains((e.getX()-left)/scale,(e.getY()-top)/scale)){hit=i;break;}
            }
            int event=e.getActionMasked();
            if(event==android.view.MotionEvent.ACTION_DOWN)pressed=hit;
            if(hit>=0)selected=hit;
            if(event==android.view.MotionEvent.ACTION_UP){
                if(hit>=0&&hit==pressed){performClick();action(hit);}
                pressed=-1;
            }
            if(event==android.view.MotionEvent.ACTION_CANCEL)pressed=-1;
            invalidate();return true;
        }
        @Override public boolean performClick(){super.performClick();return true;}
        @Override public boolean onKeyDown(int k,KeyEvent e){
            switch(k){
            case KeyEvent.KEYCODE_DPAD_RIGHT:case KeyEvent.KEYCODE_DPAD_LEFT:{
                int n=selected<48?12:3,d=k==KeyEvent.KEYCODE_DPAD_RIGHT?1:-1;
                selected=selected/n*n+(selected%n+n+d)%n;break;
            }
            case KeyEvent.KEYCODE_DPAD_DOWN:case KeyEvent.KEYCODE_DPAD_UP:{
                int d=k==KeyEvent.KEYCODE_DPAD_DOWN?1:-1;
                selected=selected>=48?(selected-48)*4+2+(d<0?36:0):
                    (selected<12&&d<0)||(selected>=36&&d>0)?48+selected%12/4:selected+12*d;break;
            }
            case KeyEvent.KEYCODE_BUTTON_A:case KeyEvent.KEYCODE_DPAD_CENTER:action(selected);break;
            case KeyEvent.KEYCODE_BUTTON_B:case KeyEvent.KEYCODE_DEL:action(48);break;
            case KeyEvent.KEYCODE_BUTTON_START:case KeyEvent.KEYCODE_ENTER:action(50);break;
            default:int c=e.getUnicodeChar();if(c<32||c>126)return super.onKeyDown(k,e);
                type((char)c);
            }
            invalidate();return true;
        }
    }
    private void onNameRequested(long handle) {
        runOnUiThread(() -> {
            if (handle != session || isDestroyed() || isFinishing() || nameDialog != null) return;
            android.app.Dialog dialog=new android.app.Dialog(this,android.R.style.Theme_Material_NoActionBar_Fullscreen);
            NameGrid grid=new NameGrid(handle);
            dialog.setContentView(grid);
            dialog.setOnCancelListener(d -> finish());
            dialog.setOnDismissListener(d -> { if (nameDialog == d) nameDialog = null; });
            nameDialog=dialog;
            dialog.show();
            grid.requestFocus();
        });
    }
    private native long start(Surface window, AssetManager assets, String dir, String packageName,long reportId);
    private static native void surface(long session, Surface window);
    private static native void active(long session, boolean active, int rotation);
    private static native void input(long session, int[] keys, int count, float x, float y, int u, int v);
    private static native void stop(long session);
    private static native void trim(long session);
    private static native void outputLevel(long session, float gain);

    private void onGameExit(long ended, int status, int pc, int svc, long frames) {
        runOnUiThread(() -> {
            if (session != ended || isFinishing() || isDestroyed()) return;
            playback.end();
        capture.close();
            update();
            if (status == 0x5449544c) {
                // TITLE. onDestroy joins both workers before the replacement
                // activity allocates a new graphics and guest session.
                recreate();
                return;
            }
            if (status == 0) { finish(); return; }
            if (nameDialog != null) nameDialog.dismiss();
            String details = status < 0
                    ? String.format(Locale.US, "Vulkan step %d (%s), frame %d", -1-status, displayStep(-1-status), frames)
                    : String.format(Locale.US, "Status %d, PC %08x, service %x, frame %d", status, pc, svc, frames);
            statistics(session,values,interpolation);
            stopInfo=details+String.format(Locale.US,"\nTarget %08x LR %08x R1 %08x",values[16],values[17],values[18]);
            stopInfo+="\nActive effects at stop"+AudioWatch.snapshot(values);
            journal.append("GAME_STOP "+stopInfo);
            retainStop(stopInfo);
            recordRecovery(true);
            android.app.AlertDialog dialog=new android.app.AlertDialog.Builder(this).setTitle("Game stopped")
                    .setNeutralButton("Save report",null)
                    .setMessage(details).setCancelable(false)
                    .setPositiveButton("Return to launcher", (d, which) -> finish()).show();
            dialog.getButton(android.content.DialogInterface.BUTTON_NEUTRAL).setOnClickListener(v->saveFlight());
        });
    }

    private void retainStop(String details){
        try{
            java.nio.ByteBuffer saved=java.nio.ByteBuffer.allocateDirect(FlightReport.LIMIT);
            int size=trace(session,saved);
            if(size<=0){journal.append("STOP_TRACE_UNAVAILABLE");return;}
            saved.limit(size);
            final SessionJournal owner=journal;
            new Thread(()->{
                try{owner.cacheStop(saved,details);}
                catch(java.io.IOException|RuntimeException e){owner.append("STOP_CACHE_FAILED");}
            },"Retain stopped session").start();
        }catch(OutOfMemoryError e){journal.append("STOP_TRACE_LOW_MEMORY");}
    }
    private String stopInfo,lastSettings;
    private RecoveryLog recoveryLog;
    private SessionJournal journal;
    private final java.util.concurrent.ThreadPoolExecutor journalWriter=new java.util.concurrent.ThreadPoolExecutor(
        0,1,10,java.util.concurrent.TimeUnit.SECONDS,new java.util.concurrent.ArrayBlockingQueue<>(2),
        new java.util.concurrent.ThreadPoolExecutor.DiscardPolicy());
    private long lastJournalSample;
    private long nextRenderSample;
    private void recordRecovery(boolean force){
        long now=SystemClock.elapsedRealtime();
        if(session!=0 && (force || now>=nextRenderSample)){
            nextRenderSample=now+5000;
            String table=renderReport(session,force);
            if(table!=null){
                journal.pendingRender=table;
                journalWriter.execute(journal::flushRender);
            }
        }
        String log=recoveryLog.update(SystemClock.elapsedRealtime(),values,stopInfo,force);
        if(log!=null)getSharedPreferences("recovery",MODE_PRIVATE).edit().putString("history",log).apply();
    }
    private long session;
    private FrameLayout layers;
    private boolean swap,haptics;
    private float volume;
    private void apply(){
        moveZone=options.number("moveZone",12)*.01f;
        lookZone=options.number("lookZone",12)*.01f;
        triggerLevel=options.number("triggerLevel",35)*.01f;
        interpolation=options.on("interp");swap=options.on("swap");bindings.load(options);labelSource=0;haptics=options.on("haptic");
        volume=options.on("mute")?0:options.number("volume",100)/100f;
        meter.setVisibility(options.on("meter")?View.VISIBLE:View.GONE);
        touch.refresh();atlas.refresh();
        layoutSent=false;
        mapSize=options.number("mapSize",100);
        mapOpacity=options.on("minimap")?options.number("mapOpacity",86):0;
        rumble=options.on("rumble")&&motor!=null&&motor.hasVibrator();
        if(session!=0){
            int mask=(options.on("fxaa")?1:0)|(options.on("bloom")?2:0)|
                    (options.on("ao")?4:0)|(options.on("shadows")?8:0)|
                    (options.on("ao")&&options.on("aoOnly")&&options.number("aoStrength",100)>0?256:0)|(options.on("groundMist")?512:0)|(options.on("grass")?16:0)|(options.on("expand")?128:0);
            orbit(0,0);
            tune(options.flags(),options.tuning());
            int resolution=options.on("enhanced")?Math.max(2,options.number("resolution",2)):1;
            publishHud();
            String settings="Display "+view.getWidth()+"x"+view.getHeight()+" effects="+mask+" interp="+interpolation+
                " scale="+resolution+" shadow="+options.number("shadowSize",3)+" picture="+java.util.Arrays.toString(options.picture());
            if(!settings.equals(lastSettings)){
                lastSettings=settings;
                journal.append(settings);
            }
            configure(session,mask,interpolation,resolution,options.number("shadowSize",3),options.picture());
        }
    }
    private static final int SAVE_FLIGHT=4110;
    private final FlightCapture capture=new FlightCapture();
    private TextView export;
    private long nextCapture;
    private java.nio.ByteBuffer pendingTrace;
    private String diagnosticSettings;
    private void saveFlight(){
        if(session==0 || pendingTrace!=null || !export.isEnabled())return;
        java.nio.ByteBuffer snapshot=java.nio.ByteBuffer.allocateDirect(FlightReport.LIMIT);
        int size=trace(session,snapshot);
        if(size<=0){Toast.makeText(this,"Trace unavailable",Toast.LENGTH_LONG).show();return;}
        snapshot.limit(size);
        pendingTrace=snapshot;
        statistics(session,values,interpolation);
        diagnosticSettings=RecoveryLog.BUILD_LABEL+"    "+Build.MANUFACTURER+" "+Build.MODEL+"    Android "+Build.VERSION.RELEASE+
            "\nPipelines warmed "+values[14]+"    Driver cache bytes loaded "+values[15]+
            "\nSurface "+view.getWidth()+" x "+view.getHeight()+"    Requested Hz "+requestedRate+
            "\nInterpolation "+interpolation+"    Enhanced "+options.on("enhanced")+"    Scale "+(options.on("enhanced")?Math.max(2,options.number("resolution",2)):1)+
            "\nAO "+options.on("ao")+"    AO only "+(options.on("ao")&&options.on("aoOnly")&&options.number("aoStrength",100)>0)+"    Intensity "+options.number("aoStrength",100)+
            "    Shadows preference "+options.on("shadows")+"    Fog "+options.on("groundMist")+"    Grass "+options.on("grass")+"    Clock "+options.number("clockSize",50)+
            "\nShadow setting "+options.number("shadowSize",3)+"    Picture "+java.util.Arrays.toString(options.picture());
        diagnosticSettings+="\nDirect gyro "+options.on("directGyro")+" gain "+options.number("gyroGain",100)+
                " samples "+values[29]+" aim updates "+values[30]+
                "\nActive effects at export"+AudioWatch.snapshot(values);
        recordRecovery(true);
        diagnosticSettings+="\nRecovery history (cumulative per session)\n"+recoveryLog.report();
        if(stopInfo!=null)diagnosticSettings+="\n"+stopInfo;
        else {
            capture.poll(view,64);
            for(int delay:new int[]{220,450})export.postDelayed(()->{
                if(playing() && pendingTrace==snapshot && !isDestroyed())capture.poll(view,64);
            },delay);
        }
        export.setEnabled(false);
        // Give the final surface copy a chance to complete before Android
        // replaces the window with the document picker.
        export.postDelayed(this::chooseReportDestination,stopInfo==null?700:0);
    }
    private void chooseReportDestination(){
        if(isFinishing() || isDestroyed() || (!playing() && stopInfo==null)){
            pendingTrace=null;export.setEnabled(true);return;
        }
        try{
            startActivityForResult(new Intent(Intent.ACTION_CREATE_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("application/zip").putExtra(Intent.EXTRA_TITLE,"MM3D-Report-"+System.currentTimeMillis()+".zip"),SAVE_FLIGHT);
        }catch(android.content.ActivityNotFoundException e){
            pendingTrace=null;export.setEnabled(true);
            Toast.makeText(this,"Android file picker unavailable",Toast.LENGTH_LONG).show();
        }
    }
    @Override protected void onActivityResult(int request,int result,Intent data){
        super.onActivityResult(request,result,data);
        if(request!=SAVE_FLIGHT)return;
        final java.nio.ByteBuffer buffer=pendingTrace;
        pendingTrace=null;
        if(result!=RESULT_OK || data==null || data.getData()==null || buffer==null){
            export.setEnabled(true);
            if(result==RESULT_OK)Toast.makeText(this,"Session changed. Please capture again.",Toast.LENGTH_LONG).show();
            return;
        }
        final android.net.Uri uri=data.getData();
        final String info=diagnosticSettings;
        final java.util.List<FlightReport.Shot> images=capture.snapshot();
        export.setText("Saving…");
        new Thread(()->{
            android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_BACKGROUND);
            String message;
            try(java.io.OutputStream stream=getContentResolver().openOutputStream(uri,"wt")){
                if(stream==null)throw new java.io.IOException("No document stream");
                journal.flushRender();
                FlightReport.write(stream,buffer,info,images,getFilesDir(),journal.id,CrashReports.exits(this));
                message="Session diagnostics saved";
            }catch(java.io.IOException|RuntimeException e){
                message="Could not save diagnostics. Try another folder.";
            }
            final String feedback=message;
            runOnUiThread(()->{
                if(isDestroyed())return;
                export.setEnabled(true);export.setText("Save ZIP");
                Toast.makeText(this,feedback,Toast.LENGTH_LONG).show();
            });
        },"Write flight report").start();
    }

    private long nextRumble;
    private final Runnable icons=new Runnable(){
        @Override public void run(){
            if(!playing()||session==0)return;
            if(SystemClock.uptimeMillis()>=nextCapture){
                nextCapture=SystemClock.uptimeMillis()+60;
                capture.poll(view,trace(session,null));
            }
            int state=shortcuts(session,atlasState);
            if(atlas.update(atlasState)){
                touch.clear();
                bar.setVisibility(atlas.open()?View.INVISIBLE:View.VISIBLE);
                count=0;
                leftTrigger=rightTrigger=false;mouseButtons=0;
                x=y=rx=ry=hatX=hatY=0;
                orbit(0,0);
                input(session,sent,0,0,0,-1,-1);
            }
            if(atlas.open()){
                touch.menuState(true,false,ScreenMap.MAP);
                boolean stick=touch.x!=0 || touch.y!=0;
                atlas.axes(stick?touch.x:Math.abs(hatX)>.5f?hatX:x,
                           stick?touch.y:Math.abs(hatY)>.5f?hatY:y,rx,ry,leftTrigger,rightTrigger);
            }
            touch.shoulderMask=(state>>>26)&3;
            if(!atlas.open() && touch.menuState((state&0x1000000)!=0,(state&0x2000000)!=0,state&63))send();
            publishHud();
            int amplitude=(state>>>16)&255;
            if(rumble&&amplitude>0&&SystemClock.uptimeMillis()>=nextRumble){
                nextRumble=SystemClock.uptimeMillis()+32;
                motor.vibrate(android.os.VibrationEffect.createOneShot(40,amplitude));
            }
            touch.postOnAnimation(this);
        }
    };
    private boolean playing(){return playback.playing();}
    @Override boolean inGame(){return true;}
    @Override public void onBackPressed(){
        if(isFinishing())return;
        if(playback.pauseOpen){show(screen==SETTINGS?HOME:SETTINGS);return;}
        if(!playback.ready||session==0)return;
        if(atlas.open()){atlas.key(KeyEvent.KEYCODE_BACK,0);return;}
        playback.pauseOpen=true;
        update();
        touch.setVisibility(View.INVISIBLE);
        root.setVisibility(View.VISIBLE);
        show(SETTINGS);
    }
    @Override void show(int page){
        if(!playback.pauseOpen)return;
        boolean enter=screen==HOME;
        screen=page;
        if(root.getChildCount()>1)root.removeViews(1,root.getChildCount()-1);
        if(page==HOME){
            root.setVisibility(View.GONE);
            playback.pauseOpen=false;
            touch.setVisibility(View.VISIBLE);
            apply();
            update();
            return;
        }
        w=layers.getWidth();h=layers.getHeight();density=getResources().getDisplayMetrics().density;
        if(w<=0||h<=0)return;
        if(page==EDITOR){editor();return;}
        panel();
        View card=root.getChildAt(1);
        if(enter && options.on("motion") && android.animation.ValueAnimator.areAnimatorsEnabled()){
            card.setTranslationX(card.getLayoutParams().width);
            card.animate().translationX(0).setDuration(220)
                .setInterpolator(new android.view.animation.DecelerateInterpolator()).start();
        }
    }
    private void immersive(){
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_HIDE_NAVIGATION|
            View.SYSTEM_UI_FLAG_FULLSCREEN|View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
    private AudioManager audio;
    private SoundFocus focus;

    // One listener per foreground request. A delayed callback from an old
    // activity or surface must never unmute the current session.
    private final class SoundFocus implements AudioManager.OnAudioFocusChangeListener {
        final AudioFocusRequest request = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                .setAudioAttributes(new AudioAttributes.Builder()
                        .setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
                .setAcceptsDelayedFocusGain(true)
                .setOnAudioFocusChangeListener(this).build();

        @Override public void onAudioFocusChange(int change) {
            if (focus != this || session == 0) return;
            if (change == AudioManager.AUDIOFOCUS_LOSS) {
                releaseFocus();
            } else if (change == AudioManager.AUDIOFOCUS_GAIN) {
                outputLevel(session, volume);
            } else {
                outputLevel(session, change == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK ? volume*.2f : 0f);
            }
        }
    }

    private void requestFocus() {
        if (session == 0 || focus != null || !playing() || audio == null) return;
        focus = new SoundFocus();
        int result = audio.requestAudioFocus(focus.request);
        if (result == AudioManager.AUDIOFOCUS_REQUEST_FAILED) focus = null;
        outputLevel(session, result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED ? volume : 0f);
    }

    private void releaseFocus() {
        if (session != 0) outputLevel(session, 0f);
        SoundFocus previous = focus;
        focus = null;
        if (previous != null) audio.abandonAudioFocusRequest(previous.request);
    }

    @Override public void onWindowFocusChanged(boolean visible) {
        super.onWindowFocusChanged(visible);
        if (visible) { immersive(); requestFocus(); }
        syncMouse(visible);
    }

    private void syncMouse(boolean focused){
        if(view==null || Build.VERSION.SDK_INT<26)return;
        if(focused && playing() && options.on("aimMouse")){
            if(!view.hasPointerCapture()){
                view.setFocusableInTouchMode(true);
                view.requestFocus();
                view.requestPointerCapture();
            }
        }else if(view.hasPointerCapture()){
            view.releasePointerCapture();
            mouseAim(false,0,0);
        }
    }

    @Override public void onPointerCaptureChanged(boolean captured){
        super.onPointerCaptureChanged(captured);
        mouseAim(captured,0,0);
        if(!captured && mouseButtons!=0){mouseButtons=0;send();}
    }

    private TextView meter, preparing;
    private final AudioWatch audioWatch=new AudioWatch();
    private final long[] values = new long[AudioWatch.FIRST+AudioWatch.SLOTS], previous = new long[3];
    private boolean showTimings;

    // Index order follows Device::Step in render/device.hpp.
    private static final String[] DISPLAY_STEPS = {
        "Waiting for frame", "Window", "Vulkan setup", "Pipelines", "GPU fence",
        "Acquire", "Submit", "Present", "Posted", "Rebuilding", "Window copy", "Display failed", "Frame validation"
    };
    private static String displayStep(int step) {
        return step>=0 && step<DISPLAY_STEPS.length ? DISPLAY_STEPS[step] : "Unknown";
    }
    private boolean interpolation = true;
    private long lastSample;
    private float requestedRate;

    // Use the highest advertised refresh at the current resolution. Android
    // can still select a lower mode for power, thermal or app policy reasons.
    private void requestRefresh() {
        Display display = getWindowManager().getDefaultDisplay();
        Display.Mode current = display.getMode(), best = current;
        for (Display.Mode mode : display.getSupportedModes()) {
            if (mode.getPhysicalWidth() == current.getPhysicalWidth()
                    && mode.getPhysicalHeight() == current.getPhysicalHeight()
                    && mode.getRefreshRate() > best.getRefreshRate()) best = mode;
        }
        requestedRate = best.getRefreshRate();
        WindowManager.LayoutParams params = getWindow().getAttributes();
        params.preferredDisplayModeId = best.getModeId();
        getWindow().setAttributes(params);
    }

    private final Runnable sample = new Runnable() {
        @Override public void run() {
            if (!playing() || session == 0) return;
            statistics(session, values, interpolation);
            recordRecovery(false);
            long stamp=SystemClock.elapsedRealtime();
            if(stamp-lastJournalSample>=950){
                lastJournalSample=stamp;
                long[] copy=values.clone();
                long time=System.currentTimeMillis();
                journalWriter.execute(()->{
                    journal.sample(time,copy);
                    String alert=audioWatch.sample(copy);
                    if(alert!=null)journal.append(alert);
                });
            }
            if(values[13]>=0){
                preparing.setText("Preparing graphics  "+values[13]+"%");
                preparing.setVisibility(View.VISIBLE);
                meter.postDelayed(this,160);
                return;
            }
            preparing.setVisibility(View.GONE);
            long now = SystemClock.elapsedRealtime();
            if (lastSample != 0 && now > lastSample) {
                double scale = 1000.0 / (now - lastSample);
                String extra = interpolation
                        ? String.format(Locale.US, "%.1f", (values[2] - previous[2]) * scale) : "off";
                String message = String.format(Locale.US, "Output %.1f  ·  Game %.1f  ·  Interp %s",
                        (values[1] - previous[1]) * scale, (values[0] - previous[0]) * scale, extra);
                if (values[1] == previous[1]) message += "\n" + displayStep((int) values[3]);
                else if (values[4] != 0) message += "\nVulkan window copy";
                if (values[5] != 0) message += "\nCPU fallback · " + values[5] + " slots this session";
                if (showTimings) {
                    String peaks = PerformanceText.peakTimings(values);
                    android.util.Log.i("TerminaPerf", "Frame " + values[0] + " " + message.replace('\n', ' ')
                            + " " + peaks.replace('\n', ' ') + "   Duplicate starts blocked " + values[12]);
                    message += "\n" + peaks;
                }
                meter.setText(message);
            }
            lastSample = now;
            System.arraycopy(values, 0, previous, 0, 3);
            meter.postDelayed(this, 1000);
        }
    };

    private void resetMeter() {
        meter.removeCallbacks(sample);
        lastSample = 0;
        meter.setText(interpolation ? "Interpolation on" : "Interpolation off");
        if (playing() && session != 0) sample.run();
    }

    private SurfaceView view;
    private final PlaybackState playback=new PlaybackState();
    private static native void hardwareLabels(boolean pad,byte[] text);
    private int labelSource;
    private void captions(boolean pad){
        if(labelSource==(pad?1:2))return;
        hardwareLabels(pad,bindings.badges(pad));labelSource=pad?1:2;
    }
    private final HardwareBindings bindings=new HardwareBindings();
    private int mouseButtons;
    private final int[] keys = new int[48], sent = new int[96];
    private boolean leftTrigger,rightTrigger;
    private int count;
    private TouchControls touch;
    private float x, y, hatX, hatY;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        journal=CrashReports.begin(this);
        journal.append("PID "+android.os.Process.myPid()+" "+RecoveryLog.BUILD_LABEL+" "+Build.MANUFACTURER+" "+Build.MODEL+" Android "+Build.VERSION.RELEASE);
        recoveryLog=new RecoveryLog(getSharedPreferences("recovery",MODE_PRIVATE).getString("history",""),journal.id);
        options=new Options(this);immersive();
        motor=getSystemService(android.os.Vibrator.class);
        audio = getSystemService(AudioManager.class);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        requestRefresh();
        view = new SurfaceView(this);
        if(Build.VERSION.SDK_INT>=26)view.setOnCapturedPointerListener((v,e)->{
            if(!playing() || !e.isFromSource(InputDevice.SOURCE_MOUSE_RELATIVE))return false;
            if(mouseButtons!=e.getButtonState()){mouseButtons=e.getButtonState();send();}
            if(e.getActionMasked()==MotionEvent.ACTION_MOVE && (e.getX()!=0 || e.getY()!=0))
                mouseAim(true,e.getX(),e.getY());
            return true;
        });
        view.getHolder().addCallback(this);
        touch = new TouchControls(this,false);
        touch.setOnTouchListener((ignored,event)->{
            if(atlas.open()){
                // Give each gesture one owner. Visible controller buttons
                // take priority over the chart (B can overlap Fly/Confirm).
                // Keep the navigation tabs directly selectable as elsewhere.
                touch.menuState(true,false,ScreenMap.MAP);
                if(event.getActionMasked()==MotionEvent.ACTION_DOWN){
                    float a=event.getX(),b=event.getY();
                    if(atlas.tabAt(a,b) || !touch.controllerAt(a,b,atlas.inside(a,b)))return false;
                }
            }else if(event.getActionMasked()==MotionEvent.ACTION_DOWN&&session!=0){
                int menuFlags=shortcuts(session,null);
                touch.shoulderMask=(menuFlags>>>26)&3;
                touch.menuState((menuFlags&0x1000000)!=0,(menuFlags&0x2000000)!=0,menuFlags&63);
            }
            int previous=touch.buttons;
            touch.sample(event);
            if(touch.tabRequest!=0 && session!=0)menuTab(session,touch.tabRequest);
            if(haptics&&(touch.buttons&~previous)!=0)
                touch.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
            if(atlas.open()){
                int pressed=touch.buttons&~previous;
                for(int i=0;i<TouchControls.CODES.length;i++)
                    if((pressed&(1<<i))!=0)atlas.key(TouchControls.CODES[i],0);
                return true;
            }
            if(touch.releasePoint){
                send();touch.releasePoint=false;touch.u=touch.v=-1;
            }
            send();return true;
        });
        layers = new FrameLayout(this);
        layers.addView(view);
        atlas=new AtlasView(this,options,command->{
            if(session!=0 && playing())atlasCommand(session,command);
        });
        meter = new TextView(this);
        meter.setTextColor(0xffffffff);
        meter.setBackgroundColor(0xb0000000);
        meter.setTextSize(12);
        meter.setMaxLines(2);
        meter.setGravity(Gravity.CENTER);
        meter.setPadding(12, 4, 12, 4);
        meter.setContentDescription("Tap to toggle interpolation. Hold to show performance timings.");
        meter.setOnLongClickListener(v -> {
            showTimings = !showTimings;
            float dp = getResources().getDisplayMetrics().density;
            meter.setMaxWidth(Math.round((showTimings ? 345 : 202)*dp));
            meter.setMaxLines(showTimings ? 5 : 2);
            android.view.ViewGroup.LayoutParams size = meter.getLayoutParams();
            size.height = Math.round((showTimings ? 78 : 42)*dp);
            meter.setLayoutParams(size);
            resetMeter();
            return true;
        });
        meter.setOnClickListener(v -> {
            interpolation = !interpolation;
            options.set("interp",interpolation);
            resetMeter();
        });
        float density=getResources().getDisplayMetrics().density;
        bar=new android.widget.LinearLayout(this);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        meter.setMaxWidth(Math.round(202*density));
        meter.setAutoSizeTextTypeUniformWithConfiguration(8,12,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        bar.addView(meter,-2,Math.round(42*density));
        export=new TextView(this);
        export.setText("Save ZIP");
        export.setTextColor(0xffb6ffed);
        export.setBackgroundColor(0xd018302f);
        export.setTextSize(13);
        export.setGravity(Gravity.CENTER);
        export.setContentDescription("Save fairy diagnostics with game screenshots");
        export.setOnClickListener(v->saveFlight());
        bar.addView(export,Math.round(82*density),Math.round(44*density));
        FrameLayout.LayoutParams lp=new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.CENTER_HORIZONTAL);
        lp.topMargin=Math.round(4*density);
        layers.addView(atlas);
        layers.addView(touch);
        layers.addView(bar,lp);
        preparing=new TextView(this);
        preparing.setTextColor(0xfff5ecdc);
        preparing.setTextSize(18);
        preparing.setGravity(Gravity.CENTER);
        preparing.setVisibility(View.GONE);
        layers.addView(preparing,new FrameLayout.LayoutParams(-2,-2,Gravity.CENTER));
        root=new FrameLayout(this);
        root.setVisibility(View.GONE);
        root.setFocusable(true);
        View scrim=new View(this);
        scrim.setBackgroundColor(0x64030d0e);
        scrim.setOnClickListener(v->onBackPressed());
        root.addView(scrim);
        layers.addView(root);
        layers.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob)->{
            if(playback.pauseOpen && (w!=r-l || h!=b-t))layers.post(()->show(screen));
        });
        setContentView(layers);
    }

    private void update() {
        syncMouse(hasWindowFocus());
        if (!playing()) {
            count = 0;
            leftTrigger=rightTrigger=false;mouseButtons=0;
            touch.clear();
            x = y = rx = ry = hatX = hatY = 0;
            if(rumble)motor.cancel();
        }
        touch.removeCallbacks(icons);
        if(playing())icons.run();
        if (playing()) requestFocus();
        else releaseFocus();
        if (session != 0) active(session, playing(), getWindowManager().getDefaultDisplay().getRotation());
        resetMeter();
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {}
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if(playback.ended() || isFinishing())return;
        if (Build.VERSION.SDK_INT >= 30 && holder.getSurface().isValid()) {
            holder.getSurface().setFrameRate(requestedRate, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        }
        if (session == 0) {
            if(!GameInstall.graphicsReady){
                startActivity(new Intent(this,HomeActivity.class).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP));
                finish();
                return;
            }
            tune(options.flags(),options.tuning());
            session = start(holder.getSurface(), getAssets(), getFilesDir().getAbsolutePath(), getPackageName(),journal.id);
            if (session == 0) {
                journal.append("START_FAILED");
                Toast.makeText(this, "Unable to open the prepared game.", Toast.LENGTH_LONG).show();
                finish();
                return;
            }
            atlas.setOwl(mapOwl(session));
            // Upload immutable, app-authored plates before the first play tick.
            android.graphics.Bitmap plate=android.graphics.Bitmap.createBitmap(
                InventoryArt.PIXEL_W,InventoryArt.PIXEL_H,android.graphics.Bitmap.Config.ARGB_8888);
            int[] buffer=new int[InventoryArt.PIXEL_W*InventoryArt.PIXEL_H];
            for(int page:new int[]{ScreenMap.GEAR,ScreenMap.MASKS,ScreenMap.ITEMS,ScreenMap.MAP,ScreenMap.NOTEBOOK}){
                plate.eraseColor(0);
                atlas.inventory.drawSheet(new android.graphics.Canvas(plate),page);
                plate.getPixels(buffer,0,InventoryArt.PIXEL_W,0,0,InventoryArt.PIXEL_W,InventoryArt.PIXEL_H);
                inventorySheet(session,page,buffer);
            }
            plate.recycle();
            apply();
        } else surface(session, holder.getSurface());
        playback.ready = true;
        update();
    }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        playback.ready = false;
        update();
        if (session != 0) surface(session, null);
    }
    @Override protected void onResume() { super.onResume(); apply(); playback.resumed = true; update(); }
    @Override protected void onPause() { playback.resumed = false; update(); super.onPause(); }
    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (session != 0 && level >= TRIM_MEMORY_RUNNING_LOW) trim(session);
    }
    @Override public void onLowMemory() {
        super.onLowMemory();
        if (session != 0) trim(session);
    }
    @Override protected void onDestroy() {
        playback.end();
        capture.close();
        view.getHolder().removeCallback(this);
        if (nameDialog != null) nameDialog.dismiss();
        touch.removeCallbacks(icons);
        meter.removeCallbacks(sample);
        releaseFocus();
        if(session!=0)recordRecovery(true);
        stop(session);
        journalWriter.shutdown();
        CrashReports.finish(journal);
        session = 0;
        super.onDestroy();
    }

    private int previousAtlasKeys;
    private void send() {
        if (session == 0 || !playing()) return;
        int n = count;
        int kx=0,ky=0;
        System.arraycopy(keys,0,sent,0,count);
        if(leftTrigger)sent[n++]=KeyEvent.KEYCODE_BUTTON_L2;
        if(rightTrigger)sent[n++]=KeyEvent.KEYCODE_BUTTON_R2;
        if (Math.abs(hatX) > .5f) sent[n++] = hatX > 0 ? KeyEvent.KEYCODE_DPAD_RIGHT : KeyEvent.KEYCODE_DPAD_LEFT;
        if (Math.abs(hatY) > .5f) sent[n++] = hatY > 0 ? KeyEvent.KEYCODE_DPAD_DOWN : KeyEvent.KEYCODE_DPAD_UP;
        for(int bit=1;bit<=16;bit<<=1)if((mouseButtons&bit)!=0)sent[n++]=-(HardwareBindings.MOUSE+bit);
        if(n>0)captions(sent[n-1]>0);
        else if(rx!=0||ry!=0||x!=0||y!=0||labelSource==0)captions(true);
        int held=n;
        for(int i=0;i<held;i++){
            int index=bindings.find(sent[i]>0,Math.abs(sent[i]));
            if(index<0){sent[i]=0;continue;}
            if(index<14)sent[i]=HardwareBindings.PAD[index];
            else if(index<=17){
                if(index<16)kx+=index==14?1:-1;else ky+=index==16?-1:1;
                sent[i]=0;
            }else if(index<20)sent[i]=HardwareBindings.PAD[index==18?1:9];
            else{
                sent[i]=KeyEvent.KEYCODE_BUTTON_R2;
                sent[n++]=index==20?KeyEvent.KEYCODE_BUTTON_X:KeyEvent.KEYCODE_BUTTON_Y;
            }
        }
        // Route edge presses through the same mapping as gameplay. Many
        // drivers report triggers and the hat exclusively as analog axes.
        int atlasKeys=0;
        for(int i=0;i<n;i++)
            for(int j=0;j<HardwareBindings.PAD.length;j++)
                if(sent[i]==HardwareBindings.PAD[j])atlasKeys|=1<<j;
        int pressed=atlasKeys&~previousAtlasKeys;
        previousAtlasKeys=atlasKeys;
        if(atlas.open()){
            for(int j=0;j<HardwareBindings.PAD.length&&atlas.open();j++)
                if((pressed&(1<<j))!=0)atlas.key(HardwareBindings.PAD[j],0);
            return;
        }
        int physical=n;
        for (int i=0; i<TouchControls.CODES.length; i++)
            if ((touch.buttons & (1<<i)) != 0) sent[n++] = TouchControls.CODES[i];
        boolean stick = touch.x != 0 || touch.y != 0;
        // The in-menu prompts name native actions. Remapping applies
        // only to the hardware and the editable gameplay controls.
        if(swap)for(int i=physical;i<(touch.menuVisible()?physical:n);i++){
            switch(sent[i]){
                case KeyEvent.KEYCODE_BUTTON_L1:sent[i]=KeyEvent.KEYCODE_BUTTON_L2;break;
                case KeyEvent.KEYCODE_BUTTON_L2:sent[i]=KeyEvent.KEYCODE_BUTTON_L1;break;
                case KeyEvent.KEYCODE_BUTTON_R1:sent[i]=KeyEvent.KEYCODE_BUTTON_R2;break;
                case KeyEvent.KEYCODE_BUTTON_R2:sent[i]=KeyEvent.KEYCODE_BUTTON_R1;break;
            }
        }
        orbit(touch.looking?touch.rx:rx,touch.looking?touch.ry:ry);
        // Physical axes have already been filtered. Retain the touch stick's
        // original 12 percent centre without imposing a second dead zone.
        float gain=stick?axisGain(touch.x,touch.y,.12f):1;
        input(session, sent, n, stick ? touch.x*gain : kx!=0?kx:x, stick ? touch.y*gain : ky!=0?ky:y, touch.u, touch.v);
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int code = e.getKeyCode();
        if(playback.pauseOpen){
            if(code==KeyEvent.KEYCODE_BUTTON_B){
                if(e.getAction()==KeyEvent.ACTION_UP&&!e.isCanceled())onBackPressed();
                return true;
            }
            if(code==KeyEvent.KEYCODE_BUTTON_A && getCurrentFocus()!=null && getCurrentFocus().isClickable()){
                if(e.getAction()==KeyEvent.ACTION_UP&&!e.isCanceled())getCurrentFocus().performClick();
                return true;
            }
            return super.dispatchKeyEvent(e);
        }
        if(!playing())return super.dispatchKeyEvent(e);
        if(atlas.open() && code==KeyEvent.KEYCODE_BACK){
            if(e.getAction()==KeyEvent.ACTION_DOWN)atlas.key(code,e.getRepeatCount());
            return true;
        }
        // DekUI maps left-stick click to the minimap. Consume repeats and
        // release as well, without injecting Select into the guest.
        if(code==KeyEvent.KEYCODE_BUTTON_THUMBL){
            if(e.getAction()==KeyEvent.ACTION_DOWN&&e.getRepeatCount()==0&&touch!=null&&
                    session!=0&&(shortcuts(session,null)&0x2000000)!=0){
                mapHidden=!mapHidden;layoutSent=false;publishHud();
            }
            return true;
        }
        boolean controller=HardwareBindings.controller(e);
        int action=bindings.find(controller,code);
        if(action<0)return super.dispatchKeyEvent(e);
        if(atlas.open() && e.getAction()==KeyEvent.ACTION_DOWN && e.getRepeatCount()>0 &&
           action>=4 && action<=7)atlas.key(HardwareBindings.PAD[action],e.getRepeatCount());
        if(!controller)code=-code;
        int i = 0;
        while (i < count && keys[i] != code) ++i;
        if (e.getAction() == KeyEvent.ACTION_UP && i < count) keys[i] = keys[--count];
        if (e.getAction() == KeyEvent.ACTION_DOWN && i == count && count < 24) keys[count++] = code;
        send();
        return true;
    }
    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if (!playing() || e.getActionMasked()!=MotionEvent.ACTION_MOVE ||
                (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) && !e.isFromSource(InputDevice.SOURCE_GAMEPAD)))
            return super.onGenericMotionEvent(e);
        x = e.getAxisValue(MotionEvent.AXIS_X);
        y = e.getAxisValue(MotionEvent.AXIS_Y);
        // Some drivers advertise both pairs but report motion on only one.
        float z=e.getAxisValue(MotionEvent.AXIS_Z),rz=e.getAxisValue(MotionEvent.AXIS_RZ);
        float ax=e.getAxisValue(MotionEvent.AXIS_RX),ay=e.getAxisValue(MotionEvent.AXIS_RY);
        boolean useZ=z*z+rz*rz>=ax*ax+ay*ay;
        rx=useZ?z:ax;ry=useZ?rz:ay;
        float move=axisGain(x,y,moveZone),look=axisGain(rx,ry,lookZone);
        x*=move;y*=move;rx*=look;ry*=look;
        leftTrigger=Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER),e.getAxisValue(MotionEvent.AXIS_BRAKE))>triggerLevel;
        rightTrigger=Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER),e.getAxisValue(MotionEvent.AXIS_GAS))>triggerLevel;
        hatX = e.getAxisValue(MotionEvent.AXIS_HAT_X);
        hatY = e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        send();
        return true;
    }
}
