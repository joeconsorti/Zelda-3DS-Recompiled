# SPDX-License-Identifier: GPL-2.0-or-later
"""Bring the Android procedural scene and animation into the Win32 build.

Keep the actual drawing instructions in Grove.java. The small adapter handles
its current Canvas subset. Unsupported changes fail at generation or compile time.
"""
from pathlib import Path
import re, sys

def compile_scene(root):
    src=(Path(root)/'port/android/Grove.java').read_text()
    scene=src[src.index('        portrait=h>w;'):src.index('crop.set(')]
    scene=re.sub(r'        (forest|sky)=Bitmap.*?c.scale\(k,k\);',
                 '        begin(w,h,k); Canvas c(*scene); c.scale(k,k);',scene,flags=re.S)
    # Windows crops a centered panorama into its own illustration pane.
    # Mobile places controls on top of the art and darkens the left edge.
    scene=scene[:scene.index('paint.setShader(portrait?')]
    scene=re.sub(r'cx=w\*\(portrait\?[^;]+;', 'cx=w*.5f;', scene)
    motion=src[src.index('        c.save();c.translate(cx,cy);',src.index('protected void onDraw')):src.index('        if(animate&&')]
    code='''void resize(int w,int h){
        '''+scene+'''
    }
    void animate(Canvas& c,int w,int h,float t,bool panel){
        '''+motion+'\n    }'
    code=code.replace('new int[]{0xff592854','std::array{0xff592854')
    code=code.replace('new int[]','').replace('new float[]','')
    code=re.sub(r'new (Linear|Radial)Gradient\(',r'Gradient(Gradient::\1,',code)
    code=code.replace(',Shader.TileMode.CLAMP','').replace('paint.setShader(null)','paint.reset()')
    code=code.replace('int[] depths','DWORD depths[]').replace('depths.length','std::size(depths)')
    code=code.replace('new int[]{1,-1}', '{1,-1}').replace('motes.length','motes.size()')
    code=code.replace('Random r=new Random(', 'Random r(').replace(')%1;',');drift-=std::floor(drift);')
    code=code.replace('Math.PI','3.141592653589793').replace('Math.min(88,','Math.min(88.f,')
    code=code.replace('Math.max(0,','Math.max(0.,').replace('Math.','std::').replace('Color.WHITE','0xffffffff')
    code=re.sub(r'\b(\d+)f\b',lambda m:m[0] if code[m.start()-1]=='.' else m[1]+'.f',code)
    # C++ doesn't specify argument evaluation order. Preserve the RNG order.
    code=code.replace('c.drawCircle(104+r.nextFloat()*150,-205+r.nextFloat()*49,23+r.nextFloat()*34,paint);',
        'float bx=104+r.nextFloat()*150,by=-205+r.nextFloat()*49,br=23+r.nextFloat()*34;c.drawCircle(bx,by,br,paint);')
    return code
if __name__=='__main__':
    oot,mm=map(compile_scene,sys.argv[2:])
    (Path(sys.argv[1])/'grove.inc').write_text('#ifdef TERMINA_BOOT\n'+mm+'\n#else\n'+oot+'\n#endif\n')
