// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../ground_mist.hpp"
#include <vector>

namespace saria::port {
// Page 0 holds two wake samples in RG and folded displacement in BA.
// Pages 1/2 hold cloud noise, 4 the header and 5 the longer-lived wake.
// The production terrain tiles live separately in MistWorld.
struct MistField {
    static constexpr int side=96, count=side*side, levels=7, rows=side*(levels+2), bytes=rows*side*4;
    static constexpr int midScale=4,farScale=12,period=side-2, scales[levels]={1,4,12,36,120,480,2400};
    static constexpr float cell=6.f, wakeCell=3.f, hz=30.f;
    static constexpr int wakeScale=int(cell/wakeCell);
    static_assert(wakeScale*wakeCell==cell);
    // Inverse CDF of the undisturbed two-layer field, sampled across
    // eight wind phases. Coverage is area above the half-density contour.
    // Preserve the original smoothstep exactly at the measured baseline.
    static constexpr float coverageShift(U percent){
        constexpr float thresholds[]={2.f,1.2810f,1.2046f,1.1511f,1.1081f,1.0712f,
            1.0374f,1.0061f,.9767f,.9486f,.9208f,.8927f,.8641f,.8348f,
            .8038f,.7708f,.7339f,.6911f,.6380f,.5613f,0.f};
        if(percent==38)return 0.f;
        const U n=std::min(percent,100u),i=std::min(n/5,19u);
        return .99f-std::lerp(thresholds[i],thresholds[i+1],(n-i*5)*.2f);
    }
    static int anchor(float units){
        return int(std::floor(units/(cell*farScale)+.5f))*farScale;
    }
    static int shift(int a,int scale){
        return int(std::round(float(a)/scale))*scale-a;
    }
    struct Sample { float u,v,d,dx{},dz{}; };
    std::vector<Sample> front,back;
    std::vector<unsigned char> banks;
    int left{},top{};
    GroundMist previous{};
    float time{},stride{},windTime{};
    bool ready{},stepping{};
    float peak{};
    bool hasWake{};
    MistImpulse impulse{};
    MistAttack observed{},pending{};
    // Occupied bounds are absolute grid coordinates, so an anchor snap
    // only changes the destination indices. Include a bilinear guard band.
    struct Bounds {
        int x0=1000000,z0=1000000,x1=-1000000,z1=-1000000;
        void add(int x,int z,int pad=0){
            x0=std::min(x0,x-pad);z0=std::min(z0,z-pad);
            x1=std::max(x1,x+pad);z1=std::max(z1,z+pad);
        }
        void track(int x,int z,const Sample& s){
            // Below a fraction of one packed step in every channel.
            if(std::abs(s.d)>.0001f || std::abs(s.dx)+std::abs(s.dz)>.002f ||
               std::abs(s.u)+std::abs(s.v)>.00001f)add(x,z);
        }
    } fine,broad;

