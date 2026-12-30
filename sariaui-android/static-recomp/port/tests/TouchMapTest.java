// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

import static org.saria.port.TouchMap.*;

public final class TouchMapTest {
    static void close(float actual,float expected){
        if(Math.abs(actual-expected)>.001f)throw new AssertionError(actual+" != "+expected);
    }
    static void check(int w,int h,boolean inner,int scale,int spacing){
        TouchMap m=new TouchMap(w,h,inner,scale,spacing);
        assert m.profile.equals((inner?"inner":"cover")+(h>=w?"-portrait":"-landscape"));
        for(int i=0;i<=PAD;i++)assert m.hit(m.x[i],m.y[i],true)==i;
        assert m.hit(m.x[PAD],m.y[PAD],false)!=PAD;
        if(h>=w)assert m.x[ZL]+m.size[ZL]/2 < m.x[ZR]-m.size[ZR]/2;
        assert m.x[L]>m.x[ZL] && m.x[R]<m.x[ZR];
        assert m.y[L]<m.y[ZL] && m.y[R]<m.y[ZR];
        int[] shoulders={L,ZL,R,ZR};
        for(int key:shoulders){
            m.reset();
            int partner=key<ZL?key+2:key-2,group=GROUP[m.hit(m.x[key],m.y[key],true)];
            assert GROUP[partner]==group;
            float sx=m.nx[group],sy=m.ny[group];
            float[] x=m.x.clone(),y=m.y.clone();
            for(int step:new int[]{1,-1,12,-12}){
                m.drag(group,sx,sy,w*step*.23f,h*step*.21f);
                close(m.x[partner]-m.x[key],x[partner]-x[key]);
                close(m.y[partner]-m.y[key],y[partner]-y[key]);
                for(int i=0;i<=PAD;i++)if(i!=key&&i!=partner){
                    close(m.x[i],x[i]);close(m.y[i],y[i]);
                }
                for(int i:shoulders){
                    assert Math.min(m.x[i],w-m.x[i])>=m.size[i]*.5f;
                    assert Math.min(m.y[i],h-m.y[i])>=m.size[i]*.25f;
                }
                TouchMap restored=new TouchMap(w,h,inner,scale,spacing);
                restored.set(group,m.nx[group],m.ny[group]);
                for(int i:shoulders){close(restored.x[i],m.x[i]);close(restored.y[i],m.y[i]);}
            }
        }
    }
    public static void main(String[] args){
        TouchMap layout=new TouchMap(1280,1016,true,defaultSize(false),defaultGap(false));
        int[][] reference={{L,205,459},{ZL,130,524},{R,1135,447},{ZR,1193,514},
                           {PAD,279,562},{X,1077,531},{B,1077,663},{START,1033,475},{SELECT,971,540}};
        for(int[] point:reference){
            int key=point[0];
            assert Math.abs(layout.x[key]-point[1])<4 && Math.abs(layout.y[key]-point[2])<4:key;
            assert layout.hit(point[1],point[2],true)==key;
        }
        FaceDragCamera face=new FaceDragCamera();
        face.down(31,10,20);face.down(2,40,20);
        assert !face.move(31,14,20,4,56);
        assert face.move(31,42,20,4,56);
        close(face.x,.5f);close(face.y,0);
        assert !face.move(2,40,100,4,56);
        assert face.move(31,10,20,4,56);
        close(face.x,0);close(face.y,0);
        face.up(31);
        assert face.move(2,40,-80,4,56);
        close(face.y,-1);
        face.cancel();
        assert !face.move(2,40,-80,4,56);
        int cases=0;
        for(int[] panel:new int[][]{{1248,1972,0},{1848,2448,1},{1080,2400,0},{1800,1800,1}})
            for(int flip=0;flip<2;flip++)
                for(int scale:new int[]{50,70,100,155})
                    for(int spacing:new int[]{25,104,150}){
                        check(panel[flip],panel[1-flip],panel[2]==1,scale,spacing);cases++;
                    }
        System.out.println(cases+" layout cases passed");
    }
}
