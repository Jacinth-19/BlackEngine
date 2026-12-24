#version 450
// Ocean shading: fresnel mix of body colour with the sky-cube reflection,
// sun glint, cheap animated detail normals and Jacobian crest foam.
// Wave displacement math lives in ocean.vert (tuxalin/water-shader, MIT).
// Frame UBO (set 0, binding 0) — layout copied from common.glsl; that header
// also declares the Material push block, and Vulkan allows only one push
// block per stage, so the ocean shaders declare the frame themselves.
#define MAX_LIGHTS 16
struct PointLight { vec4 posRadius; vec4 color; vec4 spot; };
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj; mat4 lightViewProj[3]; vec4 camPos; vec4 sunDir; vec4 sunColor; vec4 params;
    PointLight lights[MAX_LIGHTS]; ivec4 counts; vec4 cascade; vec4 giMin, giInv; vec4 mood; mat4 mirVP; vec4 mirP;
} F;
layout(set = 0, binding = 2) uniform samplerCube tEnv;
layout(push_constant) uniform Ocean { mat4 model; vec4 deep; vec4 shallow; vec4 wave; vec4 misc; } O;
layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vNrm;
layout(location = 2) in float vFoam;
layout(location = 3) in float vH;
layout(location = 4) in float vT;
layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oNormalDepth;
float hash12(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), f.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), f.x), f.y); }
void main() {
    vec3 N = normalize(vNrm);
    vec2 q = vPos.xz;
    float n1 = vnoise(q * 0.9 + vT * vec2(0.4, 0.25));
    float n2 = vnoise(q * 3.7 - vT * vec2(0.7, 0.3));
    N = normalize(N + vec3(n1 - 0.5, 0.0, n2 - 0.5) * 0.35); // wind detail ripple
    vec3 V = normalize(F.camPos.xyz - vPos);
    float ndv = clamp(dot(N, V), 0.0, 1.0);
    float fres = clamp(pow(1.0 - ndv, 5.0) * O.misc.x, 0.0, 1.0) * 0.92 + 0.02;
    vec3 R = reflect(-V, N);
    vec3 sky = textureLod(tEnv, R, 1.25).rgb;
    vec3 body = mix(O.deep.rgb, O.shallow.rgb, clamp(vH * 0.75 + (n1 - 0.5) * 0.25, 0.0, 1.0));
    vec3 col = mix(body, sky, fres * O.misc.w);
    vec3 L = normalize(F.sunDir.xyz);
    float ndl = clamp(dot(N, L), 0.0, 1.0);
    col += body * ndl * 0.3;
    vec3 H = normalize(L + V);
    col += F.sunColor.rgb * pow(clamp(dot(N, H), 0.0, 1.0), 520.0) * 2.2; // sun glitter path
    float foamPat = n1 * 0.6 + n2 * 0.4;
    float foamMask = smoothstep(1.15 - O.misc.y * 0.5, 1.7, vFoam * 1.6 + (foamPat - 0.5) * 0.7);
    col = mix(col, vec3(0.92, 0.96, 0.98), clamp(foamMask, 0.0, 1.0) * 0.85);
    oColor = vec4(col, O.misc.z);
    oNormalDepth = vec4(N * 0.5 + 0.5, distance(F.camPos.xyz, vPos));
}