    static float noise(int x,int z){
        U n=U(x)*0x8da6b343u+U(z)*0xd8163841u;
        n=(n^(n>>16))*0x7feb352du;
        return float((n^(n>>15))&65535)/65535.f;
    }
    static float clouds(float x,float z,int mask){
        int i=int(std::floor(x)),j=int(std::floor(z));
        x-=i;z-=j;x*=x*(3-2*x);z*=z*(3-2*z);
        float a=noise(i&mask,j&mask),b=noise(i&mask,(j+1)&mask);
        a+=x*(noise((i+1)&mask,j&mask)-a);b+=x*(noise((i+1)&mask,(j+1)&mask)-b);
        return a+z*(b-a);
    }
    // Two independently seeded, seamless banks. Warp the long contours
    // before adding the wisps so clearings have uneven, connected edges.
    void pattern(int ax,int az,unsigned char* dst){
        if(banks.empty()){
            banks.resize(2*count);
            for(int layer=0;layer<2;layer++)
            for(int j=0;j<period;j++)for(int i=0;i<period;i++){
                float x=i*(8.f/period),z=j*(8.f/period);
                float u=x+1.32f*(clouds(z+layer*2,x+z,7)-.5f);
                float v=z+1.18f*(clouds(x-z,x+1+layer,7)-.5f);
                // Twist adjacent wisps in opposite directions. Bake this
                // once into the periodic bank, never per frame or pixel.
                if(layer==0){
                    float dx=x-std::floor(x)-.5f,dz=z-std::floor(z)-.5f;
                    float w=std::max(0.f,1.f-4.f*(dx*dx+dz*dz));
                    float angle=(noise(int(x),int(z))-.5f)*7.f*w*w;
                    float c=std::cos(angle)-1.f,s=std::sin(angle);
                    u+=dx*c-dz*s;v+=dx*s+dz*c;
                }
                float a=clouds(u+v+layer,2*v-u,7);
                float b=clouds(2*u+v,2*v-u+layer*3,7);
                float c=clouds(3*u-2*v,2*u+3*v,7);
                banks[layer*count+j*side+i]=static_cast<unsigned char>(
                    255.f*std::clamp(.5f+1.34f*(.57f*a+.29f*b+.14f*c-.5f),0.f,1.f));
            }
            for(int layer=0;layer<2;layer++)for(int j=0;j<period;j++){
                auto row=banks.data()+layer*count+j*side;
                row[period]=row[0];
            }
        }
        // Use exact integer offsets on anchor changes. Each channel
        // carries a different current, including a crosswind for shear.
        // Divergence-free cross currents: each component varies along
        // the other axis. Integer periods keep the wind continuous when
        // the terrain anchor scrolls. Pack in the broad bank's spare BA.
        unsigned char curlX[side],curlZ[side];
        for(int i=0;i<period;i++){
            float x=((ax/6+i-side/2)%period)*(6.2831853f/period);
            float z=((az/6+i-side/2)%period)*(6.2831853f/period);
            curlX[i]=static_cast<unsigned char>(128.f+77.f*std::sin(11*z+windTime*.55f)+
                                                46.f*std::cos(17*z-windTime*.81f));
            curlZ[i]=static_cast<unsigned char>(128.f-78.f*std::sin(13*x-windTime*.52f)+
                                                44.f*std::sin(19*x+windTime*.73f));
        }
        for(int i=period;i<side;i++){curlX[i]=curlX[i-period];curlZ[i]=curlZ[i-period];}
        for(int page:{1,2}){
            const int pitch=page==1?2:6;
            const float t=windTime;
            unsigned char layers[2][count];
            for(int ch=0;ch<2;ch++){
                const auto* src=banks.data()+count*((page-1)^ch);
                float x=ch ? .51f*t : (page==1?-.96f:.178f)*t;
                float z=ch ? -.63f*t : (page==1?.35f:-.23f)*t;
                x+=1.8f*std::sin(t*(ch?.21f:.134f));
                z+=1.2f*std::sin(t*(ch?.17f:.28f));
                int ix=int(std::floor(x)),iz=int(std::floor(z));
                x-=ix;z-=iz;
                // Precompute normalized bilinear weights once per layer.
                // Contiguous eight-bit rows allow SIMD loads and stores.
                const int topWeight=int(256*(1-z)+.5f);
                const int w10=int(topWeight*x+.5f),w00=topWeight-w10;
                const int w11=int((256-topWeight)*x+.5f),w01=256-topWeight-w11;
                const int ox=(ax/pitch+ix)%period+2*period-side/2;
                const int oz=(az/pitch+iz)%period+2*period-side/2;
                for(int j=0;j<side;j++){
                    auto* row=src+((oz+j)%period)*side;
                    auto* next=src+((oz+j+1)%period)*side;
                    // Split at the wrap so the inner loop reads contiguous pairs.
                    int a=ox%period;
                    for(int i=0;i<side;a=0){
                        int end=std::min(side,i+period-a);
                        for(;i<end;i++,a++){
                            int sum=w00*row[a]+w10*row[a+1]+w01*next[a]+w11*next[a+1];
                            layers[ch][j*side+i]=static_cast<unsigned char>((sum+128)>>8);
                        }
                    }
                }
            }
            for(int j=0;j<side;j++)for(int i=0;i<side;i++){
                int k=j*side+i;
                auto* out=dst+4*(page*count+k);
                out[0]=layers[0][k];out[1]=layers[1][k];
                out[2]=page==2?curlX[j]:128;out[3]=page==2?curlZ[i]:128;
            }
        }
    }
    static Sample blend(Sample a,Sample b,float t){
        return {a.u+t*(b.u-a.u),a.v+t*(b.v-a.v),a.d+t*(b.d-a.d),
                a.dx+t*(b.dx-a.dx),a.dz+t*(b.dz-a.dz)};
    }
    Sample advect(float x,float z)const{
        if(x<0 || z<0 || x>=side-1 || z>=side-1)return {};
        int i=int(x),j=int(z);
        const Sample* a=front.data()+j*side+i;
        return blend(blend(a[0],a[1],x-i),blend(a[side],a[side+1],x-i),z-j);
    }
    // Drive two small trailing vortices from alternating foot contacts.
    // Distances here are in wake cells. There is no radial impulse.
    // Soft 18-unit footprint centred on the body, in addition to the
    // individual plants. Only movement feeds it. The outer folds follow
    // the sides of the stride, so the leading edge never forms a ring.
    static constexpr float bodyRadius=18.f/wakeCell;
    static void stir(Sample& s,float along,float across,float foot,float push){
        // Curl behind the heel. Carry the outside edge with the step and
        // let its tip turn back inwards as the planted foot passes it.
        const float sign=foot<0?-1.f:1.f;
        const float a=along+1.45f,b=sign*(across-foot);
        const float envelope=std::max(0.f,1.f-a*a/23.f-b*b/27.f);
        const float radius2=along*along+across*across;
        const float body=std::max(0.f,1.f-radius2/(bodyRadius*bodyRadius));
        const float pressure=body*body*(3.f-2.f*body);
        const float side=std::abs(across);
        const float back=along+1.25f;
        const float edgeDistance=side-5.10f+.070f*back*back;
        const float flank=std::max(0.f,1.f-back*back/23.f-edgeDistance*edgeDistance/7.25f);
        if(envelope+body+flank<=0.f)return;
        // Part the mist around both legs, carrying it slightly along
        // with the stride. The pressure falls smoothly to zero.
        s.u+=.08f*push*pressure;
        s.v+=.085f*push*pressure*across;
        const float offset=b-1.4f;
        const float curl=push*envelope*.93f/(2.f+a*a+offset*offset);
        s.u-=offset*curl;
        s.v+=sign*(a*curl+.10f*push*envelope);
        const float heel=along+.55f;
        const float core=std::max(0.f,1.f-heel*heel/10.f-b*b/4.5f);
        const float edge=b-2.25f+.12f*a*a;
        const float fold=std::max(0.f,1.f-a*a/16.f-edge*edge/6.25f);
        const float gather=flank*flank*(.23f+.065f*std::clamp(sign*across,-1.f,1.f));
        const float change=gather+.20f*fold*fold-.29f*core*core-.39f*pressure;
        s.d=std::clamp(s.d+push*change,-.46f,.46f);
    }
    void wake(GroundMist feet,int ax,int az,float dt,bool clear,unsigned char* dst){
        if(front.empty()){front.resize(count);back.resize(count);}
        const int ox=ax*wakeScale-side/2,oz=az*wakeScale-side/2;
        const float px=feet.x/wakeCell,pz=feet.z/wakeCell;
        float dx=clear?0.f:(feet.x-previous.x)/wakeCell;
        float dz=clear?0.f:(feet.z-previous.z)/wakeCell;
        float distance=std::sqrt(dx*dx+dz*dz);
        float vx=dx/std::max(.001f,distance),vz=dz/std::max(.001f,distance);
        if(clear)stride=0;
        bool contact=feet.grounded && previous.grounded && distance>.015f && distance*wakeCell<18.f*dt;
        stepping=contact;
        impulse.update(feet.attack.kind?feet.attack:pending,pending.kind!=MistAttack::None,px,pz,dt,clear);
        pending={};
        Bounds region=clear?Bounds{}:fine;
        fine={};
        if(contact)region.add(int(px),int(pz),9);
        if(impulse.active)region.add(int(impulse.originX),int(impulse.originZ),int(impulse.radius)+5);
        std::memset(dst,128,4*count);
        peak=0;
        if(region.x0>region.x1){
            if(clear || hasWake)std::fill(front.begin(),front.end(),Sample{});
            left=ox;top=oz;return;
        }
        std::fill(back.begin(),back.end(),Sample{});
        float push=contact?std::min(1.f,distance*wakeCell/3.f):0.f;
        // The snapshots expose ground contact and root motion. Estimate
        // alternating plants by distance travelled, independent of FPS.
        if(contact)stride=std::fmod(stride+distance*wakeCell,32.f);
        float foot=stride<16.f?-1.25f:1.25f;
        float drag=1.f/(1.f+.045f*dt),recover=1.f/(1.f+.012f*dt);
        // A slowly turning current shears the two sides of the wake.
        float breeze=.039f*feet.wind;
        // Separable currents need two trig evaluations per row, not per cell.
        float currentX[side],currentZ[side];
        for(int k=0;k<side;k++){
            currentX[k]=breeze*(1.f+.84f*std::sin((oz+k)*.19f+windTime*.46f));
            currentZ[k]=breeze*(-.38f+.91f*std::cos((ox+k)*.16f-windTime*.34f));
        }
        const int pad=int(.94f*dt)+1;
        for(int j=std::max(0,region.z0-oz-pad);j<=std::min(side-1,region.z1-oz+pad);j++)
        for(int i=std::max(0,region.x0-ox-pad);i<=std::min(side-1,region.x1-ox+pad);i++){
            int k=j*side+i,sx=ox+i-left,sz=oz+j-top;
            float x=ox+i-px,z=oz+j-pz;
            float before=0;
            Sample s{};
            if(x*x+z*z<30.f*30.f){
                if(!clear && unsigned(sx)<side && unsigned(sz)<side){
                    auto prior=front[sz*side+sx];
                    before=prior.d;
                    // Preserve the immediate foot response while the outer
                    // wake drifts independently after the stride passes.
                    bool strideZone=contact && x*x+z*z<16.f*16.f;
                    float wx=strideZone?.013f*feet.wind:currentX[j];
                    float wz=strideZone?-.45f*wx:currentZ[i];
                    s=advect(sx-dt*(prior.u+wx),sz-dt*(prior.v+wz));
                    // Transport the coordinates of displaced mist beyond
                    // the initial pressure pulse, even after Link stops.
                    s.dx=std::clamp((s.dx-s.u*dt)/(1.f+.006f*dt),-12.f,12.f);
                    s.dz=std::clamp((s.dz-s.v*dt)/(1.f+.006f*dt),-12.f,12.f);
                    if(strideZone){
                        s.u/=1.f+.075f*dt;s.v/=1.f+.075f*dt;s.d/=1.f+.044f*dt;
                    }else{s.u*=drag;s.v*=drag;s.d*=recover;}
                }
                if(push>0 && x*x+z*z<64.f){
                    // Work in the walking basis, then rotate only the new
                    // velocity back. Existing swirls survive a turn.
                    Sample local{0,0,s.d};
                    stir(local,x*vx+z*vz,z*vx-x*vz,foot,push);
                    s.d=local.d;
                    s.u+=local.u*vx-local.v*vz;
                    s.v+=local.u*vz+local.v*vx;
                    float v2=s.u*s.u+s.v*s.v;
                    float cap=std::min(.32f,.28f*distance/dt);
                    if(v2>cap*cap){
                        float scale=cap/std::sqrt(v2);
                        s.u*=scale;s.v*=scale;
                    }
                }
                if(impulse.active)impulse.apply(s,ox+i-impulse.originX,oz+j-impulse.originZ);
                fine.track(ox+i,oz+j,s);
            }
            peak=std::max(peak,std::abs(s.d));
            back[k]=s;
            dst[4*k]=static_cast<unsigned char>(128.5f+255.f*before);
            dst[4*k+1]=static_cast<unsigned char>(128.5f+255.f*s.d);
        }
        // Fold the gradient into the displaced coordinates once per tick.
        // Leave the border neutral so samples never wrap across the atlas.
        for(int j=std::max(1,fine.z0-oz-1);j<=std::min(side-2,fine.z1-oz+1);j++)
        for(int i=std::max(1,fine.x0-ox-1);i<=std::min(side-2,fine.x1-ox+1);i++){
            int k=j*side+i;
            auto pack=[](float d,float slope){
                return static_cast<unsigned char>(128.5f+std::clamp(10.f*d+45.f*slope,-127.f,127.f));
            };
            dst[4*k+2]=pack(back[k].dx,back[k+1].d-back[k-1].d);
            dst[4*k+3]=pack(back[k].dz,back[k+side].d-back[k-side].d);
        }
        front.swap(back);left=ox;top=oz;
    }
    // Keep displaced mist in world coordinates after the detailed heel
    // simulation has scrolled past. The 72-unit snap is nine cells here.
    std::vector<Sample> trail,nextTrail;
    int trailX{},trailZ{};
    void transport(GroundMist feet,int ax,int az,float dt,bool clear,unsigned char* dst){
        if(trail.empty()){trail.resize(count);nextTrail.resize(count);}
        const int ox=ax*6/8-48,oz=az*6/8-48;
        std::memset(dst+20*count,128,4*count);
        if(!stepping && !impulse.active && (clear || broad.x0>broad.x1)){
            if(clear || hasWake)std::fill(trail.begin(),trail.end(),Sample{});
            broad={};trailX=ox;trailZ=oz;return;
        }
        float windX[side],windZ[side];
        for(int i=0;i<side;i++){
            windX[i]=feet.wind*(.032f+.025f*std::sin((oz+i)*.32f+windTime*.47f));
            windZ[i]=feet.wind*(-.012f+.028f*std::cos((ox+i)*.29f-windTime*.28f));
        }
        Bounds region=clear?Bounds{}:broad;
        broad={};
        if(stepping || impulse.active)region.add(int(feet.x/8),int(feet.z/8),impulse.active?11:4);
        const int pad=int(.45f*dt)+1;
        std::fill(nextTrail.begin(),nextTrail.end(),Sample{});
        for(int j=std::max(0,region.z0-oz-pad);j<=std::min(side-1,region.z1-oz+pad);j++)
        for(int i=std::max(0,region.x0-ox-pad);i<=std::min(side-1,region.x1-ox+pad);i++){
            int k=j*side+i,sx=ox+i-trailX,sz=oz+j-trailZ;
            Sample s{};
            float before=0;
            if(!clear && unsigned(sx)<side && unsigned(sz)<side){
                auto prior=trail[sz*side+sx];
                before=prior.d;
                float x=sx-dt*(prior.u+windX[j]),z=sz-dt*(prior.v+windZ[i]);
                if(x>=0 && z>=0 && x<side-1 && z<side-1){
                    auto* p=&trail[int(z)*side+int(x)];
                    s=blend(blend(p[0],p[1],x-int(x)),blend(p[side],p[side+1],x-int(x)),z-int(z));
                    s.u/=1+.024f*dt;s.v/=1+.024f*dt;
                    s.dx=std::clamp((s.dx-s.u*dt*1.33f)/(1+.006f*dt),-6.f,6.f);
                    s.dz=std::clamp((s.dz-s.v*dt*1.33f)/(1+.006f*dt),-6.f,6.f);
                    s.d/=1+.008f*dt;
                }
            }
            float x=(ox+i)*8-feet.x,z=(oz+j)*8-feet.z;
            const float extent=impulse.active?78.f:22.f;
            if((stepping || impulse.active) && x*x+z*z<extent*extent){
                auto a=advect((ox+i)*8.f/3-left,(oz+j)*8.f/3-top);
                float weight=std::min(1.f,(extent*extent-x*x-z*z)/(impulse.active?1500.f:250.f));
                s=blend(s,{a.u*.375f,a.v*.375f,a.d,a.dx*.5f,a.dz*.5f},weight);
            }
            broad.track(ox+i,oz+j,s);
            nextTrail[k]=s;
            auto* out=dst+4*(5*count+k);
            out[0]=static_cast<unsigned char>(128.5f+255.f*before);
            out[1]=static_cast<unsigned char>(128.5f+255.f*s.d);
            out[2]=static_cast<unsigned char>(128.5f+20.f*s.dx);
            out[3]=static_cast<unsigned char>(128.5f+20.f*s.dz);
        }
        trail.swap(nextTrail);trailX=ox;trailZ=oz;
    }
    // Keep the two previous raw terrain samples at the same world
    // coordinates. Reject one-tick holes before feathering can spread
    // them across an entire bank. Never filter moving cloud or wake data.
    // The last two RGBA pages hold one fractional height byte per
    // terrain level, with the same bilinear coordinates as the coarse byte.
    static unsigned char& fraction(unsigned char* map,int level,int cellIndex){
        return map[4*((levels+level/4)*count+cellIndex)+level%4];
    }
    struct Cell { unsigned char y,a,low; };
    struct Snapshot { std::vector<Cell> cells; int x{},z{}; float y{}; };
    Snapshot history[2];
    unsigned samples{};
    void stabilize(unsigned char* map){
        const int ax=anchor(previous.x),az=anchor(previous.z);
        auto& older=history[samples%2];
        auto& last=history[(samples+1)%2];
        older.cells.resize((levels-1)*count);
        for(int page=1;page<levels;page++){
            const int scale=scales[page],unit=1<<page;
            int cx=(ax+shift(ax,scale))/scale,cz=(az+shift(az,scale))/scale;
            // Ring addressing avoids copies when the atlas scrolls.
            int dx=cx-(older.x+shift(older.x,scale))/scale;
            int dz=cz-(older.z+shift(older.z,scale))/scale;
            int lx=cx-(last.x+shift(last.x,scale))/scale;
            int lz=cz-(last.z+shift(last.z,scale))/scale;
            for(int j=0;j<side;j++)for(int i=0;i<side;i++){
                int k=(page-1)*count+((j+cz%side+side)%side)*side+(i+cx%side+side)%side;
                auto* p=map+4*(page*count+j*side+i)+2;
                Cell a=older.cells[k];
                auto& low=fraction(map,page,j*side+i);
                older.cells[k]={p[0],p[1],low};
                if(samples<2 || unsigned(i+dx)>=side || unsigned(j+dz)>=side ||
                   unsigned(i+lx)>=side || unsigned(j+lz)>=side)continue;
                Cell b=last.cells[k];
                if(!a.a && !b.a){p[1]=0;continue;}
                if(!a.a || !b.a)continue;
                if(!p[1]){
                    int height=std::clamp(256*int(b.y)+b.low+
                        int(std::round(256.f*(last.y-previous.y)/unit)),0,65535);
                    p[0]=height>>8;
                    low=height&255;
                }
                p[1]=std::clamp(p[1],std::min(a.a,b.a),std::max(a.a,b.a));
            }
        }
        older.x=ax;older.z=az;older.y=previous.y;
        ++samples;
    }
    bool step(GroundMist feet,float* pc,unsigned char* texels){
        const float now=feet.seconds*hz;
        const bool clear=!ready || previous.actor!=feet.actor || previous.scene!=feet.scene || now<time-.01f || now-time>5.f ||
            std::abs(feet.x-previous.x)+std::abs(feet.z-previous.z)>96.f ||
            std::abs(feet.y-previous.y)>32.f;
        const float dt=clear?1.f:std::floor(now-time+.001f);
        const bool advance=clear || dt>=.999f;
        // A 60 Hz contact may begin and end between two 30 Hz ticks.
        // Retain its leading edge once, but never across a scene or warp.
        if(clear){pending={};observed={};}
        const auto a=feet.attack;
        if(a.kind && (a.kind!=observed.kind || (a.animation!=observed.animation &&
           a.kind!=MistAttack::Slam && a.kind!=MistAttack::Spin)))pending=a;
        observed=a;
        if(advance){
            if(clear)samples=0;
            int ax=anchor(feet.x),az=anchor(feet.z);
            if(!ready || previous.scene!=feet.scene)windTime=0;
            else windTime+=std::clamp(now-time,0.f,5.f)*feet.wind/hz;
            for(int page:{3,4,5,6}){
                auto* phase=texels+4*(4*count+page-3+(page>=5));
                phase[0]=128+shift(ax,scales[page])/farScale;
                phase[1]=128+shift(az,scales[page])/farScale;
            }
            pattern(ax,az,texels);
            const bool fading=!clear && (fine.x0<=fine.x1 || broad.x0<=broad.x1);
            wake(feet,ax,az,dt,clear,texels);
            transport(feet,ax,az,dt,clear,texels);
            hasWake=fading || stepping || impulse.active;
            previous=feet;
            time=clear?now:time+dt;ready=true;
        }
        // Keep the uploaded origin between simulation ticks, even when an
        // interpolated pose crosses the next snap boundary.
        // Vertical offsets in the atlas are relative to the last upload.
        // Camera motion continues between uploads, as does the actor.
        pc[25]+=previous.y-feet.y;
        pc[28]=(feet.x/cell-anchor(previous.x)+48.5f)/side;
        pc[29]=(feet.z/cell-anchor(previous.z)+48.5f)/side;
        pc[30]=1.f+std::clamp(now-time,0.f,1.f);
        return advance;
    }
};
}
