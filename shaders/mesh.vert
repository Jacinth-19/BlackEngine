#version 450
#include "common.glsl"
layout(std430, set = 0, binding = 4) readonly buffer Instances { Instance I[]; };
layout(std430, set = 0, binding = 5) readonly buffer Joints { mat4 J[]; };
layout(std430, set = 0, binding = 11) readonly buffer Morphs { vec4 MD[]; };
layout(location = 0) in vec3 aPos; layout(location = 1) in vec4 aNrm; layout(location = 2) in vec4 aTan; layout(location = 3) in vec2 aUV;
layout(location = 4) in vec4 aCol; layout(location = 5) in vec4 aMR; layout(location = 6) in uvec4 aJ; layout(location = 7) in vec4 aW; layout(location = 8) in vec4 aBlink;
layout(location = 0) out vec3 vPos; layout(location = 1) out vec3 vNrm; layout(location = 2) out vec4 vTan; layout(location = 3) out vec2 vUV; layout(location = 4) out vec4 vCol; layout(location = 5) out vec3 vMR; layout(location = 6) flat out float vFlash;
layout(location = 7) flat out float vFade; // LOD cross-fade screen-door amount (inst.misc.w; <=0 means opaque)
invariant gl_Position;
void main() {
    Instance inst = I[gl_InstanceIndex]; mat4 m = inst.model; vec3 p = aPos + aBlink.xyz * 0.02 * inst.misc.y;
    if (inst.moff.y > 0.5) { uint o = uint(inst.moff.x); uint vc = uint(inst.moff.y); uint id = gl_VertexIndex; p += MD[o + id].xyz * inst.morph.x + MD[o + vc + id].xyz * inst.morph.y + MD[o + 2u * vc + id].xyz * inst.morph.z + MD[o + 3u * vc + id].xyz * inst.morph.w; } // morph targets (pre-skinning)
    if (inst.misc.x >= 0.0) { uint o = uint(inst.misc.x); m = m * (J[o + aJ.x] * aW.x + J[o + aJ.y] * aW.y + J[o + aJ.z] * aW.z + J[o + aJ.w] * aW.w); }
    vec4 w = m * vec4(p, 1.0); gl_Position =
#ifdef SHADOW
        F.lightViewProj[M.mode.w] * w;
    vUV = aUV; vCol = aCol * inst.tint; vFade = inst.misc.w <= 0.0 ? 1.0 : inst.misc.w;
#else
        F.viewProj * w;
    vec3 sx = vec3(dot(m[0].xyz, m[0].xyz), dot(m[1].xyz, m[1].xyz), dot(m[2].xyz, m[2].xyz)); vPos = w.xyz;
    vNrm = mat3(m) * (aNrm.xyz / max(sx, vec3(1e-9))); vec3 t = aTan.xyz; vUV = aUV;
    if (M.mr.z > 0.0) { // world-size tiling for boxes: project along the dominant object axis, in metres
        vec3 s = p * sqrt(sx), a = abs(aNrm.xyz); if (a.y > a.x && a.y > a.z) { vUV = s.xz * vec2(1, sign(aNrm.y)); t = vec3(1, 0, 0); } else if (a.x > a.z) { vUV = vec2(-s.z * sign(aNrm.x), -s.y); t = vec3(0, 0, -sign(aNrm.x)); } else { vUV = vec2(s.x * sign(aNrm.z), -s.y); t = vec3(sign(aNrm.z), 0, 0); }
        vUV /= M.mr.z; }
    vTan = vec4(mat3(m) * t, aTan.w); vCol = vec4(aCol.rgb * aCol.rgb, aCol.a) * inst.tint; vMR = aMR.xyz; vFlash = inst.misc.z; vFade = inst.misc.w <= 0.0 ? 1.0 : inst.misc.w;
#endif
}
