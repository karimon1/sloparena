#version 330 core
// SLOPARENA - soft-edged contact shadow.
#include "common/noise.glsl"
in vec2 vUV;
uniform float uStrength;
out vec4 fragColor;
void main() {
    float r = length(vUV * 2.0 - 1.0);
    float a = smoothstep(1.0, 0.3, r) * uStrength;
    if (a < 0.01) discard;
    fragColor = vec4(0.0, 0.0, 0.0, a * 0.75);
}
