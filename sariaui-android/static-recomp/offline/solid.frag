// SPDX-License-Identifier: GPL-2.0-or-later
#version 450
layout(location=0) in vec4 tint;
layout(location=0) out vec4 color;
void main() {
    color=clamp(tint,0.0,1.0);
}
