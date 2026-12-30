// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec4 tint;
layout(location=1) in vec3 coord;
layout(location=2) in vec4 otherCoords;
layout(location=3) in vec3 orientation;
layout(location=4) in vec3 viewDirection;
#ifdef MM3D_RENDERER
layout(location=5) in vec3 probeNormal;
layout(location=6) flat in vec3 sceneAmbient;
layout(location=7) flat in vec3 lightDir0;
layout(location=8) flat in vec3 lightRGB0;
layout(location=9) flat in vec3 lightDir1;
layout(location=10) flat in vec3 lightRGB1;
vec3 lightProbe=vec3(1.);
vec4 secondaryLight=vec4(0.);
#endif
layout(location=0) out vec4 result;
layout(push_constant) uniform Draw {
    vec4 projection[4];
    vec4 model[3];
    uvec4 textureInfo;
} d;
layout(std430,binding=0) readonly buffer Images { uint rgba[]; };
layout(binding=1) uniform sampler2D materials;
// Transient images and oversized working sets share the native pixel
// buffer. At most one adjacent texel per axis can cross an image edge.
vec4 fetchPixel(uint image,ivec2 p,ivec2 size,uint s,uint t){
    // wrapAxis already reduced UVs to [0,1]. Avoid integer divisions
    // for each of the four bilinear taps on the storage-buffer path.
    p.x=s==0u ? (p.x<0?size.x-1:(p.x>=size.x?0:p.x)) : clamp(p.x,0,size.x-1);
    p.y=t==0u ? (p.y<0?size.y-1:(p.y>=size.y?0:p.y)) : clamp(p.y,0,size.y-1);
    return unpackUnorm4x8(rgba[image+uint(p.y*size.x+p.x)]);
}
float wrapAxis(float x,uint mode){
    if(mode>=2u)return clamp(x,0.,1.);
    if(mode==1u)return 1.-abs(2.*fract(x*.5)-1.);
    return fract(x);
}
vec4 sampleLayer(uint image,uvec2 size,uint sampling,vec2 coord){
    if(size.x==0u)return vec4(1.);
    uint s=(sampling>>8)&3u,t=(sampling>>10)&3u;
#ifndef SARIA_SIMPLE
    if((s==3u && (coord.x<0. || coord.x>1.)) ||
       (t==3u && (coord.y<0. || coord.y>1.)))discard;
#endif
    vec2 uv=vec2(wrapAxis(coord.x,s),wrapAxis(coord.y,t));
    vec2 pos=vec2(uv.x,1.-uv.y)*vec2(size);
    vec4 texel;
    if((sampling&16384u)!=0u){
        vec2 origin=vec2(image&65535u,image>>16);
        if((sampling&8192u)!=0u)
            texel=textureLod(materials,(origin+pos)/vec2(textureSize(materials,0)),0.);
        else
            texel=texelFetch(materials,ivec2(origin)+ivec2(min(uvec2(pos),size-uvec2(1))),0);
    }else if((sampling&8192u)!=0u){
        ivec2 base=ivec2(floor(pos-.5)),dims=ivec2(size);
        vec2 f=fract(pos-.5);
        texel=mix(mix(fetchPixel(image,base,dims,s,t),fetchPixel(image,base+ivec2(1,0),dims,s,t),f.x),
                  mix(fetchPixel(image,base+ivec2(0,1),dims,s,t),fetchPixel(image,base+ivec2(1,1),dims,s,t),f.x),f.y);
    }else{
        uvec2 p=min(uvec2(pos),size-uvec2(1));
        texel=unpackUnorm4x8(rgba[image+p.y*size.x+p.x]);
    }
    if((sampling&4096u)!=0u)texel=vec4(0.,0.,0.,texel.r);
    return texel;
}
vec4 sampleMip(uint image,uvec2 size,uint mode,vec2 uv,uint mip,uint level){
    if(level==0u)return sampleLayer(image,size,mode,uv);
    uint first=rgba[mip];
    // A chain and its base are independent allocations. In the image
    // atlas each progressively smaller level has a one-texel gutter.
    uint atlas=rgba[mip+2u]&16384u;
    for(uint i=1u;i<level;++i)
        first+=atlas!=0u ? ((size.y>>i)+2u)<<16 : (size.x>>i)*(size.y>>i);
    return sampleLayer(first,size>>level,(mode&~16384u)|atlas,uv);
}
vec4 filtered(uint image,uvec2 size,uint mode,vec2 uv,uint mip){
    // Measure the footprint before wrapping, including across repeat seams.
    vec2 dx=dFdx(uv)*vec2(size),dy=dFdy(uv)*vec2(size);
    uint options=rgba[mip+2u];
    if(options==0u)return sampleLayer(image,size,mode,uv);
    float last=float(options&255u);
    float bias=uintBitsToFloat(rgba[mip+3u]);
    float lod=clamp(.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1.e-12))+bias,0.,last);
    // The forest uses nearest texels between two mip levels but linear
    // magnification. Keep the base atlas and buffer paths consistent.
    if(lod>0. && (options&512u)!=0u)mode&=~8192u;
    if((options&256u)==0u)return sampleMip(image,size,mode,uv,mip,uint(lod+.5));
    uint lo=uint(lod);
    vec4 a=sampleMip(image,size,mode,uv,mip,lo);
    if(lod==float(lo))return a;
    return mix(a,sampleMip(image,size,mode,uv,mip,lo+1u),fract(lod));
}
#ifdef MM3D_RENDERER
// Primary and mip snapshots use the same bordered atlas as OoT.
vec4 modelTexture(uint image,uvec2 size,uint mode,vec2 uv,uint chain){
    bool nativeImage=(d.textureInfo.z&65536u)!=0u;
    if(!nativeImage && chain==0u)return sampleLayer(image,size,mode,uv);
    vec2 dx=dFdx(uv)*vec2(size),dy=dFdy(uv)*vec2(size);
    uint options=chain!=0u?rgba[chain+1u]:0u;
    float bias=chain!=0u?uintBitsToFloat(rgba[chain+2u]):0.;
    float lod=clamp(.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1.e-12))+bias,
                    float((options>>10)&15u),float(options&255u));
    if(nativeImage){
        if(((mode&768u)==768u && (uv.x<0. || uv.x>1.)) ||
           ((mode&3072u)==3072u && (uv.y<0. || uv.y>1.)))discard;
        vec4 texel=textureLod(materials,vec2(uv.x,1.-uv.y),lod);
        return (mode&4096u)!=0u?vec4(0.,0.,0.,texel.r):texel;
    }
    // Storage fallback, without a divergent loop around a discard.
    if(lod>0.)mode=(mode&~8192u)|((options&512u)!=0u?0u:8192u);
    if((options&256u)==0u)lod=floor(lod+.5);
    uint lo=uint(lod);
    vec4 a=sampleMip(image,size,mode,uv,chain-1u,lo);
    if(lod==float(lo))return a;
    return mix(a,sampleMip(image,size,mode,uv,chain-1u,lo+1u),fract(lod));
}
#endif
vec4 row(uint i){
    return uintBitsToFloat(uvec4(rgba[i],rgba[i+1],rgba[i+2],rgba[i+3]));
}
vec4 constantColor(uint base,uint slot){
    return unpackUnorm4x8(rgba[base+4u+slot]);
}
vec4 quantizeColor(vec4 c){
    return round(clamp(c,0.,1.)*255.)/255.;
}
float distribution(uint key,vec3 n,vec3 h,vec3 v){
    float x=clamp(dot(n,(key&64u)!=0u?v:h),0.,1.)*256.;
    switch(key&63u){
        // Compiled distribution curves
        default:return 1.;
    }
}
#ifdef MM3D_RENDERER
// MM unlit effects. Each stage reads the previous RGBA simultaneously.
vec4 sourceValue(vec4 diffuse,uint id,vec4 prev,vec4 delayed,vec4 k,vec4 a,vec4 b,vec4 c){
    if(id==0u)return floor(tint*255.+.5)/255.;
    if(id==1u)return diffuse;
    if(id==2u)return secondaryLight;
    if(id==3u)return a;
    if(id==4u)return b;
    if(id==5u)return c;
    if(id==13u)return delayed;
    return id==14u?k:prev;
}
vec3 componentRGB(vec4 v,uint mode){
    vec3 x=mode<2u?v.rgb:mode<4u?v.aaa:mode<6u?v.rrr:mode<10u?v.ggg:v.bbb;
    return (mode&1u)==0u?x:1.-x;
}
float componentA(vec4 v,uint mode){
    float x=v[((mode>>1u)+3u)&3u];
    return (mode&1u)==0u?x:1.-x;
}
vec4 operation(uint op,vec4 a,vec4 b,vec4 c){
    if(op==0u)return a;
    if(op==1u)return a*b;
    if(op==2u)return a+b;
    if(op==3u)return a+b-.5;
    if(op==4u)return mix(b,a,c);
    if(op==5u)return a-b;
    if(op==6u || op==7u)return vec4(4.*dot(a.rgb-.5,b.rgb-.5));
    if(op==8u)return a*b+c;
    return min(a+b,vec4(1.))*c;
}
vec3 lightColor(uint word);
// A disabled second light is a zero vector. Keep the normalization
// finite even when the interpolated normal vanishes at a seam.
vec3 lightUnit(vec3 v){
    return v*inversesqrt(max(dot(v,v),1.e-16));
}
void cmbLighting(uint base,vec4 t0,vec4 t1,vec4 t2,out vec4 diffuse,out vec4 specular);
vec3 primaryLight(uint base,vec4 t0,vec4 t1,vec4 t2){
    if((rgba[base+12u]&0xc0000000u)==0xc0000000u){
        vec4 light;
        cmbLighting(base-144u,t0,t1,t2,light,secondaryLight);
        lightProbe=light.rgb;
        return lightProbe;
    }
    float len2=dot(orientation,orientation);
    vec3 n=len2>1.e-16 && len2<1.e30 ? orientation*inversesqrt(len2) : vec3(0.);
    vec3 diffuse=lightRGB0*max(dot(n,lightDir0),0.)+
                 lightRGB1*max(dot(n,lightDir1),0.);
    lightProbe=clamp(sceneAmbient+diffuse,0.,1.);
    return lightProbe;
}
#ifdef MM3D_DIFFUSE
vec4 directStage(vec4 inputColor,uint scale){
    vec4 stage=floor(clamp(inputColor,0.,1.)*255.+.5)/255.;
    return vec4(min(stage.rgb*float(scale),vec3(1.)),stage.a);
}
vec4 directDiffuse(uint base,vec4 texel){
    vec3 diffuse=primaryLight(base,texel,vec4(0.),vec4(0.));
    vec4 primary=floor(tint*255.+.5)/255.;
    vec4 prev=directStage(texel*vec4(diffuse,primary.a),rgba[base+4u]);
    uint mode=rgba[base+7u]&255u;
    if(mode==1u)return prev;
    vec4 k=unpackUnorm4x8(rgba[base+6u]);
    if(mode==2u || mode==5u)prev.rgb*=primary.rgb;
    if(mode==3u)prev.rgb=prev.rgb*k.a+k.rgb;
    if(mode==6u)prev.rgb*=k.rgb;
    if(mode>=4u)prev.a*=k.a;
    return directStage(prev,rgba[base+5u]);
}
#endif
vec4 layered(uint base,vec4 t0,vec4 t1,vec4 t2){
    vec4 diffuse=vec4(primaryLight(base,t0,t1,t2),1.);
    uint at=rgba[base+4u],n=min(6u,rgba[base+5u]);
    vec4 prev=tint,delayed=vec4(0.),pending=unpackUnorm4x8(rgba[base+6u]);
    uint updates=rgba[base+7u];
    for(uint j=0u;j<n;j++,at+=5u){
        uint src=rgba[at],modifiers=rgba[at+1u],ops=rgba[at+2u],scale=rgba[at+4u];
        vec4 k=unpackUnorm4x8(rgba[at+3u]);
        vec4 v[3];
        for(uint i=0u;i<3u;++i){
            vec4 rgb=sourceValue(diffuse,src&15u,prev,delayed,k,t0,t1,t2);
            vec4 a=sourceValue(diffuse,(src>>16u)&15u,prev,delayed,k,t0,t1,t2);
            v[i]=vec4(componentRGB(rgb,modifiers&15u),componentA(a,(modifiers>>12u)&7u));
            src>>=4u;modifiers>>=4u;
        }
        vec3 rgb=operation(ops&15u,v[0],v[1],v[2]).rgb;
        uint alphaOp=(ops>>16u)&15u;
        float a=(ops&15u)==7u?rgb.r:operation(alphaOp,v[0].aaaa,v[1].aaaa,v[2].aaaa).a;
        // Quantize before scaling, including values fed back to later stages.
        vec4 stage=floor(clamp(vec4(rgb,a),0.,1.)*255.+.5)/255.;
        prev=clamp(vec4(stage.rgb*float(1u<<(scale&3u)),stage.a*float(1u<<((scale>>16u)&3u))),0.,1.);
        // Stage zero sees transparent black. Stage one sees the
        // initial colour, then each write reaches the next-but-one stage.
        delayed=pending;
        if(j<4u){
            if((updates&(1u<<j))!=0u)pending.rgb=prev.rgb;
            if((updates&(16u<<j))!=0u)pending.a=prev.a;
        }
    }
    return prev;
}
vec3 lightColor(uint word){
    return vec3((uvec3(word)>>uvec3(20,10,0))&255u)/255.;
}
float curve(uint start,float cosine){
    float x=clamp(cosine,0.,1.)*256.;
    uint i=min(255u,uint(x));
    uint v=rgba[start+i];
    float slope=float((v>>12)&2047u)*((v&0x800000u)!=0u?-1.:1.);
    // 12-bit base and signed 11-bit magnitude have distinct scales.
    return clamp(float(v&4095u)/4095.+slope*(x-float(i))/2047.,0.,1.);
}
vec4 directional(uint base,vec4 t){
    vec3 n=orientation/max(length(orientation),1.e-8);
    vec3 v=viewDirection/max(length(viewDirection),1.e-8);
    vec3 diffuse=lightColor(rgba[base+6u]),specular=vec3(0.);
    float rim=rgba[base+8u]!=0u?curve(rgba[base+5u],dot(n,v)):0.;
    for(uint i=0u;i<2u;i++){
        uint at=rgba[base+7u]+6u*i;
        vec3 l=vec3(unpackHalf2x16(rgba[at+4u]),unpackHalf2x16(rgba[at+5u]).x);
        l/=max(length(l),1.e-8);
        diffuse+=lightColor(rgba[at+2u])*max(dot(n,l),0.);
        vec3 h=l+v;
        h/=max(length(h),1.e-8);
        specular+=lightColor(rgba[at])*curve(rgba[base+4u],dot(n,h))+lightColor(rgba[at+1u])*rim;
    }
    lightProbe=diffuse;
    vec3 surface=min(t.rgb+t.a*min(specular,vec3(1.)),vec3(1.));
    return vec4(min(2.*surface*diffuse,vec3(1.)),t.a*tint.a);
}
#endif
vec4 combine(uint base,vec4 t0,vec4 t1,vec4 t2,vec4 diffuse,vec4 specular);
// Both titles use the same CMB normal reconstruction and three-light loop.
void cmbLighting(uint base,vec4 t0,vec4 t1,vec4 t2,out vec4 diffuse,out vec4 specular){
    diffuse=vec4(1.);
    specular=vec4(0.);
    uint lighting=rgba[base+2u];
    if((lighting&1u)!=0u){
        vec3 surface=vec3(0.,0.,1.);
        uint map=(lighting>>1)&3u;
        if(map!=0u){
            surface=2.*(map==1u?t0:map==2u?t1:t2).rgb-1.;
            if((lighting&8u)!=0u)
                surface.z=sqrt(max(0.,1.-dot(surface.xy,surface.xy)));
        }
        // The interpolated rotation has w=0. Use the whole sampled vector,
        // including the authored Z when reconstruction is disabled.
        vec3 q=orientation/max(length(orientation),1.e-8);
        vec3 n=2.*dot(q,surface)*q-surface;
        vec3 v=viewDirection/max(length(viewDirection),1.e-8);
        uint profile=(rgba[base+2u]>>9)&127u;
        vec3 kd=row(base+72u).rgb,ka=row(base+76u).rgb;
        vec3 ks=unpackUnorm4x8(rgba[base+11u]).rgb;
        vec3 light=unpackUnorm4x8(rgba[base+10u]).rgb;
        vec3 highlights=vec3(0.);
        bool enabled=false;
        for(uint i=0u;i<3u;++i){
            uint at=base+80u+12u*i;
            vec4 direction=row(at);
            if(direction.w!=1.)continue;
            enabled=true;
            vec3 energy=row(at+4u).rgb;
            float lambert=max(0.,dot(n,-direction.xyz));
            light+=ka*row(at+8u).rgb+kd*energy*lambert;
            vec3 h=v-direction.xyz;
            h/=max(length(h),1.e-8);
            if(lambert>0.){
#ifdef MM3D_RENDERER
                // MM supplies the specular products and live distribution tables.
                uint d0=rgba[base],d1=rgba[base+1u];
                vec3 a=unpackUnorm4x8(rgba[base+4u+2u*i]).rgb;
                vec3 b=unpackUnorm4x8(rgba[base+5u+2u*i]).rgb;
                highlights+=a*(d0==0u?1.:curve(d0-1u,dot(n,h)));
                if(d1!=0u)highlights+=b*curve(d1-1u,dot(n,v));
#else
                highlights+=energy*ks*distribution(profile,n,h,v);
#endif
            }
        }
        if(enabled){
            diffuse.rgb=clamp(light,0.,1.);
            specular.rgb=clamp(highlights,0.,1.);
        }
    }
}
vec4 shade(uint base,vec4 t0,vec4 t1,vec4 t2){
    vec4 diffuse,specular;
    cmbLighting(base,t0,t1,t2,diffuse,specular);
    return combine(base,t0,t1,t2,diffuse,specular);
}
vec4 combine(uint base,vec4 t0,vec4 t1,vec4 t2,vec4 diffuse,vec4 specular){
    vec4 prev=tint,saved=vec4(0.),pending=vec4(0.,0.,0.,1.);
    switch(rgba[base]){
#ifdef MM3D_RENDERER
        case 12u:case 13u:case 14u:return layered(base,t0,t1,t2);
        case 1u:{
            vec4 k=unpackUnorm4x8(rgba[base+4u]);
            vec3 layer=t1.rgb*t2.rgb;
            vec3 glow=min(layer*t0.rgb*float(1u<<rgba[base+6u]),vec3(1.));
            return vec4(glow*k.rgb,k.a*t0.a);
        }
        case 2u:{
            vec4 k=unpackUnorm4x8(rgba[base+4u]);
            return vec4(k.rgb*t0.rgb,k.a*t1.a);
        }
        case 3u:{
            vec3 mask=min(tint.rgb*t0.rgb*float(1u<<rgba[base+5u]),vec3(1.));
            return vec4(min(mask+t0.rrr*t1.rgb,vec3(1.)),tint.a*t0.a);
        }
        case 4u:return vec4(min(t0.rgb+t0.a*t1.rgb,vec3(1.)),tint.a*t0.a);
        case 10u:case 11u:{
            float opacity=tint.a*t2.g;
            if(rgba[base]==11u || rgba[base]==14u)opacity*=unpackUnorm4x8(rgba[base+4u]).a;
            return vec4(min(t0.rgb+t1.rgb+t2.rgb,vec3(1.))*tint.rgb,opacity);
        }
        case 5u:return directional(base,t0);
        case 8u:return vec4(tint.rgb*t0.rgb,tint.a*t0.a*t0.r);
        case 9u:{
            vec3 mask=1.-t0.rgb;
            float k=unpackUnorm4x8(rgba[base+4u]).a;
            float opacity=min(2.*mask.r*mask.g*mask.b,1.);
            return vec4(tint.rgb*t0.rgb,max(0.,opacity-k));
        }
        case 7u:return vec4(min(tint.rgb+t0.rgb,vec3(1.)),tint.a*t0.a);
        case 6u:{
            vec3 dye=unpackUnorm4x8(rgba[base+4u]).rgb;
            float alpha=unpackUnorm4x8(rgba[base+5u]).a;
            // Keep the base path's vertex approximation for primary
            // lighting. Clamp the doubled result before applying the dye.
            vec3 lit=clamp(2.*t0.rgb*tint.rgb,0.,1.);
            return vec4(lit*dye,t0.a*tint.a*alpha);
        }
#endif
        // Compiled material functions
        default:return t0*tint;
    }
}
bool alphaPass(uint func,float a,uint ref){
    uint v=uint(round(clamp(a,0.,1.)*255.));
    if(func==7u)return true;
    if(func==4u)return v>ref;
    if(func==1u)return v<ref;
    if(func==2u)return v==ref;
    if(func==3u)return v<=ref;
    if(func==5u)return v!=ref;
    return func==6u && v>=ref;
}
void applyFog(uint fog){
    if(fog!=0u){
        uint start=fog-1u;
        float z=rgba[start+1u]==2u?1.-gl_FragCoord.z:gl_FragCoord.z;
        float x=clamp(z,0.,1.)*128.;
        uint segment=min(uint(x),127u);
        uint entry=rgba[start+2u+segment];
        float a=float((entry>>13)&2047u);
        float slope=float(bitfieldExtract(int(entry),0,13));
        float amount=clamp((a+slope*(x-float(segment)))/2047.,0.,1.);
        result.rgb=mix(unpackUnorm4x8(rgba[start]).rgb,result.rgb,amount);
    }
}
#ifdef MM3D_RENDERER
// Catmull-Rom coverage reconstruction in the current MessageWindow cell.
// Limit overshoot to the nearest four samples, preserving thin outlines
// and authored half-tones even at non-integer display scales.
vec4 cubicWeights(float t){
    float t2=t*t,t3=t*t2;
    return vec4(-t+2.*t2-t3,2.-5.*t2+3.*t3,t+4.*t2-3.*t3,t3-t2)*.5;
}
vec4 glyphPixel(uint image,uint sampling,vec2 coord){
    vec2 pos=clamp(vec2(coord.x,1.-coord.y)*256.,vec2(0.),vec2(255.999,251.999));
    ivec2 cell=ivec2(pos)/ivec2(16,18)*ivec2(16,18);
    ivec2 base=ivec2(floor(pos-.5));
    vec2 f=fract(pos-.5);
    vec4 wx=cubicWeights(f.x),wy=cubicWeights(f.y);
    vec4 accum=vec4(0.),lo=vec4(1.),hi=vec4(0.),linear=vec4(0.);
    for(int y=0;y<4;++y){
        for(int x=0;x<4;++x){
            ivec2 at=clamp(base+ivec2(x-1,y-1),cell,cell+ivec2(15,17));
            vec4 sampleValue;
            if((sampling&16384u)!=0u)
                sampleValue=texelFetch(materials,ivec2(image&65535u,image>>16)+at,0);
            else sampleValue=unpackUnorm4x8(rgba[image+uint(at.y*256+at.x)]);
            accum+=sampleValue*wx[x]*wy[y];
            if(x>=1 && x<=2 && y>=1 && y<=2){
                lo=min(lo,sampleValue);hi=max(hi,sampleValue);
                linear+=sampleValue*(x==1?1.-f.x:f.x)*(y==1?1.-f.y:f.y);
            }
        }
    }
    vec4 value=mix(linear,clamp(accum,lo,hi),float(sampling&255u)*.01);
    if((sampling&4096u)!=0u)value=vec4(0.,0.,0.,value.r);
    return value;
}
#endif
#ifdef MM3D_RENDERER
// Keep authored alpha and discard tests so each stage has the same coverage.
void inspectStage(vec4 base,vec4 second,vec3 material){
    uint stage=(d.textureInfo.z>>18)&15u;
    if(stage==1u)result.rgb=base.rgb;
    if(stage==2u)result.rgb=tint.rgb;
    if(stage==3u)result.rgb=.5+.5*lightUnit(probeNormal);
    if(stage==4u)result.rgb=lightProbe;
    if(stage==5u)result.rgb=material;
    if(stage==10u)result.rgb=second.rgb;
    if(stage==11u){
        uint id=d.textureInfo.z>>22;
        result.rgb=vec3(id&255u,id>>8,(id*71u)&255u)/255.;
    }
    if(stage==12u)result.rgb=base.rgb*tint.rgb;
}
#endif
void main(){
    uint flags=d.textureInfo.w,sampling=d.textureInfo.y>>16;
    uvec2 size=d.textureInfo.yz&uvec2(65535u);
#ifdef MM3D_DIFFUSE
    uint base=(flags>>3)-1u;
    vec4 pixel=modelTexture(d.textureInfo.x,size,sampling,coord.xy,rgba[base+9u]);
    result=directDiffuse(base,pixel);
    if(!alphaPass(rgba[base+10u]>>16,result.a,sampling&255u))discard;
    vec3 beforeFog=result.rgb;
    applyFog(rgba[base+11u]);
    inspectStage(pixel,vec4(0.),beforeFog);
#elif defined(SARIA_SIMPLE)
    // AOT-selected opaque formulas never discard or use secondary layers.
    uint base=((flags>>2)&0x3ffffffu)-1u-((flags&0x80000000u)!=0u?44u:0u)-144u;
    vec2 uv0=coord.z!=0. ? coord.xy/coord.z : vec2(.5);
    vec4 t0=filtered(d.textureInfo.x,size,sampling,uv0,base+116u);
    result=combine(base,t0,vec4(1.),vec4(1.),vec4(1.),vec4(0.));
    applyFog(rgba[base+128u]);
#else
#ifndef SARIA_UI_ONLY
    if((flags&0x10000000u)!=0u){
        uint base=((flags>>2)&0x3ffffffu)-1u-((flags&0x80000000u)!=0u?44u:0u)-144u;
        uint s=base+40u,t=base+56u;
        vec2 uv0=coord.z!=0. ? coord.xy/coord.z : vec2(.5);
        vec4 texel=filtered(d.textureInfo.x,size,sampling,uv0,base+116u);
        vec4 t1=filtered(rgba[s],uvec2(rgba[s+1u],rgba[s+2u]),rgba[s+3u],otherCoords.xy,base+120u);
        vec4 t2=filtered(rgba[t],uvec2(rgba[t+1u],rgba[t+2u]),rgba[t+3u],otherCoords.zw,base+124u);
        result=shade(base,texel,t1,t2);
        if(!alphaPass(rgba[base+1u],result.a,sampling&255u))discard;
        uint fog=rgba[base+128u];
        applyFog(fog);
        return;
    }
#endif
#ifndef SARIA_SCENE_ONLY
#ifdef MM3D_EQUATIONS
    {
#else
    if((flags&1u)==0u && (flags>>3)!=0u){
#endif
        uint base=(flags>>3)-1u;
#ifdef MM3D_RENDERER
        vec4 t0=modelTexture(d.textureInfo.x,size,sampling,coord.xy,rgba[base+9u]);
#else
        vec4 t0=sampleLayer(d.textureInfo.x,size,sampling,coord.xy);
#endif
        vec4 t1=sampleLayer(rgba[base+1u],uvec2(rgba[base+2u],rgba[base+3u]),
                            rgba[base+10u],otherCoords.xy);
        vec4 t2=vec4(1.);
#ifdef MM3D_RENDERER
        if(rgba[base]==14u && rgba[base+8u]!=0u){
            uint third=rgba[base+8u];
            t2=sampleLayer(rgba[third],uvec2(rgba[third+1u],rgba[third+2u]),
                           rgba[third+3u],otherCoords.zw);
        }else if(rgba[base]==1u || rgba[base]==10u || rgba[base]==11u || rgba[base]==14u)
            t2=sampleLayer(rgba[base+1u],uvec2(rgba[base+2u],rgba[base+3u]),
                           rgba[base+10u],otherCoords.zw);
#endif
#ifdef MM3D_EQUATIONS
        result=layered(base,t0,t1,t2);
#else
        result=combine(base,t0,t1,t2,vec4(1.),vec4(0.));
#endif
        if(!alphaPass(rgba[base+10u]>>16,result.a,sampling&255u))discard;
        vec3 beforeFog=result.rgb;
        applyFog(rgba[base+11u]);
#ifdef MM3D_RENDERER
        inspectStage(t0,t1,beforeFog);
#endif
        return;
    }
#endif
    {
        vec4 pixel;
#ifdef MM3D_RENDERER
        if((sampling&32768u)!=0u && all(equal(size,uvec2(256u))))
            pixel=glyphPixel(d.textureInfo.x,sampling,coord.xy);
        else if((d.textureInfo.z&65536u)!=0u)
            pixel=modelTexture(d.textureInfo.x,size,sampling,coord.xy,0u);
        else
#endif
            pixel=sampleLayer(d.textureInfo.x,size,sampling,coord.xy);
        result=pixel*tint;
#ifdef MM3D_RENDERER
        inspectStage(pixel,vec4(0.),result.rgb);
#endif
        if(size.x!=0u && (flags&1u)!=0u && result.a<=float(sampling&255u)/255.)discard;
    }
#endif
}
