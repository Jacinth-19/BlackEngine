#version 450
#include "common.glsl"
layout(std430, set = 0, binding = 4) readonly buffer Instances { Instance I[]; };
layout(set = 2, binding = 0) uniform sampler2D tPos;
layout(set = 2, binding = 1) uniform sampler2D tNT;
layout(std140, set = 2, binding = 2) uniform VatInfo { vec4 dims; vec4 anim; } V; // dims: texW texH vertCount frameCount | anim: fps
layout(location = 0) in vec3 aPos; layout(location = 1) in vec4 aNrm; layout(location = 2) in vec4 aTan; layout(location = 3) in vec2 aUV;
layout(location = 4) in vec4 aCol; layout(location = 5) in vec4 aMR; layout(location = 6) in uvec4 aJ; layout(location = 7) in vec4 aW; layout(location = 8) in vec4 aBlink;
layout(location = 0) out vec3 vPos; layout(location = 1) out vec3 vNrm; layout(location = 2) out vec4 vTan; layout(location = 3) out vec2 vUV; layout(location = 4) out vec4 vCol; layout(location = 5) out vec3 vMR; layout(location = 6) flat out float vFlash;
layout(location = 7) flat out float vFade;
invariant gl_Position;
vec3 octDec(vec2 u) { u = u * 2.0 - 1.0; vec3 n = vec3(u.x, u.y, 1.0 - abs(u.x) - abs(u.y)); if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0); return normalize(n); }
void vatFetch(float ft, uint vid, out vec3 pos, out vec3 nrm, out vec3 tan3) {
    float fc = V.dims.w; float f0 = floor(ft); float fr = fract(ft);
    pos = vec3(0.0); nrm = vec3(0.0); tan3 = vec3(0.0);
    for (int k = 0; k < 2; k++) {
        float f = mod(f0 + float(k), fc);
        uint idx = uint(f) * uint(V.dims.z) + vid;
        vec2 uv = (vec2(float(idx % uint(V.dims.x)), float(idx / uint(V.dims.x))) + 0.5) / V.dims.xy;
        vec3 p = textureLod(tPos, uv, 0.0).xyz;
        vec4 nt = textureLod(tNT, uv, 0.0);
        float w = k == 0 ? 1.0 - fr : fr;
        pos += p * w; nrm += octDec(nt.rg) * w; tan3 += octDec(nt.ba) * w;
    }
    nrm = normalize(nrm); tan3 = normalize(tan3);
}
void main() {
    Instance inst = I[gl_InstanceIndex]; mat4 m = inst.model;
    float ft = mod(F.params.z * V.anim.x * inst.misc.y + inst.misc.x * V.dims.w, V.dims.w);
    vec3 p, nb, tb; vatFetch(ft, gl_VertexIndex, p, nb, tb);
#ifdef SHADOW
    gl_Position = F.lightViewProj[M.mode.w] * m * vec4(p, 1.0);
    vUV = aUV; vCol = aCol; vFade = 1.0;
#else
    vec4 w = m * vec4(p, 1.0); gl_Position = F.viewProj * w;
    vec3 sx = vec3(dot(m[0].xyz, m[0].xyz), dot(m[1].xyz, m[1].xyz), dot(m[2].xyz, m[2].xyz));
    vPos = w.xyz;
    vNrm = mat3(m) * (nb / max(sx, vec3(1e-9))); vec3 t = tb; vUV = aUV;
    if (M.mr.z > 0.0) { // world-size tiling for boxes: project along the dominant object axis, in metres
        vec3 s = p * sqrt(sx), a = abs(nb); if (a.y > a.x && a.y > a.z) { vUV = s.xz * vec2(1, sign(nb.y)); t = vec3(1, 0, 0); } else if (a.x > a.z) { vUV = vec2(-s.z * sign(nb.x), -s.y); t = vec3(0, 0, -sign(nb.x)); } else { vUV = vec2(s.x * sign(nb.z), -s.y); t = vec3(sign(nb.z), 0, 0); }
        vUV /= M.mr.z; }
    vTan = vec4(mat3(m) * t, aTan.w); vCol = vec4(aCol.rgb * aCol.rgb, aCol.a) * inst.tint; vMR = aMR.xyz; vFlash = inst.misc.z; vFade = 1.0;
#endif
}
