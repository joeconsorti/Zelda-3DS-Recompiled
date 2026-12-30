// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../frame.hpp"
#include <algorithm>
#include <cstring>
#include <unordered_map>
namespace saria::port {
// Immutable scene images share one sampled Vulkan image. Each has a one
// texel border so a linear sample never blends an unrelated material.
// The coordinates point at the first real texel, excluding the border.
class SampledImages {
    struct Edge { U x,y; };
    struct Tile {
        U offset,width,height,wrap,origin;
        std::shared_ptr<const Atlas> snapshot;
    };
    // Frame slot numbers are transient. Give each immutable snapshot a
    // stable tag for the lifetime of this atlas, even if an allocator
    // reuses an address. Only pending copies own a strong reference.
    struct Tag {
        std::weak_ptr<const Atlas> owner;
        U id{};
        std::vector<Wide> keys;
    };
    std::unordered_map<U,std::vector<U>> freeTiles;
    static U shape(Wide key){return U(key>>32)&0x0c3fffffu;}
    void retireSnapshots(){
        // plan() runs behind the prior frame fence. A dead owner cannot
        // supply future draws. Reuse the complete tile, including borders,
        // only for the same dimensions and number of levels.
        std::erase_if(snapshots,[&](const auto& item){
            if(!item.second.owner.expired())return false;
            for(Wide key:item.second.keys){
                auto found=locations.find(key);
                if(found==locations.end())continue;
                freeTiles[shape(key)].push_back(found->second);
                locations.erase(found);
            }
            return true;
        });
    }
    std::unordered_map<const Atlas*,Tag> snapshots;
    std::vector<U> frameTags;
    U nextTag{};
    std::unordered_map<Wide,U> locations;
    std::vector<Edge> skyline;
    std::vector<Tile> pending;
    U bytes{},rowLimit=extent;
public:
    struct View {
        U image,width,height,sampling,levels=1;
        bool snapshot()const{return !(image&preparedTexture) && (image&atlasTexture);}
        bool eligible()const{return snapshot() || ((image&preparedTexture) && (sampling&linearFilter));}
        U rows()const{
            U total=0;
            for(U i=0;i<std::min(levels,3u);++i)total+=(height>>i)+2;
            return total;
        }
        Wide key()const{
            return image | (Wide(width)<<32) | (Wide(height)<<43) |
                   (Wide((sampling>>8)&15)<<54) | (Wide(levels)<<58);
        }
    };
    static View primary(const Draw& d){
        return {d.params.texel,d.params.width,d.params.height,d.sampling};
    }
    static View lower(const Draw& d,const Frame& frame){
        const auto* m=frame.pixels.data()+d.mipRecord-1;
        return {m[0],d.params.width>>1,d.params.height>>1,d.sampling,m[2]&255};
    }
    static View secondary(const U* layer){return {layer[0],layer[1],layer[2],layer[3]};}
    static View ui(const U* second){return {second[0],second[1],second[2],second[9]};}
    static View chain(const U* layer,const U* mip){
        // Even a nearest-filtered chain can be fetched from the atlas.
        // Eligibility does not change the actual per-level filter.
        return {mip[0],layer[1]>>1,layer[2]>>1,layer[3]|linearFilter,mip[2]&255};
    }
private:
    // Each edge stores the first free row from x up to the next edge.
    // Place a rectangle on the lowest run wide enough to contain it.
    U placeTile(U w,U h){
        if(skyline.empty())skyline.push_back({0,0});
        U best=rowLimit,first=0;
        for(U i=0;i<skyline.size();++i){
            const U end=skyline[i].x+w;
            if(end>extent)break;
            U top=skyline[i].y;
            for(U j=i+1;j<skyline.size() && skyline[j].x<end && top<best;++j)
                top=std::max(top,skyline[j].y);
            if(top>=best)continue;
            first=i;
            best=top;
            if(!top)break;
        }
        if(best+h>rowLimit)return 0;
        const U x=skyline[first].x,end=x+w;
        U last=first;
        while(last+1<skyline.size() && skyline[last+1].x<end)++last;
        const U tail=skyline[last].y;
        skyline.erase(skyline.begin()+first+1,skyline.begin()+last+1);
        if(end<extent && (first+1==skyline.size() || skyline[first+1].x!=end))
            skyline.insert(skyline.begin()+first+1,Edge{end,tail});
        skyline[first].y=best+h;
        if(first+1<skyline.size() && skyline[first+1].y==best+h)
            skyline.erase(skyline.begin()+first+1);
        if(first && skyline[first-1].y==best+h)skyline.erase(skyline.begin()+first);
        return (x+1)|((best+1)<<16);
    }
    bool add(const Frame& frame,View p){
        if(!p.eligible())return true;
        std::shared_ptr<const Atlas> snapshot;
        if(p.snapshot()){
            const U slot=p.image&~atlasTexture;
            if(slot>=frame.atlases.size() || !p.levels || p.levels>3)return false;
            snapshot=frame.atlases[slot];
            Wide words=0;
            for(U i=0;i<p.levels;++i)words+=Wide(p.width>>i)*(p.height>>i);
            if(!snapshot || snapshot->size()!=words)return false;
            U& tag=frameTags[slot];
            if(!tag){
                auto& entry=snapshots[snapshot.get()];
                if(entry.owner.expired()){
                    if(nextTag>=atlasTexture-1)return false;
                    entry={snapshot,atlasTexture|++nextTag,{}};
                }
                tag=entry.id;
            }
            p.image=tag;
        }
        if(locations.contains(p.key()))return true;
        if(!p.width || !p.height || p.width>1024 || p.height>1024 || !p.levels || p.levels>3)return false;
        // Each chain is one rectangle, with independent borders
        // around every level. The shader computes the same vertical offsets.
        const U w=p.width+2;
        const U h=p.rows();
        U origin{};
        if(snapshot){
            snapshots.at(snapshot.get()).keys.push_back(p.key());
            auto& unused=freeTiles[shape(p.key())];
            if(!unused.empty()){
                origin=unused.back();
                unused.pop_back();
            }
        }
        if(!origin)origin=placeTile(w,h);
        if(!origin)return false;
        locations.emplace(p.key(),origin);
        U source=snapshot?0:p.image&~preparedTexture;
        for(U level=0;level<p.levels;++level){
            const U width=p.width>>level,height=p.height>>level;
            pending.push_back({source,width,height,(p.sampling>>8)&15,origin,snapshot});
            bytes+=4*(width+2)*(height+2);
            source+=width*height;
            origin+=(height+2)<<16;
        }
        return true;
    }
    template<class Visit>
    static bool views(const Frame& frame,const Draw& draw,Visit visit){
        if(!visit(primary(draw)))return false;
        if(draw.mipRecord && !visit(lower(draw,frame)))return false;
        const U flags=draw.params.flags;
        if(U offset=uiOffset(flags)){
            const auto* second=frame.pixels.data()+offset;
            if(second[1] && !visit(ui(second)))return false;
        }
        if(flags&materialFlag){
            auto* data=frame.pixels.data()+materialAt(flags);
            for(U i=0;i<3;++i){
                auto* layer=data+layerStart+i*layerWords;
                auto* mip=data+mipStart+i*4;
                if(i && layer[1] && !visit(secondary(layer)))return false;
                if(mip[1] && !visit(chain(layer,mip)))return false;
            }
        }
        return true;
    }
public:
    static constexpr U extent=2048;
    SampledImages()=default;
    explicit SampledImages(U height):rowLimit(std::min(height,extent)){}
    U height()const{return rowLimit;}
    void clear(){
        snapshots.clear();frameTags.clear();freeTiles.clear();nextTag=0;
        locations.clear();skyline.clear();
        pending.clear();bytes=0;
    }
    U origin(const Draw& draw)const{return origin(primary(draw));}
    U origin(View view)const{
        if(!view.eligible())return 0;
        if(view.snapshot()){
            const U slot=view.image&~atlasTexture;
            if(slot>=frameTags.size() || !frameTags[slot])return 0;
            view.image=frameTags[slot];
        }
        auto found=locations.find(view.key());
        return found==locations.end()?0:found->second;
    }
    bool snapshotsPlaced()const{return !frameTags.empty();}
    U stagingBytes()const{return bytes;}
    bool plan(const Frame& frame,U screens=3){
        auto visible=[screens](const Draw& d){return d.screen<2 && (screens&(1u<<d.screen));};
        if(!rowLimit)return false;
        pending.clear();bytes=0;
        retireSnapshots();
        frameTags.assign(frame.atlases.size(),0);
        auto place=[&](View v){return add(frame,v);};
        for(const auto& draw:frame.draws){
            if(!visible(draw) || views(frame,draw,place))continue;
            // Mixed-height materials in draw order can consume the whole
            // image while leaving large gaps. On overflow, rebuild
            // the live set tallest first so shorter tiles fit the gaps.
            clear();
            frameTags.assign(frame.atlases.size(),0);
            std::vector<View> live;
            for(const auto& item:frame.draws)if(visible(item))views(frame,item,[&](View v){
                if(v.eligible())live.push_back(v);
                return true;
            });
            std::stable_sort(live.begin(),live.end(),[](View a,View b){
                return a.rows()==b.rows()?a.width>b.width:a.rows()>b.rows();
            });
            if(std::all_of(live.begin(),live.end(),place))return true;
            // A frame larger than this image can still use storage.
            clear();
            return false;
        }
        return true;
    }
    template<class Copy>
    // Return the bytes contributed by snapshots, including their
    // gutters, separately from static prepared scene textures.
    U stage(const unsigned char* data,unsigned char* staging,Copy copy){
        U offset=0,snapshotBytes=0;
        for(const auto& tile:pending){
            const U w=tile.width,h=tile.height,stride=4*(w+2);
            const auto* src=tile.snapshot?
                reinterpret_cast<const unsigned char*>(tile.snapshot->data()+tile.offset):data+4ull*tile.offset;
            auto* dst=staging+offset;
            const bool repeatX=!(tile.wrap&3),repeatY=!(tile.wrap&12);
            for(U y=0;y<h;++y){
                const auto* row=src+4*w*y;
                auto* line=dst+stride*(y+1);
                std::memcpy(line+4,row,4*w);
                std::memcpy(line,row+(repeatX?4*(w-1):0),4);
                std::memcpy(line+4*(w+1),row+(repeatX?0:4*(w-1)),4);
            }
            std::memcpy(dst,dst+stride*(repeatY?h:1),stride);
            std::memcpy(dst+stride*(h+1),dst+stride*(repeatY?1:h),stride);
            copy(offset,(tile.origin&65535)-1,(tile.origin>>16)-1,w+2,h+2);
            offset+=stride*(h+2);
            if(tile.snapshot)snapshotBytes+=stride*(h+2);
        }
        pending.clear();
        return snapshotBytes;
    }
};
}
