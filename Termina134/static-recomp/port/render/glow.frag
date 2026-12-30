// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(binding=0) uniform sampler2D image;
layout(push_constant) uniform Filter {vec4 rect;float axis;float radius;} pc;
void main(){
    // Five bilinear fetches approximate a nine-tap separable Gaussian.
    // Express radius in screen space, independent of the glow target.
    vec2 stepUV=(pc.axis<.5?dFdx(uv):dFdy(uv))*pc.radius;
    vec2 inner=stepUV*1.3846154,outer=stepUV*3.2307692;
    vec3 rgb=.227027*textureLod(image,uv,0.).rgb;
    rgb+=.316216*(textureLod(image,uv+inner,0.).rgb+textureLod(image,uv-inner,0.).rgb);
    rgb+=.070270*(textureLod(image,uv+outer,0.).rgb+textureLod(image,uv-outer,0.).rgb);
    color=vec4(rgb,1.);
}
