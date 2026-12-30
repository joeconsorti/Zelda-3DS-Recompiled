// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.termina;

import static org.saria.termina.TerminaMap.*;

public final class TerminaMapTest {
    private static void check(boolean ok){if(!ok)throw new AssertionError();}
    static void routing(TerminaMap m,int[] d){
        // From every statue, every other unlocked statue must be reachable
        // without a touch screen. Closed and unowned sites never receive focus.
        int[] paths=new int[10];
        for(int mask=0;mask<=1023;mask++){
            d[MODE]=0;m.update(d);
            d[MODE]=FLY;d[OWLS]=mask;d[CURSOR]=4;m.update(d);
            check(mask==0?m.focus==-1:m.active(m.focus));
            for(int i=0;i<places.length;i++){
                check(m.visible(i)==(i<10 && (mask&(1<<i))!=0));
                if(!m.visible(i))continue;
                check(places[i].id==i);
                check(m.hit(m.px(m.x(i)),m.py(m.y(i)),32)==i);
                paths[i]=1<<i;
                for(int k=0;k<4;k++){
                    m.focus=i;
                    m.move(k==0?1:k==1?-1:0,k==2?1:k==3?-1:0);
                    check(m.active(m.focus));
                    paths[i]|=1<<m.focus;
                }
            }
            for(int j=0;j<10;j++)if(m.active(j))
                for(int i=0;i<10;i++)if(m.active(i)&&(paths[i]&(1<<j))!=0)paths[i]|=paths[j];
            for(int i=0;i<10;i++)if(m.active(i))check(paths[i]==mask);
            check(!m.stamp(.2f,.3f));
        }
    }
    // Reference points read from the HD painting at 1280 x 720. The same
    // point must select the same native owl in the pause and flight views.
    static void anchors(){
        int[][] targets={{326,405},{229,515},{669,69},{677,214},{666,386},
                         {580,467},{722,535},{662,512},{1028,341},{1156,347}};
        TerminaMap m=new TerminaMap();
        int[] data=new int[COUNT];data[OWLS]=1023;data[MAPS]=63;
        for(int mode:new int[]{BROWSE,FLY}){
            data[MODE]=mode;m.update(data);
            for(int w:new int[]{540,650,818,1060}){
                m.width=w;m.height=w*2160f/3840;
                for(int i=0;i<targets.length;i++){
                    float u=targets[i][0]/1280f,v=targets[i][1]/720f;
                    for(int z=1;z<=4;z++){
                        m.zoom=z;m.cx=u;m.cy=v;m.bound();
                        int target=m.hit(m.px(u),m.py(v),3);
                        check(target==i && places[target].id==i);
                    }
                }
            }
        }
    }
    public static void main(String[] args){
        for(int i=0;i<4320;i++){
            float t=cyclePosition(1+i/1440,(360+i)%1440);
            check(Math.abs(t*4320-i)<.001f);
        }
        anchors();
        TerminaMap m=new TerminaMap();int[] d=new int[COUNT];
        m.width=818;m.height=m.width*9/16;routing(m,d);
        d[MODE]=QUESTION;d[CURSOR]=7;m.update(d);check(m.focus==7);
        d[MODE]=FLY;m.update(d);check(m.focus==7);
        d[MODE]=BROWSE;d[SCENE]=0x45;d[MAPS]=63;m.update(d);
        check(m.focus==7 && m.current()==7 && places[7].name.equals("Southern Swamp"));
        m.magnify(2,.35f*m.width,.6f*m.height);
        check(Math.abs(m.u(.35f*m.width)-.35f)<.0001f && Math.abs(m.v(.6f*m.height)-.6f)<.0001f);
        m.magnify(99,0,0);m.pan(10000,-10000);
        check(m.zoom==4 && m.cx==.875f && m.cy==.125f);
        for(int i=0;i<places.length;i++){
            m.focus=i;m.reveal();
            float x=m.px(m.x(i)),y=m.py(m.y(i));
            check(x>=0 && x<=m.width && y>=0 && y<=m.height && m.hit(x,y,30)==i);
        }
        check(m.stamp(.51f,.42f) && m.stamps==1);
        m.cycleFilter();check(!m.visible(places.length));
        m.cycleFilter();check(m.focus==places.length);
        check(m.stamp(.51f,.42f) && m.stamps==0 && m.focus==-1);
        d[MODE]=0;m.update(d);
        d[MODE]=BROWSE;d[MAPS]=0;d[OWLS]=0;m.update(d);check(m.focus==-1);
        System.out.println("PASS all owl unlock patterns, routes, hit tests, pins, zoom and flight focus");
    }
}
