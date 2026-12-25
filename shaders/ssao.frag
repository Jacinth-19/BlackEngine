#version 450
// Batch AE: screen-space ambient occlusion (half resolution).
// Reads the ND target (world normal + linear camera distance) written by the
// main pass, reconstructs view-space positions, and integrates occlusion
// over 4 screen-space slices x 3 steps x 2 sides: a neighbour surface point
// rising above the tangent plane at P occludes the sky above P. Output R =
// visibility (1 = fully exposed, 0 = fully occluded); strength baked in.
layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(binding = 0) uniform sampler2D tND;

layout(push_constant) uniform PC {
    mat4 viewRot;   // view matrix (rotation used: world -> view)
    vec4 projP;     // proj m[0] (unused), proj m[5] (unused), radius scale (unused), strength
    vec4 misc;      // nd texel x/y, normal bias pad, pad
} pc;

vec3 viewPos(vec2 uv, float dist) {
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, (1.0 - uv.y) * 2.0 - 1.0);
    float tanH = 1.0 / pc.projP.y;
    float aspect = pc.projP.y / pc.projP.x;
    vec3 ray = vec3(ndc.x * aspect * tanH, ndc.y * tanH, -1.0);
    return ray * (dist / max(length(ray), 1e-5));
}

float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

void main() {
    vec4 nd = texture(tND, inUV);
    float dist = nd.a;
    if (dist > 60.0) { outColor = vec4(1.0); return; } // sky / far: no AO
    vec3 P = viewPos(inUV, dist);
    vec3 Nw = nd.rgb * 2.0 - 1.0;
    vec3 N = normalize((pc.viewRot * vec4(Nw, 0.0)).xyz);
    vec2 texel = pc.misc.xy;
    float a = ign(floor(gl_FragCoord.xy)) * 0.7853981;
    vec2 reach = vec2(texel.x / max(texel.y, 1e-6), 1.0) * clamp(0.55 / max(dist, 1e-3), texel.y * 3.0, 0.16);
    float occ = 0.0;
    for (int d = 0; d < 4; d++) for (int step = 1; step <= 3; step++) {
        float q = a + float(d) * 0.7853981;
        vec2 o = vec2(cos(q), sin(q)) * reach * float(step) / 3.0;
        for (int k = 0; k < 2; k++) {
            vec2 u = inUV + (k == 0 ? o : -o);
            if (u.x < 0.001 || u.x > 0.999 || u.y < 0.001 || u.y > 0.999) continue;
            vec3 v = viewPos(u, texture(tND, u).a) - P;
            float l = length(v);
            occ += clamp(dot(v, N) / (l + 1e-4) - 0.07 - dist * 0.004, 0.0, 1.0) * clamp(1.0 - l / 1.3, 0.0, 1.0);
        }
    }
    occ *= 5.5 / 24.0 * (1.0 - smoothstep(35.0, 60.0, dist));
    float vis = clamp(1.0 - occ * pc.projP.w, 0.0, 1.0);
    outColor = vec4(vis, vis, vis, 1.0);
}
