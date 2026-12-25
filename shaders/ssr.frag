#version 450
// Batch AF: screen-space reflections (half resolution).
// Reflects the view ray about the surface normal (view space), ray-marches
// with growing steps against the ND target (normal + linear distance),
// and fetches the reflected scene color on hit. Gated to up-facing
// surfaces (floors/water) since no roughness/metalness G-buffer exists.
// Output RGB is premultiplied by fresnel * strength * confidence; the
// postprocess composite simply adds it.
layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler2D tND;
layout(binding = 1) uniform sampler2D tScene;

layout(push_constant) uniform PC {
    mat4 viewRot;   // view matrix (rotation used: world -> view)
    vec4 projP;     // proj m[0], m[5], unused, unused
    vec4 prm;       // strength, thickness (m), normal bias (m), pad
} pc;

vec3 viewPos(vec2 uv, float dist) {
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, (1.0 - uv.y) * 2.0 - 1.0);
    float tanH = 1.0 / pc.projP.y;
    float aspect = pc.projP.y / pc.projP.x;
    vec3 ray = vec3(ndc.x * aspect * tanH, ndc.y * tanH, -1.0);
    return ray * (dist / max(length(ray), 1e-5));
}

vec2 projectUV(vec3 p) {
    float w = max(-p.z, 1e-4);
    vec2 ndc = vec2(p.x * pc.projP.x / w, p.y * pc.projP.y / w);
    return vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
}

void main() {
    vec4 nd = texture(tND, inUV);
    float dist = nd.a;
    vec3 Nw = nd.rgb * 2.0 - 1.0;
    if (dist > 30.0 || Nw.y < 0.6 || pc.prm.x <= 0.001) { outColor = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec3 P = viewPos(inUV, dist);
    vec3 N = normalize((pc.viewRot * vec4(Nw, 0.0)).xyz);
    vec3 V = normalize(P);
    vec3 R = reflect(V, N);
    if (R.z > -0.05) { outColor = vec4(0.0, 0.0, 0.0, 1.0); return; } // reflects away from screen
    vec3 origin = P + N * pc.prm.z;
    float thickness = pc.prm.y;
    vec3 col = vec3(0.0);
    float conf = 0.0;
    float t = 0.04, prevT = 0.04;
    for (int i = 0; i < 34; i++) {
        vec3 S = origin + R * t;
        if (S.z > -0.05) break;
        vec2 suv = projectUV(S);
        if (suv.x < 0.02 || suv.x > 0.98 || suv.y < 0.02 || suv.y > 0.98) break;
        float dQ = -viewPos(suv, texture(tND, suv).a).z;
        float dS = -S.z;
        if (dS >= dQ - pc.prm.z * 1.5) {
            // bisection refinement between prevT and t kills step banding
            float lo = prevT, hi = t;
            vec2 huv = suv; float hd = dS - dQ, ht = t;
            for (int b = 0; b < 4; b++) {
                float tm = 0.5 * (lo + hi);
                vec3 Sm = origin + R * tm;
                if (Sm.z > -0.05) { hi = tm; continue; }
                vec2 muv = projectUV(Sm);
                if (muv.x < 0.001 || muv.x > 0.999 || muv.y < 0.001 || muv.y > 0.999) { hi = tm; continue; }
                float mdQ = -viewPos(muv, texture(tND, muv).a).z;
                float mdS = -Sm.z;
                huv = muv; hd = mdS - mdQ; ht = tm;
                if (mdS >= mdQ - pc.prm.z * 1.5) hi = tm; else lo = tm;
            }
            if (hd < thickness) {
                float edge = smoothstep(0.02, 0.12, min(min(huv.x, 1.0 - huv.x), min(huv.y, 1.0 - huv.y)));
                col = texture(tScene, huv).rgb;
                conf = edge * (1.0 - clamp(hd / thickness, 0.0, 1.0)) * (1.0 - 0.6 * smoothstep(2.5, 6.0, ht));
            }
            break;
        }
        prevT = t;
        t += 0.03 + t * 0.11;
        if (t > 6.0) break;
    }
    float fres = 0.04 + 0.96 * pow(1.0 - max(dot(N, -V), 0.0), 5.0);
    outColor = vec4(col * conf * fres * pc.prm.x * 0.5, 1.0);
}
