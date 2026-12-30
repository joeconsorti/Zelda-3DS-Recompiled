// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <bit>
#include "frame.hpp"
#include <array>
#include <limits>
#include <iterator>
#include <unordered_map>

namespace saria::port {
// Sample on the physical display timeline. Retain one refresh of headroom
// for a late game thread, and keep fractional phase across game boundaries.
struct SampleClock {
    static constexpr int64_t tick=16666667, tolerance=250000;
    int64_t start{},end{};
    void reset(){*this={};}
    void begin(int64_t stamp,int64_t refresh,Wide ticks){
        const auto grace=std::max(tick,std::clamp<int64_t>(refresh,2000000,25000000));
        start=end && std::abs(stamp-end)<=grace+tolerance ? end : stamp;
        end=start+int64_t(ticks)*tick;
    }
    float fraction(int64_t stamp)const{
        if(end<=start || stamp+tolerance>=end)return 1;
        if(stamp<=start+tolerance)return 0;
        return float(stamp-start)/float(end-start);
    }
};

// Armature, rigid-object and camera rows are affine transforms. Interpolate
// their translations and lengths independently from orientation. Rebuild
// orthogonal bases for rotations so turning limbs don't collapse mid-step.
class Interpolator {
    using Matrix=std::array<float,12>;
    struct Change {
        U index;
        bool model;
        U view=~0u;
        Matrix a,b;
        float lengths[2][3]{};
        bool orthogonal=true;
        float sign=1;
    };
    struct Zoom {
        U draw;
        float a[4][4],b[4][4];
    };
    Frame sample;
    GroundMist fromMist{},toMist{};
    std::vector<Change> changes;
    std::vector<Zoom> zooms;
    struct LocalLight { U at,vertex;float from[3],to[3]; };
    std::vector<LocalLight> localLights;
    void trackLights(const Frame& old,U x,const Frame& current,U y,bool vertex){
        // The fragment record and optional vertex-light copy must follow
        // the same interpolated eye-space position. Match slots only while
        // the light kind, radius and color agree.
        const bool four=old.pixels[x+1]&current.pixels[y+1]&256;
        for(U i=0;i<(four?4u:3u);++i){
            if(i==3 && (x<12 || y<12))continue;
            const U a=i==3?x-12:x+lightsIndex+12*i,b=i==3?y-12:y+lightsIndex+12*i;
            const U copy=vertex && i!=3?y+materialWords+8+i*12:0;
            if(std::bit_cast<float>(current.pixels[b+3])>=0 ||
               std::memcmp(&old.pixels[a+3],&current.pixels[b+3],16) ||
               !std::memcmp(&old.pixels[a],&current.pixels[b],12))continue;
            LocalLight c{b,copy,{},{}};
            std::memcpy(c.from,&old.pixels[a],12);
            std::memcpy(c.to,&current.pixels[b],12);
            float dist=0;
            for(U k=0;k<3;++k)dist+=(c.from[k]-c.to[k])*(c.from[k]-c.to[k]);
            if(dist<128.f*128.f)localLights.push_back(c);
        }
    }
    // Sort only within one geometry/marker group. Repeated instances can
    // enter and leave the frustum at either end of the submission order.
    struct Pair { float cost; U from,to; };
    std::vector<Pair> pairs;
    std::vector<U> before,after,matchedFrom;
    std::vector<uint8_t> claimed;
    static float dot(const Matrix& a,int i,const Matrix& b,int j){
        return a[i]*b[j]+a[i+4]*b[j+4]+a[i+8]*b[j+8];
    }
    static float determinant(const Matrix& a){
        return a[0]*(a[5]*a[10]-a[6]*a[9])-a[1]*(a[4]*a[10]-a[6]*a[8])
               +a[2]*(a[4]*a[9]-a[5]*a[8]);
    }
    static Matrix read(const void* src){
        Matrix m;
        std::memcpy(m.data(),src,sizeof m);
        return m;
    }
    static bool rigid(const Matrix& m){
        for(int j=0;j<3;++j){
            if(!(std::abs(dot(m,j,m,j)-1)<.002f && std::abs(m[4*j+3])<1.e6f))return false;
            for(int i=0;i<j;++i)if(!(std::abs(dot(m,i,m,j))<.002f))return false;
        }
        return true;
    }
    static Matrix compose(const Matrix& a,const Matrix& b){
        Matrix m;
        for(int r:{0,4,8})for(int j=0;j<4;++j)
            m[r+j]=a[r]*b[j]+a[r+1]*b[j+4]+a[r+2]*b[j+8]+(j==3?a[r+3]:0);
        return m;
    }
    static Matrix inEye(const Matrix& view,Matrix m){
        // Invert a rigid camera once the interpolated pose and camera
        // agree on a world space. Subtract before rotating for precision.
        for(int r:{0,4,8})m[r+3]-=view[r+3];
        Matrix out;
        for(int i=0;i<3;++i)for(int j=0;j<4;++j)
            out[4*i+j]=dot(view,i,m,j);
        return out;
    }
    static bool baked(const Frame& frame,const Draw& d){
        if(!(d.params.flags&materialFlag) || !d.params.projection[3][2])return false;
        const auto data=frame.pixels.data()+materialAt(d.params.flags);
        constexpr Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0};
        return read(data+cameraIndex)==identity && rigid(read(data+viewIndex));
    }
    static void normalize(Matrix& a,int col,float length){
        for(int i=col;i<12;i+=4)a[i]/=length;
    }
    static Matrix blend(const Change& c,float t){
        Matrix m;
        for(int i=0;i<12;++i)m[i]=std::lerp(c.a[i],c.b[i],t);
        if(!c.orthogonal)return m;
        normalize(m,0,std::sqrt(dot(m,0,m,0)));
        const float overlap=dot(m,0,m,1);
        for(int row:{0,4,8})m[row+1]-=overlap*m[row];
        const float n=std::sqrt(dot(m,1,m,1));
        if(n<1.e-5f)return t<.5f?c.a:c.b;
        normalize(m,1,n);
        m[2]=c.sign*(m[4]*m[9]-m[8]*m[5]);
        m[6]=c.sign*(m[8]*m[1]-m[0]*m[9]);
        m[10]=c.sign*(m[0]*m[5]-m[4]*m[1]);
        for(int col=0;col<3;++col){
            const float length=std::lerp(c.lengths[0][col],c.lengths[1][col],t);
            for(int row:{0,4,8})m[row+col]*=length;
        }
        return m;
    }
    bool add(const void* from,const void* to,U index,bool model=false,bool camera=false,U view=~0u){
        if(view==~0u && !std::memcmp(from,to,sizeof(Matrix)))return true;
        Change c{};
        c.index=index;c.model=model;c.view=view;
        std::memcpy(c.a.data(),from,sizeof(Matrix));
        std::memcpy(c.b.data(),to,sizeof(Matrix));
        for(int i=0;i<12;++i)
            if(!(std::abs(c.a[i])<1.e7f && std::abs(c.b[i])<1.e7f))return false;
        for(int row:{0,4,8})
            if(std::abs(c.a[row+3]-c.b[row+3])>(camera?1000.f:600.f))return false;
        for(int col=0;col<3;++col){
            float l=std::sqrt(dot(c.a,col,c.a,col)),r=std::sqrt(dot(c.b,col,c.b,col));
            if(l<1.e-7f || r<1.e-7f || l>4*r || r>4*l)return false;
            if(dot(c.a,col,c.b,col)<(camera?.70f:-.65f)*l*r)return false;
            c.lengths[0][col]=l;c.lengths[1][col]=r;
            for(int j=0;j<col;++j)
                if(std::abs(dot(c.a,col,c.a,j))>.001f*l*c.lengths[0][j] ||
                   std::abs(dot(c.b,col,c.b,j))>.001f*r*c.lengths[1][j])c.orthogonal=false;
        }
        const auto da=determinant(c.a),db=determinant(c.b);
        if(da*db<=0)return false;
        c.sign=da<0?-1:1;
        changes.push_back(c);
        return true;
    }
    static bool scene(const Frame& f,const Draw& d){
        return !d.screen && (d.params.flags&1) && d.mesh && d.mesh<=f.meshes.size() && d.marker;
    }
    // Additive particle strips and fairy billboard pairs are transient
    // draws. Their atlas slot may change on every frame. Match the actual
    // texture and geometry, never the slot number or orthographic HUD.
    struct SpriteVertex {
        U index{};
        float from[7],to[7];
    };
    std::vector<SpriteVertex> sprites;
    std::vector<U> candidates;
    static bool effect(const Frame& f,const Draw& d){
        if(d.screen || d.mesh || (d.params.flags&1) || !d.params.projection[3][2] ||
           Wide(d.first)+d.count>f.vertices.size())return false;
        // Billboards and particle ribbons use several blend modes,
        // texture resolutions and aspect ratios. Exclude feedback passes.
        return !f.samplesHistory(d) && d.params.width && d.params.height &&
               d.count>=3 && d.count<=3072;
    }
    // Six vertices per quad for lists. A connected strip shares its
    // degenerate endpoints and may omit the two outside connectors.
    static U moteCount(const Draw& d){
        if(d.count<4)return 0;
        if(!(d.params.flags&2) && d.count%6==4)return (d.count+2)/6;
        return d.count%6==0?d.count/6:0;
    }
    static bool forestStrip(const Draw& d){
        return !d.screen && !d.mesh && !(d.params.flags&3) &&
            (d.uiState&3)==2 && d.params.projection[3][2]<-.25f &&
            d.params.width==64 && d.params.height==64 && moteCount(d)>=3;
    }
    static bool sameSprite(const Frame& a,const Draw& x,const Frame& b,const Draw& y){
        // A particle emitter may gain or lose complete quads. In that
        // case require the same emitter as well as the same image.
        if(x.count!=y.count && !(forestStrip(x) && forestStrip(y)) && (!x.marker || x.marker!=y.marker || !moteCount(x) || !moteCount(y) || x.count%6!=y.count%6))return false;
        if(x.uiState!=y.uiState || x.params.width!=y.params.width || x.params.height!=y.params.height ||
           ((x.params.flags^y.params.flags)&7) || x.sampling!=y.sampling)return false;
        const U l=x.params.texel,r=y.params.texel;
        if((l|r)&preparedTexture)return l==r;
        if(!((l|r)&atlasTexture)){
            // Serialized replays and uncached dynamic effects store the
            // actual RGBA words inline. Offsets alone are not identities.
            Wide size=Wide(x.params.width)*x.params.height;
            return size<=512*512 && l+size<=a.pixels.size() && r+size<=b.pixels.size() &&
                   !std::memcmp(a.pixels.data()+l,b.pixels.data()+r,size*4);
        }
        if(!(l&r&atlasTexture))return false;
        const U i=l&~atlasTexture,j=r&~atlasTexture;
        if(i>=a.atlases.size() || j>=b.atlases.size())return false;
        const auto& s=a.atlases[i];
        const auto& t=b.atlases[j];
        return s && t && (s==t || *s==*t);
    }
    // Pair orthographic batches only within one page. Never dissolve
    // complete screens, interpolate UVs or blend different glyphs.
    struct Tint { U at,from,to; };
    std::vector<Tint> tints;
    void sampleTints(Frame& frame,float t)const{
        for(const auto& c:tints){
            U value=0;
            for(U shift=0;shift<32;shift+=8){
                float a=(c.from>>shift)&255,b=(c.to>>shift)&255;
                value|=U(std::lerp(a,b,t)+.5f)<<shift;
            }
            frame.pixels[c.at]=value;
        }
    }
    // Marker IDs identify nodes, not individual passes. A glyph can have
    // both ink and shadow; the radar has three taps and a face. Group the
    // layers in submission order independently of the preceding world.
    struct Overlay {
        U marker,width,height,state,index;
        bool operator<(const Overlay& b)const{
            if(marker!=b.marker)return marker<b.marker;
            if(width!=b.width)return width<b.width;
            if(height!=b.height)return height<b.height;
            if(state!=b.state)return state<b.state;
            return index<b.index;
        }
        bool sameGroup(const Overlay& b)const{
            return marker==b.marker && width==b.width && height==b.height && state==b.state;
        }
    };
    std::vector<Overlay> oldLayers,newLayers;
    static void collectLayers(const Frame& f,std::vector<Overlay>& layers){
        layers.clear();
        for(U i=0;i<f.draws.size();++i){
            const auto& d=f.draws[i];
            if(d.mesh || d.screen || (d.params.flags&1) || !d.count ||
               d.params.projection[3][2] || Wide(d.first)+d.count>f.vertices.size())continue;
            layers.push_back({d.marker,d.params.width,d.params.height,d.uiState,i});
        }
        std::sort(layers.begin(),layers.end());
    }
    void overlayMotion(const Frame& old,const Frame& current){
        collectLayers(old,oldLayers);
        collectLayers(current,newLayers);
        size_t src=0,dst=0;
        while(src<oldLayers.size() && dst<newLayers.size()){
            const auto& prev=oldLayers[src];
            const auto& next=newLayers[dst];
            if(!prev.sameGroup(next)){
                if(prev<next)++src;
                else ++dst;
                continue;
            }
            size_t a=src+1,b=dst+1;
            while(a<oldLayers.size() && prev.sameGroup(oldLayers[a]))++a;
            while(b<newLayers.size() && next.sameGroup(newLayers[b]))++b;
            // A changed layer count is a discrete visibility event. Use
            // current data for this group only, never reuse a prior layer.
            if(a-src==b-dst)for(size_t k=0;k<a-src;++k)
                pairLayer(old,current,oldLayers[src+k].index,newLayers[dst+k].index);
            src=a;dst=b;
        }
    }
    void pairLayer(const Frame& old,const Frame& current,U j,U i){
        const auto& a=old.draws[j];
        const auto& b=current.draws[i];
        // Text reveal can append complete glyphs. Only move the common
        // prefix, checking UVs per quad so a replaced glyph never morphs.
        const bool list=(b.params.flags&2) && a.count%6==0 && b.count%6==0;
        if((a.count!=b.count && (!list || !b.marker)) ||
           ((a.params.flags^b.params.flags)&7) || a.uiDepthBias!=b.uiDepthBias ||
           std::memcmp(a.params.model[2],b.params.model[2],sizeof(a.params.model[2])) ||
           std::memcmp(a.params.projection,b.params.projection,sizeof(a.params.projection)) ||
           (b.params.width && !sameSprite(old,a,current,b)))return;
        if(current.samplesHistory(b) || old.samplesHistory(a))return;
        const U x=uiOffset(a.params.flags),y=uiOffset(b.params.flags);
        if(bool(x)!=bool(y) || (x && (Wide(x)+24>old.pixels.size() ||
           Wide(y)+24>current.pixels.size() || old.pixels[x-1]!=current.pixels[y-1])))return;
        // Do not animate across different UI cameras or alpha tests.
        if(x && (old.pixels[x+9]!=current.pixels[y+9] ||
                 std::memcmp(&old.pixels[x+12],&current.pixels[y+12],12*sizeof(U))))return;
        const U stride=list?6:b.count;
        const float limit=b.marker==Frame::fileParticles?24.f:80.f;
        const auto start=sprites.size();
        bool compatible=true;
        for(U k=0;k<std::min(a.count,b.count);k+=stride){
            const auto mark=sprites.size();
            for(U v=k;v<k+stride;++v){
                const auto& p=old.vertices[a.first+v];
                const auto& q=current.vertices[b.first+v];
                if(std::memcmp(p.uv,q.uv,sizeof(p.uv)) ||
                   std::memcmp(p.uv1,q.uv1,sizeof(p.uv1)) ||
                   !(std::abs(p.position[0]-q.position[0])<limit &&
                     std::abs(p.position[1]-q.position[1])<limit &&
                     p.position[2]==q.position[2])){
                    sprites.resize(mark);
                    compatible=false;
                    break;
                }
                if(!std::memcmp(p.position,q.position,sizeof(p.position)) &&
                   !std::memcmp(p.color,q.color,sizeof(p.color)))continue;
                auto& c=sprites.emplace_back();
                c.index=b.first+v;
                std::copy_n(p.position,3,c.from);std::copy_n(q.position,3,c.to);
                std::copy_n(p.color,4,c.from+3);std::copy_n(q.color,4,c.to+3);
            }
        }
        if(std::memcmp(a.params.model,b.params.model,sizeof(a.params.model)) &&
           (!compatible || std::abs(a.params.model[0][3]-b.params.model[0][3])>=limit ||
            std::abs(a.params.model[1][3]-b.params.model[1][3])>=limit ||
            !add(a.params.model,b.params.model,i,true))){
            sprites.resize(start);
            return;
        }
        // Some continue switches animate a combiner constant instead
        // of a vertex tint. UiData offsets are one-based in the flags.
        if(compatible && x)for(U k=3;k<9;++k){
            U from=old.pixels[x+k],to=current.pixels[y+k];
            if(from!=to)tints.push_back({y+k,from,to});
        }
    }
    // Forest emitters compact their active list as motes expire. Match
    // surviving quads locally, never a new spawn to a distant old slot.
    std::vector<unsigned char> usedMotes;
    void moveMotes(const Frame& old,const Draw& a,const Frame& current,const Draw& b){
        const U n=moteCount(a),m=moteCount(b);
        // Both forms occur. The Kokiri list has 192 vertices, with
        // two degenerate connectors per quad including a trailing pair.
        // Vertex 5 is the first corner of the NEXT mote, never this one.
        const U width=b.params.flags&2?6:4;
        usedMotes.assign(n,0);
        for(U j=0;j<m;++j){
            U best=n;
            float cost=32*32;
            // Bound search even for unusually large emitters. Nearby slots
            // cover deletions, insertions and small changes in depth order.
            const U begin=j>8?j-8:0,end=std::min(n,j+9);
            const Vertex* q=&current.vertices[b.first+j*6];
            for(U i=begin;i<end;++i){
                if(usedMotes[i])continue;
                const Vertex* p=&old.vertices[a.first+i*6];
                float error=0;
                for(U k=0;k<width;++k){
                    float d=0;
                    for(U axis=0;axis<3;++axis){
                        float delta=q[k].position[axis]-p[k].position[axis];
                        d+=delta*delta;
                    }
                    if(!(d<cost) || std::memcmp(q[k].uv,p[k].uv,sizeof(q[k].uv))){
                        error=cost;break;
                    }
                    error=std::max(error,d);
                }
                if(error<cost){cost=error;best=i;if(!cost)break;}
            }
            if(best==n)continue;
            usedMotes[best]=1;
            auto move=[&](U dst,U src){
                const auto& p=old.vertices[a.first+best*6+src];
                const auto& v=current.vertices[dst];
                if(!std::memcmp(p.position,v.position,sizeof(p.position)) &&
                   !std::memcmp(p.color,v.color,sizeof(p.color)))return;
                auto& c=sprites.emplace_back();c.index=dst;
                std::copy_n(p.position,3,c.from);std::copy_n(v.position,3,c.to);
                std::copy_n(p.color,4,c.from+3);std::copy_n(v.color,4,c.to+3);
            };
            U at=b.first+j*6;
            for(U k=0;k<width;++k)move(at+k,k);
            if(width==4){
                if(j)move(at-1,0);
                if(j*6+4<b.count)move(at+4,3);
            }
        }
    }
    void addSprites(const Frame& old,const Frame& current,U anchor){
        // Some emitters store world-space vertices with only the eye
        // transform as their model. Use the same interpolated view as
        // terrain even on the very first frame of such an emitter.
        U view=~0u;
        Matrix world{};
        if(anchor!=~0u){
            const auto& d=current.draws[anchor];
            const auto& prev=old.draws[matchedFrom[anchor]];
            view=materialAt(d.params.flags)+viewIndex;
            world=read(current.pixels.data()+view);
            if(world==read(old.pixels.data()+materialAt(prev.params.flags)+viewIndex))view=~0u;
        }
        candidates.clear();
        for(U i=0;i<old.draws.size();++i)
            if(effect(old,old.draws[i]))candidates.push_back(i);
        for(U i=0;i<current.draws.size();++i){
            const Draw& b=current.draws[i];
            if(!effect(current,b))continue;
            const bool strip=b.count>4;
            bool emitter=false;
            Matrix basis{};
            if(view!=~0u && strip){
                basis=compose(world,read(b.params.model));
                emitter=std::abs(basis[3])+std::abs(basis[7])+std::abs(basis[11])<.1f &&
                    rigid(basis) && basis[0]+basis[5]+basis[10]>2.999f;
            }
            // Distant sky sprites travel hundreds of eye-space units
            // in a turn. Keep the tighter radius for nearby billboards.
            float best=emitter || forestStrip(b) || (b.marker && std::abs(b.params.model[2][3])>800.f)?
                600.f*600.f:120.f*120.f;
            size_t match=candidates.size();
            for(size_t j=0;j<candidates.size();j++){
                const auto& a=old.draws[candidates[j]];
                if(emitter && !forestStrip(b) && a.marker && b.marker && a.marker!=b.marker)continue;
                if(!sameSprite(old,a,current,b))continue;
                if(std::abs(a.params.projection[0][1]-b.params.projection[0][1])>.35f ||
                   std::abs(a.params.projection[1][0]-b.params.projection[1][0])>.35f)continue;
                float distance=0;
                for(U k=0;k<3;++k){
                    float delta=a.params.model[k][3]-b.params.model[k][3];
                    distance+=delta*delta;
                }
                // Multiple forest batches share one view and texture.
                // Compare several anchors so a single recycled mote
                // cannot select the wrong batch.
                if(strip)for(U v=0;v<std::min({24u,a.count,b.count});v+=6)for(U k=0;k<3;++k){
                    const float delta=old.vertices[a.first+v].position[k]-current.vertices[b.first+v].position[k];
                    distance+=std::min(900.f,delta*delta);
                }
                if(distance<best){match=j;best=distance;}
            }
            if(match==candidates.size()){
                if(emitter)add(basis.data(),basis.data(),i,true,false,view);
                continue;
            }
            const Draw& a=old.draws[candidates[match]];
            const U x=uiOffset(a.params.flags),y=uiOffset(b.params.flags);
            if(bool(x)!=bool(y) || (x && (Wide(x)+24>old.pixels.size() ||
                                         Wide(y)+24>current.pixels.size())))continue;
            const size_t begin=changes.size();
            if(emitter)add(basis.data(),basis.data(),i,true,false,view);
            else if(!add(a.params.model,b.params.model,i,true))continue;
            if(x && !add(old.pixels.data()+x+12,current.pixels.data()+y+12,y+12,false,true)){
                changes.resize(begin);continue;
            }
            if(std::memcmp(a.params.projection,b.params.projection,sizeof(Zoom::a))){
                auto& z=zooms.emplace_back();z.draw=i;
                std::memcpy(z.a,a.params.projection,sizeof z.a);
                std::memcpy(z.b,b.params.projection,sizeof z.b);
            }
            candidates.erase(candidates.begin()+match);
            if((forestStrip(b) && forestStrip(a)) ||
               (b.marker && a.marker==b.marker && moteCount(b) && moteCount(a) &&
                (b.uiState&3)==2 && std::max(a.count,b.count)>6)){
                moveMotes(old,a,current,b);
                continue;
            }
            // Treat the repeated strip endpoints as part of the particle
            // they reference. Reject respawns instead of drawing streaks.
            for(U v=0;v<std::min(a.count,b.count);++v){
                const auto& p=old.vertices[a.first+v];
                const auto& q=current.vertices[b.first+v];
                if(std::memcmp(p.uv,q.uv,sizeof(p.uv)))continue;
                float distance=0;
                for(U k=0;k<3;++k){
                    const float delta=q.position[k]-p.position[k];
                    distance+=delta*delta;
                }
                if(!(distance<32.f*32.f) || (!distance && !std::memcmp(p.color,q.color,sizeof(p.color))))continue;
                auto& change=sprites.emplace_back();
                change.index=b.first+v;
                std::copy_n(p.position,3,change.from);std::copy_n(q.position,3,change.to);
                std::copy_n(p.color,4,change.from+3);std::copy_n(q.color,4,change.to+3);
            }
        }
    }
    static Wide key(const Draw& d){return (Wide(d.marker)<<32)|d.firstIndex;}
    static bool valid(const Frame& f,const Draw& d){
        const U flags=d.params.flags,palette=(flags>>2)&paletteMask;
        if((flags&materialFlag) && palette<=materialWords+((flags&litFlag)?lightWords:0))return false;
        return (!d.bones && !palette) ||
               (palette && Wide(palette-1)+Wide(d.bones)*12<=f.pixels.size());
    }
    // One CMB mesh can submit several palette groups and many instances.
    // Compare their origins in world coordinates. The primary view is baked
    // into the MM pose, so eye-space distance can swap two trees on a pan.
    static std::array<float,3> origin(const Frame& f,const Draw& d){
        Matrix m;
        const auto flags=d.params.flags;
        if(d.bones)std::memcpy(m.data(),f.pixels.data()+((flags>>2)&paletteMask)-1,sizeof m);
        else std::memcpy(m.data(),d.params.model,sizeof m);
        std::array<float,3> pos{m[3],m[7],m[11]};
        if(!(flags&materialFlag))return pos;
        Matrix view;
        std::memcpy(view.data(),f.pixels.data()+materialAt(flags)+viewIndex,sizeof view);
        if(!(dot(view,0,view,0)>.99f && dot(view,0,view,0)<1.01f))return pos;
        for(int i=0;i<3;++i)
            pos[i]=view[i*4]*m[3]+view[i*4+1]*m[7]+view[i*4+2]*m[11]+view[i*4+3];
        return pos;
    }
    static bool compatible(const Frame& old,const Draw& a,const Frame& current,const Draw& b){
        return old.meshes[a.mesh-1]==current.meshes[b.mesh-1] &&
               a.count==b.count && a.first==b.first && a.bones==b.bones &&
               !((a.params.flags^b.params.flags)&(materialFlag|litFlag|rigidLightFlag));
    }
    void matchGroups(const Frame& old,const Frame& current){
        auto collect=[](const Frame& f,std::vector<U>& ids){
            ids.clear();
            for(U i=0;i<f.draws.size();++i)
                if(scene(f,f.draws[i]) && valid(f,f.draws[i]))ids.push_back(i);
            std::sort(ids.begin(),ids.end(),[&](U a,U b){
                auto l=key(f.draws[a]),r=key(f.draws[b]);
                return l!=r?l<r:a<b;
            });
        };
        collect(old,before);collect(current,after);
        matchedFrom.assign(current.draws.size(),~0u);
        claimed.assign(old.draws.size(),0);
        for(size_t i=0,j=0;i<before.size() && j<after.size();){
            Wide a=key(old.draws[before[i]]),b=key(current.draws[after[j]]);
            if(a<b){++i;continue;}
            if(b<a){++j;continue;}
            size_t first=i,start=j;
            while(i<before.size() && key(old.draws[before[i]])==a)++i;
            while(j<after.size() && key(current.draws[after[j]])==b)++j;
            if(i-first==1 && j-start==1){
                U l=before[first],r=after[start];
                if(compatible(old,old.draws[l],current,current.draws[r]))matchedFrom[r]=l;
                continue;
            }
            // An entrant must not consume a surviving tree's old pose.
            // Cap comparisons for pathological batches. Leave those at
            // their original endpoint instead of guessing by array index.
            if((i-first)*(j-start)>16384)continue;
            pairs.clear();
            for(size_t u=first;u<i;++u){
                U l=before[u];
                auto& x=old.draws[l];
                auto p=origin(old,x);
                for(size_t v=start;v<j;++v){
                    U r=after[v];
                    auto& y=current.draws[r];
                    if(!compatible(old,x,current,y))continue;
                    auto q=origin(current,y);
                    float cost=0;
                    for(int k=0;k<3;++k)cost+=(p[k]-q[k])*(p[k]-q[k]);
                    if(std::isfinite(cost))pairs.push_back({cost,l,r});
                }
            }
            std::sort(pairs.begin(),pairs.end(),[](const Pair& x,const Pair& y){
                if(x.cost!=y.cost)return x.cost<y.cost;
                return x.from!=y.from?x.from<y.from:x.to<y.to;
            });
            for(const auto& p:pairs)if(!claimed[p.from] && matchedFrom[p.to]==~0u){
                claimed[p.from]=1;
                matchedFrom[p.to]=p.from;
            }
        }
    }
    // The same camera is folded into both rigid models and every
    // skinning matrix. Interpolating the eye-space translation directly
    // traces a chord inside a turn, with error proportional to pivot
    // distance. Recover both world poses before blending instead.
    void pose(const Frame& old,const Draw& a,const Frame& current,const Draw& b,U i,bool entrant){
        const auto af=a.params.flags,bf=b.params.flags;
        bool world=baked(current,b) && baked(old,a);
        U view=~0u;
        Matrix va{},vb{};
        if(world){
            view=materialAt(bf)+viewIndex;
            va=read(old.pixels.data()+materialAt(af)+viewIndex);
            vb=read(current.pixels.data()+view);
            world=va!=vb;
        }
        if(entrant && !world)return;
        auto part=[&](const void* beforePose,const void* now,U dst,bool model){
            if(!world)return add(beforePose,now,dst,model);
            const Matrix end=compose(vb,read(now));
            if(!entrant){
                const Matrix start=compose(va,read(beforePose));
                // A slot may have been recycled, or a bone may flip or
                // collapse in one tick. Retain the camera even then.
                float distance=0;
                for(int r:{3,7,11})distance+=(end[r]-start[r])*(end[r]-start[r]);
                if(distance<120.f*120.f && add(start.data(),end.data(),dst,model,false,view))return true;
            }
            // Zero-scale meshes (including flat shadow cards) cannot
            // be orthonormalized. A rigid change of camera is still
            // well-defined and must not introduce a one-frame jump.
            for(float value:end)if(!(std::abs(value)<1.e7f))return false;
            Change c{};
            c.a=c.b=end;c.index=dst;c.model=model;c.view=view;c.orthogonal=false;
            changes.push_back(c);
            return true;
        };
        if(!b.bones){part(a.params.model,b.params.model,i,true);return;}
        const U x=((af>>2)&paletteMask)-1,y=((bf>>2)&paletteMask)-1;
        const auto begin=changes.size();
        for(U j=0;j<b.bones;++j){
            const auto* dst=current.pixels.data()+y+12*j;
            if(!part(entrant?dst:old.pixels.data()+x+12*j,dst,y+12*j,false) && !world){
                changes.resize(begin);break;
            }
        }
    }
public:
    void release(){*this=Interpolator{};}
    bool prepare(const Frame& old,const Frame& current){
        changes.clear();zooms.clear();sprites.clear();tints.clear();localLights.clear();
        if(old.draws.empty() || old.menu!=current.menu || old.title!=current.title ||
           old.panelFrom!=current.panelFrom || old.dekPage!=current.dekPage ||
           old.pausePage!=current.pausePage || old.startupPrompt!=current.startupPrompt)return false;
        overlayMotion(old,current);
        matchGroups(old,current);
        size_t eligible=0,matched=0;
        U anchor=~0u;
        for(U i:after)if(matchedFrom[i]!=~0u && baked(current,current.draws[i]) &&
            baked(old,old.draws[matchedFrom[i]]) && (anchor==~0u || current.draws[i].count>current.draws[anchor].count))
            anchor=i;
        for(U i=0;i<current.draws.size();++i){
            const auto& b=current.draws[i];
            if(!scene(current,b))continue;
            ++eligible;
            const bool entrant=matchedFrom[i]==~0u;
            if(entrant){
                if(anchor==~0u || !valid(current,b) || !baked(current,b))continue;
                const auto& main=current.draws[anchor];
                if(std::memcmp(main.params.projection,b.params.projection,sizeof(Zoom::a)) ||
                   std::memcmp(current.pixels.data()+materialAt(main.params.flags)+viewIndex,
                               current.pixels.data()+materialAt(b.params.flags)+viewIndex,sizeof(Matrix)))continue;
            }else ++matched;
            const auto& a=old.draws[matchedFrom[entrant?anchor:i]];
            const auto af=a.params.flags,bf=b.params.flags;
            const auto& ap=a.params.projection;
            const auto& bp=b.params.projection;
            if(std::memcmp(ap,bp,sizeof(ap))){
                Zoom z{};z.draw=i;
                for(int r=0;r<4;++r)for(int j=0;j<4;++j){
                    if(!(std::abs(ap[r][j]-bp[r][j])<.35f))return false;
                    z.a[r][j]=ap[r][j];z.b[r][j]=bp[r][j];
                }
                zooms.push_back(z);
            }
            if(bf&materialFlag){
                const U x=materialAt(af),y=materialAt(bf);
                if(!entrant)trackLights(old,x,current,y,bf&litFlag);
                if(!add(old.pixels.data()+x+cameraIndex,current.pixels.data()+y+cameraIndex,
                        y+cameraIndex,false,true))return false;
                if(!add(old.pixels.data()+x+viewIndex,current.pixels.data()+y+viewIndex,y+viewIndex,false,true)
                   && baked(current,b) && baked(old,a))return false;
            }
            pose(old,a,current,b,i,entrant);
        }
        // A change of scene or UI-only pass must go straight to its
        // endpoint. Occlusion and fades can still hide changed poses.
        if(matched*2<eligible)return false;
        if((matched || !eligible) && !current.menu)addSprites(old,current,anchor);
        if(changes.empty() && zooms.empty() && sprites.empty() && tints.empty())return false;
        fromMist=old.mist;toMist=current.mist;
        sample=current;
        sample.images.clear();
        return true;
    }
    const Frame& at(float fraction){
        sampleTints(sample,fraction);
        sample.mist=GroundMist::mix(fromMist,toMist,fraction);
        for(const auto& c:changes){
            auto m=blend(c,fraction);
            if(c.view!=~0u)m=inEye(read(sample.pixels.data()+c.view),m);
            if(c.model)std::memcpy(sample.draws[c.index].params.model,m.data(),sizeof(m));
            else std::memcpy(sample.pixels.data()+c.index,m.data(),sizeof(m));
        }
        for(const auto& l:localLights){
            for(U i=0;i<3;++i){
                const U value=std::bit_cast<U>(std::lerp(l.from[i],l.to[i],fraction));
                sample.pixels[l.at+i]=value;
                if(l.vertex)sample.pixels[l.vertex+i]=value;
            }
        }
        for(const auto& v:sprites){
            auto& dst=sample.vertices[v.index];
            for(int i=0;i<3;++i)dst.position[i]=std::lerp(v.from[i],v.to[i],fraction);
            for(int i=0;i<4;++i)dst.color[i]=std::lerp(v.from[i+3],v.to[i+3],fraction);
        }
        for(const auto& z:zooms){
            auto& p=sample.draws[z.draw].params.projection;
            for(int r=0;r<4;++r)for(int j=0;j<4;++j)p[r][j]=std::lerp(z.a[r][j],z.b[r][j],fraction);
        }
        return sample;
    }
};
}
