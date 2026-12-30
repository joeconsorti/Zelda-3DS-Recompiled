// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mist_field.hpp"
#include <array>

namespace saria::port {
// B = local ground height, A = amount of fog allowed. Unclassified ground
// stays clear. Geometry and UV sampling are shared with the blade pass.
struct MistTerrain {
    static constexpr int side=MistField::side;
    static constexpr float cell=MistField::cell;
    unsigned char* map;
    GroundMist actor;
    const float (&view)[3][4];
    float gain,range;
    int left,top;
    bool visible{};
    unsigned covered[MistField::levels]{};
    MistTerrain(unsigned char* map,GroundMist feet,const float (&view)[3][4],float gain,float range)
        :map(map),actor(feet),view(view),gain(gain*feet.density),range(range),
         left(MistField::anchor(feet.x)-side/2),top(MistField::anchor(feet.z)-side/2){
        std::memset(map+4*MistField::levels*MistField::count,128,8*MistField::count);
        for(int k=0;k<MistField::levels*MistField::count;++k){map[4*k+2]=128;map[4*k+3]=0;}
    }
    // Inward chamfer distance approximates circular erosion. The first
    // covered ring retains height but has zero opacity. This keeps all
    // bilinear taps with positive opacity on classified ground.
    void finish(){
        if(!visible)return;
        visible=false;
        feather(map,25);
        feather(map+4*MistField::count,15);
        for(int page=2;page<MistField::levels;page++)feather(map+4*page*MistField::count,13);
    }
    void feather(unsigned char* tile,int full){
        auto& cells=covered[(tile-map)/(4*MistField::count)];
        cells=0;
        std::array<unsigned char,side*side> border{};
        for(int j=1;j<side-1;j++)for(int i=1;i<side-1;i++){
            int k=j*side+i;
            if(tile[k*4+3])border[k]=std::min({64,5+border[k-1],5+border[k-side],
                                                 7+border[k-side-1],7+border[k-side+1]});
        }
        for(int j=side-2;j>0;j--)for(int i=side-2;i>0;i--){
            int k=j*side+i;
            if(!border[k])continue;
            int d=std::min({int(border[k]),5+border[k+1],5+border[k+side],
                             7+border[k+side-1],7+border[k+side+1]});
            border[k]=d;
            if(d>=full){visible=true;++cells;continue;}
            float a=std::max(0,d-7)/float(full-7);
            tile[4*k+3]=static_cast<unsigned char>(tile[4*k+3]*a*a*(3.f-2.f*a)+.5f);
            cells+=tile[4*k+3]!=0;
            visible|=tile[4*k+3]!=0;
        }
    }
    // The model matrix maps mesh coordinates to eye space. Undo that
    // camera once per draw, including the room's local translation.
    template<class Matrix> auto world(const Matrix& model)const{
        std::array<std::array<float,4>,3> out{};
        for(int r=0;r<3;r++)for(int c=0;c<4;c++){
            double v=c==3?view[r][3]:0.;
            for(int k=0;k<3;k++)v+=view[r][k]*model[k][c];
            out[r][c]=float(v);
        }
        return out;
    }
    template<class Triangle,class Matrix,class Mask>
    void add(Triangle tri,const Matrix& transform,const Mask& mask,bool shore){
        for(auto& v:tri){
            auto axis=[&](int i){auto& row=transform[i];
                return row[0]*v.x+row[1]*v.y+row[2]*v.z+row[3];};
            // Remove sub-pixel noise from the inverse camera transform at shared edges.
            auto snap=[](float x){return std::round(x*64.f)/64.f;};
            float x=snap(axis(0))/cell-left,y=snap(axis(1))-actor.y,z=snap(axis(2))/cell-top;
            if(!(std::abs(x)<1e6f && std::abs(z)<1e6f && std::abs(y)<1e6f &&
                 std::isfinite(v.u) && std::isfinite(v.v)))return;
            v.x=x;v.y=y;v.z=z;
        }
        // Transform the mesh once. All levels use the same UV
        // material test, slope limit and shoreline exclusion.
        raster(tri,mask,shore,1,map);
        for(int level=1;level<MistField::levels;level++){
            int scale=MistField::scales[level];
            int dx=MistField::shift(left+side/2,scale),dz=MistField::shift(top+side/2,scale);
            auto coarse=tri;
            for(auto& v:coarse){
                v.x=(v.x-side/2-dx)/scale+side/2;
                v.z=(v.z-side/2-dz)/scale+side/2;
            }
            raster(coarse,mask,shore,scale,map+4*level*MistField::count);
        }
    }
    template<class Triangle,class Mask>
    void raster(const Triangle& tri,const Mask& mask,bool shore,int scale,unsigned char* tile){
        const auto& [a,b,c]=tri;
        const int level=int((tile-map)/(4*MistField::count));
        const float pitch=cell*scale;
        const float radius=range*MistField::scales[4];
        const float yScale=scale==1?1.f:scale==MistField::midScale?2.f:scale==12?4.f:scale==36?8.f:scale==120?16.f:scale==480?32.f:64.f;
        int x0=std::max(0,int(std::ceil(std::min({a.x,b.x,c.x}))));
        int z0=std::max(0,int(std::ceil(std::min({a.z,b.z,c.z}))));
        int x1=std::min(side-1,int(std::floor(std::max({a.x,b.x,c.x}))));
        int z1=std::min(side-1,int(std::floor(std::max({a.z,b.z,c.z}))));
        if(x1<x0 || z1<z0)return;
        float bx=b.x-a.x,bz=b.z-a.z,cx=c.x-a.x,cz=c.z-a.z;
        float det=bx*cz-cx*bz;
        if(std::abs(det)<.00028f)return;
        float dyx=cz*(b.y-a.y)-bz*(c.y-a.y),dyz=bx*(c.y-a.y)-cx*(b.y-a.y);
        if(dyx*dyx+dyz*dyz>.81f*pitch*pitch*det*det)return;
        // The transition bands finish before the outer texels of each
        // level, even at the largest snap offset of 36 world units.
        const float limit=std::min(radius,scale==1?246.f:scale==MistField::midScale?1090.f:scale==12?3290.f:scale==36?9850.f:scale==120?33000.f:scale==480?132000.f:radius);
        const float invRadius2=1.f/(radius*radius);
        const float offsetX=(left+side/2+MistField::shift(left+side/2,scale))*cell-actor.x,offsetZ=(top+side/2+MistField::shift(top+side/2,scale))*cell-actor.z;
        for(int j=z0;j<=z1;++j)for(int i=x0;i<=x1;++i){
            float x=offsetX+(i-side/2)*pitch,z=offsetZ+(j-side/2)*pitch;
            float r2=x*x+z*z;
            if(r2>=limit*limit)continue;
            float u=((i-a.x)*cz-(j-a.z)*cx)/det;
            float v=((j-a.z)*bx-(i-a.x)*bz)/det;
            if(u<-.0001f || v<-.0001f || u+v>1.0001f)continue;
            float h=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if(std::abs(h)>120*yScale || (shore && actor.y+h<=0))continue;
            float cover=mask(a.u+u*(b.u-a.u)+v*(c.u-a.u),a.v+u*(b.v-a.v)+v*(c.v-a.v));
            if(!(cover>.025f))continue;
            auto* p=tile+4*(j*side+i);
            auto& low=MistField::fraction(map,level,j*side+i);
            float oldHeight=(int(p[2])-128+(int(low)-128)/256.f)*yScale;
            if(p[3] && std::abs(oldHeight)<std::abs(h)-.5f*yScale/256.f)continue;
            float fade=std::min(1.f,(1.f-r2*invRadius2)*2.5f);
            fade*=fade*(3.f-2.f*fade);
            int encoded=128*256+128+int(std::round(h*256.f/yScale));
            p[2]=encoded>>8;
            low=encoded&255;
            p[3]=static_cast<unsigned char>(std::min(255.f,64.f*gain*fade*std::min(1.f,cover*3.f))+.5f);
            visible|=p[3]!=0;
        }
    }
};
}
