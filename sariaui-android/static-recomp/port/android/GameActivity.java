// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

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
    private static native void configure(long session,int effects,boolean interpolation,int resolution,int shadowLevel,int[] picture);
    private static native int[] atlas(long session);
    private static native boolean setHyrule(java.nio.ByteBuffer pixels,int stride);
    private static synchronized void preloadHyrule(AssetManager assets){
        if(setHyrule(null,0))return;
        // No file I/O or Bitmap conversion on the pause/input thread.
        try(java.io.InputStream stream=assets.open("hyrule.jpg")){
            android.graphics.BitmapFactory.Options opts=new android.graphics.BitmapFactory.Options();
            opts.inScaled=false;
            opts.inPreferredConfig=android.graphics.Bitmap.Config.ARGB_8888;
            android.graphics.Bitmap image=android.graphics.BitmapFactory.decodeStream(stream,null,opts);
            if(image==null)return;
            try{
                if(image.getWidth()!=1920 || image.getHeight()!=1080 ||
                   image.getConfig()!=android.graphics.Bitmap.Config.ARGB_8888)return;
                java.nio.ByteBuffer rgba=java.nio.ByteBuffer.allocateDirect(image.getByteCount());
                image.copyPixelsToBuffer(rgba);
                setHyrule(rgba,image.getRowBytes());
            }finally{image.recycle();}
        }catch(java.io.IOException error){
            android.util.Log.w("Saria","Hyrule map unavailable",error);
        }
    }
    private static native void aimOptions(int sensitivity,int gain,int invert);
    private static native void mouseAim(boolean captured,float x,float y);
    private static native void orbit(float x,float y);
    private static native void tune(long session,int flags,int[] values);
    private static native int shortcuts(long session);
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
    static native int[] countGlyphs(boolean light);
    static native void moveChart(float x,float y,float u,float v,float ratio);
    static native boolean menuHit(int u,int v);
    private static native long touchSlots(int mask,boolean visible,boolean actions,boolean vanilla);
    private boolean actionPrompts,vanillaButtons;
    private static native long equipment(long session);
    private static native void statistics(long session, long[] counts, boolean enabled);
    private native long start(Surface window, AssetManager assets, String dir, String packageName,long reportId,int seed);
    private static native void surface(long session, Surface window);
    private static native void active(long session, boolean active, int rotation);
    private static native void input(long session, int[] keys, int count, float x, float y, int u, int v);
    private static native void stop(long session);
    private static native void trim(long session);
    private static native void outputLevel(long session, float gain);

    private static native String renderReport(long session,boolean force);
    private static native int trace(long session,java.nio.ByteBuffer destination);
    private void onGameExit(long ended, int status, int pc, int svc, long frames) {
        runOnUiThread(() -> {
            if (session != ended || isFinishing() || isDestroyed()) return;
            endedSession=true;
            capture.close();
            update();
            if (status == 0) { finish(); return; }
            String details = status < 0
                    ? String.format(Locale.US, "Vulkan step %d (%s), frame %d", -1-status, displayStep(-1-status), frames)
                    : String.format(Locale.US, "Status %d, PC %08x, service %x, frame %d", status, pc, svc, frames);
            statistics(session,values,interpolation);
            stopInfo=details+String.format(Locale.US,"\nTarget %08x LR %08x R1 %08x",values[16],values[17],values[18]);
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
    private boolean endedSession;
    private long session;
    private FrameLayout layers;
    private boolean pauseOpen,swap,haptics,dual,lower;
    private TextView screenSwitch;
    private void flip(){
        if(dual)return;
        lower=!lower;
        apply();
        send();
    }
    private float volume;
    private void apply(){
        moveZone=options.number("moveZone",12)*.01f;
        lookZone=options.number("lookZone",12)*.01f;
        triggerLevel=options.number("triggerLevel",35)*.01f;
        interpolation=options.on("interp");swap=options.on("swap");bindings.load(options);labelSource=0;haptics=options.on("haptic");
        volume=options.on("mute")?0:options.number("volume",100)/100f;
        dual=options.on("dual");
        if(dual)lower=false;
        screenSwitch.setVisibility(!dual&&(lower||options.on("screenShortcut"))?View.VISIBLE:View.GONE);
        screenSwitch.setText(lower?"Game":"Screen");
        screenSwitch.setContentDescription(lower?"Return to game screen":"Open touch screen");
        touch.lowerOnly=lower;
        vanillaButtons=options.number("buttonStyle",1)==2;
        actionPrompts=options.on("actionPrompts");
        meter.setVisibility(!lower&&options.on("meter")?View.VISIBLE:View.GONE);
        touch.refresh();
        rumble=options.on("rumble")&&motor!=null&&motor.hasVibrator();
        if(session!=0){
            int mask=(options.on("fxaa")?1:0)|(options.on("bloom")?2:0)|
                    (options.on("ao")?4:0)|(options.on("shadows")?8:0)|
                    (options.on("groundMist")?512:0)|(options.on("grass")?16:0)|(dual?32:0)|(lower?64:0)|(options.on("expand")?128:0);
            orbit(0,0);
            tune(session,options.flags(),options.tuning());
            int resolution=options.on("enhanced")?Math.max(2,options.number("resolution",2)):1;
            aimOptions(options.number("mouseSpeed",100),
                       options.on("directGyro")?options.number("gyroGain",100):-1,
                       (options.on("gyroPitch")?1:0)|(options.on("gyroYaw")?2:0));
            configure(session,mask,interpolation,resolution,options.number("shadowSize",3),options.picture());
            String settings="Settings effects="+mask+" resolution="+resolution+" interpolation="+interpolation+
                " shadow="+options.number("shadowSize",3)+" picture="+java.util.Arrays.toString(options.picture());
            if(!settings.equals(lastSettings)){journal.append(settings);lastSettings=settings;}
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
        final java.nio.ByteBuffer snapshot;
        try{snapshot=java.nio.ByteBuffer.allocateDirect(FlightReport.LIMIT);}
        catch(OutOfMemoryError e){
            Toast.makeText(this,"Low memory. Save the report from the launcher.",Toast.LENGTH_LONG).show();
            return;
        }
        int size=trace(session,snapshot);
        if(size<=0){Toast.makeText(this,"Trace unavailable",Toast.LENGTH_LONG).show();return;}
        snapshot.limit(size);
        pendingTrace=snapshot;
        diagnosticSettings=RecoveryLog.BUILD_LABEL+"    "+Build.MANUFACTURER+" "+Build.MODEL+"    Android "+Build.VERSION.RELEASE+
            "\nPipelines warmed "+values[14]+"    Driver cache bytes loaded "+values[15]+
            "\nSurface "+view.getWidth()+" x "+view.getHeight()+"    Requested Hz "+requestedRate+
            "\nInterpolation "+interpolation+"    Enhanced "+options.on("enhanced")+"    Scale "+options.number("resolution",2)+
            "\nShadow setting "+options.number("shadowSize",3)+"    Picture "+java.util.Arrays.toString(options.picture());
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
                .setType("application/zip").putExtra(Intent.EXTRA_TITLE,"OOT3D-Report-"+System.currentTimeMillis()+".zip"),SAVE_FLIGHT);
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

    private final Runnable icons=new Runnable(){
        @Override public void run(){
            if(!ready||!playing()||session==0)return;
            if(SystemClock.uptimeMillis()>=nextCapture){
                nextCapture=SystemClock.uptimeMillis()+60;
                capture.poll(view,trace(session,null));
            }
            int state=shortcuts(session);
            touch.items(equipment(session),touchSlots(touch.mask(),touch.showingControls(),actionPrompts,vanillaButtons),state);
            boolean worldMap=(state&0x10000000)!=0;
            int visibility=!worldMap&&!lower&&options.on("meter")?View.VISIBLE:View.GONE;
            if(meter.getVisibility()!=visibility)meter.setVisibility(visibility);
            int amplitude=(state>>>16)&255;
            if(rumble&&amplitude>0)
                motor.vibrate(android.os.VibrationEffect.createOneShot(40,amplitude));
            touch.postDelayed(this,rumble?33:66);
        }
    };
    private boolean playing(){return resumed&&!pauseOpen&&!endedSession;}
    @Override boolean inGame(){return true;}
    @Override public void onBackPressed(){
        if(isFinishing())return;
        if(pauseOpen){show(screen==SETTINGS?HOME:SETTINGS);return;}
        if(!ready||session==0)return;
        pauseOpen=true;
        update();
        touch.setVisibility(View.INVISIBLE);
        root.setVisibility(View.VISIBLE);
        show(SETTINGS);
    }
    @Override void show(int page){
        if(!pauseOpen)return;
        boolean enter=screen==HOME;
        screen=page;
        if(root.getChildCount()>1)root.removeViews(1,root.getChildCount()-1);
        if(page==HOME){
            root.setVisibility(View.GONE);
            pauseOpen=false;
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
        if (session == 0 || focus != null || !ready || !playing() || audio == null) return;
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

    @Override public void onWindowFocusChanged(boolean visible) {
        syncMouse(visible);
        super.onWindowFocusChanged(visible);
        if (visible) { immersive(); requestFocus(); }
    }

    private TextView meter,preparing;
    private final long[] values = new long[29], previous = new long[3];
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
            if (!ready || !playing() || session == 0) return;
            statistics(session, values, interpolation);
            recordRecovery(false);
            long stamp=SystemClock.elapsedRealtime();
            if(stamp-lastJournalSample>=950){
                lastJournalSample=stamp;
                long[] copy=values.clone();
                long time=System.currentTimeMillis();
                journalWriter.execute(()->journal.sample(time,copy));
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
                if (values[1] == previous[1]) message += "\n" + DISPLAY_STEPS[(int) values[3]];
                else if (values[4] != 0) message += "\nVulkan window copy";
                if (values[5] != 0) message += "\nEmergency JIT · " + values[5] + " slots this session";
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
        if (ready && playing() && session != 0) sample.run();
    }

    private SurfaceView view;
    private boolean resumed, ready;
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
        AssetManager startupAssets=getApplicationContext().getAssets();
        new Thread(()->preloadHyrule(startupAssets),"Hyrule map").start();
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
            if(event.getActionMasked()==MotionEvent.ACTION_DOWN&&session!=0){
                int menuFlags=shortcuts(session);
                touch.menuState(menuFlags);
            }
            int previous=touch.buttons;
            touch.sample(event);
            if(haptics&&(touch.buttons&~previous)!=0)
                touch.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
            if(touch.releasePoint){
                send();touch.releasePoint=false;touch.u=touch.v=-1;
            }
            send();return true;
        });
        layers = new FrameLayout(this);
        layers.addView(view);
        layers.addView(touch);
        meter = new TextView(this);
        meter.setTextColor(0xffffffff);
        meter.setBackgroundColor(0xb0000000);
        meter.setTextSize(12);
        meter.setMaxLines(2);
        meter.setGravity(Gravity.CENTER);
        meter.setPadding(12, 4, 12, 4);
        meter.setContentDescription("Toggle frame interpolation");
        meter.setOnClickListener(v -> {
            interpolation = !interpolation;
            options.set("interp",interpolation);
            resetMeter();
        });
        float density=getResources().getDisplayMetrics().density;
        screenSwitch=new TextView(this);
        screenSwitch.setGravity(Gravity.CENTER);
        screenSwitch.setTextSize(13);
        screenSwitch.setTextColor(Grove.IVORY);
        screenSwitch.setOnClickListener(v->flip());
        android.graphics.drawable.GradientDrawable pill=new android.graphics.drawable.GradientDrawable();
        pill.setColor(0xb6092523);
        pill.setStroke(Math.round(density),0xafe5d6a2);
        pill.setCornerRadius(22*density);
        screenSwitch.setBackground(pill);
        android.widget.LinearLayout bar=new android.widget.LinearLayout(this);
        bar.setGravity(Gravity.CENTER_VERTICAL);
        bar.addView(screenSwitch,Math.round(74*density),Math.round(42*density));
        meter.setMaxWidth(Math.round(202*density));
        meter.setAutoSizeTextTypeUniformWithConfiguration(8,12,1,android.util.TypedValue.COMPLEX_UNIT_SP);
        bar.addView(meter,-2,Math.round(42*density));
        export=new TextView(this);
        export.setText("Save ZIP");
        export.setTextColor(0xffb6ffed);
        export.setBackgroundColor(0xd018302f);
        export.setTextSize(13);
        export.setGravity(Gravity.CENTER);
        export.setContentDescription("Save diagnostics with game screenshots");
        export.setOnClickListener(v->saveFlight());
        bar.addView(export,Math.round(82*density),Math.round(44*density));
        FrameLayout.LayoutParams lp=new FrameLayout.LayoutParams(-2,-2,Gravity.TOP|Gravity.CENTER_HORIZONTAL);
        lp.topMargin=Math.round(4*density);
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
            if(pauseOpen && (w!=r-l || h!=b-t))layers.post(()->show(screen));
        });
        setContentView(layers);
    }

    private void update() {
        if (!playing() || !ready) {
            count = 0;
            leftTrigger=rightTrigger=false;mouseButtons=0;
            touch.clear();
            x = y = rx = ry = hatX = hatY = 0;
            if(rumble)motor.cancel();
        }
        touch.removeCallbacks(icons);
        if(playing()&&ready)icons.run();
        if (playing() && ready) requestFocus();
        else releaseFocus();
        syncMouse(hasWindowFocus());
        if (session != 0) active(session, playing() && ready, getWindowManager().getDefaultDisplay().getRotation());
        resetMeter();
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {}
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (Build.VERSION.SDK_INT >= 30 && holder.getSurface().isValid()) {
            holder.getSurface().setFrameRate(requestedRate, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        }
        if (session == 0) {
            // Android can restore this activity directly after process death.
            if(!GameInstall.ready){
                startActivity(new Intent(this,HomeActivity.class).addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP));
                finish();
                return;
            }
            session = start(holder.getSurface(), getAssets(), getFilesDir().getAbsolutePath(), getPackageName(),journal.id,getIntent().getIntExtra("chestSeed",0));
            if (session == 0) {
                journal.append("START_FAILED");
                Toast.makeText(this, "Unable to open the prepared game.", Toast.LENGTH_LONG).show();
                finish();
                return;
            }
            touch.setAtlas(atlas(session));
            apply();
        } else surface(session, holder.getSurface());
        ready = true;
        update();
    }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        ready = false;
        update();
        if (session != 0) surface(session, null);
    }
    @Override protected void onResume() { super.onResume(); apply(); resumed = true; update(); }
    @Override protected void onPause() { resumed = false; update(); super.onPause(); }
    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (session != 0 && level >= TRIM_MEMORY_RUNNING_LOW) trim(session);
    }
    @Override public void onLowMemory() {
        super.onLowMemory();
        if (session != 0) trim(session);
    }
    @Override protected void onDestroy() {
        endedSession=true;
        capture.close();
        view.getHolder().removeCallback(this);
        touch.removeCallbacks(icons);
        meter.removeCallbacks(sample);
        releaseFocus();
        if(session!=0){
            statistics(session,values,interpolation);
            recordRecovery(true);
            journal.sample(System.currentTimeMillis(),values);
        }
        stop(session);
        journalWriter.shutdown();
        CrashReports.finish(journal);
        session=0;
        super.onDestroy();
    }

    private void send() {
        if (session == 0 || !ready || !playing()) return;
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
        int physical=n;
        for (int i=0; i<TouchControls.CODES.length; i++)
            if ((touch.buttons & (1<<i)) != 0) sent[n++] = TouchControls.CODES[i];
        boolean stick = touch.x != 0 || touch.y != 0;
        if(swap)for(int i=physical;i<n;i++){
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
        if(pauseOpen){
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
        if(!dual && code==KeyEvent.KEYCODE_BUTTON_THUMBR){
            if(e.getAction()==KeyEvent.ACTION_UP&&!e.isCanceled())flip();
            return true;
        }
        boolean controller=HardwareBindings.controller(e);
        if(bindings.find(controller,code)<0)return super.dispatchKeyEvent(e);
        if(!controller)code=-code;
        touch.controller();
        int i = 0;
        while (i < count && keys[i] != code) ++i;
        if (e.getAction() == KeyEvent.ACTION_UP && i < count) keys[i] = keys[--count];
        if (e.getAction() == KeyEvent.ACTION_DOWN && i == count && count < 24) keys[count++] = code;
        send();
        return true;
    }
    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if (pauseOpen || (!e.isFromSource(InputDevice.SOURCE_JOYSTICK) &&
                !e.isFromSource(InputDevice.SOURCE_GAMEPAD))) return super.onGenericMotionEvent(e);
        touch.controller();
        x = e.getAxisValue(MotionEvent.AXIS_X);
        y = e.getAxisValue(MotionEvent.AXIS_Y);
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
