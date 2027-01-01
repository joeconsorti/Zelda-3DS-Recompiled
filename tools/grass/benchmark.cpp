// SPDX-License-Identifier: GPL-2.0-or-later
// Moving camera over 288 synthetic terrain triangles. See README.md.
#include "port/materials.hpp"
#include "port/render/meadow.hpp"
#include <chrono>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <vector>
using namespace saria;
using namespace saria::port;
using Clock=std::chrono::steady_clock;
using namespace OOT3D::GrassBlades;
int main(int argc,char**argv){
  const int n=argc>1?atoi(argv[1]):130;
  const int density=argc>2?atoi(argv[2]):100;
  if(n<1 || n>10000 || density<1 || density>100)return 1;
  Meadow::Patch patch;
  Settings s{}; s.detailed=argc<4 || atoi(argv[3])!=0;s.density=density;
  std::vector<double> gen,sort,filter,total;
  long long count=0,tri=0,vertices=0;
  unsigned long long fingerprint=0;
  auto mask=[](float u,float v){return .92f;};
  auto capture=[](std::vector<Triangle>& list){
    for(int z=-6;z<6;z++)for(int x=-6;x<6;x++){
        auto v=[&](int i,int j){return Blades::Vertex{(x+i)*640.f,0.f,(z+j)*640.f,float(i),float(j)};};
        list.push_back({v(0,0),v(0,1),v(1,1)});
        list.push_back({v(1,1),v(1,0),v(0,0)});
    }
    return true;
  };
  for (int i=1;i<=n+30;++i){
    float a=i*.028f,c=cosf(a),p=sinf(a),x=i*2.f,z=i*1.15f;
    auto m=OOT3D::Interpolation::Math::Identity();
    m[0]={.96*c,0.,-.96*p,-.96*(x*c-z*p)};
    m[1]={.4*p,1.6,.4*c,-.4*(x*p+z*c)-120.};
    m[2]={0,0,0,-1.};
    m[3]={p,0.,c,-x*p-z*c};
    patch.transform=m;
    m[3][3]+=6.;
    patch.settings=s;
    auto start=Clock::now();
    auto& cache=patch.cache;
    cache.Begin(i,0,0,0,{x,z},s);
    if(!cache.Add({1,1},FullView(m,.96f,.96f),capture,[&]{return std::optional{mask};},false))return 5;
    auto mid=Clock::now();
#ifdef GRASS_BASELINE
    auto roots=cache.Finish();
#else
    auto roots=cache.FinishDraw(262144);
#endif
    auto step=Clock::now();
    patch.filter(roots);
    long long medium=0;
#ifndef GRASS_BASELINE
    patch.selectDetail();
    medium=patch.medium;
#endif
    auto end=Clock::now();
    if(i<=30)continue;
    auto us=[](auto a,auto b){return std::chrono::duration<double,std::micro>(b-a).count();};
    gen.push_back(us(start,mid));sort.push_back(us(mid,step));filter.push_back(us(step,end));total.push_back(us(start,end));
    long long nr=patch.ribbons.size(),nd=patch.distant.size(),nc=patch.cards.size();
    count+=nr+nd+nc;
    tri+=nr*(s.detailed?34:6)-medium*18+nd+nc*2;
    vertices+=nr*(s.detailed?38:9)-medium*18+nd*3+nc*4;
    // Hash every attribute of every submitted root outside the timed section.
    // The sum is independent of submission order within a draw.
    unsigned groupId=0;
    for(auto* group:{&patch.ribbons,&patch.distant,&patch.cards}){
      ++groupId;
      for(const auto& r:*group){
        unsigned long long hash=groupId;
        for(auto word:std::bit_cast<std::array<uint32_t,8>>(r))
          hash=(hash^word)*1099511628211ull;
        fingerprint+=hash;
      }
    }
  }
  auto print=[&](auto& times){std::sort(times.begin(),times.end());printf(" %.1f/%.1f",times[n/2],times[n*95/100]);};
  printf("%s density %d roots %lld tri %lld vs %lld hash %llx; gen sort filter total us median/p95",s.detailed?"Detailed":"BOTW",density,count/n,tri/n,vertices/n,fingerprint);print(gen);print(sort);print(filter);print(total);puts("");
}
