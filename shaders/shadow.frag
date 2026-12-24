#version 450
#include "common.glsl"
layout(location = 3) in vec2 vUV; layout(location = 4) in vec4 vCol; layout(set = 1, binding = 0) uniform sampler2D tAlbedo;
void main() { if (texture(tAlbedo, vUV).a * vCol.a < 0.4) discard; }
