// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "mist_terrain.hpp"
#include <unordered_set>
#include <deque>
namespace saria::port {
// One resolution, populated only for classified terrain. Preserve the tile
// and its address for the life of the scene, independent of draw culling.
struct MistWorld {
    static constexpr int width=2048,height=4096,side=64,pad=4,inner=56;
    static constexpr int capacity=30*64,batch=128,tableBytes=128*128*4,tileBytes=side*side*4;
    static constexpr int staging=MistField::bytes+tableBytes+batch*tileBytes;
    struct Tile {
        std::array<unsigned char,tileBytes> pixels{};
        int key{},next=-1;
        bool dirty=true,published=false;
    };
    std::deque<Tile> tiles;
    std::array<U,16384> table{};
    static constexpr size_t triangleLimit=200000;
    std::unordered_set<Wide> seen;
    U scene=~0u,overflow{},resident{};
    void reset(U room){
        tiles.clear();seen.clear();table.fill(0);scene=room;overflow=resident=0;
    }
    int find(int x,int z,bool create){
        U tag=(U(x)&65535)|(U(z)<<16);
        U k=(U(x)*73856093u ^ U(z)*19349663u)&8191u;
        for(int n=0;n<32;n++,k=(k+1)&8191u){
            U& id=table[2*k+1];
            if(!id){
                if(!create)return -1;
                if(tiles.size()==capacity)break;
                table[2*k]=tag;
                tiles.emplace_back();id=U(tiles.size());
                tiles.back().key=2*k+1;
            }
            if(table[2*k]==tag)return int(id)-1;
        }
        if(create)++overflow;
        return -1;
    }
    // Unpublished entries retain a nonzero sentinel to preserve probe chains.
    template<class Copy> U stage(unsigned char* dst,Copy copy){
        auto* index=dst+MistField::bytes;
        std::memcpy(index,table.data(),tableBytes);
        U count=0;
        for(int id=0;id<int(tiles.size());++id){
            auto& tile=tiles[id];
            if(tile.dirty && count<batch){
                auto* out=index+tableBytes+count*tileBytes;
                std::memcpy(out,tile.pixels.data(),tileBytes);
                copy(128+id%30*side,id/30*side,int(out-dst));
                tile.dirty=false;++count;
                if(!tile.published){tile.published=true;++resident;}
            }
            // The low word is the texture page. The high word links
            // the next floor's table slot (one-based, zero ends the list).
            U entry=tile.published?U(id+1):~0u;
            if(tile.next>=0)entry|=U(tiles[tile.next].key/2+1)<<16;
            std::memcpy(index+4*tile.key,&entry,sizeof(entry));
        }
        return count;
    }
    // A cell can contain several grass surfaces (e.g. an overhang).
    // Only allocate extra pages for tiles with actual overlapping floors.
    // Valid page coordinates are below 3000 in magnitude, so a stride
    // of 8192 keeps all eight layer keys distinct in the packed tag.
    MistWater water{};
    void store(int i,int j,float h){
        if(water.submerged(i*6,j*6,h))return;
        U value=U(std::round(h*64)+8388608.f);
        for(int tz=int(std::floor((j-4)/56.f));tz<=int(std::floor((j+4)/56.f));tz++)
        for(int tx=int(std::floor((i-4)/56.f));tx<=int(std::floor((i+4)/56.f));tx++){
            int id=find(tx,tz,true);
            int k=4*((j-tz*56+4)*64+i-tx*56+4);
            for(int layer=0;id>=0;++layer){
                auto& tile=tiles[id];
                auto* p=tile.pixels.data()+k;
                if(!p[3]){
                    p[0]=value;p[1]=value>>8;p[2]=value>>16;p[3]=255;
                    tile.dirty=true;
                    break;
                }
                int floor=p[0]+(p[1]<<8)+(p[2]<<16);
                if(std::abs(floor-int(value))<=4*64)break;
                if(layer==7){++overflow;break;}
                if(tile.next<0)tile.next=find(tx,tz+8192*(layer+1),true);
                // Mark only columns that actually have another floor.
                if(tile.next>=0 && p[3]!=254){p[3]=254;tile.dirty=true;}
                id=tile.next;
            }
        }
    }
    U cover(int x,int z){
        int tx=int(std::floor(x/float(inner))),tz=int(std::floor(z/float(inner)));
        int id=find(tx,tz,false);
        return id>=0 && tiles[id].pixels[4*((z-tz*inner+pad)*side+x-tx*inner+pad)+3]?255u:0u;
    }
};
struct WorldTerrain {
    MistWorld& cache;
    const float (&view)[3][4];
    U material{};
    // Grid units. Stage a full extra tile ahead of the visible volume.
    // Keep existing tiles when moving, and never cache a skipped triangle.
    float focusX{},focusZ{},radius{};
    void focus(const GroundMist& feet,float range){
        focusX=feet.x/6.f;focusZ=feet.z/6.f;
        radius=range/6.f+MistWorld::inner;
    }
    template<class Matrix> auto world(const Matrix& model)const{
        std::array<std::array<float,4>,3> out{};
        for(int r=0;r<3;r++)for(int c=0;c<4;c++){
            double v=c==3?view[r][3]:0.;
            for(int k=0;k<3;k++)v+=view[r][k]*model[k][c];
            out[r][c]=float(v);
        }
        return out;
    }
    // Grass can land on sub-cell islands of an otherwise bare material.
    // Supplement the persistent terrain once per new placement, without
    // replacing its sampled floor with the buried base of each blade.
    template<class Patch,class Matrix>
    void includeRoots(Patch& patch,const Matrix& transform,bool shore){
        if(!patch.ready || (patch.fogPlacement==patch.placement && patch.fogScene==cache.scene))return;
        patch.fogPlacement=patch.placement;
        patch.fogScene=cache.scene;
        for(auto* group:{&patch.ribbons,&patch.distant,&patch.cards}){
            for(const auto& root:*group){
                // Clipped cards may be centred outside the triangle.
                if(root.width<0 && root.shade<0)continue;
                const auto& b=root.base;
                auto axis=[&](int k){const auto& r=transform[k];
                    return r[0]*b[0]+r[1]*b[1]+r[2]*b[2]+r[3];};
                float x=axis(0),z=axis(2);
                if(!(std::abs(x)<1e6f && std::abs(z)<1e6f))continue;
                int i=int(std::round(x/6)),j=int(std::round(z/6));
                float h=axis(1)+.08f;
                if(std::abs(h)<100000.f && (!shore || h>0))cache.store(i,j,h);
            }
        }
    }
    template<class Triangle,class Matrix,class Mask>
    void add(Triangle tri,const Matrix& transform,const Mask& mask,bool shore){
        Wide key=1469598103934665603ull^material;
        auto hash=[&](U a){key=(key^a)*1099511628211ull;};
        hash(shore);
        for(auto& v:tri){
            auto axis=[&](int i){auto& r=transform[i];
                return std::round((r[0]*v.x+r[1]*v.y+r[2]*v.z+r[3])*16.f)/16.f;};
            float x=axis(0),y=axis(1),z=axis(2);
            if(!(std::abs(x)<1e6f && std::abs(z)<1e6f && std::abs(y)<100000.f &&
                 std::isfinite(v.u) && std::isfinite(v.v)))return;
            hash(U(int(x*16)));hash(U(int(y*16)));hash(U(int(z*16)));
            hash(std::bit_cast<U>(v.u));hash(std::bit_cast<U>(v.v));
            v.x=x/6;v.y=y;v.z=z/6;
        }
        const auto& [a,b,c]=tri;
        if(radius>0){
            const float dx=std::max({0.f,std::min({a.x,b.x,c.x})-focusX,
                                     focusX-std::max({a.x,b.x,c.x})});
            const float dz=std::max({0.f,std::min({a.z,b.z,c.z})-focusZ,
                                     focusZ-std::max({a.z,b.z,c.z})});
            if(dx*dx+dz*dz>radius*radius)return;
        }
        // The cap limits allocations, not lookups. Otherwise reaching it
        // makes every previously cached triangle rasterize again each tick.
        if(cache.seen.size()<MistWorld::triangleLimit){
            if(!cache.seen.insert(key).second)return;
        }else if(cache.seen.contains(key))return;
        float bx=b.x-a.x,bz=b.z-a.z,cx=c.x-a.x,cz=c.z-a.z,det=bx*cz-cx*bz;
        float dx=cz*(b.y-a.y)-bz*(c.y-a.y),dz=bx*(c.y-a.y)-cx*(b.y-a.y);
        if(std::abs(det)<.00028f || dx*dx+dz*dz>.81f*36*det*det)return;
        int x0=int(std::ceil(std::min({a.x,b.x,c.x}))),x1=int(std::floor(std::max({a.x,b.x,c.x})));
        int z0=int(std::ceil(std::min({a.z,b.z,c.z}))),z1=int(std::floor(std::max({a.z,b.z,c.z})));
        if(Wide(x1-x0+1)*(z1-z0+1)>16000000){++cache.overflow;return;}
        for(int j=z0;j<=z1;++j)for(int i=x0;i<=x1;++i){
            float u=((i-a.x)*cz-(j-a.z)*cx)/det,v=((j-a.z)*bx-(i-a.x)*bz)/det;
            if(u<-.0001f || v<-.0001f || u+v>1.0001f)continue;
            float h=a.y+u*(b.y-a.y)+v*(c.y-a.y);
            if(shore && h<=0)continue;
            // The blade mask is a placement probability. Even a faint
            // positive value is turf. Sample the cell footprint when
            // its centre misses a tuft, staying on this triangle.
            auto eligible=[&](float s,float t){
                return mask(a.u+s*(b.u-a.u)+t*(c.u-a.u),
                            a.v+s*(b.v-a.v)+t*(c.v-a.v))>0.f;
            };
            if(!eligible(u,v)){
                bool found=false;
                for(int jz=-1;jz<=1 && !found;jz++)for(int ix=-1;ix<=1;ix++){
                    if(!ix && !jz)continue;
                    float s=u+(ix*cz-jz*cx)/(3.f*det),t=v+(jz*bx-ix*bz)/(3.f*det);
                    if(s>=0 && t>=0 && s+t<=1 && eligible(s,t)){found=true;break;}
                }
                if(!found)continue;
            }
            cache.store(i,j,h);
        }
    }
};
}
