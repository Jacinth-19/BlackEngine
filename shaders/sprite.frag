#version 450
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D tex;
layout(set = 1, binding = 1) uniform sampler2D texN;
layout(location = 0) in vec2 vUV; layout(location = 1) in vec2 vNUv; layout(location = 2) in vec4 vCol; layout(location = 3) in vec3 vWPos;
layout(location = 0) out vec4 oColor; layout(location = 1) out vec4 oND;
void main() { vec4 t = texture(tex, vUV); vec4 c = vec4(t.rgb * vCol.rgb, t.a * vCol.a); if (c.a < 0.003) discard;
    vec4 nr = texture(texN, vNUv); float str = nr.a; /* Batch FJ: alpha = normal strength (0 on the flat fallback) */
    vec3 N = vec3(nr.rg * 2.0 - 1.0, max(nr.b * 2.0 - 1.0, 0.0));
    if (str > 0.001) { vec3 L = normalize(F.sunDir.xyz); float dif = clamp(dot(normalize(N), L), 0.0, 1.0); float difFlat = clamp(L.z, 0.0, 1.0); c.rgb *= 1.0 + str * (dif - difFlat) * 1.6; }
    oColor = c; oND = vec4(str > 0.001 ? N.xy * 0.5 + 0.5 : vec2(0.5), 1.0, distance(F.camPos.xyz, vWPos)); }
