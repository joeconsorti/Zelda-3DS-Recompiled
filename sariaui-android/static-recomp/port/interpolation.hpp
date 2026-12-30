// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "frame.hpp"
#include <array>
#include <bit>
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
        Matrix a,b,submitted;
        U view=~0u;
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
    std::unordered_map<Wide,U> lookup;
    std::vector<U> siblings;
    std::vector<unsigned char> claimed;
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
        if(d.stream.vertex)return false;
        // MM world alpha strips carry their own camera and colour. Include
        // rectangular foliage atlases, excluding orthographic menu strips.
        if(d.uiState==5 && (d.params.flags&2) && d.params.projection[3][2]<-.25f &&
           d.count>=6 && d.count<=3072 && d.count%3==0)return true;
        if(d.params.width!=d.params.height)return false;
        const U blend=d.uiState&3;
        if(d.count==4)return (blend==2 && d.params.width==64) ||
                            (blend==1 && d.params.width==32);
        return blend==2 && d.params.width==64 && d.count>=6 && d.count<=3072 && moteCount(d);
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
        if(x.uiState!=y.uiState || x.params.width!=y.params.width || x.params.height!=y.params.height ||
           ((x.params.flags^y.params.flags)&7) || x.sampling!=y.sampling)return false;
        const U l=x.params.texel,r=y.params.texel;
        if((l|r)&preparedTexture)return l==r;
        if(!((l|r)&atlasTexture)){
            const Wide words=Wide(x.params.width)*x.params.height;
            return words && words<=(!x.params.projection[3][2]?262144u:(x.uiState==5?65536u:4096u)) && l+words<=a.pixels.size() && r+words<=b.pixels.size() &&
                   !std::memcmp(&a.pixels[l],&b.pixels[r],words*4);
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
        const U x=uiOffset(a.params.flags),y=uiOffset(b.params.flags);
        if(bool(x)!=bool(y) || (x && (Wide(x)+24>old.pixels.size() ||
           Wide(y)+24>current.pixels.size() || old.pixels[x-1]!=current.pixels[y-1])))return;
        // Do not animate across different UI cameras or alpha tests.
        if(x && (old.pixels[x+9]!=current.pixels[y+9] ||
                 std::memcmp(&old.pixels[x+12],&current.pixels[y+12],12*sizeof(U))))return;
        const U stride=list?6:b.count;
        const float limit=80.f;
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
        // Streamed material records can repurpose these slots as offsets.
        if(compatible && x && !a.mipRecord && !b.mipRecord && !b.stream.vertex)for(U k=3;k<9;++k){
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
    void addSprites(const Frame& old,const Frame& current){
        candidates.clear();
        for(U i=0;i<old.draws.size();++i)
            if(effect(old,old.draws[i]))candidates.push_back(i);
        for(U i=0;i<current.draws.size() && !candidates.empty();++i){
            const Draw& b=current.draws[i];
            if(!effect(current,b))continue;
            const bool strip=b.count>4;
            float best=forestStrip(b)?600.f*600.f:120.f*120.f;
            size_t match=candidates.size();
            for(size_t j=0;j<candidates.size();j++){
                const auto& a=old.draws[candidates[j]];
                if((a.count!=b.count && !(forestStrip(a)&&forestStrip(b))) ||
                   !sameSprite(old,a,current,b))continue;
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
            if(match==candidates.size())continue;
            const Draw& a=old.draws[candidates[match]];
            const U x=uiOffset(a.params.flags),y=uiOffset(b.params.flags);
            if(bool(x)!=bool(y) || (x && (Wide(x)+24>old.pixels.size() ||
                                         Wide(y)+24>current.pixels.size())))continue;
            const size_t begin=changes.size();
            if(!add(a.params.model,b.params.model,i,true))continue;
            if(x && !add(old.pixels.data()+x+12,current.pixels.data()+y+12,y+12,false,true)){
                changes.resize(begin);continue;
            }
            candidates.erase(candidates.begin()+match);
            if(forestStrip(b) && forestStrip(a)){
                moveMotes(old,a,current,b);
                continue;
            }
            // Treat the repeated strip endpoints as part of the particle
            // they reference. Reject respawns instead of drawing streaks.
            for(U v=0;v<b.count;++v){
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
    // MM3D already skins its dynamic vertices on the producer. Regular
    // room batches retain their rigid transform. Pair by source buffers,
    // never by transient Vulkan upload offsets or submission ordinal.
    bool prepareStreams(const Frame& old,const Frame& current){
        if(old.preserveScene || current.preserveScene || current.historyAlpha>0)return false;
        auto key=[](const Draw& d){return (Wide(d.stream.vertex)<<32)|d.stream.index;};
        auto valid=[](const Draw& d,const Frame& f){
            return !d.screen && d.stream.vertex && d.count &&
                   (d.mesh ? (d.mesh<=f.meshes.size() && d.vertexCount &&
                        (d.stream.rigid || (d.stream.pose && d.stream.matrices && d.stream.matrices<=16 &&
                          Wide(d.stream.pose)-1+12*d.stream.matrices<=f.pixels.size()))) :
                        Wide(d.first)+d.count<=f.vertices.size()) && d.params.projection[3][2]<-.25f;
        };
        auto anchor=[](const Frame& frame,const Draw& d,U axis){
            if(d.stream.rigid)return d.params.model[axis][3];
            if(!d.mesh)return frame.vertices[d.first].position[axis];
            return std::bit_cast<float>(frame.pixels[d.stream.pose-1+axis*4+3]);
        };
        // Cuttable plants reuse both buffers for every instance.
        // Keep a chain per mesh instead of invalidating repeated IDs.
        siblings.assign(old.draws.size(),~0u);
        claimed.assign(old.draws.size(),0);
        for(U i=0;i<old.draws.size();++i){
            const auto& a=old.draws[i];
            if(!valid(a,old))continue;
            auto [it,fresh]=lookup.emplace(key(a),i);
            if(!fresh){siblings[i]=it->second;it->second=i;}
        }
        U rooms=0,paired=0;
        for(U i=0;i<current.draws.size();++i){
            const auto& b=current.draws[i];
            if(!valid(b,current))continue;
            if(b.stream.rigid)++rooms;
            auto it=lookup.find(key(b));
            if(it==lookup.end())continue;
            U selected=~0u;
            float best=1.e30f;
            for(U j=it->second;j!=~0u;j=siblings[j]){
                const auto& x=old.draws[j];
                if(claimed[j] || x.count!=b.count || x.uiState!=b.uiState || x.stream.rigid!=b.stream.rigid ||
                   x.stream.texture!=b.stream.texture || x.stream.actor!=b.stream.actor)continue;
                if(bool(x.mesh)!=bool(b.mesh) || (b.mesh && (x.stream.matrices!=b.stream.matrices ||
                    old.meshes[x.mesh-1]!=current.meshes[b.mesh-1])))continue;
                float error=0;
                // Reordered instances and disappearing tufts must not pull
                // their neighbours across the screen. Use view-space anchors.
                for(U k=0;k<3;++k){
                    float delta=anchor(old,x,k)-anchor(current,b,k);
                    error+=delta*delta;
                }
                if(siblings[it->second]!=~0u && error>64.f*64.f)continue;
                if(error<best){best=error;selected=j;}
                else if(error==best)selected=~0u;
            }
            if(selected==~0u)continue;
            claimed[selected]=1;
            const auto& a=old.draws[selected];
            if(b.stream.rigid){
                // A cut or a reloaded room invalidates the pair as a whole.
                if(!b.mesh && std::memcmp(old.vertices[a.first].position,current.vertices[b.first].position,12))continue;
                if(!add(a.params.model,b.params.model,i,true,true))return false;
                ++paired;
            }else if(b.mesh){
                // Mesh identity is stable across poses. Interpolate the joint
                // palette once per presentation, never the triangle corners.
                const auto start=changes.size();
                if(!add(a.params.model,b.params.model,i,true))continue;
                for(U joint=0;joint<b.stream.matrices;++joint){
                    U x=a.stream.pose-1+12*joint,y=b.stream.pose-1+12*joint;
                    if(!add(old.pixels.data()+x,current.pixels.data()+y,y)){
                        changes.resize(start);break;
                    }
                }
            }else{
                // Reject an entire discontinuous prop rather than stretching
                // triangles between a disappearing and a newly spawned actor.
                const auto start=sprites.size();
                for(U j=0;j<b.count;++j){
                    const auto& p=old.vertices[a.first+j];const auto& q=current.vertices[b.first+j];
                    float delta=0;
                    for(U k=0;k<3;k++){
                        float v=p.position[k]-q.position[k];delta+=v*v;
                    }
                    if(!(delta<160.f*160.f)){
                        // Sky and cloud shells are already in view space. A
                        // small turn moves distant vertices thousands of
                        // units. Accept a short chord at nearly fixed depth
                        // from the eye, only for unambiguous blended meshes.
                        auto radius2=[](const Vertex& v){
                            const auto& x=v.position;
                            return x[0]*x[0]+x[1]*x[1]+x[2]*x[2];
                        };
                        const float radius=radius2(q);
                        if(b.stream.actor || a.stream.opaque || b.stream.opaque ||
                           !(b.uiState&3) || siblings[it->second]!=~0u ||
                           !(radius>1024.f*1024.f && delta<.04f*radius &&
                             std::abs(radius2(p)-radius)<.02f*radius)){
                            sprites.resize(start);
                            break;
                        }
                    }
                    if(delta<1.e-10f)continue;
                    auto& v=sprites.emplace_back();
                    v.index=b.first+j;
                    std::copy_n(p.position,3,v.from);std::copy_n(q.position,3,v.to);
                    std::copy_n(p.color,4,v.from+3);std::copy_n(q.color,4,v.to+3);
                }
            }
            if(std::memcmp(a.params.projection,b.params.projection,sizeof(b.params.projection))){
                Zoom z{};z.draw=i;
                std::memcpy(z.a,a.params.projection,sizeof(z.a));
                std::memcpy(z.b,b.params.projection,sizeof(z.b));
                zooms.push_back(z);
            }
        }
        if(!paired)return rooms==0 && (!sprites.empty() || !changes.empty() || !tints.empty());
        if(paired*2<rooms)return false;
        addSprites(old,current);
        if(changes.empty() && sprites.empty() && zooms.empty() && tints.empty())return false;
        return true;
    }
    static Wide key(const Draw& d){return (Wide(d.marker)<<32)|d.firstIndex;}
    static bool valid(const Frame& f,const Draw& d){
        const U flags=d.params.flags,palette=(flags>>2)&paletteMask;
        if((flags&materialFlag) && palette<=materialWords+((flags&litFlag)?lightWords:0))return false;
        return (!d.bones && !palette) ||
               (palette && Wide(palette-1)+Wide(d.bones)*12<=f.pixels.size());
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
                if(distance<120.f*120.f && add(start.data(),end.data(),dst,model,false,view)){
                    changes.back().submitted=read(now);
                    return true;
                }
            }
            // Zero-scale meshes (including flat shadow cards) cannot
            // be orthonormalized. A rigid change of camera is still
            // well-defined and must not introduce a one-frame jump.
            for(float value:end)if(!(std::abs(value)<1.e7f))return false;
            Change c{};
            c.submitted=read(now);c.a=c.b=end;c.index=dst;c.model=model;c.view=view;c.orthogonal=false;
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
    friend class Presentation;
    bool plan(const Frame& old,const Frame& current){
        fromMist=old.mist;toMist=current.mist;
        changes.clear();zooms.clear();sprites.clear();tints.clear();lookup.clear();
        if(old.draws.empty() || old.menu!=current.menu || old.menuId!=current.menuId || old.title!=current.title)return false;
        overlayMotion(old,current);
        for(const auto& d:current.draws)if(d.stream.vertex)return prepareStreams(old,current);
        for(U i=0;i<old.draws.size();++i){
            const auto& a=old.draws[i];
            if(!scene(old,a))continue;
            auto [it,fresh]=lookup.emplace(key(a),i);
            if(!fresh)it->second=~0u; // ambiguous instance, never guess
        }
        size_t eligible=0,matched=0;
        U anchor=~0u,priorAnchor=~0u;
        for(U i=0;i<current.draws.size();++i){
            const auto& b=current.draws[i];
            if(!scene(current,b))continue;
            ++eligible;
            const auto it=lookup.find(key(b));
            if(it==lookup.end() || it->second==~0u)continue;
            const auto& a=old.draws[it->second];
            const auto af=a.params.flags,bf=b.params.flags;
            if(old.meshes[a.mesh-1]!=current.meshes[b.mesh-1] ||
               a.count!=b.count || a.first!=b.first || a.bones!=b.bones ||
               ((af^bf)&(materialFlag|litFlag|rigidLightFlag)) ||
               !valid(old,a) || !valid(current,b))continue;
            ++matched;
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
                if(!add(old.pixels.data()+x+cameraIndex,current.pixels.data()+y+cameraIndex,
                        y+cameraIndex,false,true))return false;
                if(!add(old.pixels.data()+x+viewIndex,current.pixels.data()+y+viewIndex,y+viewIndex,false,true)
                   && baked(current,b) && baked(old,a))return false;
                if((anchor==~0u || b.count>current.draws[anchor].count) && baked(current,b) && baked(old,a)){
                    anchor=i;priorAnchor=it->second;
                }
            }
            pose(old,a,current,b,i,false);
        }
        // A newly visible terrain patch has no prior local pose. Only borrow
        // a camera from a matched draw in exactly the same view.
        if(anchor!=~0u && eligible>matched){
            const auto& main=current.draws[anchor];
            const auto& prev=old.draws[priorAnchor];
            const auto va=old.pixels.data()+materialAt(prev.params.flags)+viewIndex;
            const auto vb=current.pixels.data()+materialAt(main.params.flags)+viewIndex;
            for(U i=0;i<current.draws.size();++i){
                const auto& b=current.draws[i];
                if(!scene(current,b) || lookup.contains(key(b)) || !valid(current,b) || !baked(current,b) ||
                   std::memcmp(main.params.projection,b.params.projection,sizeof(Zoom::a)))continue;
                const U view=materialAt(b.params.flags)+viewIndex;
                if(std::memcmp(current.pixels.data()+view,vb,sizeof(Matrix)))continue;
                if(!add(va,vb,view,false,true))return false;
                pose(old,prev,current,b,i,true);
            }
        }
        // A change of scene or UI-only pass must go straight to its
        // endpoint. Occlusion and fades can still hide changed poses.
        if(matched*2<eligible)return false;
        if(matched && !current.menu)addSprites(old,current);
        if(changes.empty() && zooms.empty() && sprites.empty() && tints.empty())return false;
        return true;
    }
    // All input values are retained in the plan. Each presentation can
    // be evaluated independently, even after skipping a display pulse.
    void apply(Frame& target,float fraction)const{
        sampleTints(target,fraction);
        target.mist=GroundMist::mix(fromMist,toMist,fraction);
        for(const auto& c:changes){
            auto m=blend(c,fraction);
            if(c.view!=~0u)m=inEye(read(target.pixels.data()+c.view),m);
            if(c.model)std::memcpy(target.draws[c.index].params.model,m.data(),sizeof(m));
            else std::memcpy(target.pixels.data()+c.index,m.data(),sizeof(m));
        }
        for(const auto& v:sprites){
            auto& dst=target.vertices[v.index];
            for(int i=0;i<3;++i)dst.position[i]=std::lerp(v.from[i],v.to[i],fraction);
            for(int i=0;i<4;++i)dst.color[i]=std::lerp(v.from[i+3],v.to[i+3],fraction);
        }
        for(const auto& z:zooms){
            auto& p=target.draws[z.draw].params.projection;
            for(int r=0;r<4;++r)for(int j=0;j<4;++j)p[r][j]=std::lerp(z.a[r][j],z.b[r][j],fraction);
        }
    }
    // Recover the exact submitted bits before pairing with the next frame.
    // Rebuilding a rotation at t=1 can round or normalize its matrix.
    void restore(Frame& target)const{
        for(const auto& c:tints)target.pixels[c.at]=c.to;
        target.mist=toMist;
        for(const auto& c:changes){
            const auto& end=c.view==~0u?c.b:c.submitted;
            if(c.model)std::memcpy(target.draws[c.index].params.model,end.data(),sizeof(end));
            else std::memcpy(target.pixels.data()+c.index,end.data(),sizeof(end));
        }
        for(const auto& v:sprites){
            auto& dst=target.vertices[v.index];
            std::copy_n(v.to,3,dst.position);
            std::copy_n(v.to+3,4,dst.color);
        }
        for(const auto& z:zooms)
            std::memcpy(target.draws[z.draw].params.projection,z.b,sizeof(z.b));
    }
public:
    void release(){*this=Interpolator{};}
    // Offline callers retain ownership of both source frames.
    bool prepare(const Frame& old,const Frame& current){
        if(!plan(old,current))return false;
        sample=current;
        sample.images.clear();
        return true;
    }
    const Frame& at(float fraction){
        apply(sample,fraction);
        return sample;
    }
};
}
