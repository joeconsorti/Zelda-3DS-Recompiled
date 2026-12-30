// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 result;
layout(binding=0) uniform sampler2D resolved;
void main(){
    result=vec4(textureLod(resolved,uv,0.).rgb,1.);
}
