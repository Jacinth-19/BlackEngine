#version 450
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D tex;
layout(location = 0) in vec2 vUV; layout(location = 1) in vec2 vNUv; layout(location = 2) in vec4 vCol; layout(location = 3) in vec3 vWPos;
layout(location = 0) out vec4 oColor; layout(location = 1) out vec4 oND;
void main() { vec4 t = texture(tex, vUV); vec4 c = vec4(t.rgb * vCol.rgb, t.a * vCol.a); if (c.a < 0.003) discard; oColor = c; oND = vec4(0.5, 0.5, 1.0, distance(F.camPos.xyz, vWPos)); }
