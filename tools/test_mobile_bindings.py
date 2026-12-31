# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the production Android binding lookup against an isolated in-memory profile."""
import os
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
sdk=os.environ["ANDROID_JAR"]
for title,tree in [('termina','Termina134'),('port','sariaui-android')]:
    package='org.saria.'+title
    source=root/tree/'static-recomp/port/android/HardwareBindings.java'
    with tempfile.TemporaryDirectory() as tmp:
        sample=Path(tmp)/'ControlsTest.java'
        sample.write_text('package '+package+';\n'+'''
import java.util.*;
import android.view.KeyEvent;
class Options {
    final Map<String,Integer> data=new HashMap<>();
    android.content.SharedPreferences prefs;
    boolean swap;
    int number(String k,int v){return data.getOrDefault(k,v);}
    boolean on(String k){return k.equals("swap") && swap;}
}
class SettingsActivity extends android.app.Activity {Options options;}
public class ControlsTest {
    static String label(byte[] b,int i){
        int p=i*8,n=0;
        while(b[p+n]!=0)++n;
        return new String(b,p,n);
    }
    public static void main(String[] args){
        Options opts=new Options();
        HardwareBindings h=new HardwareBindings();
        h.load(opts);
        for(int i=0;i<h.keys.length;i++)assert h.find(false,h.keys[i])==i;
        for(int i=0;i<h.pad.length;i++)assert h.find(true,h.pad[i])==i;
        assert h.find(false,HardwareBindings.MOUSE+1)==18;
        assert h.find(false,HardwareBindings.MOUSE+2)==19;
        assert label(h.badges(true),1).equals("X");
        assert label(h.badges(true),0).equals(HardwareBindings.MOON?"RT+X":"LT");
        opts.swap=true;
        h.load(opts);
        assert h.find(true,KeyEvent.KEYCODE_BUTTON_R1)==13;
        assert h.find(true,KeyEvent.KEYCODE_BUTTON_R2)==8;
        opts.data.put(HardwareBindings.key(true,10),KeyEvent.KEYCODE_BUTTON_Y);
        opts.data.put(HardwareBindings.key(true,11),KeyEvent.KEYCODE_BUTTON_X);
        opts.data.put(HardwareBindings.key(false,10),HardwareBindings.MOUSE+8);
        h=new HardwareBindings();
        h.load(opts);
        assert h.find(false,HardwareBindings.MOUSE+8)==10;
        assert h.find(true,KeyEvent.KEYCODE_BUTTON_Y)==10;
        assert label(h.badges(true),1).equals("Y");
        assert label(h.badges(true),0).equals(HardwareBindings.MOON?"RB+Y":"LB");
        opts.data.clear();opts.swap=false;
        h.load(opts);
        assert h.find(true,KeyEvent.KEYCODE_BUTTON_Y)==11;
        assert h.find(false,HardwareBindings.MOUSE+8)<0;
        System.out.println("Bindings, trigger swap, HUD labels and reset passed for "+args[0]);
    }
}
''')
        subprocess.run([os.getenv('JAVAC','javac'),'-cp',sdk,'-d',tmp,source,sample],check=True)
        subprocess.run(['java','-ea','-cp',tmp+os.pathsep+sdk,package+'.ControlsTest',tree],check=True)
