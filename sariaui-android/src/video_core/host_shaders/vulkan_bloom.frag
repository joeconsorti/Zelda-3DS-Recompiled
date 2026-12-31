// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#version 450 core

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 0, binding = 0) uniform sampler2D highlights;
// Shared with the fullscreen triangle vertex shader.
layout(push_constant) uniform SourceRect {
    vec2 scale;
    vec2 offset;
    float axis;
};

void main() {
    vec2 half_texel = 0.5 / vec2(textureSize(highlights, 0));
    vec2 inset = min(half_texel, abs(scale) * 0.5);
    vec2 low = min(offset, offset + scale) + inset;
    vec2 high = max(offset, offset + scale) - inset;
    // A separable version of the same 7x7 binomial kernel. The horizontal
    // pass retains the input height so vertical bilinear sampling still
    // sees the same source rows and fractional offsets.
    vec2 step_uv = (axis < 0.5 ? dFdx(uv) : dFdy(uv)) * 0.65;
    const float weights[7] = float[](1., 6., 15., 20., 15., 6., 1.);
    vec3 glow = vec3(0);
    for (int i = -3; i <= 3; ++i) {
        vec2 p = clamp(uv + float(i) * step_uv, low, high);
        glow += textureLod(highlights, p, 0.).rgb * weights[i+3];
    }
    color = vec4(glow / 64., 1.);
}
