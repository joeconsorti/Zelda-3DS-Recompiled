// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import android.app.AlertDialog;
import android.app.Dialog;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.widget.TextView;
import android.view.Gravity;
import static android.view.KeyEvent.*;

// Hardware mappings are evaluated before touch contacts are added. A held
// button, trigger or hat is still delivered as one logical guest input.
final class HardwareBindings {
    static final boolean MOON=true;
    static final int[] PAD={KEYCODE_BUTTON_A,KEYCODE_BUTTON_B,KEYCODE_BUTTON_SELECT,KEYCODE_BUTTON_START,
        KEYCODE_DPAD_RIGHT,KEYCODE_DPAD_LEFT,KEYCODE_DPAD_UP,KEYCODE_DPAD_DOWN,
        KEYCODE_BUTTON_R1,KEYCODE_BUTTON_L1,KEYCODE_BUTTON_X,KEYCODE_BUTTON_Y,KEYCODE_BUTTON_L2,KEYCODE_BUTTON_R2};
    static final String[] LABEL={"A  ·  Interact","B  ·  Sword","Select","Start","D-pad right","D-pad left",
        "D-pad up","D-pad down","R  ·  Shield","L  ·  Target","X  ·  Item","Y  ·  Item",
        MOON?"ZL  ·  Pictograph":"Item I",MOON?"ZR  ·  Modifier":"Item II",
        "Move right","Move left","Move forward","Move back","Sword (alternate)","Target (alternate)",
        "Item I","Item II"};
    static final int MOUSE=10000;
    static final int[] KEYS={KEYCODE_E,KEYCODE_Q,KEYCODE_GRAVE,KEYCODE_ESCAPE,
        KEYCODE_DPAD_RIGHT,KEYCODE_DPAD_LEFT,KEYCODE_DPAD_UP,KEYCODE_DPAD_DOWN,
        KEYCODE_SHIFT_LEFT,KEYCODE_SPACE,KEYCODE_2,KEYCODE_3,MOON?KEYCODE_C:KEYCODE_1,
        MOON?KEYCODE_CTRL_LEFT:KEYCODE_4,KEYCODE_D,KEYCODE_A,KEYCODE_W,KEYCODE_S,
        MOUSE+1,MOUSE+2,KEYCODE_1,KEYCODE_4};
    static String key(boolean pad,int i){return (pad?"padBinding.":"keyBinding.")+i;}
    final int[] pad=new int[14],keys=new int[MOON?22:20];
    void load(Options o){
        for(int i=0;i<keys.length;i++)keys[i]=o.number(key(false,i),KEYS[i]);
        for(int i=0;i<pad.length;i++){
            boolean shoulder=i==8||i==9||i==12||i==13;
            pad[i]=o.number(key(true,i),PAD[shoulder&&o.on("swap")?21-i:i]);
        }
    }
    int find(boolean controller,int code){
        int[] values=controller?pad:keys;
        for(int i=0;i<values.length;i++)if(values[i]==code)return i;
        return -1;
    }
    private String badge(boolean controller,int index){
        if(controller){
            String[] names={"A","B","SEL","ST","DR","DL","DU","DD","RB","LB","X","Y","LT","RT"};
            for(int i=0;i<PAD.length;i++)if(pad[index]==PAD[i])return names[i];
        }
        int key=keys[index];
        if(key>=MOUSE)return key==MOUSE+1?"LMB":key==MOUSE+2?"RMB":key==MOUSE+4?"MMB":key==MOUSE+8?"M4":"M5";
        String s=name(key).replace(" ","");
        return s.substring(0,Math.min(s.length(),4));
    }
    byte[] badges(boolean controller){
        byte[] result=new byte[48];
        int[] slots={12,10,11,13,0,!controller&&keys[1]==KEYS[1]?18:1};
        for(int i=0;i<6;i++){
            String str=MOON&&(i==0||i==3)?(controller?badge(true,13)+"+"+badge(true,i==0?10:11):
                badge(false,i==0?20:21)):badge(controller,slots[i]);
            for(int j=0;j<Math.min(6,str.length());j++)result[i*8+j]=(byte)str.charAt(j);
        }
        return result;
    }
    static String name(int code){
        if(code>=MOUSE)return code==MOUSE+1?"Left mouse":code==MOUSE+2?"Right mouse":
            code==MOUSE+4?"Middle mouse":code==MOUSE+8?"Mouse 4":"Mouse 5";
        return KeyEvent.keyCodeToString(code).replace("KEYCODE_","").replace("BUTTON_","").replace('_',' ');
    }
    static boolean controller(KeyEvent e){
        return e.isFromSource(InputDevice.SOURCE_GAMEPAD)||e.isFromSource(InputDevice.SOURCE_JOYSTICK)
            ||isGamepadButton(e.getKeyCode())||e.isFromSource(InputDevice.SOURCE_DPAD);
    }
    static void show(SettingsActivity a,boolean controller){
        HardwareBindings map=new HardwareBindings();map.load(a.options);
        int[] values=controller?map.pad:map.keys;
        String[] items=new String[values.length];
        for(int i=0;i<items.length;i++)items[i]=LABEL[i]+"      "+name(values[i]);
        new AlertDialog.Builder(a).setTitle(controller?"Controller  ·  Right stick aims":"Keyboard and mouse")
            .setItems(items,(d,i)->capture(a,controller,i,map))
            .setNegativeButton("Done",null).setPositiveButton(controller?"Keyboard":"Controller",(d,i)->show(a,!controller))
            .setNeutralButton("Reset device",(d,i)->{
                android.content.SharedPreferences.Editor edit=a.options.prefs.edit();
                for(int n=0;n<values.length;n++)edit.remove(key(controller,n));
                edit.apply();show(a,controller);
            }).show();
    }
    static void capture(SettingsActivity a,boolean pad,int index,HardwareBindings map){
        Dialog dialog=new Dialog(a){
            boolean done;
            void assign(int code){
                if(done)return;
                done=true;
                int from=map.find(pad,code);
                android.content.SharedPreferences.Editor e=a.options.prefs.edit();
                if(from>=0)e.putInt(key(pad,from),(pad?map.pad:map.keys)[index]);
                e.putInt(key(pad,index),code).apply();
                dismiss();HardwareBindings.show(a,pad);
            }
            @Override public boolean dispatchKeyEvent(KeyEvent event){
                int c=event.getKeyCode();
                if(c==KEYCODE_BACK)return super.dispatchKeyEvent(event);
                if(event.getAction()==ACTION_DOWN&&event.getRepeatCount()==0&&controller(event)==pad){
                    if(pad){
                        for(int key:PAD)if(c==key)assign(c);
                    }else if(c>0 && c!=KEYCODE_VOLUME_DOWN && c!=KEYCODE_VOLUME_UP)assign(c);
                }
                return true;
            }
            boolean motion(MotionEvent e){
                if(!pad&&e.isFromSource(InputDevice.SOURCE_MOUSE)&&e.getButtonState()!=0)
                    assign(MOUSE+Integer.lowestOneBit(e.getButtonState()));
                if(pad&&e.isFromSource(InputDevice.SOURCE_JOYSTICK)){
                    float x=e.getAxisValue(MotionEvent.AXIS_HAT_X),y=e.getAxisValue(MotionEvent.AXIS_HAT_Y);
                    if(Math.abs(x)>.5f)assign(x>0?PAD[4]:PAD[5]);
                    else if(Math.abs(y)>.5f)assign(y>0?PAD[7]:PAD[6]);
                    else if(Math.max(e.getAxisValue(MotionEvent.AXIS_LTRIGGER),e.getAxisValue(MotionEvent.AXIS_BRAKE))>.5f)assign(PAD[12]);
                    else if(Math.max(e.getAxisValue(MotionEvent.AXIS_RTRIGGER),e.getAxisValue(MotionEvent.AXIS_GAS))>.5f)assign(PAD[13]);
                }
                return done;
            }
            @Override public boolean dispatchGenericMotionEvent(MotionEvent e){return motion(e)||super.dispatchGenericMotionEvent(e);}
            @Override public boolean dispatchTouchEvent(MotionEvent e){return motion(e)||super.dispatchTouchEvent(e);}
        };
        dialog.setOnCancelListener(d->show(a,pad));
        dialog.setTitle(LABEL[index]);
        TextView tip=new TextView(a);tip.setGravity(Gravity.CENTER);tip.setPadding(44,42,44,42);
        tip.setText((pad?"Press a controller button or trigger":"Press a key or mouse button")+
            "\nAssigned inputs swap actions. Back cancels.");
        dialog.setContentView(tip);dialog.show();
    }
}
