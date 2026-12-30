// SPDX-License-Identifier: GPL-2.0-or-later
#include "../render/window_copy.hpp"
#include <cassert>
#include <vector>
using saria::port::WindowCopy;
int main(){
    std::vector<uint32_t> pixels(400*480);
    for(int i=0;i<400*240;++i)pixels[i]=1;
    for(int y=240;y<480;++y)for(int x=40;x<360;++x)pixels[y*400+x]=2;
    auto* src=reinterpret_cast<const unsigned char*>(pixels.data());
    for(auto layout:{WindowCopy(1080,2340),WindowCopy(2340,1080),WindowCopy(2208,1840),
                     WindowCopy(1840,2208),WindowCopy(1440,1440),WindowCopy(1920,500)}){
        auto w=layout.width,h=layout.height,stride=w+11;
        std::vector<uint32_t> out(h*stride,3);
        assert(!layout.copy(out.data(),w,h,w-1,src));
        assert(!layout.copy(out.data(),w-1,h,stride,src));
        assert(layout.copy(out.data(),w,h,stride,src));
        assert(std::count(out.begin(),out.end(),1u)==400*240);
        assert(std::count(out.begin(),out.end(),2u)==320*240);
        assert(std::count(out.begin(),out.end(),3u)==11*h);
        const int left=(w-(layout.wide?720:400))/2,top=(h-(layout.wide?240:480))/2;
        assert(out[top*stride+left]==1);
        assert(out[(top+(layout.wide?0:240))*stride+left+(layout.wide?400:40)]==2);
    }
    for(int width:{1080,2340,1248,1972,1848,2448})for(bool lower:{false,true}){
        WindowCopy layout(width,1800,true,lower);
        int w=layout.width,h=layout.height,stride=w+7;
        std::vector<uint32_t> out(h*stride,3);
        assert(layout.copy(out.data(),w,h,stride,src));
        assert(std::count(out.begin(),out.end(),1u)==(lower?0:400*240));
        assert(std::count(out.begin(),out.end(),2u)==(lower?320*240:0));
        assert(std::count(out.begin(),out.end(),3u)==7*h);
        assert(out[h/2*stride+w/2]==(lower?2u:1u));
    }
    assert(!WindowCopy(0,0).width);
    for(int width:{820,1080,1440,1920,2400})for(int height:{720,1080,1280,2400}){
        saria::port::GameReadback target(width,height);
        int w=target.width,h=target.height;
        assert(w>0 && h>0 && w*h<=262144);
        assert(std::abs(double(w)/h-double(width)/height)<.015);
        std::vector<uint32_t> source(w*h,42),out((w+7)*h,1);
        assert(!target.copy(out.data(),w,h,w-1,(unsigned char*)source.data()));
        assert(target.copy(out.data(),w,h,w+7,(unsigned char*)source.data()));
        assert(std::count(out.begin(),out.end(),42u)==w*h);
        assert(std::count(out.begin(),out.end(),1u)==7*h);
    }
}
