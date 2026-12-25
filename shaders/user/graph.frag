#version 450
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D tAlbedo;
layout(set = 1, binding = 1) uniform sampler2D tNormal;
layout(set = 1, binding = 2) uniform sampler2D tORM;
layout(set = 1, binding = 5) uniform sampler2D tGraph;
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNrm; layout(location = 2) in vec4 vTan;
layout(location = 3) in vec2 vUV; layout(location = 4) in vec4 vCol; layout(location = 5) in vec3 vMR; layout(location = 6) flat in float vFlash;
layout(location = 0) out vec4 oColor; layout(location = 1) out vec4 oNormalDepth;
void main() {
    vec4 graphPx = texture(tGraph, vUV);
    float amt = clamp(graphPx.a, 0., 1.);
    vec4 baseTex = texture(tAlbedo, vUV);
    vec3 base = mix(baseTex.rgb * vCol.rgb, graphPx.rgb * vCol.rgb, amt) * M.base.rgb;
    vec3 orm = texture(tORM, vUV).rgb;
    float rough = clamp(orm.g * vMR.x * M.mr.x, 0.045, 1.0);
    float metal = clamp(orm.b * vMR.y * M.mr.y, 0.0, 1.0);
    vec3 N = normalize(vNrm); vec3 V = normalize(F.camPos.xyz - vPos);
    float ndv = clamp(dot(N, V), 0., 1.);
    float fr = pow(1. - ndv, 2.05);
    vec3 herd = mix(vec3(0.973, 0.953, 0.914), vec3(0.941, 0.906, 0.839), fr * 0.45);
    base = mix(base, herd * vCol.rgb * M.base.rgb, fr * 0.45 * amt + fr * 0.45 * (1. - amt));
    float alpha = clamp(mix(M.base.a, clamp(mix(0.42, 0.86, fr) + 0.03, 0.36, 0.94), amt), 0., 1.);
    oColor = vec4(base + (M.fx.z > 0.5 ? F.globals[int(M.fx.z - 0.5)].rgb * M.fx.w : vec3(0.0)), alpha);
    oNormalDepth = vec4(N * 0.5 + 0.5, distance(F.camPos.xyz, vPos));
}
