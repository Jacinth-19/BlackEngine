#version 450
// FSR-style temporal-free upscaler (EASU-inspired): edge-directed anisotropic Lanczos.
// Reads the (possibly lower-res) graded LDR image and writes an upscaled result at output res.
// layout(push_constant) v = (1/inW, 1/inH, inW/outW, 0)
layout(set = 0, binding = 0) uniform sampler2D t;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(push_constant) uniform P { vec4 v; } p;
float L(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 S(vec2 q) { return texture(t, q).rgb; }
void main() {
    vec2 texel = p.v.xy;
    vec3 center = S(uv);
    vec3 n = S(uv + vec2(0.0, -texel.y)), s = S(uv + vec2(0.0, texel.y));
    vec3 e = S(uv + vec2(texel.x, 0.0)), w = S(uv - vec2(texel.x, 0.0));
    float lc = L(center), ln = L(n), ls = L(s), le = L(e), lw = L(w);
    float lmin = min(lc, min(min(ln, ls), min(le, lw)));
    float lmax = max(lc, max(max(ln, ls), max(le, lw)));
    float edge = clamp(lmax - lmin, 0.0, 1.0);
    // Edge normal from the luma gradient; the filter runs along the edge (perpendicular).
    vec2 grad = vec2(le - lw, ls - ln);
    float gl = length(grad);
    vec2 dir = gl > 1e-5 ? grad / gl : vec2(1.0, 0.0);
    vec2 along = vec2(-dir.y, dir.x);
    // Stretch the footprint along the edge where a strong edge runs, shrink across it.
    float stretch = mix(0.85, 1.9, smoothstep(0.03, 0.35, edge));
    vec2 stepA = along * texel * stretch;
    vec2 stepC = dir * texel * 0.5;
    // Directional Lanczos-2 style taps: strong along-edge, gentle across-edge.
    float w0 = 0.34, w1 = 0.26, w2 = 0.07;
    vec3 acc = center * w0;
    acc += (S(uv + stepA) + S(uv - stepA)) * w1;
    acc += (S(uv + stepA * 2.0) + S(uv - stepA * 2.0)) * w2;
    acc += (S(uv + stepC) + S(uv - stepC)) * (w1 * 0.55);
    acc += (S(uv + stepA + stepC) + S(uv - stepA + stepC) + S(uv + stepA - stepC) + S(uv - stepA - stepC)) * (w0 * 0.28);
    float wsum = w0 + 2.0 * w1 + 2.0 * w2 + 2.0 * w1 * 0.55 + 4.0 * w0 * 0.28;
    vec3 c = acc / wsum;
    // Anti-ringing clamp to the local neighbourhood range.
    vec3 mn = min(center, min(min(n, s), min(e, w)));
    vec3 mx = max(center, max(max(n, s), max(e, w)));
    c = clamp(c, mn, mx);
    // Flat areas keep the plain sample (no directional noise); edges get the upscale.
    c = mix(center, c, smoothstep(0.015, 0.12, edge));
    o = vec4(c, 1.0);
}
