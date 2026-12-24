#version 450
#include "common.glsl"
layout(std430, set = 0, binding = 4) readonly buffer Instances { Instance I[]; };
layout(std430, set = 0, binding = 5) readonly buffer Joints { mat4 J[]; };
layout(location = 0) in vec3 aPos; layout(location = 1) in vec4 aNrm; layout(location = 2) in vec4 aTan; layout(location = 3) in vec2 aUV;
layout(location = 4) in vec4 aCol; layout(location = 5) in vec4 aMR; layout(location = 6) in uvec4 aJ; layout(location = 7) in vec4 aW; layout(location = 8) in vec4 aBlink;
invariant gl_Position;
void main() {
    Instance inst = I[gl_InstanceIndex]; mat4 m = inst.model; vec3 p = aPos + aBlink.xyz * 0.02 * inst.misc.y;
    vec3 n = aNrm.xyz;
    if (inst.misc.x >= 0.0) { uint o = uint(inst.misc.x); mat4 sk = J[o + aJ.x] * aW.x + J[o + aJ.y] * aW.y + J[o + aJ.z] * aW.z + J[o + aJ.w] * aW.w; m = m * sk; n = mat3(sk) * n; }
    p += n * inst.misc.w;
    gl_Position = F.viewProj * m * vec4(p, 1.0);
}
