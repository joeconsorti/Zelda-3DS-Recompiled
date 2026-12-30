// SPDX-License-Identifier: GPL-2.0-or-later
package org.saria.port;

/** Touch transform mirrors the viewport selection in Device::render. */
final class ScreenMap {
    static int game(int width,int height,float x,float y){
        if(width<=0||height<=0)return -1;
        float scale=Math.min(width/400f,height/240f);
        float u=(x-width*.5f)/scale+200,v=(y-height*.5f)/scale+120;
        return u>=0&&v>=0&&u<400&&v<240?(int)u|((int)v<<16):-1;
    }
    // The SariaUI+ presentation is authored on a centered 16:9 canvas.
    // Invert the exact uniform fit used by the native game renderer.
    static int menu(int width,int height,boolean expand,float x,float y){
        return menu(width,height,expand,x,y,false);
    }
    static int menu(int width,int height,boolean expand,float x,float y,boolean save){
        // Save choices fit even at 4:3, so they retain full height. Reject
        // the margins before converting to the guest's centered coordinates.
        if(width<=0||height<=0)return -1;
        float span=expand?Math.max(320f,Math.min(240f*32/9,240f*width/height)):240f*16/9;
        float unit=Math.min(width/span,height/240f);
        if(x<(width-span*unit)*.5f || x>=(width+span*unit)*.5f)return -1;
        float scale=unit*(save?1:Math.min(1f,span/(240f*16/9)));
        float u=(x-width*.5f)/scale+120f*16/9,v=(y-height*.5f)/scale+120;
        return u>=0&&v>=0&&u<240f*16/9&&v<240?(int)u|((int)v<<16):-1;
    }
    // SariaUI receives original 16:9 coordinates. Inventory lives on the
    // left edge, map geometry stays centered and navigation hugs the edges.
    static int pause(int width,int height,boolean inventory,float x,float y){
        return pause(width,height,true,inventory,x,y);
    }
    static int pause(int screen,int height,boolean expand,boolean inventory,float x,float y){
        float width=screen;
        if(width<=0||height<=0)return -1;
        final float design=240f*16/9;
        float span=expand?Math.max(320f,Math.min(240f*32/9,240f*screen/height)):design;
        float unit=Math.min(screen/span,height/240f);
        width=unit*span;
        x-=(screen-width)*.5f;
        if(x<0||x>=width||Math.abs(y-height*.5f)>=120*unit)return -1;
        float rail=inventory?152:0;
        float scale=Math.min(unit,(width-rail*unit)/(design-rail));
        float side=Math.max(0,(width-design*scale)/2);
        float u=x/scale,v=(y-height*.5f)/scale+120;
        // The three pause tabs stay on the left edge, including both maps.
        if(y<height*.5f-92*unit && x>=width-108*unit){
            // The shoulder hints stay attached to the top-right corner.
            u=design+(x-width)/unit;
            v=(y-height*.5f)/unit+120;
        }else if(x<152*unit && (inventory || y>=height*.5f+94*unit)){
            u=x/unit;
            v=(y-height*.5f)/unit+120;
        }else if(y>=height*.5f+120*unit-16*scale){
            v=240+(y-height*.5f-120*unit)/scale;
            u-=(inventory?side+rail*.5f*(unit-scale):2*side)/scale;
        }else if(inventory){
            if(x<width-56*scale)return -1;
            u-=2*side/scale;
        }else if(x>=44*scale){
            u-=side/scale;
            if(u<44)return -1;
        }
        return u>=0&&v>=0&&u<design&&v<240?(int)u|((int)v<<16):-1;
    }
    // The custom world chart and its zoom controls are drawn in a
    // centred 240-high viewport. Keep the tabs and shoulders edge-pinned.
    static int chart(int screen,int height,boolean expand,float x,float y){
        if(screen<=0||height<=0)return -1;
        final float design=240f*16/9;
        float span=expand?Math.max(320f,Math.min(240f*32/9,240f*screen/height)):design;
        float unit=Math.min(screen/span,height/240f);
        float v=(y-height*.5f)/unit+120;
        if(v<29||v>=214)return pause(screen,height,expand,false,x,y);
        float u=(x-screen*.5f)/unit+design*.5f;
        return Math.abs(x-screen*.5f)<span*unit*.5f && u>=0 && u<design?(int)u|((int)v<<16):-1;
    }
    static int lower(int width,int height,boolean dual,boolean touch,float x,float y){
        if(width<=0||height<=0||(!dual&&!touch))return -1;
        boolean wide=width>height;
        float w=dual?(wide?720:400):320,h=dual&&!wide?480:240;
        float scale=Math.min(width/w,height/h);
        float u=(x-(width-scale*w)/2)/scale-(dual?(wide?400:40):0);
        float v=(y-(height-scale*h)/2)/scale-(dual&&!wide?240:0);
        if(u<0||v<0||u>=320||v>=240)return -1;
        return (int)u|((int)v<<16);
    }
}
