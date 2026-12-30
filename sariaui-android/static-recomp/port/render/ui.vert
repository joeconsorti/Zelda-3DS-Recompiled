// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec3 position;
layout(location=1) in vec4 color;
layout(location=2) in vec2 uv;
layout(location=3) in uvec4 joints;
layout(location=4) in vec4 weights;
layout(location=5) in vec4 normal;
layout(location=6) in vec2 uv1;
layout(std430,binding=0) readonly buffer Poses { uint words[]; };
vec4 row(uint i){
    return uintBitsToFloat(uvec4(words[i],words[i+1],words[i+2],words[i+3]));
}
layout(push_constant) uniform Draw {
    vec4 projection[4];
    vec4 model[3];
    uvec4 textureInfo;
} d;
layout(location=0) out vec4 tint;
layout(location=1) out vec3 coord;
layout(location=2) out vec4 otherCoords;
layout(location=3) out vec3 orientation;
layout(location=4) out vec3 viewDirection;
#ifdef MM3D_RENDERER
layout(location=5) out vec3 probeNormal;
layout(location=6) flat out vec3 sceneAmbient;
layout(location=7) flat out vec3 lightDir0;
layout(location=8) flat out vec3 lightRGB0;
layout(location=9) flat out vec3 lightDir1;
layout(location=10) flat out vec3 lightRGB1;
#endif
vec3 texCoord(uint layer,uint slot,vec3 n,vec3 viewN,vec3 viewP){
    uint samplerFlags=words[layer+3u];
    uint method=samplerFlags>>24;
    vec4 src=vec4(((samplerFlags>>16)&255u)==1u?uv1:uv,0.,1.);
    if(method==3u)src=vec4(n.xy*.5+.5,1.,1.);
    if(method==4u)src=vec4(viewP,1.);
    vec2 p=vec2(dot(row(layer+4u),src),dot(row(layer+8u),src));
    if(method==4u){
        vec4 z=row(layer+12u);
        // Slot zero passes a homogeneous coordinate to the fragment
        // sampler. Slot two performs the signed divide at each vertex.
        float q=dot(src,z);
        if(slot==0u)return vec3(p+.5*q,q);
        if(slot==2u)return vec3(q!=0. ? .5-p/q : vec2(.5),1.);
        // Projector slot 1 compares both tests against f93.x (zero).
        // The original f95.w offset is 32, applied before interpolation.
        if(dot(viewN,z.xyz)<=0. || q>0.)
            p+=mix(vec2(32.),vec2(-32.),lessThanEqual(p,vec2(0.)));
        p+=.5;
    }
    return vec3(p,1.);
}
vec3 cmbRotation(vec3 n){
    float halfZ=.5*(1.+n.z);
    return halfZ>0.?vec3(.5*n.xy*inversesqrt(halfZ),sqrt(halfZ)):vec3(1.,0.,0.);
}
void main(){
    vec4 v=vec4(position,1.0);
    vec4 p=vec4(dot(v,d.model[0]),dot(v,d.model[1]),dot(v,d.model[2]),1);
    uint flags=d.textureInfo.w;
    uint palette=(flags&1u)!=0u ? (flags>>2)&0x3ffffffu : 0u;
    uint ui=(flags&1u)==0u ? flags>>3 : 0u;
#ifdef MM3D_RENDERER
    bool mesh=(d.textureInfo.z&131072u)!=0u;
    uint state=ui+24u;
    uint attr=mesh?words[state+11u]:0u;
    vec3 direction=normal.xyz;
    if(mesh){
        palette=words[state];
        v.xyz*=uintBitsToFloat(words[state+1u]);
        if((attr&1u)!=0u)direction=row(state+8u).xyz;
        if(palette==0u)p.xyz=vec3(dot(v,d.model[0]),dot(v,d.model[1]),dot(v,d.model[2]));
    }
#else
    vec3 direction=normal.xyz;
#endif
    uint uiLights=ui!=0u ? words[ui+11u] : 0u;
#ifdef MM3D_RENDERER
    sceneAmbient=vec3(1.);
    lightDir0=lightDir1=lightRGB0=lightRGB1=vec3(0.);
    bool ootLight=(uiLights&0xc0000000u)==0xc0000000u;
    if(!ootLight && ui>=16u && (uiLights&0x80000000u)!=0u){
        sceneAmbient=row(ui-16u).xyz;
        lightDir0=row(ui-13u).xyz;
        lightRGB0=row(ui-10u).xyz;
        lightDir1=row(ui-7u).xyz;
        lightRGB1=row(ui-4u).xyz;
    }
#endif
    // Fragment light blocks have no vertex colour or alpha products.
    if((uiLights&0x80000000u)!=0u)uiLights=0u;
    bool lit=(flags&0x80000000u)!=0u || uiLights!=0u;
    bool material=(flags&0x10000000u)!=0u;
    vec3 n=vec3(0);
    if(palette!=0u && (flags&0x20000000u)==0u){
        vec3 positionSum=vec3(0);
        float total=0;
        for(int j=0;j<4;j++){
            if(weights[j]==0.)continue;
            uint i=palette-1u+joints[j]*12u;
            vec4 x=row(i), y=row(i+4), z=row(i+8);
            positionSum+=weights[j]*vec3(dot(v,x),dot(v,y),dot(v,z));
#ifdef MM3D_RENDERER
            if(mesh || lit || material)
#else
            if(lit || material)
#endif
                n+=weights[j]*vec3(dot(direction,x.xyz),dot(direction,y.xyz),dot(direction,z.xyz));
            total+=weights[j];
        }
        if(total>0.)p.xyz=positionSum/total;
    }else if(lit || material){
        n=vec3(dot(normal.xyz,d.model[0].xyz),dot(normal.xyz,d.model[1].xyz),dot(normal.xyz,d.model[2].xyz));
    }
#ifdef MM3D_RENDERER
    if(mesh){
        if(palette!=0u)p.xyz=vec3(dot(p,d.model[0]),dot(p,d.model[1]),dot(p,d.model[2]));
        else n=direction;
    }
#endif
    if(dot(n,n)>0.)n=normalize(n);
    uint materialBase=material?palette-1u-(lit?44u:0u)-144u:0u;
    if(ui!=0u){
        vec4 x=row(ui+12u),y=row(ui+16u),z=row(ui+20u);
        p=vec4(dot(x,p),dot(y,p),dot(z,p),1.);
        n=vec3(dot(x.xyz,n),dot(y.xyz,n),dot(z.xyz,n));
    }
    if(material){
        // The original CMB vertex program applies rows 4..6 to the
        // skinned position and the normalized normal before projection.
        vec4 x=row(materialBase+132u),y=row(materialBase+136u),z=row(materialBase+140u);
        p=vec4(dot(x,p),dot(y,p),dot(z,p),1.);
        n=vec3(dot(x.xyz,n),dot(y.xyz,n),dot(z.xyz,n));
    }
    gl_Position=vec4(-dot(p,d.projection[1]),-dot(p,d.projection[0]),
                     -dot(p,d.projection[2]),dot(p,d.projection[3]));
#ifdef SARIA_CASTER
    return;
#else
    tint=color;
    if(lit){
        uint start=uiLights!=0u ? uiLights-1u : palette-1u-44u;
        vec4 diffuse=row(start), ambient=row(start+4u);
        vec4 light=vec4(0);
        for(uint i=0u;i<3u;++i){
            uint base=start+8u+i*12u;
            vec4 direction=row(base);
            if(direction.w!=1.)continue;
            vec4 product=diffuse*row(base+4u);
            light.rgb+=ambient.rgb*row(base+8u).rgb+max(dot(n,-direction.xyz),0.)*product.rgb;
            light.a+=product.a;
        }
        if(uiLights!=0u || (flags&0x40000000u)!=0u)light*=color;
        tint=clamp(light,0.,1.);
    }
    coord=vec3(uv,1.);
    otherCoords=vec4(uv1,0.,0.);
#ifdef MM3D_RENDERER
    if(mesh){
        tint=color*row(state+4u);
        if((attr&8u)!=0u)tint.a=uintBitsToFloat(words[state+7u]);
        vec2 raw=(attr&2u)!=0u?row(state+12u).xy:uv;
        vec2 aux=(attr&4u)!=0u?uv1:raw;
        vec2 scales=row(state).zw;
        vec2 a=raw*scales.x;
        vec2 b=(attr&16u)!=0u?n.xy*.5+.5:aux*scales.y;
        vec2 c=(attr&32u)!=0u?n.xy*.5+.5:aux*scales.y;
        for(uint i=0u;i<2u;++i){
            vec4 x=row(state+16u+4u*i), y=row(state+24u+4u*i), z=row(state+32u+4u*i);
            coord[i]=dot(a,x.xy)+x.w;
            otherCoords[i]=dot(b,y.xy)+y.w;
            otherCoords[i+2u]=dot(c,z.xy)+z.w;
        }
        if((attr&64u)!=0u){coord.xy=vec2(0.);otherCoords=vec4(0.);}
    }else if(ui!=0u){
        uint mode=words[ui-1u];
        if(mode==1u || mode==10u || mode==11u || mode==14u)otherCoords.zw=color.xy;
        if(mode==10u || mode==11u || mode==14u)tint=vec4(joints)/255.;
    }
#endif
    // CMB fragment lighting interpolates a rotation with w=0. At the
    // south pole the vertex program selects the X axis explicitly.
    orientation=cmbRotation(n);
    viewDirection=vec3(0);
#ifdef MM3D_RENDERER
    probeNormal=mesh?vec3(dot(n,d.model[0].xyz),dot(n,d.model[1].xyz),dot(n,d.model[2].xyz)):normal.xyz;
    if(ui!=0u && (words[ui-1u]==5u || (words[ui-1u]>=12u && words[ui-1u]<=14u))){
        vec3 local=mesh?n:normal.xyz;
        orientation=vec3(dot(local,d.model[0].xyz),dot(local,d.model[1].xyz),dot(local,d.model[2].xyz));
        if(ootLight){
            vec3 unit=orientation/max(length(orientation),1.e-8);
            orientation=cmbRotation(unit);
        }
        viewDirection=-p.xyz;
    }
#endif
    if(material){
        uint base=materialBase;
        if(!lit && (words[base+2u]&256u)!=0u)tint=row(base+72u);
        vec4 x=row(base+12u),y=row(base+16u),z=row(base+20u);
        vec3 viewP=vec3(dot(x,p),dot(y,p),dot(z,p));
        vec3 viewN=vec3(dot(x.xyz,n),dot(y.xyz,n),dot(z.xyz,n));
        viewDirection=-p.xyz;
        coord=texCoord(base+24u,0u,n,viewN,viewP);
        otherCoords.xy=texCoord(base+40u,1u,n,viewN,viewP).xy;
        otherCoords.zw=texCoord(base+56u,2u,n,viewN,viewP).xy;
    }
#endif
}
