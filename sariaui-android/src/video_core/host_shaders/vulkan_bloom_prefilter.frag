// SPDX-License-Identifier: GPL-2.0-or-later
// Modified for Zelda 3DS Recompiled relative to SariaUI-v1.0.0. Project revision 2026-12-30.
#version 450 core

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(push_constant) uniform SourceRect {
    vec2 scale;
    vec2 offset;
};

void main() {
    vec2 size = vec2(textureSize(scene, 0));
    vec2 center = uv * size;
    vec2 footprint = fwidth(center);
    vec2 low = max(center - 0.5 * footprint, round(offset * size));
    vec2 high = min(center + 0.5 * footprint, round((offset + scale) * size));
    ivec2 first = ivec2(floor(low));
    ivec2 end = ivec2(ceil(high));

    // Preserve each highlight's contribution as it crosses a cell boundary.
    // Apply the brightness curve before averaging so thin bright edges survive.
    vec3 sum = vec3(0.0);
    ivec2 span = end - first;
    ivec2 pairs = (span + 1) / 2;
    // Gather four source texels per channel when it saves texture instructions.
    // The scalar path handles small footprints and narrow clipped rectangles.
    if (3 * pairs.x * pairs.y < span.x * span.y) {
        for (int y = first.y; y < end.y; y += 2) {
            vec2 row = vec2(y, y + 1);
            vec2 wy = max(vec2(0), min(high.yy, row + 1.0) - max(low.yy, row));
            for (int x = first.x; x < end.x; x += 2) {
                vec2 column = vec2(x, x + 1);
                vec2 wx = max(vec2(0), min(high.xx, column + 1.0) - max(low.xx, column));
                vec2 at = (vec2(x, y) + 1.0) / size;
                vec4 r = textureGather(scene, at, 0);
                vec4 g = textureGather(scene, at, 1);
                vec4 b = textureGather(scene, at, 2);
                vec4 brightness = 0.2126 * r + 0.7152 * g + 0.0722 * b;
                // Gather order starts at (x,y+1) and ends at (x,y).
                vec4 weight = wx.xyyx * wy.yyxx * smoothstep(vec4(0.62), vec4(0.94), brightness);
                sum += vec3(dot(r, weight), dot(g, weight), dot(b, weight));
            }
        }
    } else {
        for (int y = first.y; y < end.y; ++y) {
            float wy = min(float(y + 1), high.y) - max(float(y), low.y);
            for (int x = first.x; x < end.x; ++x) {
                float wx = min(float(x + 1), high.x) - max(float(x), low.x);
                vec3 rgb = texelFetch(scene, ivec2(x, y), 0).rgb;
                float brightness = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
                sum += rgb * smoothstep(0.62, 0.94, brightness) * (wx * wy);
            }
        }
    }
    vec2 area = high - low;
    color = vec4(sum / (area.x * area.y), 1.0);
}
