// Keep one sample site per texture, including the trilinear path. A discard
// depends on the original UV and sampler, which are identical for both taps.
vec4 filtered(uint image,uvec2 size,uint mode,vec2 uv,uint mip){
    vec2 dx=dFdx(uv)*vec2(size),dy=dFdy(uv)*vec2(size);
    if(size.x==0u)return vec4(1.);
#ifndef SARIA_SIMPLE
    if(((mode&768u)==768u && (uv.x<0. || uv.x>1.)) ||
       ((mode&3072u)==3072u && (uv.y<0. || uv.y>1.)))discard;
#endif
    uint options=rgba[mip+2u];
    float lod=0.;
    if(options!=0u){
        float bias=uintBitsToFloat(rgba[mip+3u]);
        lod=clamp(.5*log2(max(max(dot(dx,dx),dot(dy,dy)),1.e-12))+bias,0.,float(options&255u));
        if(lod>0. && (options&512u)!=0u)mode&=~8192u;
        if((options&256u)==0u)lod=floor(lod+.5);
    }
    vec4 resultColor=vec4(0.);
    uint last=uint(ceil(lod));
    for(uint level=uint(lod);level<=last;++level){
        uint ptr=image,flags=mode;
        if(level!=0u){
            ptr=rgba[mip];
            uint atlas=options&16384u;
            flags=(mode&~16384u)|atlas;
            for(uint i=1u;i<level;++i)
                ptr+=atlas!=0u ? ((size.y>>i)+2u)<<16 : (size.x>>i)*(size.y>>i);
        }
        vec4 c=sampleLayer(ptr,size>>level,flags,uv);
        resultColor=level==uint(lod)?c:mix(resultColor,c,fract(lod));
    }
    return resultColor;
}
