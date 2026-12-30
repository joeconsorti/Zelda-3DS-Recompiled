// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(binding=0) uniform sampler2D scene;
layout(push_constant) uniform Filter {vec4 rect;float threshold;float radius;} pc;

// Apply the knee to each tap before averaging. Saturated fairy lights
// carry more energy than a luminance-only threshold would give them.
vec3 bright(vec2 at){
    vec3 c=textureLod(scene,at,0.).rgb;
    float peak=max(max(c.r,c.g),c.b);
    float value=mix(dot(c,vec3(.2126,.7152,.0722)),peak,.45);
    return c*smoothstep(pc.threshold-.12,pc.threshold+.15,value);
}
void main(){
    vec2 tap=.25*fwidth(uv);
    vec2 flip=vec2(tap.x,-tap.y);
    color=vec4(.25*(bright(uv+tap)+bright(uv-tap)+bright(uv+flip)+bright(uv-flip)),1.);
}
