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
void main(){
    vec4 v=vec4(position,1.0);
    vec4 p=vec4(dot(v,d.model[0]),dot(v,d.model[1]),dot(v,d.model[2]),1);
    uint flags=d.textureInfo.w;
    uint palette=(flags&1u)!=0u ? (flags>>2)&0x3ffffffu : 0u;
    uint ui=(flags&1u)==0u ? flags>>3 : 0u;
    uint uiLights=ui!=0u ? words[ui+11u] : 0u;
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
            if(lit || material)n+=weights[j]*vec3(dot(normal.xyz,x.xyz),dot(normal.xyz,y.xyz),dot(normal.xyz,z.xyz));
            total+=weights[j];
        }
        if(total>0.)p.xyz=positionSum/total;
    }else if(lit || material){
        n=vec3(dot(normal.xyz,d.model[0].xyz),dot(normal.xyz,d.model[1].xyz),dot(normal.xyz,d.model[2].xyz));
    }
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
            if(direction.w==0.)continue;
            vec4 product=diffuse*row(base+4u);
            if(material && direction.w<0.){
                vec3 delta=p.xyz-direction.xyz;
                float r2=dot(delta,delta);
                float q=clamp(1.-r2*direction.w*direction.w,0.,1.);
                product.rgb*=q*q;
                direction.xyz=delta*inversesqrt(max(r2,1.e-6));
            }
            light.rgb+=ambient.rgb*row(base+8u).rgb+max(dot(n,-direction.xyz),0.)*product.rgb;
            light.a+=product.a;
        }
        if(uiLights!=0u || (flags&0x40000000u)!=0u)light*=color;
        tint=clamp(light,0.,1.);
    }
    coord=vec3(uv,1.);
    otherCoords=vec4(uv1,0.,0.);
    // CMB fragment lighting interpolates a rotation with w=0. At the
    // south pole the vertex program selects the X axis explicitly.
    float halfZ=.5*(1.+n.z);
    orientation=halfZ>0.?vec3(.5*n.xy*inversesqrt(halfZ),sqrt(halfZ)):vec3(1.,0.,0.);
    viewDirection=vec3(0);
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
