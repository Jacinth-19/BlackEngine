#version 450
// Bloom as a chain of half-size pictures: down with a soft threshold, then back up, each step adding a wider glow.
layout(set = 0, binding = 0) uniform sampler2D a; layout(set = 0, binding = 1) uniform sampler2D b;
layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; layout(push_constant) uniform P { vec4 v; } p; // mode (0 copy, 1 threshold, 2 down, 3 up), threshold, spread
void main() {
    vec2 px = 1.0 / vec2(textureSize(a, 0)); vec3 c;
    if (p.v.x < 2.5) { c = texture(a, uv).rgb * 0.5; for (int i = 0; i < 4; i++) { vec3 s = texture(a, uv + vec2((i & 1) * 2 - 1, (i & 2) - 1) * px).rgb; c += s * 0.125; }
        if (p.v.x < 0.5) c = min(c, vec3(40.0)); else if (p.v.x < 1.5) { float l = max(c.r, max(c.g, c.b)), k = p.v.y * 0.5, q = clamp(l - p.v.y + k, 0.0, 2.0 * k); c *= max(q * q / (4.0 * k + 1e-4), l - p.v.y) / max(l, 1e-4); } }
    else { c = vec3(0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) c += texture(a, uv + vec2(x, y) * px * p.v.z).rgb * float((2 - abs(x)) * (2 - abs(y))) / 16.0; c = c * p.v.w + texture(b, uv).rgb; }
    o = vec4(c, 1.0);
}
