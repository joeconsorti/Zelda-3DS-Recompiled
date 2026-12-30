// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
layout(binding=0) uniform sampler2D resolved;
layout(push_constant) uniform Params {
    vec4 rect;
    float exposure;
    float radius;
    uint biasColor;
    uint coefficients;
    uint tint;
} pc;
vec3 quantize(vec3 v){return round(clamp(v,0.,1.)*255.)/255.;}
void main(){
    float strength=pc.exposure>0.?pc.exposure:1.;
    vec3 src=textureLod(resolved,uv,0.).rgb*strength;
    if(pc.biasColor!=0u){
        vec4 bias=unpackUnorm4x8(pc.biasColor);
        vec4 tint=unpackUnorm4x8(pc.tint);
        vec3 coeff=unpackUnorm4x8(pc.coefficients).rgb;
        vec3 shifted=quantize(src*bias.rgb+bias.aaa);
        vec3 gray=quantize(vec3(4.*dot(shifted-.5,coeff-.5)));
        src=quantize(mix(src,quantize(gray*tint.rgb),tint.a));
    }
    result=vec4(src,1.);
}
