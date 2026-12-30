// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace desktop {
// Android's filtered Bitmap samples source texels at destination pixel
// centres. GDI+ rounds a fractional source rectangle differently per driver.
// Cache only the visible crop. Marker and clock updates reuse its pixels.
struct MapPixels {
    struct Tap { int first,second; unsigned weight; };
    static Tap tap(double coord,int extent){
        double pos=std::clamp(coord-.5,0.,double(extent-1));
        int first=int(pos);
        return {first,std::min(first+1,extent-1),unsigned((pos-first)*256+.5)};
    }
    static unsigned blend(unsigned a,unsigned b,unsigned w){
        unsigned rb=((a&0xff00ff)*(256-w)+(b&0xff00ff)*w+0x800080)>>8;
        unsigned g=((a&0xff00)*(256-w)+(b&0xff00)*w+0x8000)>>8;
        return 0xff000000|(rb&0xff00ff)|(g&0xff00);
    }
    std::vector<unsigned> pixels;
    std::vector<Tap> horizontal;
    float key[7]{};
    bool paint(Graphics& g,Bitmap& art,RectF r,float scale,float ox,float oy,float cx,float cy,float zoom){
        int left=int(std::round(ox+r.X*scale)),top=int(std::round(oy+r.Y*scale));
        int w=int(std::round(ox+r.GetRight()*scale))-left,h=int(std::round(oy+r.GetBottom()*scale))-top;
        if(w<=0||h<=0)return false;
        float next[]={ox+r.X*scale,oy+r.Y*scale,r.Width*scale,r.Height*scale,cx,cy,zoom};
        if(pixels.size()!=size_t(w)*h||horizontal.size()!=size_t(w)||
           !std::equal(std::begin(key),std::end(key),next)){
            key[2]=0; // Retry after a failed LockBits, even if the viewport returns to its old size.
            pixels.resize(size_t(w)*h);horizontal.resize(w);
            int iw=art.GetWidth(),ih=art.GetHeight();
            Rect all(0,0,iw,ih);
            BitmapData data{};
            if(art.LockBits(&all,ImageLockModeRead,PixelFormat32bppARGB,&data)!=Ok)return false;
            for(int x=0;x<w;x++)
                horizontal[x]=tap(iw*(cx+((left+x+.5-next[0])/next[2]-.5)/zoom),iw);
            for(int y=0;y<h;y++){
                auto v=tap(ih*(cy+((top+y+.5-next[1])/next[3]-.5)/zoom),ih);
                auto row=[&](int n){return reinterpret_cast<unsigned*>(static_cast<BYTE*>(data.Scan0)+n*data.Stride);};
                auto a=row(v.first),b=row(v.second);
                unsigned* out=pixels.data()+size_t(w)*y;
                for(auto u:horizontal)
                    *out++=blend(blend(a[u.first],a[u.second],u.weight),
                                 blend(b[u.first],b[u.second],u.weight),v.weight);
            }
            art.UnlockBits(&data);
            std::copy(std::begin(next),std::end(next),key);
        }
        auto saved=g.Save();g.ResetTransform();
        g.SetInterpolationMode(InterpolationModeNearestNeighbor);
        Bitmap bitmap(w,h,4*w,PixelFormat32bppPARGB,reinterpret_cast<BYTE*>(pixels.data()));
        auto status=g.DrawImage(&bitmap,left,top,w,h);
        g.Restore(saved);
        return status==Ok;
    }
};
}
