// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.Build;
import android.view.Display;
import android.view.WindowManager;

final class Options {
    final SharedPreferences prefs;
    private final Context context;
    Options(Context c){ context=c;prefs=c.getSharedPreferences("grove",Context.MODE_PRIVATE); }
    int number(String k,int base){
        // Only an explicitly selected Light weight overrides Heavy. Older
        // installs may have stored zero or disabled the font separately.
        if(k.equals("font"))return prefs.getBoolean("hdText",true)&&prefs.getInt(k,2)==1?1:2;
        return prefs.getInt(k,base);
    }
    boolean on(String k){
        if(k.equals("aimMouse"))return prefs.getBoolean(k,true);
        if(k.equals("directGyro"))return prefs.getBoolean(k,true);
        if(k.equals("resumeHere"))return prefs.getBoolean(k,true);
        if(k.equals("fxaa"))return prefs.getBoolean(k,false);
        // Existing profiles used sliders with a built-in off position.
        if(k.equals("enhanced"))return prefs.getBoolean(k,number("resolution",2)>1);
        if(k.equals("extended"))return prefs.getBoolean(k,number("actors",375)>100);
        return prefs.getBoolean(k,k.equals("orbit")||k.equals("collision")||k.equals("dialogue")||
            k.equals("shortcuts")||k.equals("swim")||k.equals("hop")||k.equals("arrows")||
            k.equals("interp")||k.equals("touch")||k.equals("floating")||
            k.equals("groundMist")||k.equals("grass")||k.equals("ao")||k.equals("shadows")||k.equals("meter")||k.equals("pad")||k.equals("motion"));}
    int flags(){
        int mask=0;
        if(on("orbit"))mask|=1<<0;
        if(on("flipX"))mask|=1<<1;
        if(on("flipY"))mask|=1<<2;
        if(on("collision"))mask|=1<<3;
        if(on("dialogue"))mask|=1<<4;
        if(on("shortcuts"))mask|=1<<5;
        if(on("jump"))mask|=1<<6;
        if(on("swim"))mask|=1<<7;
        if(on("arrows"))mask|=1<<8;
        if(on("dash"))mask|=1<<9;
        if(on("hop"))mask|=1<<10;
        if(on("quiet"))mask|=1<<11;
        if(on("beep"))mask|=1<<12;
        if(on("bombchu"))mask|=1<<13;
        if(on("stones"))mask|=1<<14;
        if(on("rumble"))mask|=1<<15;
        if(on("noHearts"))mask|=1<<16;
        if(on("noFairies"))mask|=1<<17;
        if(on("noCoins"))mask|=1<<18;
        if(on("noMagic"))mask|=1<<19;
        if(on("noAmmo"))mask|=1<<20;
        if(on("noRevive"))mask|=1<<21;
        if(on("weak"))mask|=1<<22;
        if(on("loss"))mask|=1<<23;
        if(on("resumeHere"))mask|=1<<24;
        return mask;
    }
    static final String FOG_DISTANCE_KEY="mistDistance50";
    static final int FOG_STEP=50, FOG_DEFAULT=1600/FOG_STEP, FOG_MAX=14400/FOG_STEP;
    static final int FOG_COVERAGE=35, FOG_DENSITY=65, FOG_HEIGHT=35, FOG_MIN_HEIGHT=5;
    static int fogUnits(int ticks){
        return FOG_STEP*Math.max(1,Math.min(FOG_MAX,ticks));
    }
    int[] picture(){
        return new int[]{number("glowStrength",100),number("glowThreshold",65),
            number("glowRadius",100),number("glowLevel",1),number("aoStrength",100),
            number("shadowStrength",100),number("fxaaStrength",100),number("wind",100),
            number("mistDensity",FOG_DENSITY),fogUnits(number(FOG_DISTANCE_KEY,FOG_DEFAULT)),Math.max(FOG_MIN_HEIGHT,number("mistHeight",FOG_HEIGHT)),number("mistCoverage",FOG_COVERAGE)};
    }
    int[] tuning(){
        return new int[]{
            number("sensitivity",100),
            number("distance",100),
            number("accel",200),
            number("decel",200),
            number("fov",65),
            on("extended")?number("actors",375):100,
            number("run",100),
            number("roll",135),
            number("spin",135),
            number("climb",100),
            number("strength",80),
            number("damage",1),
            number("red",20),
            number("blue",20),
            number("fairy",20),
            number("density",100),
            number("range",0),
            number("farDensity",0),
            number("farRange",0),
            number("font",2),
            number("textboxSize",80),
            number("echoVolume",100),
            number("textRate",0),on("swap")?1:0,
            number("grassStyle",1),
        };
    }
    void reset(String key){
        // Legacy switches infer their state from the slider. Preserve it
        // for a single reset. A section reset removes the switch last.
        SharedPreferences.Editor edit=prefs.edit();
        if(key.equals("resolution"))edit.putBoolean("enhanced",on("enhanced"));
        if(key.equals("actors"))edit.putBoolean("extended",on("extended"));
        if(key.equals("font"))edit.remove("hdText");
        edit.remove(key).apply();
    }
    void set(String key,boolean value){prefs.edit().putBoolean(key,value).apply();}
    void set(String key,int value){
        SharedPreferences.Editor edit=prefs.edit();
        if(key.equals("font"))edit.remove("hdText");
        edit.putInt(key,value).apply();
    }
    TouchMap layout(int w,int h){
        boolean fold=Build.MODEL.startsWith("SM-F971");
        Display.Mode m=((WindowManager)context.getSystemService(Context.WINDOW_SERVICE)).getDefaultDisplay().getMode();
        int a=fold?m.getPhysicalWidth():w,b=fold?m.getPhysicalHeight():h;
        boolean inner=(double)Math.max(a,b)/Math.max(1,Math.min(a,b))<(fold?1.50:1.64);
        String key=(inner?"inner":"cover")+(h>=w?"-portrait":"-landscape");
        TouchMap map=new TouchMap(w,h,inner,number(key+"size",TouchMap.defaultSize(h>=w)),
                number(key+"gap",TouchMap.defaultGap(h>=w)));
        for(int g=0;g<TouchMap.GROUPS;g++)
            map.set(g,prefs.getFloat(key+"x"+g,map.nx[g]),prefs.getFloat(key+"y"+g,map.ny[g]));
        return map;
    }
    void save(TouchMap map){
        SharedPreferences.Editor edit=prefs.edit();
        for(int g=0;g<TouchMap.GROUPS;g++)
            edit.putFloat(map.profile+"x"+g,map.nx[g]).putFloat(map.profile+"y"+g,map.ny[g]);
        edit.apply();
    }
}
