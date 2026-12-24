#version 450
#include "common.glsl"
layout(location = 0) out vec4 oColor; layout(location = 1) out vec4 oNormalDepth;
void main() { oColor = vec4(M.base.rgb, 1.0); oNormalDepth = vec4(0.5, 1.0, 0.5, 100000.0); }
