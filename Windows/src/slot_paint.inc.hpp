// SPDX-License-Identifier: GPL-2.0-or-later
    void paintSlot(Graphics& g,const SlotData& data,int code,int opacity,float x,float y,float size){
        if(!code||!opacity||data.pixels.empty())return;
        int ammo=code==2047?-1:code-145;
        if(ammo>=int(data.count)*128)return;
        int id=code==2047?144:ammo<0?code-1:data.counted[ammo/128];
        if(id<0||id>144)return;
        int ox=id%12*42,oy=id==144?512:id/12*42,side=id==144?48:42;
        int l=side,t=side,r=0,b=0;
        for(int j=0;j<side;j++)for(int i=0;i<side;i++)
            if((data.pixels[(oy+j)*512+ox+i]>>24)>16){
                l=std::min(l,i);r=std::max(r,i+1);t=std::min(t,j);b=std::max(b,j+1);
            }
        if(r<=l||b<=t)return;
        l=std::max(0,l-1);r=std::min(side,r+1);t=std::max(0,t-1);b=std::min(side,b+1);
        float k=.76f*size/std::max(r-l,b-t),w=(r-l)*k,h=(b-t)*k;
        Bitmap atlas(512,560,2048,PixelFormat32bppARGB,(BYTE*)data.pixels.data());
        ColorMatrix alpha{};for(int i=0;i<5;i++)alpha.m[i][i]=1;
        alpha.m[3][3]=opacity/15.f;
        ImageAttributes attr;attr.SetColorMatrix(&alpha);
        g.DrawImage(&atlas,RectF(x-w/2,y-h/2,w,h),float(ox+l),float(oy+t),float(r-l),float(b-t),UnitPixel,&attr);
        if(ammo<0)return;
        int count=ammo%128;
        float unit=size/34,width=(count>=100?20:count>=10?14.8f:9.4f)*unit;
        float cx=x+size*.39f-width/2,cy=y+size*.25f,advance=0;
        auto value=std::to_string(count);
        for(char ch:value)advance+=data.advance[ch-'0'];
        if(advance<=0)return;
        k=std::min(10.4f*unit/64,(width-2*unit)/advance);
        for(int shadow=1;shadow>=0;shadow--){
            float start=cx-advance*k/2,top=cy-32*k+shadow*.65f*unit;
            Color ink(shadow?0xff090c09:count?0xfffff9e9:0xffb0b8b6);
            alpha.m[4][0]=ink.GetR()/255.f;alpha.m[4][1]=ink.GetG()/255.f;alpha.m[4][2]=ink.GetB()/255.f;
            attr.SetColorMatrix(&alpha);
            for(char ch:value){
                int n=ch-'0';
                Bitmap glyph(64,64,256,PixelFormat32bppARGB,(BYTE*)data.digits[n]);
                g.DrawImage(&glyph,RectF(start-data.left[n]*k,top,64*k,64*k),0.f,0.f,64.f,64.f,UnitPixel,&attr);
                start+=data.advance[n]*k;
            }
        }
    }
