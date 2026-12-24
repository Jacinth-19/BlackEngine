#version 450
// FXAA + upscale + sharpen + sRGB encode. Runs at output resolution, reading the (possibly lower-res) graded image.
layout(set = 0, binding = 0) uniform sampler2D t; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; layout(push_constant) uniform P { vec4 v; } p; // v.x = sharpen
float L(vec3 c) { return sqrt(dot(c, vec3(0.299, 0.587, 0.114))); }
void main() {
    vec2 px = 1.0 / vec2(textureSize(t, 0)); vec3 m = texture(t, uv).rgb, n = texture(t, uv + vec2(0, -px.y)).rgb, s = texture(t, uv + vec2(0, px.y)).rgb, e = texture(t, uv + vec2(px.x, 0)).rgb, w = texture(t, uv - vec2(px.x, 0)).rgb;
    float lm = L(m), nw = L(texture(t, uv - px).rgb), ne = L(texture(t, uv + vec2(px.x, -px.y)).rgb), sw = L(texture(t, uv + vec2(-px.x, px.y)).rgb), se = L(texture(t, uv + px).rgb), ln = L(n), ls = L(s), le = L(e), lw = L(w);
    float lo = min(lm, min(min(ln, ls), min(le, lw))), hi = max(lm, max(max(ln, ls), max(le, lw))); vec3 c;
    if (hi - lo < max(0.04, hi * 0.10)) { c = m + (m * 4.0 - n - s - e - w) * p.v.x; c = clamp(c, min(m, min(min(n, s), min(e, w))), max(m, max(max(n, s), max(e, w)))); }
    else { vec2 d = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se)); float r = max((nw + ne + sw + se) * 0.03125, 0.0078); d = clamp(d / (min(abs(d.x), abs(d.y)) + r), -8.0, 8.0) * px;
        vec3 A = 0.5 * (texture(t, uv + d * (1.0 / 3.0 - 0.5)).rgb + texture(t, uv + d * (2.0 / 3.0 - 0.5)).rgb), B = A * 0.5 + 0.25 * (texture(t, uv - d * 0.5).rgb + texture(t, uv + d * 0.5).rgb); float lb = L(B); c = lb < lo || lb > hi ? A : B; }
    c = mix(c * 12.92, 1.055 * pow(max(c, 1e-5), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); float g = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5; o = vec4(c + g / 255.0, 1.0);
}
