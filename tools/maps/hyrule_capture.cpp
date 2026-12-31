// SPDX-License-Identifier: GPL-2.0-or-later
// Headless map-menu regression capture. Uses the production pause compositor,
// original GPU paths and a controlled discovery mask. No gameplay or saves.
#include "port/render/device.hpp"
#include "port/render/pause_skin.hpp"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <cassert>
using namespace saria;
using namespace saria::port;
extern "C" int installRenderer(const std::uint8_t*,std::size_t);
namespace fs=std::filesystem;
static std::vector<std::uint8_t> read(const char* path){
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error(path);
    return {std::istreambuf_iterator<char>(in),{}};
}
int main(int argc,char** argv){
    using namespace hyrule;
    if(argc!=4)return 2;
    auto shader=read(argv[1]),image=read(argv[2]);
    if(!installRenderer(shader.data(),shader.size()))return 3;
    if(image.size()!=Paper::width*Paper::height*4)return 4;
    const auto paper=Paper::decode([&](int start,U* dst,int n){
        std::memcpy(dst,image.data()+start*4,n*4);
        return true;
    });
    if(!paper)return 5;
    fs::path out=argv[3];
    fs::create_directories(out);
    for(unsigned w:{1280,960,1152,1680,2560}){
        auto gpu=std::make_unique<Device>();
        gpu->view=Device::View::Game;
        gpu->widescreen=true;
        gpu->expand=true;
        gpu->captureSize(w/3.f,3);
        if(!gpu->init(nullptr,UINT32_MAX,true))return 6;
        auto shot=[&](U id,float zoom,bool mirror,const std::string& name){
            Frame f;
            f.menu=true;
            f.menuId=5;
            f.pause.background=1;
            f.pause.header=2;
            f.vertices.resize(12);
            for(U i=0;i<2;++i){
                Draw d{};
                d.first=i*6;d.count=6;d.marker=i+1;
                f.draws.push_back(d);
            }
            PauseSkin skin;
            skin.paper=paper;
            skin.chart={id,4095,0,0,mirror};
            skin.chart.focus(skin.chart.landmark(id),zoom);
            bool active=false;
            if(!skin.apply(f,&active)||!active||!gpu->render(f))
                throw std::runtime_error("map capture failed");
            std::ofstream stream(out/(name+".rgba"),std::ios::binary);
            stream.write(reinterpret_cast<const char*>(gpu->pixels()),w*720*4);
            if(!stream)throw std::runtime_error("image write failed");
            std::cout<<name<<" "<<w<<"x720"<<std::endl;
        };
        if(w==1280){
            for(unsigned i=0;i<places.size();++i)shot(i,1,false,"area-"+std::to_string(i));
            shot(8,2.5f,false,"kakariko");
            shot(11,4,true,"mirror");
        }else shot(w==960?7:w==1152?2:w==1680?10:3,1,false,"width-"+std::to_string(w));
    }
}
