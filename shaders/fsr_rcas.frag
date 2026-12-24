#version 450
// FSR-style sharpening (RCAS-inspired): contrast-adaptive unsharp mask with neighbourhood
// clamping, then sRGB encode + ordered dither (matching fxaa.frag's output stage).
// layout(push_constant) v.x = sharpness (0 = off, ~0.2 default, up to ~1).
layout(set = 0, binding = 0) uniform sampler2D t;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 o;
layout(push_constant) uniform P { vec4 v; } p;
vec3 S(vec2 q) { return texture(t, q).rgb; }
void main() {
    vec2 texel = 1.0 / vec2(textureSize(t, 0));
    vec3 b = S(uv);
    vec3 n = S(uv + vec2(0.0, -texel.y)), s = S(uv + vec2(0.0, texel.y));
    vec3 e = S(uv + vec2(texel.x, 0.0)), w = S(uv - vec2(texel.x, 0.0));
    vec3 lo = min(b, min(min(n, s), min(e, w)));
    vec3 hi = max(b, max(max(n, s), max(e, w)));
    // Sharpen only where there is local contrast to sharpen (RCAS peak limiting).
    vec3 hit = clamp((hi - lo) / max(hi, vec3(1e-4)), 0.0, 1.0);
    vec3 lap = (n + s + e + w) * 0.25 - b;
    vec3 c = b - lap * hit * p.v.x * 1.6;
    c = clamp(c, lo, hi);
    c = mix(c * 12.92, 1.055 * pow(max(c, 1e-5), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
    float g = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    o = vec4(c + g / 255.0, 1.0);
}
