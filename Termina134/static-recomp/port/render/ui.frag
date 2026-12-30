// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec4 tint;
layout(location=1) in vec3 coord;
layout(location=2) in vec4 otherCoords;
layout(location=3) in vec3 orientation;
layout(location=4) in vec3 viewDirection;
layout(location=0) out vec4 result;
layout(push_constant) uniform Draw {
    vec4 projection[4];
    vec4 model[3];
    uvec4 textureInfo;
} d;
layout(std430,binding=0) readonly buffer Images { uint rgba[]; };
layout(binding=1) uniform sampler2D materials;
#if defined(TERMINA_CMB10) && defined(SARIA_UI_ONLY)
layout(binding=2) uniform sampler2D previousScene;
#endif
// Transient images and oversized working sets share the native pixel
// buffer. At most one adjacent texel per axis can cross an image edge.
vec4 fetchPixel(uint image,ivec2 p,ivec2 size,uint s,uint t){
    p.x=s==0u ? (p.x+size.x)%size.x : clamp(p.x,0,size.x-1);
    p.y=t==0u ? (p.y+size.y)%size.y : clamp(p.y,0,size.y-1);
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
#ifdef TERMINA_CMB10
    // MM stores 256 distribution samples per curve at the head of the
    // frame data. Two normalized 16-bit samples per word.
    uint table=(key&63u)|((key>>1)&448u);
    if((key&1024u)!=0u)x=clamp(dot(v,h),0.,1.)*256.;
    if(table==0u)return 1.;
    uint index=(table-1u)*256u+uint(min(x,255.));
    vec2 pair=unpackUnorm2x16(rgba[index/2u]);
    if((index&1u)==0u)return mix(pair.x,pair.y,fract(x));
    if((index&255u)==255u)return pair.y;
    return mix(pair.y,unpackUnorm2x16(rgba[index/2u+1u]).x,fract(x));
#else
    switch(key&63u){
        // Compiled distribution curves
        default:return 1.;
    }
#endif
}
vec4 combine(uint base,vec4 t0,vec4 t1,vec4 t2,vec4 diffuse,vec4 specular);
vec4 shade(uint base,vec4 t0,vec4 t1,vec4 t2){
    vec4 diffuse=vec4(1.),specular=vec4(0.);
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
        uint profile=(lighting>>9)&127u;
#ifdef TERMINA_CMB10
        profile|=(lighting&240u)<<3;
#endif
        vec3 kd=row(base+72u).rgb,ka=row(base+76u).rgb;
        vec3 ks=unpackUnorm4x8(rgba[base+11u]).rgb;
        vec3 light=unpackUnorm4x8(rgba[base+10u]).rgb;
        vec3 highlights=vec3(0.);
        bool enabled=false;
#ifdef TERMINA_CMB10
        // Clock Town can enable four lights. Preserve the fixed layout
        // of the Saria record and store the fourth just before it.
        uint count=(rgba[base+1u]&256u)!=0u?4u:3u;
#else
        const uint count=3u;
#endif
        for(uint i=0u;i<count;++i){
            uint at=i==3u?base-12u:base+80u+12u*i;
            vec4 direction=row(at);
            if(direction.w==0.)continue;
            enabled=true;
            vec3 energy=row(at+4u).rgb;
#ifdef TERMINA_CMB10
            if(direction.w<0.){
                // viewDirection is the negated eye-space surface position.
                vec3 delta=-viewDirection-direction.xyz;
                float r2=dot(delta,delta);
                float q=clamp(1.-r2*direction.w*direction.w,0.,1.);
                energy*=q*q;
                direction.xyz=delta*inversesqrt(max(r2,1.e-6));
            }
#endif
            float lambert=max(0.,dot(n,-direction.xyz));
            light+=ka*row(at+8u).rgb+kd*energy*lambert;
            vec3 h=v-direction.xyz;
            h/=max(length(h),1.e-8);
            if(lambert>0.)highlights+=energy*ks*distribution(profile,n,h,v);
        }
        if(enabled){
            diffuse.rgb=clamp(light,0.,1.);
            specular.rgb=clamp(highlights,0.,1.);
        }
    }
    return combine(base,t0,t1,t2,diffuse,specular);
}
vec4 combine(uint base,vec4 t0,vec4 t1,vec4 t2,vec4 diffuse,vec4 specular){
    vec4 prev=tint,saved=vec4(0.),pending=vec4(0.,0.,0.,1.);
    switch(rgba[base]){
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
void main(){
    uint flags=d.textureInfo.w,sampling=d.textureInfo.y>>16;
    uvec2 size=d.textureInfo.yz&uvec2(65535u);
#ifdef SARIA_SIMPLE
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
        if(!alphaPass(rgba[base+1u]&7u,result.a,sampling&255u))discard;
        uint fog=rgba[base+128u];
        applyFog(fog);
        return;
    }
#endif
#ifndef SARIA_SCENE_ONLY
    if((flags&1u)==0u && (flags>>3)!=0u){
        uint base=(flags>>3)-1u;
        vec4 t0;
#if defined(TERMINA_CMB10) && defined(SARIA_UI_ONLY)
        // The upper display is rotated in the guest texture and padded
        // to 256x256. The native history already has screen orientation.
        if((rgba[base+10u]&32768u)!=0u){
            vec2 uv=(vec2(1.)-coord.yx)*256.-vec2(0.,17.);
            t0=textureLod(previousScene,clamp(uv/vec2(199.,239.),0.,1.),0.);
        }else
#endif
        t0=sampleLayer(d.textureInfo.x,size,sampling,coord.xy);
        vec4 t1=sampleLayer(rgba[base+1u],uvec2(rgba[base+2u],rgba[base+3u]),
                            rgba[base+10u],otherCoords.xy);
        result=combine(base,t0,t1,vec4(1.),vec4(1.),vec4(0.));
        if(!alphaPass(rgba[base+10u]>>16,result.a,sampling&255u))discard;
        applyFog(rgba[base+11u]);
        return;
    }
#endif
    {
        result=sampleLayer(d.textureInfo.x,size,sampling,coord.xy)*tint;
        if(size.x!=0u && (flags&1u)!=0u && result.a<=float(sampling&255u)/255.)discard;
    }
#endif
}
