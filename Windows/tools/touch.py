# SPDX-License-Identifier: GPL-2.0-or-later
"""Carry the phone's group constraints, preset coordinates and hit tests into Win32."""
import re

def translate(root):
    src=(root/'port/android/TouchMap.java').read_text()
    part=src[src.index('    TouchMap(int w'):src.index('\n    }',src.index('    void drag('))+7]
    part+=src[src.index('    int hit(float px'):]
    part=re.sub(r'        profile=.*?;','',part)
    part=part.replace('private void','void').replace('boolean','bool').replace('Float.MAX_VALUE','1e30f')
    part=part.replace('GROUP.length','12').replace('Math.abs','std::abs').replace('Math.max','std::max<float>').replace('Math.min','std::min<float>')
    part=re.sub(r'\b(\d+)f\b',lambda x: x[0] if part[x.start()-1]=='.' else x[1]+'.f',part)
    assert 'void drag(' in part and 'int hit(' in part
    return """struct TouchMap {
    enum { A,B,X,Y,L,R,ZL,ZR,START,SELECT,STICK,PAD,SCREEN };
    static constexpr int GROUP[]={0,0,0,0,1,2,1,2,3,4,5,6};
    float x[12],y[12],size[12],nx[7],ny[7],gw[7],gh[7];
    bool portrait;
    int width,height;
    float inset,step,shoulderStep;
"""+part.rstrip()+';\n'

def screen(root):
    text=(root/'port/android/ScreenMap.java').read_text().split('final class ScreenMap {',1)[1].strip()
    text=text[text.index('    static int menu(int width,int height,boolean expand,float x,float y,boolean save)'):]
    text=text.replace('boolean','bool').replace('final float','const float').replace('Math.abs','std::abs')
    text=text.replace('Math.min','std::min<float>').replace('Math.max','std::max<float>')
    text=re.sub(r'(?<![.\d])(\d+)f\b',r'\1.f',text)
    return 'struct ScreenMap {\n'+text+';\n'

def termina(root):
    # DekUI's constants and the activity's reverse transforms must agree.
    folder=root/'port/android'
    constants=(folder/'DekLayout.java').read_text().split('class DekLayout {')[1].split('}')[0]
    text=constants+(folder/'ScreenMap.java').read_text().split('final class ScreenMap {',1)[1]
    text=text.replace('boolean','bool').replace('private static','static').replace('static final','static constexpr')
    text=text.replace('Math.abs','std::abs').replace('TouchMap.', 'TouchMap::')
    text=text.replace('Math.round','jround').replace('Math.min','jmin').replace('Math.max','jmax')
    text=text.replace('int[] RESET_KEYS=', 'int RESET_KEYS[]=').replace('int[] SLOT_X=', 'int SLOT_X[]=').replace('SLOT_Y=', 'SLOT_Y[]=')
    text=text.replace('float span=span(', 'float span=TerminaScreen::span(').replace('RESET_KEYS.length','4')
    text=re.sub(r'(?<![.\d])(\d+)f\b',r'\1.f',text)
    return '''struct TerminaScreen {
    static int jround(float v){return int(std::floor(v+.5f));}
    static float jmin(float a,float b){return std::min(a,b);}
    static float jmax(float a,float b){return std::max(a,b);}
'''+text.rstrip()+';\n'
