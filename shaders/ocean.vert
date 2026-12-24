#version 450
// Ocean surface: Gerstner wave sum after GPU Gems ch.1 ("Effective Water
// Simulation from Physical Models"), ported from tuxalin/water-shader
// (MIT License, Copyright (c) 2017 tuxalin; waves.cginc/displacement.cginc),
// extended here with analytical normals from partial derivatives and
// Jacobian-determinant crest foam. Displacement runs in world space so wave
// lengths stay in metres regardless of entity scale.
// Frame UBO (set 0, binding 0) — layout copied from common.glsl; that header
// also declares the Material push block, and Vulkan allows only one push
// block per stage, so the ocean shaders declare the frame themselves.
#define MAX_LIGHTS 16
struct PointLight { vec4 posRadius; vec4 color; vec4 spot; };
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj; mat4 lightViewProj[3]; vec4 camPos; vec4 sunDir; vec4 sunColor; vec4 params;
    PointLight lights[MAX_LIGHTS]; ivec4 counts; vec4 cascade; vec4 giMin, giInv; vec4 mood; mat4 mirVP; vec4 mirP;
} F;
// deep.w carries time in seconds (push budget); wave = amplitude scale,
// base wavelength (m), speed, steepness; misc = fresnel, foam, opacity, reflectivity.
layout(push_constant) uniform Ocean { mat4 model; vec4 deep; vec4 shallow; vec4 wave; vec4 misc; } O;
layout(location = 0) in vec3 aPos;
layout(location = 0) out vec3 vPos;
layout(location = 1) out vec3 vNrm;
layout(location = 2) out float vFoam;
layout(location = 3) out float vH;
layout(location = 4) out float vT;
void main() {
    vec3 p = (O.model * vec4(aPos, 1.0)).xyz;
    float t = O.deep.w * O.wave.z;
    float ampScale = O.wave.x, len0 = O.wave.y, steep = O.wave.w;
    vec2 D[6] = vec2[6](vec2(1.0, 0.28), vec2(0.72, -0.69), vec2(-0.42, 0.91), vec2(0.95, -0.31), vec2(-0.83, -0.55), vec2(0.31, 1.0));
    float RL[6] = float[6](1.0, 0.53, 0.27, 0.14, 0.075, 0.04);
    float RA[6] = float[6](0.55, 0.34, 0.21, 0.12, 0.065, 0.035);
    vec3 pos = p;
    vec3 dpx = vec3(1.0, 0.0, 0.0), dpz = vec3(0.0, 0.0, 1.0);
    float totalA = 0.0;
    for (int i = 0; i < 6; i++) {
        vec2 d = normalize(D[i]);
        float len = max(len0 * RL[i], 0.5);
        float k = 6.2831853 / len;
        float A = ampScale * RA[i] * len0 * 0.06;
        float Q = clamp(steep / max(k * A, 1e-4), 0.0, 1.0);
        float w = sqrt(9.8 * k); // deep-water dispersion
        float f = k * dot(d, p.xz) - w * t;
        float s = sin(f), c = cos(f);
        float qa = Q * A;
        pos += vec3(qa * d.x * c, A * s, qa * d.y * c);
        dpx += vec3(-qa * k * d.x * d.x * s, A * k * d.x * c, -qa * k * d.y * d.x * s);
        dpz += vec3(-qa * k * d.x * d.y * s, A * k * d.y * c, -qa * k * d.y * d.y * s);
        totalA += A;
    }
    vec3 n = normalize(cross(dpz, dpx));
    if (n.y < 0.0) n = -n;
    float jac = dpx.x * dpz.z - dpx.z * dpz.x; // horizontal-area determinant; <1 where crests bunch up
    vFoam = clamp((0.35 - jac) * 1.6, 0.0, 1.0);
    vH = clamp(pos.y / max(totalA, 1e-4) * 0.5 + 0.5, 0.0, 1.0);
    vPos = pos; vNrm = n; vT = O.deep.w;
    gl_Position = F.viewProj * vec4(pos, 1.0);
}
