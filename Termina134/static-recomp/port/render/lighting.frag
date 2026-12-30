// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
layout(binding=0) uniform sampler2D sceneDepth;
layout(binding=1) uniform sampler2D sceneColor;
layout(binding=3) uniform sampler2D glow;
#ifdef FOG_TRACE
layout(binding=5,std430) writeonly buffer FogSamples {uint probes[];};
#endif
layout(binding=4) uniform sampler2D fogMap;
layout(constant_id=0) const bool antialias=false;
layout(constant_id=1) const bool lighting=false;
layout(constant_id=2) const bool bloom=false;
layout(constant_id=3) const float bloomStrength=1.;
layout(constant_id=4) const float smoothing=1.;
layout(constant_id=5) const bool mist=false;
layout(constant_id=6) const bool integrateFog=false;
layout(binding=2) uniform sampler2DShadow sunDepth;
layout(push_constant) uniform Params {
    vec4 rect;
    vec4 lens; // reciprocal projection x/y, depth intercept and slope
    vec4 modes; // AO, shadow strength, solar east component and elevation sine
    vec4 rightAxis;
    vec4 upAxis;
    vec4 depthAxis;
    vec4 actorRight;
    vec4 actorUp;
} pc;
float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
// Same edge test and span as vulkan_fxaa.frag. The native scene fills its
// texture, so the sampler clamps the taps. Map the inset viewport through
// UV, never through the absolute display coordinates in gl_FragCoord.
vec3 sceneSample(ivec2 px,vec3 center){
    if(!antialias)return center;
    ivec2 dims=textureSize(sceneColor,0);
    ivec2 lo=max(px-1,ivec2(0)),hi=min(px+1,dims-1);
    float nw=luma(texelFetch(sceneColor,lo,0).rgb);
    float ne=luma(texelFetch(sceneColor,ivec2(hi.x,lo.y),0).rgb);
    float sw=luma(texelFetch(sceneColor,ivec2(lo.x,hi.y),0).rgb);
    float se=luma(texelFetch(sceneColor,hi,0).rgb);
    float mid=luma(center);
    float low=min(mid,min(min(nw,ne),min(sw,se)));
    float high=max(mid,max(max(nw,ne),max(sw,se)));
    if(high-low<max(1./24.,high/8.))return center;
    vec2 dir=vec2(sw+se-nw-ne,nw+sw-ne-se);
    float bias=max((nw+ne+sw+se)/32.,1./128.);
    dir/=min(abs(dir.x),abs(dir.y))+bias;
    vec2 span=clamp(dir,vec2(-8.),vec2(8.))/vec2(dims);
    vec3 inner=.5*(textureLod(sceneColor,uv-span/6.,0.).rgb+textureLod(sceneColor,uv+span/6.,0.).rgb);
    vec3 wide=.5*inner+.25*(textureLod(sceneColor,uv-.5*span,0.).rgb+textureLod(sceneColor,uv+.5*span,0.).rgb);
    float value=luma(wide);
    return mix(center,value<low || value>high?inner:wide,smoothing);
}
vec3 eye(ivec2 pixel){
    ivec2 dims=textureSize(sceneDepth,0);
    pixel=clamp(pixel,ivec2(0),dims-1);
    float d=texelFetch(sceneDepth,pixel,0).r;
    float z=pc.lens.w/min(-0.000001,d-pc.lens.z);
    // Reconstruct at the center of the actual fetched texel. Using a
    // fractional ray with nearest depth produces bands on sloped surfaces.
    vec2 ray=(2.*vec2(pixel)+1.)*(1./vec2(textureSize(sceneDepth,0)))-1.;
    return vec3(ray*pc.lens.xy,-1.)*z;
}
vec3 derivativeOfSurface(vec3 a,vec3 b,float tolerance,vec3 tangent){
    // A narrow post may have background on BOTH sides. Reconstruct
    // a tangent on the receiver plane if neither tap belongs to it.
    float limit=max(tolerance,4.*length(tangent));
    bool left=abs(a.z)<limit && dot(a,a)>0.;
    bool right=abs(b.z)<limit && dot(b,b)>0.;
    if(!left)return right?b:tangent;
    if(!right)return a;
    return abs(a.z-b.z)<tolerance?a+b:abs(a.z)<abs(b.z)?a:b;
}
// Both differences point in the same screen direction. A steep, continuous
// slope can exceed the edge threshold on BOTH sides. Preserve the slope
// when the differences agree to within a D16 step. A post in front of a
// wall has opposite depth signs and keeps the original edge protection.
vec3 contactTangent(vec3 a,vec3 b,vec3 fallback,float tolerance){
    float limit=max(tolerance,.35*max(abs(a.z),abs(b.z)));
    return a.z*b.z>0. && abs(a.z-b.z)<limit ? a+b : fallback;
}
// Quantization grows quadratically with eye distance on D16. Bias along
// the receiver normal and smoothly reject uncertainty instead of allowing
// a single depth step to register as a second surface.
float horizon(vec3 v,vec3 n,float bias){
    float d2=dot(v,v);
    float height=dot(n,v);
    float elevation=(height-bias)*inversesqrt(max(d2,.01));
    return max(0.,elevation-.10)*smoothstep(-bias,bias,v.z)*
           smoothstep(bias,2.*bias,height)*(1.-smoothstep(9.,121.,d2));
}
vec4 ring(ivec2 pixel,vec3 p,vec3 n,vec2 radius,vec2 axis,float bias){
    ivec2 x=ivec2(round(radius*axis));
    ivec2 y=ivec2(round(radius*vec2(-axis.y,axis.x)));
    return vec4(horizon(eye(pixel+x)-p,n,bias),horizon(eye(pixel-x)-p,n,bias),
                horizon(eye(pixel+y)-p,n,bias),horizon(eye(pixel-y)-p,n,bias));
}
float contact(ivec2 pixel,vec3 p,vec3 n,vec3 r,vec3 l,vec3 d,vec3 u){
    vec2 radius=clamp(5./(-p.z*abs(pc.lens.xy)*(1./vec2(textureSize(sceneDepth,0)))),vec2(2.),vec2(24.));
    float quantum=p.z*p.z/(65535.*max(abs(pc.lens.w),1e-6));
    float bias=.12+1.35*quantum*abs(dot(n,p)/p.z);
    vec4 nearTaps=vec4(horizon(r,n,bias),horizon(l,n,bias),horizon(d,n,bias),horizon(u,n,bias));
    vec4 a=ring(pixel,p,n,radius,vec2(.35,.15),bias);
    vec4 b=ring(pixel,p,n,radius,vec2(.54,-.38),bias);
    vec4 c=ring(pixel,p,n,radius,vec2(.9,-.06),bias);
    // Weight all samples continuously. A lone immediate tap used to win
    // an entire sector, accentuating stair steps around the near plane.
    vec4 sectors=.14*nearTaps+.32*a+.30*b+.24*c;
    return min(.30,dot(sectors,vec4(.27)))*(1.-smoothstep(300.,620.,-p.z));
}
float shadowTile(vec2 xy,float z,vec2 atlas,float start,float size,float unit,bool leaf){
    float edge=max(abs(xy.x),abs(xy.y));
    if(edge>=1.-4./size)return 0.;
    vec2 center=vec2(start,0.)+(.5*xy+.5)*size-.5;
    // A blade is typically narrower than a tent kernel. Use hardware
    // bilinear PCF for leaves, and the wider tent on solid receivers.
    float ref=z-.000265625*unit;
    if(leaf)return textureLod(sunDepth,vec3((center+.5)/atlas,ref),0.)*(1.-smoothstep(.78,.97,edge));
    vec2 f=fract(center);
    // Collapse each 2x2 quadrant of the 4x4 tent into one hardware
    // depth comparison. Filtering is applied to the four binary results.
    vec2 lo=3.-2.*f,hi=1.+2.*f;
    vec2 a=(floor(center)-.5+(2.-f)/lo)/atlas;
    vec2 b=(floor(center)+1.5+f/hi)/atlas;
    float blocked=lo.x*lo.y*textureLod(sunDepth,vec3(a,ref),0.)
                 +hi.x*lo.y*textureLod(sunDepth,vec3(b.x,a.y,ref),0.)
                 +lo.x*hi.y*textureLod(sunDepth,vec3(a.x,b.y,ref),0.)
                 +hi.x*hi.y*textureLod(sunDepth,vec3(b,ref),0.);
    return blocked*(1./16.)*(1.-smoothstep(.78,.97,edge));
}
float visibilityLoss(vec3 p,vec3 n,bool leaf){
    vec2 atlas=vec2(textureSize(sunDepth,0));
    float size=atlas.y,detail=atlas.x-size;
    float unit=1792./size;
    vec4 receiver=vec4(p+n*unit,1.);
    float z=dot(receiver,pc.depthAxis);
    if(z<=0.||z>=1.)return 0.;
    vec2 xy=vec2(dot(receiver,pc.rightAxis),dot(receiver,pc.upAxis));
    float world=shadowTile(xy,z,atlas,0.,size,unit,leaf);
    unit=352./detail;
    receiver=vec4(p+n*unit,1.);
    if(mist && pc.actorUp.z>=1.){
        xy=(1792./352.)*vec2(dot(receiver.xyz,pc.rightAxis.xyz),dot(receiver.xyz,pc.upAxis.xyz))
            +vec2(pc.actorRight.w,pc.actorUp.w);
    }else xy=vec2(dot(receiver,pc.actorRight),dot(receiver,pc.actorUp));
    float actor=shadowTile(xy,dot(receiver,pc.depthAxis),atlas,size,detail,unit,leaf);
    float incident=max(0.,dot(n,-normalize(pc.depthAxis.xyz)));
    // A canopy may already cover the ground in the world map. Preserve
    // contact there without adding two full shadows in direct sunlight.
    float coverage=max(world,actor)+.45*min(world,actor);
    return (.18+.21*incident)*coverage;
}
// Atlas header and sparse page table are exact little-endian words.
uint wordAt(ivec2 at){
    return packUnorm4x8(texelFetch(fogMap,at,0));
}
float meta(int i){return uintBitsToFloat(wordAt(ivec2(i,384)));}
// Most rays stay in one 336-unit terrain tile. Cache hits and misses
// within this invocation only. Always resolve the actual floor per sample.
ivec2 lastTile=ivec2(2147483647);
uint lastPage=0u;
uint firstPage(ivec2 cell){
    uvec2 key=uvec2(cell);
    uint tag=(key.x&65535u)|(key.y<<16);
    uint k=(key.x*73856093u ^ key.y*19349663u)&8191u;
    for(int n=0;n<32;n++,k=(k+1u)&8191u){
        ivec2 at=ivec2(int(k%64u)*2,896+int(k/64u));
        uint id=wordAt(at+ivec2(1,0));
        if(id==0u)break;
        if(wordAt(at)!=tag)continue;
        return id;
    }
    return 0u;
}
// Decode each height before interpolation. Filtering packed bytes
// independently can turn a carry across zero into a 1024-unit jump.
vec2 ground(vec2 grid,float y){
    vec2 world=grid+vec2(meta(0),meta(1));
    ivec2 cell=ivec2(floor(world/56.));
    if(any(notEqual(cell,lastTile))){
        lastTile=cell;
        lastPage=firstPage(cell);
    }
    uint id=lastPage;
    if(id==0u)return vec2(0.);
    vec2 local=world-vec2(cell)*56.;
    ivec2 offset=ivec2(floor(local))+4;
    vec2 f=fract(local);
    float origin=meta(3),target=y+origin;
    vec4 heights=vec4(0.),errors=vec4(1.e9);
    for(int layer=0;layer<8;layer++){
        uint page=(id&65535u)-1u;
        if(page>=1920u)break;
        ivec2 p=ivec2(128u+64u*(page%30u),64u*(page/30u))+offset;
        uvec4 taps=uvec4(wordAt(p),wordAt(p+ivec2(1,0)),
                          wordAt(p+ivec2(0,1)),wordAt(p+ivec2(1,1)));
        // A uniform, single-floor quad needs no multi-floor resolution.
        if(layer==0 && (taps.x>>24)==255u && all(equal(taps.yzw,taps.xxx)))
            return vec2(float(int(taps.x&0xffffffu)-8388608)/64.-origin,1.);
        vec4 h=vec4(ivec4(taps&0xffffffu)-8388608)/64.;
        uvec4 flags=taps>>24;
        vec4 error=mix(vec4(1.e9),abs(h-target),notEqual(flags,uvec4(0u)));
        heights=mix(heights,h,lessThan(error,errors));
        errors=min(errors,error);
        uint next=id>>16;
        if(next==0u || !any(equal(flags,uvec4(254u))))break;
        uint slot=next-1u;
        id=wordAt(ivec2(int(slot%64u)*2+1,896+int(slot/64u)));
    }
    // Reject unrelated heights across a cliff and normalize over
    // valid taps. Empty samples feather the mask, never the height.
    float nearest=min(min(errors.x,errors.y),min(errors.z,errors.w));
    if(nearest>=1.e9)return vec2(0.);
    vec4 weights=vec4(1.-f.x,f.x,1.-f.x,f.x)*vec4(1.-f.y,1.-f.y,f.y,f.y);
    weights*=1.-smoothstep(vec4(6.),vec4(8.),errors-nearest);
    float support=dot(weights,vec4(1.));
    return vec2(dot(heights,weights)/max(support,.000001)-origin,support);
}
vec4 cloudSample(vec2 grid,float page){
    // The first and last columns/rows duplicate the opposite edge.
    vec2 coord=mod(grid+47.,94.)+1.5+vec2(0.,page*96.);
    return textureLod(fogMap,coord/vec2(textureSize(fogMap,0)),0.);
}
vec2 pattern(vec2 grid,float page){
    return cloudSample(grid,page).rg;
}
// Broad rolling crests and smaller wisps share the existing wind field.
float localHeight(float ceiling,vec2 broad){
    float crest=smoothstep(.12,.84,dot(broad,vec2(.38,.62)));
    return max(.05,ceiling*mix(.50,1.,crest));
}
float airDensity(vec3 point,float height){
    vec2 xz=.70710678*vec2(point.z+point.x,point.z-point.x);
    float radius2=dot(xz,xz);
    if(radius2>meta(5)*meta(5))return 0.;
    vec2 grid=pc.actorUp.xy*96.-48.5+xz/6.;
    vec2 terrain=ground(grid,point.y-17.*height);
    float gap=point.y-terrain.x;
    if(terrain.y<=0. || gap<=-3.*height || gap>=42.*height)return 0.;

    // Refract the bank along the fold in the advected wake. Warp only
    // cloud coordinates, never the terrain mask or the shadow lookup.
    float delta=0.;
    vec2 shift=vec2(0.);
    // Phase 3 means no wake pages were needed for this frame.
    bool stirred=pc.actorUp.z<=2.;
    if(stirred && radius2>46.*46. && radius2<320.*320.){
        vec2 uv=grid*.75+vec2(48.5,528.5);
        vec4 history=textureLod(fogMap,uv/vec2(textureSize(fogMap,0)),0.);
        float fade=1.-smoothstep(235.*235.,320.*320.,radius2);
        delta=fade*(mix(history.r,history.g,pc.actorUp.z-1.)-128./255.);
        shift=fade*(history.ba*255.-128.)*.05;
    }
    if(stirred && radius2<81.*81.){
        float weight=1.-smoothstep(46.*46.,81.*81.,radius2);
        // The simulation packs the folded gradient and displacement
        // with both time samples. One bilinear fetch serves all four.
        vec2 t=grid*2.+48.5;
        vec4 wake=textureLod(fogMap,t/vec2(textureSize(fogMap,0)),0.);
        delta=mix(delta,mix(wake.r,wake.g,pc.actorUp.z-1.)-128./255.,weight);
        shift=mix(shift,(wake.ba*255.-128.)*.05,weight);
    }
    grid+=shift;
    vec4 cloud=cloudSample(grid/6.,2.);
    vec2 broad=cloud.rg;
    float h=gap/localHeight(height,broad);
    float vertical=smoothstep(-3.,5.,h)*(1.-smoothstep(15.,42.,h));
    if(vertical<=0.)return 0.;
    float coverage=vertical*terrain.y*meta(4);
    // Bend only the finer wisps with the rolling cross currents.
    // Keep the terrain, coverage and the ceiling in world space.
    vec2 curl=(cloud.ba-128./255.)*3.6;
    vec2 wisps=pattern(grid*.5+(broad-.5)*vec2(5.,3.5)+curl,1.);
    float field=dot(wisps,vec2(.78,.34))+dot(broad,vec2(.74,.14));
    // Move the half-density contour through the existing noise. Keep
    // high wisps distinct even when the whole lawn is covered.
    float bias=meta(6);
    if(bias<=-1.)return 0.;
    if(bias>0.)field+=bias*max(0.,1.46-field)/(.47+bias);
    else field+=bias;
    float density=smoothstep(.52,1.46,field);
    float optical=1.65*density*coverage;
    // A sole parts existing fog. The rolling crest carries its own
    // optical depth so it can cross a trough in the static pattern.
    // Coverage still enforces terrain, height, user density and weather.
    float alpha=.82*optical/(1.+optical);
    alpha*=1.+1.95*min(delta,0.);
    float lifted=max(delta,0.)*coverage*3.15;
    if(lifted>0.){
        float strands=pattern(grid*1.75,1.).r;
        lifted*=.45+.55*smoothstep(.18,.80,strands);
    }
    alpha+=(1.-alpha)*lifted/(1.+lifted);
    return alpha;
}
// Blend extinction rather than sliding a short sample interval across
// potentially thousands of units as coverage changes at a grass edge.
float column(vec3 origin,vec3 dir,float depth,float mid,float span,float height){
    float end=min(depth,mid+.5*span);
    float start=max(0.,mid-.5*span);
    if(end<=start)return 0.;
    float stepLen=(end-start)/3.;
    float amount=0.;
    for(int i=0;i<3;++i){
        float t=start+(float(i)+.5)*stepLen;
        amount+=airDensity(origin+dir*t,height);
    }
    return min(.76,amount*stepLen*(2.05/span));
}
vec2 followFloor(vec2 grid,float y,float height){
    vec2 terrain=ground(grid,y);
    float gap=y-terrain.x;
    float weight=smoothstep(0.,.10,terrain.y)*(1.-smoothstep(22.,50.,abs(gap)/max(height,.5)));
    return vec2(weight,weight*clamp(gap,0.,42.*height));
}
float fogOpacity(vec3 p){
    // Undo the moving sun basis before entering the fixed mist grid.
    float east=pc.modes.z,elev=pc.modes.w;
    float south=sqrt(max(0.,1.-east*east)),horizontal=sqrt(max(0.,1.-elev*elev));
    float r=896.*dot(p,pc.rightAxis.xyz),u=896.*dot(p,pc.upAxis.xyz);
    float h=-elev*u-horizontal*4800.*dot(p,pc.depthAxis.xyz);
    float x=south*r+east*h,z=-east*r+south*h;
    vec3 ray=vec3(.70710678*(x-z),horizontal*u-elev*4800.*dot(p,pc.depthAxis.xyz),.70710678*(x+z));
    float depth=length(ray);
    vec3 dir=ray/max(depth,.0001);
    vec3 origin=-pc.actorRight.xyz;
    // Sample a short column of air. Compress the interval when looking
    // down and stop at the first depth hit, including actors and blades.
    // Anchor the column to the terrain rather than the final pixel.
    // Adjacent rays hitting different blades should traverse the same air.
    float height=max(.05,meta(2)*.01);
    float span=42.*height/max(.26,abs(dir.y));
    float mid=dot(-origin,dir);
    if(abs(dir.y)>.001){
        float crossing=(20.*height-origin.y)/dir.y;
        mid=mix(mid,crossing,smoothstep(.06,.26,abs(dir.y)));
    }
    // Keep the samples near visible ground on a slope or a distant lawn.
    // Fade back to the foreground column for rays ending high on a wall.
    vec3 hit=origin+ray;
    vec2 offset=.70710678*vec2(hit.z+hit.x,hit.z-hit.x);
    vec2 grid=pc.actorUp.xy*96.-48.5+offset/6.;
    vec2 guide=followFloor(grid,hit.y,height);
    float localMid=depth-.5*span+smoothstep(.03,.09,-dir.y)*guide.y/
                   (max(.0001,guide.x)*max(.26,-dir.y));
    float alpha=0.;
    if(guide.x<1.)alpha=(1.-guide.x)*column(origin,dir,depth,mid,span,height);
    if(guide.x>0.)alpha+=guide.x*column(origin,dir,depth,localMid,span,height);
    return alpha;
}
// Resolve four neighbours with a depth test so a bank behind an actor
// cannot spill onto it. Store linear view depth in two UNORM8 channels.
vec3 drift(vec3 color,vec3 p){
    float depth=-p.z;
    ivec2 sizeLow=textureSize(glow,0);
    vec2 coord=gl_FragCoord.xy*(1./vec2(textureSize(sceneDepth,0)))*vec2(sizeLow)-.5;
    ivec2 base=ivec2(floor(coord));
    vec2 f=fract(coord);
    vec4 weights=vec4(1.-f.x,f.x,1.-f.x,f.x)*vec4(1.-f.y,1.-f.y,f.y,f.y);
    vec4 taps,z;
    for(int i=0;i<4;i++){
        ivec2 offset=ivec2(i&1,i>>1);
        vec3 v=texelFetch(glow,clamp(base+offset,ivec2(0),sizeLow-1),0).rgb;
        taps[i]=v.r;
        z[i]=dot(v.gb,vec2(65280.,255.))*.25;
    }
    float tolerance=3.+depth*.035;
    vec4 delta=abs(z-depth);
    weights*=1.-smoothstep(vec4(tolerance),vec4(tolerance*2.),delta);
    float alpha=dot(weights,taps)/max(.05,dot(weights,vec4(1.)));
#ifdef FOG_TRACE
    // One fragment per bin. Zero means no invocation, not clear air.
    ivec2 size=textureSize(sceneColor,0);
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    ivec2 bin=pixel*ivec2(16,12)/size;
    if(all(equal(pixel,(bin*2+1)*size/ivec2(32,24)))){
        probes[bin.y*16+bin.x]=0x80000000u | (uint(clamp(depth,0.,8388607.))<<8)
                              | uint(round(alpha*255.));
    }
#endif
    return mix(color,vec3(.91,.935,.96),alpha);
}
void main(){
    if(integrateFog){
        ivec2 samplePixel=ivec2(uv*vec2(textureSize(sceneDepth,0)));
        vec3 p=eye(samplePixel);
        float z=-p.z;
        float alpha=0.;
        if(z>=1. && z<meta(5)+800.)alpha=fogOpacity(p);
        uint depth=uint(clamp(z*4.+.5,0.,65535.));
        result=vec4(alpha,vec2(depth>>8,depth&255u)/255.,1.);
        return;
    }
    ivec2 pixel=ivec2(gl_FragCoord.xy);
    vec4 source=texelFetch(sceneColor,pixel,0);
    vec3 scene=sceneSample(pixel,source.rgb);
    if(bloom){
        vec3 light=textureLod(glow,uv,0.).rgb;
        scene+=min(vec3(1.),light*(.72*bloomStrength))*(1.-scene);
    }
    result=vec4(scene,1.);
    if(!lighting)return;
    bool isolated=pc.modes.x>=4.;
    float strength=pc.modes.x-(isolated?4.:0.);
    if(isolated)result=vec4(1.);
    bool grass=abs(source.a-1./255.)<.001;
    bool fog=mist && pc.actorUp.z>=1. && !isolated;
    vec3 p=eye(pixel);
    if(grass && pc.modes.y<=0. && !fog)return;
    if(-p.z<1.)return;
    // The sun and AO retain their own cutoffs. A distant meadow can
    // still be visible beyond them, especially behind a trailing camera.
    if(-p.z>=1300. || (pc.modes.y<=0. && -p.z>=800.)){
        if(fog && -p.z<meta(5)+800.)result.rgb=drift(result.rgb,p);
        return;
    }
    // Scene alpha is the remaining visibility of the solid receiver.
    // Grass uses the existing 1/255 tag and has its own root contact.
    float transmission=grass?0.:source.a;
    bool ao=strength>0. && -p.z<620. && transmission>0.;
    bool sun=!isolated && pc.modes.y>0.;
    if(!ao && !sun){
        if(fog)result.rgb=drift(result.rgb,p);
        return;
    }
    float occlusion=0.;
    // Project the visible, wind-deformed leaf into both sun tiles.
    // For foliage use world up from Sun::fit instead of the noisy
    // normal across adjacent blades. Root contact is in the grass pass.
    vec3 n=sqrt(max(0.,1.-pc.modes.w*pc.modes.w))*normalize(pc.upAxis.xyz)-pc.modes.w*normalize(pc.depthAxis.xyz);
    if(!grass){
        vec3 r=eye(pixel+ivec2(1,0))-p,l=eye(pixel-ivec2(1,0))-p;
        vec3 d=eye(pixel+ivec2(0,1))-p,u=eye(pixel-ivec2(0,1))-p;
        float tolerance=max(.18,-p.z*.003);
        vec2 stepXY=-2.*p.z*pc.lens.xy*(1./vec2(textureSize(sceneDepth,0)));
        vec3 dx=derivativeOfSurface(r,-l,tolerance,vec3(stepXY.x,0.,0.));
        vec3 dy=derivativeOfSurface(d,-u,tolerance,vec3(0.,stepXY.y,0.));
        // One receiver normal drives the sun bias, incidence and AO even
        // when AO is disabled. A flat floor at a grazing angle must not
        // change into a camera-facing surface at the silhouette cutoff.
        float quantum=p.z*p.z/(65535.*max(abs(pc.lens.w),1e-6));
        float error=max(tolerance,1.2*quantum);
        n=cross(contactTangent(d,-u,dy,error),contactTangent(r,-l,dx,error));
        n=dot(n,n)>1e-10?normalize(n):vec3(0.,0.,1.);
        if(dot(n,p)>0.)n=-n;
        if(ao)occlusion=transmission*strength*contact(pixel,p,n,r,l,d,u);
    }
    if(isolated){result.rgb=vec3(1.-occlusion);return;}
    float shade=sun?pc.modes.y*visibilityLoss(p,n,grass)*(1.-smoothstep(850.,1300.,-p.z)):0.;
    result.rgb*= (1.-occlusion*vec3(1.,.97,.91))*(1.-shade*vec3(1.,.94,.78));
    if(fog)result.rgb=drift(result.rgb,p);
}
