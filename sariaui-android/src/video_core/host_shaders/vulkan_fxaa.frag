// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#version 450 core

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(push_constant) uniform SourceRect {
    vec2 scale;
    vec2 offset;
    float strength;
};

float luma(vec3 rgb) {
    return dot(rgb, vec3(0.299, 0.587, 0.114));
}

vec3 sampleScene(vec2 position, vec2 texel) {
    // The guest framebuffer can occupy a subrectangle of a larger image.
    return textureLod(scene, clamp(position, offset + 0.5 * texel,
                                   offset + scale - 0.5 * texel), 0.0).rgb;
}

void main() {
    ivec2 extent = textureSize(scene, 0);
    vec2 texel = 1.0 / vec2(extent);
    // The FXAA scratch pass matches the integer-sized source rectangle 1:1.
    // Its initial five taps already hit texel centers; filtering is needed
    // only for the fractional samples along the detected edge.
    ivec2 origin = ivec2(round(offset * vec2(extent)));
    ivec2 last = origin + ivec2(round(scale * vec2(extent))) - 1;
    ivec2 px = origin + ivec2(gl_FragCoord.xy);
    ivec2 lo = max(px - 1, origin);
    ivec2 hi = min(px + 1, last);
    vec3 center = texelFetch(scene, px, 0).rgb;
    float nw = luma(texelFetch(scene, lo, 0).rgb);
    float ne = luma(texelFetch(scene, ivec2(hi.x, lo.y), 0).rgb);
    float sw = luma(texelFetch(scene, ivec2(lo.x, hi.y), 0).rgb);
    float se = luma(texelFetch(scene, hi, 0).rgb);
    float mid = luma(center);
    float low = min(mid, min(min(nw, ne), min(sw, se)));
    float high = max(mid, max(max(nw, ne), max(sw, se)));
    if (high - low < max(1.0 / 24.0, high / 8.0)) {
        color = vec4(center, 1.0);
        return;
    }

    // Filter along the local edge. Limit the span to preserve narrow details.
    vec2 direction = vec2(sw + se - nw - ne, nw + sw - ne - se);
    float bias = max((nw + ne + sw + se) / 32.0, 1.0 / 128.0);
    direction /= min(abs(direction.x), abs(direction.y)) + bias;
    vec2 span = clamp(direction, vec2(-8.0), vec2(8.0)) * texel;
    vec3 inner = 0.5 * (sampleScene(uv - span / 6.0, texel) + sampleScene(uv + span / 6.0, texel));
    vec3 wide = 0.5 * inner + 0.25 * (sampleScene(uv - span * 0.5, texel) + sampleScene(uv + span * 0.5, texel));
    float brightness = luma(wide);
    vec3 filtered = brightness < low || brightness > high ? inner : wide;
    color = vec4(mix(center, filtered, clamp(strength, 0.0, 1.0)), 1.0);
}
