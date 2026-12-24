#version 450
#include "common.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec2 aUV; layout(location = 2) in vec2 aNUv; layout(location = 3) in vec4 aCol;
layout(location = 0) out vec2 vUV; layout(location = 1) out vec2 vNUv; layout(location = 2) out vec4 vCol; layout(location = 3) out vec3 vWPos;
void main() { gl_Position = F.viewProj * vec4(aPos, 1.0); vUV = aUV; vNUv = aNUv; vCol = aCol; vWPos = aPos; }
