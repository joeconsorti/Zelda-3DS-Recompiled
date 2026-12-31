// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the shared name applet without a game or a save directory.
#include "oot3d/name_host.h"
#include <cassert>
#include <fstream>
#include <iterator>
int main(int argc,char** argv){
    assert(argc==2);
    std::ifstream in(argv[1],std::ios::binary);
    std::vector<unsigned char> font{std::istreambuf_iterator<char>(in),{}};
    assert(!font.empty());
    saria::naming::Grid grid;
    grid.init(font.data(),font.size());
    assert(grid.ready && !grid.event(8));
    auto& view=grid.keyboard.view;
    for(auto [w,h]:{std::pair{854,480},std::pair{720,1280},std::pair{2560,720}}){
        grid.resize(w,h);
        for(int page=0;page<2;page++){
            grid.draw();
            for(unsigned i=0;i<view.Count();i++){
                auto k=view.At(i);
                assert(grid.hit(grid.px(grid.x(k)),grid.py(grid.y(k)))==int(i));
            }
            grid.event(10);
        }
    }
    grid.event(1,-1,-1);
    grid.event(3,0,0);
    assert(!view.length);
    view.focus=2;
    grid.event(6);grid.event(4,1);grid.event(6);
    assert(grid.result()=="Ab");
    grid.event(9);
    grid.event(7,0xe9);
    assert(grid.result()=="A\xc3\xa9");
    for(int i=0;i<10;i++)grid.event(7,'x');
    assert(view.length==8 && grid.event(8));
    for(int i=0;i<9;i++)grid.event(9);
    grid.event(7,' ');
    assert(!grid.event(8));
}
