// SPDX-License-Identifier: GPL-2.0-or-later
#include "../port/presentation.hpp"
#ifdef TERMINA_SESSION
#include "../mm_file_fx.hpp"
#endif
#include <cassert>
#include <cstdio>
using namespace saria;
using namespace saria::port;

static Frame panel(U page,float x){
    Frame f;
#ifdef TERMINA_SESSION
    f.panelFrom=0;f.mainFinished=true;
    f.pausePage=f.dekPage=Frame::Page(page);
#else
    f.menu=true;f.menuId=page;
#endif
    Draw d{};
    d.params.flags=2;d.count=6;d.marker=13;
    f.vertices.resize(6);
    for(auto& v:f.vertices){v.position[0]=x;v.color[3]=.5f;}
    f.draws.push_back(d);
    return f;
}

int main(){
    Interpolator motion;
    for(U page=1;page<=16;++page){
        auto a=panel(page,0),b=panel(page,10);
        assert(motion.prepare(a,b));
        assert(motion.at(.25f).vertices.front().position[0]==2.5f);
        assert(!motion.prepare(a,a));
        assert(!motion.prepare(a,panel(page+1,10)));
        assert(!motion.prepare(a,panel(page,190)));
        b.vertices[1].uv[0]=.25f;
        assert(!motion.prepare(a,b));
    }
    auto left=panel(5,0),right=panel(5,0);
    for(auto* f:{&left,&right}){
        auto& d=f->draws.front();
        d.params.model[0][0]=d.params.model[1][1]=d.params.model[2][2]=1;
    }
    right.draws.front().params.model[0][3]=12;
    assert(motion.prepare(left,right));
    assert(motion.at(.5f).draws.front().params.model[0][3]==6);
    assert(right.draws.front().params.model[0][3]==12);
    Presentation disabled;
    disabled.submit(left,2);
    assert(disabled.next(1000000000,8333333,false).frame);
    disabled.submit(right,4);
    auto raw=disabled.next(1033333333,8333333,false);
    assert(raw.frame && !raw.generated && raw.frame->draws.front().params.model[0][3]==12);
    assert(!disabled.next(1041666666,8333333,false).frame);
    for(int hz:{60,90,120,144,165})for(int fps:{30,60}){
        Presentation p;
        int last=-1,outputs=0,generated=0;
        float lastX=0;int moved=0;
#ifdef TERMINA_SESSION
        FileFx fx;
#endif
        for(int i=0;i<hz*3;++i){
            int tick=i*fps/hz;
            if(tick!=last){
                auto f=panel(5,0);
#ifdef TERMINA_SESSION
                auto& d=f.draws.front();
                d.params.width=512;d.params.height=256;d.count=12;
                f.vertices.resize(12);f.vertices[0].position[1]=240;
                fx.append(f,125+tick);
                assert(f.draws.size()==2 && f.vertices.size()>12);
#else
                f.vertices.front().position[0]=tick;
#endif
                p.submit(f,2+tick*(60/fps));last=tick;
            }
            auto o=p.next(1000000000LL+i*1000000000LL/hz,1000000000LL/hz,true);
            if(i>=hz && o.frame){
                ++outputs;generated+=o.generated;
#ifdef TERMINA_SESSION
                const float x=o.frame->vertices[12].position[0];
#else
                const float x=o.frame->vertices.front().position[0];
#endif
                moved+=x!=lastX;
                lastX=x;
            }
        }
        printf("%d -> %d Hz: %d outputs, %d generated in 2s\n",fps,hz,outputs,generated);
        assert(outputs==hz*2 && moved>=outputs-2);
        if(hz>fps)assert(generated>0);
    }
}
