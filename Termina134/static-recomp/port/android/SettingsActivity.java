// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.app.Activity;
import android.content.res.*;
import android.graphics.*;
import android.graphics.drawable.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import static org.saria.termina.Grove.*;
import static android.view.ViewGroup.LayoutParams.*;

abstract class SettingsActivity extends Activity {
    static final int HOME=0,SETTINGS=1,EDITOR=2,EXIT=3;
    static final int INK=0xff150d2b;
    Options options;
    abstract void show(int page);
    boolean inGame(){return false;}
    void motionChanged(){}
    FrameLayout root;
    int screen,section;
    float density;
    int w,h;
    final String[] tabs={"Picture","Controls","Sound","Camera","Play","Challenge"};
    int dp(float n){return Math.round(n*density);}
    static FrameLayout.LayoutParams frame(int w,int h,int gravity){
        return new FrameLayout.LayoutParams(w,h,gravity);
    }
    static LinearLayout.LayoutParams row(int w,int h){
        return new LinearLayout.LayoutParams(w,h);
    }
    LinearLayout stack(boolean vertical){
        LinearLayout box=new LinearLayout(this);
        box.setOrientation(vertical?LinearLayout.VERTICAL:LinearLayout.HORIZONTAL);
        box.setGravity(Gravity.CENTER);return box;
    }
    TextView text(String title,float size,int color,boolean serif){
        TextView t=new TextView(this);
        t.setText(title);t.setTextSize(size);t.setTextColor(color);t.setGravity(Gravity.CENTER);
        t.setIncludeFontPadding(false);
        t.setTypeface(serif?Typeface.SERIF:Typeface.create("sans-serif-medium",Typeface.NORMAL));
        return t;
    }
    GradientDrawable surface(int fill,int line,float radius){
        GradientDrawable bg=new GradientDrawable();
        bg.setColor(fill);bg.setCornerRadius(dp(radius));
        bg.setStroke(Math.max(1,dp(1)),line);return bg;
    }
    TextView action(String title,boolean primary,Runnable click){
        TextView t=text(title,15,primary?INK:IVORY,false);
        t.setLetterSpacing(.045f);t.setFocusable(true);t.setClickable(true);
        t.setPadding(dp(10),0,dp(10),0);
        StateListDrawable states=new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_pressed},surface(0xffeba6b9,IVORY,28));
        states.addState(new int[]{android.R.attr.state_focused},surface(primary?IVORY:0xff783956,IVORY,28));
        GradientDrawable normal=surface(primary?GOLD:0xc2281537,primary?IVORY:0x97f1d99d,28);
        if(primary){
            normal.setOrientation(GradientDrawable.Orientation.TOP_BOTTOM);
            normal.setColors(new int[]{0xffffd996,0xfffe8c68});
        }
        states.addState(new int[]{},normal);t.setBackground(states);
        t.setOnClickListener(view->click.run());
        return t;
    }
    void gap(LinearLayout box,int n){box.addView(new Space(this),row(1,dp(n)));}
    void panel(){
        int width=inGame()?Math.min(dp(460),Math.min(w-dp(12),Math.max(dp(326),Math.round(w*.48f)))):Math.min(dp(540),w-dp(26));
        LinearLayout card=stack(true);
        card.setClickable(true);
        card.setBackground(surface(inGame()?0xfb20112f:0xf020112f,0x60d6a5c7,inGame()?14:24));
        card.setPadding(dp(16),dp(15),dp(16),dp(15));
        if(screen==EXIT){
            card.addView(text("Return to the title?",25,IVORY,true));gap(card,12);
            card.addView(text("You’ll lose any progress since your last in-game save.",14,IVORY,false));
            gap(card,18);
            card.addView(action("Keep playing",true,()->show(HOME)),row(MATCH_PARENT,dp(48)));gap(card,8);
            card.addView(action("Leave game",false,this::finish),row(MATCH_PARENT,dp(48)));
            root.addView(card,frame(width,WRAP_CONTENT,Gravity.CENTER));return;
        }
        LinearLayout header=stack(false);
        TextView heading=text("Settings",27,IVORY,true);heading.setGravity(Gravity.LEFT|Gravity.CENTER_VERTICAL);
        header.addView(heading,new LinearLayout.LayoutParams(0,dp(46),1));
        if(inGame()){
            header.addView(action("Exit",false,()->show(EXIT)),row(dp(65),dp(42)));
            header.addView(new Space(this),row(dp(6),1));
        }
        header.addView(action("Done",false,()->show(HOME)),row(dp(85),dp(44)));
        card.addView(header,row(MATCH_PARENT,WRAP_CONTENT));gap(card,12);
        LinearLayout strip=stack(false);strip.setBackground(surface(0x80140c23,0x28e88dbb,16));
        for(int i=0;i<tabs.length;i++){
            if(i==3){
                card.addView(strip,row(MATCH_PARENT,WRAP_CONTENT));gap(card,2);
                strip=stack(false);strip.setBackground(surface(0x80140c23,0x28e88dbb,16));
            }
            final int k=i;
            TextView tab=text(tabs[i],14,section==i?INK:IVORY,false);
            tab.setFocusable(true);tab.setSelected(k==section);
            StateListDrawable states=new StateListDrawable();
            states.addState(new int[]{android.R.attr.state_focused},surface(section==i?MINT:0xff773b67,GOLD,16));
            states.addState(new int[]{},surface(section==i?MINT:0,0,16));tab.setBackground(states);
            tab.setOnClickListener(v->{section=k;show(SETTINGS);});
            strip.addView(tab,new LinearLayout.LayoutParams(0,dp(44),1));
        }
        card.addView(strip,row(MATCH_PARENT,WRAP_CONTENT));gap(card,9);
        ScrollView scroller=new ScrollView(this);
        LinearLayout body=stack(true);body.setPadding(dp(3),0,dp(3),0);
        if(section==0){
            LinearLayout mist=effect(body,"Ground fog","Mist on natural terrain, influenced by time and weather","groundMist");
            slider(mist,"Fog coverage","mistCoverage",0,100,Options.FOG_COVERAGE);
            slider(mist,"Fog density","mistDensity",10,200,Options.FOG_DENSITY);
            slider(mist,"Maximum fog height","mistHeight",Options.FOG_MIN_HEIGHT,200,Options.FOG_HEIGHT);
            slider(mist,"Fog distance",Options.FOG_DISTANCE_KEY,1,Options.FOG_MAX,Options.FOG_DEFAULT);
            LinearLayout grass=effect(body,"3D grass","Wind-swept blades on grassy terrain","grass");
            slider(grass,"Grass style","grassStyle",1,2,1);
            slider(grass,"Blade density","density",17,300,100);
            slider(grass,"Blade distance","range",0,3000,0);
            slider(grass,"Distant grass density","farDensity",0,600,0);
            slider(grass,"Distant grass range","farRange",0,14000,0);
            slider(grass,"Wind strength","wind",0,200,100);
            LinearLayout shadows=effect(body,"Directional shadows","Cast shadows onto the ground and grass","shadows");
            slider(shadows,"Shadow resolution","shadowSize",0,5,3);
            slider(shadows,"Intensity","shadowStrength",0,160,100);
            LinearLayout ao=effect(body,"Ambient occlusion","Shade corners and contact points","ao");
            slider(ao,"Intensity","aoStrength",0,200,100);
            toggle(ao,"Show AO only","Diagnostic view. Dark areas show ambient occlusion. Use Save ZIP to capture.","aoOnly");
            LinearLayout bloom=effect(body,"Bloom","Spread light from highlights","bloom");
            slider(bloom,"Intensity","glowStrength",0,200,46);
            slider(bloom,"Brightness threshold","glowThreshold",25,95,77);
            slider(bloom,"Radius","glowRadius",50,200,100);
            slider(bloom,"Glow resolution","glowLevel",0,2,1);
            LinearLayout fxaa=effect(body,"FXAA","Soften edges in the game view","fxaa");
            slider(fxaa,"Smoothing","fxaaStrength",10,100,100);
            LinearLayout resolution=effect(body,"Enhanced resolution","Switch off for native 240p","enhanced");
            slider(resolution,"Rendering resolution","resolution",2,6,2);
            LinearLayout actors=effect(body,"Extended draw distance","Keep distant characters visible","extended");
            slider(actors,"Actor draw distance","actors",100,375,375);
            toggle(body,"Frame interpolation","Smooth movement between game frames","interp");
            toggle(body,"Frame counter","Show output, game and interpolated FPS","meter");
            slider(body,"HUD button style","buttonStyle",1,2,1);
            toggle(body,"Action prompts","Show A and B on the HUD when touch controls are off","actionPrompts");
            toggle(body,"Expand Aspect Ratio","Fit the world to the display","expand");
            slider(body,"HD text resolution","dekScale",1,4,4);
            toggle(body,"Termina map","Use the interactive map for browsing and Song of Soaring","atlas");
            toggle(body,"Compact clock","Show the small clock beside the minimap in place of the three-day timeline","sideClock");
            slider(body,"Clock size","clockSize",50,100,50);
            slider(body,"Dialogue box size","textboxSize",80,110,80);
            slider(body,"Dialogue box position","textboxY",-20,5,0);
            slider(body,"Game language (next launch)","gameLanguage",0,3,0);
            LinearLayout map=effect(body,"Minimap","Show your position and markers on acquired maps","minimap");
            slider(map,"Size","mapSize",60,130,100);
            slider(map,"Map opacity","mapOpacity",15,100,86);
            toggle(body,"Menu motion","Animate the forest and menu transitions","motion");
        }else if(section==1){
            String key=options.layout(w,h).profile;
            gap(body,6);
            body.addView(action("Keyboard and mouse bindings",true,()->HardwareBindings.show(this,false)),row(MATCH_PARENT,dp(49)));
            gap(body,6);
            body.addView(action("Controller bindings",true,()->HardwareBindings.show(this,true)),row(MATCH_PARENT,dp(49)));
            gap(body,6);
            body.addView(action("Arrange touch controls",true,()->show(EDITOR)),row(MATCH_PARENT,dp(49)));
            gap(body,8);
            body.addView(text("Layout    ·    "+key.replace('-',' '),13,GOLD,false));
            slider(body,"Control size",key+"size",50,155,TouchMap.defaultSize(h>=w));
            slider(body,"Face button spacing",key+"gap",25,150,TouchMap.defaultGap(h>=w));
            slider(body,"Opacity","opacity",10,100,50);
            toggle(body,"Touch controls","Show the gamepad alongside the HUD","touch");
            toggle(body,"Item icons","Move actions, items and ammo onto the touch buttons","labels");
            toggle(body,"D-pad","Up Goron · Left Zora · Down Deku · Right instrument · ZR + Right Tatl","pad");
            toggle(body,"Floating stick","Touch open space on the left to move","floating");
            slider(body,"Movement dead zone","moveZone",0,40,12);
            slider(body,"Camera dead zone","lookZone",0,40,12);
            slider(body,"Trigger threshold","triggerLevel",5,95,35);
            toggle(body,"Swap shoulder rows","Swap L and R actions with ZL and ZR","swap");
            toggle(body,"Touch feedback","Vibrate lightly on button presses","haptic");
            toggle(body,"Game rumble","Feel impacts on supported phones","rumble");
            slider(body,"Rumble strength","strength",0,100,80);
        }else if(section==3){
            toggle(body,"Free camera","Drag open space on the right or use the right stick","orbit");
            slider(body,"Sensitivity","sensitivity",25,300,100);
            slider(body,"Field of view","fov",45,70,65);
            slider(body,"Cutscene field of view","cutFov",45,70,49);
            slider(body,"Camera distance","distance",50,200,100);
            toggle(body,"Match free camera distance","Keep the orbit distance when releasing the stick","orbitDistance");
            slider(body,"Human offset","formHuman",-50,50,0);
            slider(body,"Deku offset","formDeku",-50,50,0);
            slider(body,"Goron offset","formGoron",-50,50,-17);
            slider(body,"Zora offset","formZora",-50,50,-17);
            slider(body,"Fierce Deity offset","formFierce",-50,50,0);
            toggle(body,"Invert horizontal","Reverse left and right","flipX");
            toggle(body,"Invert vertical","Reverse up and down","flipY");
            toggle(body,"Smooth collision return","Ease back after passing an obstacle","collision");
            slider(body,"Acceleration","accel",0,1000,200);
            slider(body,"Deceleration","decel",0,1000,200);
            LinearLayout gyro=effect(body,"Direct gyro aiming","Use phone motion for first-person and zoom. Off restores native aiming.","directGyro");
            slider(gyro,"Gyro sensitivity","gyroGain",0,300,100);
            toggle(gyro,"Invert gyro pitch","Reverse vertical motion","gyroPitch");
            toggle(gyro,"Invert gyro yaw","Reverse horizontal motion","gyroYaw");
            slider(body,"First-person sensitivity","aimSpeed",25,300,100);
            slider(body,"Aim acceleration smoothing","aimRise",0,100,50);
            slider(body,"Aim deceleration smoothing","aimFall",0,100,50);
            toggle(body,"Shoulder fire","Use R to fire while aiming","shoulderFire");
            toggle(body,"Mouse aiming","Capture an attached mouse during play","aimMouse");
            slider(body,"Mouse sensitivity","mouseSpeed",25,300,100);
            toggle(body,"Dialogue camera","Use Majora’s Mask style conversation framing","dialogue");
        }else if(section==4){
            speedChoices(body,"Dialogue speed","textRate",0,2,0);
            gap(body,16);
            body.addView(text("Start opens the inventory. Use L and R to change pages. Hold ZR and press X or Y for slots I and II, or A for the instrument. ZL opens the pictograph box.",15,MINT,false));
            gap(body,12);
            toggle(body,"Cycle arrows","Use L and R while aiming the bow","arrows");
            toggle(body,"Manual jump","Reserve X for jumping on foot","jump");
            toggle(body,"Swim burst","Tap X while swimming","swim");
            toggle(body,"Climb hop","Press X while climbing in a direction","hop");
            slider(body,"Climb speed","climb",50,300,100);
            slider(body,"Ground speed","run",50,300,100);
            toggle(body,"Roll dash","Hold A through a roll to keep dashing while running","dash");
            slider(body,"Roll speed","roll",50,300,135);
            slider(body,"Roll animation","spin",50,300,135);
            toggle(body,"Faster clock","Use the original three-tick time rate","fastClock");
            toggle(body,"Stop time in temples","Pause the clock in temples and boss rooms","templeClock");
            toggle(body,"Classic saving","After your next Song of Time save, owl saves return to the title and can be loaded once. The cycle save is then restored.","classicSaving");
            toggle(body,"Classic Song of Double Time","Skip to the next dawn or dusk.","classicDoubleTime");
            toggle(body,"Strike to awaken owls","Use a sword or stick to activate owl statues.","owlSword");
            toggle(body,"Skip owl tutorial","Skip the first owl introduction and its Tatl reminder.","owlIntro");
            toggle(body,"Stop Bomber approaches","Prevent unsolicited visits while the Bombers wander. The challenge stays active.","bomberApproach");
            toggle(body,"Quiet low health","Silence the warning beep","beep");
            toggle(body,"Bombchu camera","Stay in third person after placing a Bombchu","bombchu");
            toggle(body,"Hide hint stones","Hide Sheikah Stones when loading an area","stones");
        }else if(section==5){
            slider(body,"After game over","respawn",0,2,0);
            slider(body,"Purchase prices (next launch)","prices",1,3,1);
            slider(body,"Damage taken","damage",1,16,1);
            toggle(body,"Weaker defense","Reduce the benefit of double defense","weak");
            toggle(body,"Lose rupees on death","Empty the wallet after a fatal hit without revival","loss");
            toggle(body,"No heart drops","Remove recovery heart drops","noHearts");
            toggle(body,"No rupee drops","Remove dropped rupees","noCoins");
            toggle(body,"No magic drops","Remove magic jar drops","noMagic");
            toggle(body,"No ammo drops","Remove ammunition drops","noAmmo");
            toggle(body,"No fairy drops","Remove loose recovery fairies","noRevive");
            toggle(body,"No fairy healing","Disable fairy recovery and revival","noFairies");
            slider(body,"Red potion healing","red",1,20,20);
            slider(body,"Blue potion healing","blue",1,20,20);
            slider(body,"Bottled fairy healing","fairy",1,20,10);
        }else{
            slider(body,"Game volume","volume",0,100,100);
            toggle(body,"Mute game audio","Keep your volume level for later","mute");
            gap(body,14);
            body.addView(text(RecoveryLog.BUILD_LABEL,13,GOLD,false));
        }
        gap(body,10);scroller.addView(body);
        card.addView(scroller,new LinearLayout.LayoutParams(MATCH_PARENT,0,1));
        int ideal=section==2?dp(360):dp(664);
        root.addView(card,inGame()?frame(width,MATCH_PARENT,Gravity.RIGHT):
            frame(width,Math.min(ideal,h-dp(26)),Gravity.CENTER));
    }
    // Keep reset actions local to this panel. Restore child values before
    // switches whose defaults depend on resolution, font or actor distance.
    static final class Defaults {
        final java.util.ArrayList<Runnable> actions=new java.util.ArrayList<>();
        void restore(){
            for(int i=actions.size()-1;i>=0;i--)actions.get(i).run();
        }
    }
    void resetControl(LinearLayout parent,LinearLayout line,String name,Runnable reset){
        if(parent.getTag() instanceof Defaults)((Defaults)parent.getTag()).actions.add(reset);
        TextView button=text("↺",21,MINT,false);
        String description="Reset "+name+" to default";
        button.setContentDescription(description);
        button.setTooltipText(description);
        button.setFocusable(true);
        button.setBackgroundResource(android.R.drawable.list_selector_background);
        button.setOnClickListener(v->reset.run());
        line.addView(button,row(dp(48),dp(48)));
    }
    LinearLayout effect(LinearLayout parent,String name,String hint,String key){
        Defaults group=new Defaults();
        LinearLayout line=toggle(parent,name,hint,key,group);
        LinearLayout details=stack(true);
        details.setTag(group);
        TextView reset=action("Reset to defaults",false,group::restore);
        reset.setContentDescription("Reset all settings for "+name);
        reset.setTextSize(13);
        gap(details,8);
        details.addView(reset,row(WRAP_CONTENT,dp(44)));
        details.setBackground(surface(0x5510091d,0x28b589ba,14));
        details.setPadding(dp(14),0,dp(14),dp(8));
        details.setVisibility(View.GONE);
        TextView arrow=text("⌄",23,MINT,false);
        arrow.setGravity(Gravity.CENTER);
        arrow.setContentDescription("Show "+name+" settings");
        arrow.setFocusable(true);
        arrow.setBackgroundResource(android.R.drawable.list_selector_background);
        arrow.setOnClickListener(v->{
            boolean open=details.getVisibility()!=View.VISIBLE;
            details.setVisibility(open?View.VISIBLE:View.GONE);
            arrow.setText(open?"⌃":"⌄");
            arrow.setContentDescription((open?"Hide ":"Show ")+name+" settings");
        });
        line.addView(arrow,row(dp(48),dp(48)));
        parent.addView(details,row(MATCH_PARENT,WRAP_CONTENT));
        return details;
    }
    void toggle(LinearLayout parent,String name,String hint,String key){
        toggle(parent,name,hint,key,null);
    }
    LinearLayout toggle(LinearLayout parent,String name,String hint,String key,Defaults group){
        LinearLayout line=stack(false);line.setPadding(0,dp(11),0,dp(11));
        LinearLayout labels=stack(true);
        TextView label=text(name,16,IVORY,false);label.setGravity(Gravity.LEFT);
        TextView sub=text(hint,12,0xffd6c4dc,false);sub.setGravity(Gravity.LEFT);
        labels.addView(label,row(MATCH_PARENT,WRAP_CONTENT));gap(labels,3);
        labels.addView(sub,row(MATCH_PARENT,WRAP_CONTENT));
        line.addView(labels,new LinearLayout.LayoutParams(0,WRAP_CONTENT,1));
        Switch button=new Switch(this);boolean inverse=key.equals("labels");button.setChecked(options.on(key)!=inverse);button.setContentDescription(name);
        button.setThumbTintList(colors(MINT,0xffbcb0c6));button.setTrackTintList(colors(0xffb75587,0xff513952));
        CompoundButton.OnCheckedChangeListener changed=(v,value)->{
            options.set(key,value!=inverse);
            if(key.equals("motion"))motionChanged();
        };
        button.setOnCheckedChangeListener(changed);
        Runnable reset=()->{
            options.reset(key);
            button.setOnCheckedChangeListener(null);
            button.setChecked(options.on(key)!=inverse);
            button.setOnCheckedChangeListener(changed);
            if(key.equals("motion"))motionChanged();
        };
        if(group!=null)group.actions.add(reset);
        else resetControl(parent,line,name,reset);
        line.addView(button,row(dp(56),dp(46)));line.setOnClickListener(v->button.toggle());
        parent.addView(line,row(MATCH_PARENT,WRAP_CONTENT));
        View rule=new View(this);rule.setBackgroundColor(0x23c89dbf);parent.addView(rule,row(MATCH_PARENT,1));
        return line;
    }
    ColorStateList colors(int on,int off){
        return new ColorStateList(new int[][]{{android.R.attr.state_checked},{}},new int[]{on,off});
    }
    static String display(String key,int n){
        switch(key){
            case "gameLanguage":return new String[]{"System","English","Français","Español"}[n];
            case "respawn":return n==2?"Moon crash":n==1?"Advance 6 hours":"Normal";
            case "prices":return n+"×";
            case "textboxY":return n==0?"Default":Math.abs(n)+(n<0?" up":" down");
            case "glowLevel":return new String[]{"⅛ scale","¼ scale","½ scale"}[n];
            case "shadowSize":return new int[]{256,512,768,1024,1536,2048}[n]+" px";
            case "textRate":return n==2?"Instant":n==1?"2×":"Normal";
            case "grassStyle":return n==2?"Detailed":"BOTW Style";
            case "buttonStyle":return n==2?"Vanilla":"Stylized";
            case "resolution":return n==1?"Native · 240p":n+"× · "+(240*n)+"p";
            case "dekScale":return n+"×";
            case "cutFov":case "fov":return n+"°";
            case "accel":case "decel":return n+" ms";
            case "damage":return n+"×";
            case "red":case "blue":case "fairy":return n+" ♥";
            case Options.FOG_DISTANCE_KEY:return Integer.toString(Options.fogUnits(n));
            case "range":case "farRange":return n==0?"Auto":Integer.toString(Math.max(250,n));
            case "farDensity":return n==0?"Auto":Math.max(17,n)+"%";
            default:return n+"%";
        }
    }
    // Discrete choices keep all three speeds visible, including with a gamepad.
    void speedChoices(LinearLayout parent,String name,String key,int min,int max,int initial){
        LinearLayout line=stack(false);
        TextView title=text(name,16,IVORY,false);
        title.setGravity(Gravity.START);
        line.addView(title,new LinearLayout.LayoutParams(0,WRAP_CONTENT,1));
        RadioGroup choices=new RadioGroup(this);
        choices.setOrientation(LinearLayout.HORIZONTAL);
        choices.setContentDescription(name);
        int[] ids=new int[max-min+1];
        for(int i=min;i<=max;++i){
            RadioButton button=new RadioButton(this);
            button.setId(ids[i-min]=View.generateViewId());
            button.setButtonDrawable((Drawable)null);
            button.setText(display(key,i));
            button.setContentDescription(name+", "+display(key,i));
            button.setTypeface(title.getTypeface());
            button.setTextSize(14);
            button.setGravity(Gravity.CENTER);
            button.setPadding(0,0,0,0);
            button.setMinWidth(0);
            button.setTextColor(new ColorStateList(new int[][]{{android.R.attr.state_checked},{}},
                new int[]{INK,IVORY}));
            StateListDrawable fill=new StateListDrawable();
            fill.addState(new int[]{android.R.attr.state_checked,android.R.attr.state_focused},surface(MINT,GOLD,12));
            fill.addState(new int[]{android.R.attr.state_checked},surface(MINT,0,12));
            fill.addState(new int[]{android.R.attr.state_focused},surface(0x44222222,GOLD,12));
            fill.addState(new int[]{},surface(0x55000000,0x55ffffff,12));
            button.setBackground(fill);
            RadioGroup.LayoutParams params=new RadioGroup.LayoutParams(0,dp(48),1);
            if(i>min)params.setMarginStart(dp(5));
            choices.addView(button,params);
        }
        choices.check(ids[Math.max(min,Math.min(max,options.number(key,initial)))-min]);
        choices.setOnCheckedChangeListener((group,id)->{
            for(int i=0;i<ids.length;++i)if(ids[i]==id)options.set(key,min+i);
        });
        resetControl(parent,line,name,()->{
            choices.check(ids[initial-min]);
            options.reset(key);
        });
        parent.addView(line,row(MATCH_PARENT,WRAP_CONTENT));
        parent.addView(choices,row(MATCH_PARENT,WRAP_CONTENT));
    }
    void slider(LinearLayout parent,String name,String key,int min,int max,int initial){
        gap(parent,12);
        LinearLayout line=stack(false);
        TextView label=text(name,15,IVORY,false);label.setGravity(Gravity.LEFT);
        line.addView(label,new LinearLayout.LayoutParams(0,WRAP_CONTENT,1));
        int start=Math.max(min,Math.min(max,options.number(key,initial)));
        TextView amount=text(display(key,start),14,MINT,false);
        line.addView(amount);parent.addView(line,row(MATCH_PARENT,WRAP_CONTENT));
        SeekBar bar=new SeekBar(this);bar.setContentDescription(name);bar.setMax(max-min);bar.setProgress(start-min);
        bar.setProgressTintList(ColorStateList.valueOf(MINT));bar.setThumbTintList(ColorStateList.valueOf(GOLD));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener(){
            public void onProgressChanged(SeekBar b,int value,boolean user){
                if(user){options.set(key,value+min);amount.setText(display(key,value+min));}
            }
            public void onStartTrackingTouch(SeekBar b){}
            public void onStopTrackingTouch(SeekBar b){}
        });
        resetControl(parent,line,name,()->{
            options.reset(key);
            bar.setProgress(initial-min);
            amount.setText(display(key,initial));
        });
        parent.addView(bar,row(MATCH_PARENT,dp(44)));
    }
    void editor(){
        TouchControls preview=new TouchControls(this,true);
        root.addView(preview,frame(MATCH_PARENT,MATCH_PARENT,Gravity.CENTER));
        LinearLayout tools=stack(true);tools.setPadding(dp(12),dp(9),dp(12),dp(10));
        tools.setBackground(surface(0xf620112f,0x66e1dc99,19));
        TextView guide=text("Drag either shoulder to move its pair",13,IVORY,false);
        tools.addView(guide);gap(tools,2);
        tools.addView(text("Tap empty space to hide or show this panel",11,MINT,false));gap(tools,6);
        LinearLayout actions=stack(false);
        actions.addView(action("Reset",false,()->{
            if(preview.map!=null){preview.map.reset();options.save(preview.map);preview.refresh();}
        }),row(dp(92),dp(44)));
        actions.addView(new Space(this),row(dp(10),1));
        actions.addView(action("Done",true,()->show(SETTINGS)),row(dp(92),dp(44)));
        tools.addView(actions);
        FrameLayout.LayoutParams lp=frame(Math.min(dp(280),w-dp(16)),WRAP_CONTENT,Gravity.TOP|Gravity.CENTER_HORIZONTAL);
        lp.topMargin=dp(12);root.addView(tools,lp);
        preview.setOnTouchListener((v,e)->{
            if(e.getActionMasked()==MotionEvent.ACTION_DOWN&&preview.map!=null&&
               preview.map.hit(e.getX(),e.getY(),options.on("pad"))==TouchMap.SCREEN)
                tools.setVisibility(tools.getVisibility()==View.VISIBLE?View.INVISIBLE:View.VISIBLE);
            preview.sample(e);return true;
        });
    }
}
