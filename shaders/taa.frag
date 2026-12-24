#version 450
// Temporal anti-aliasing: the camera moves by less than a pixel each frame, and earlier frames are carried over to where the surface is now.
layout(set = 0, binding = 0) uniform sampler2D tNow; layout(set = 0, binding = 1) uniform sampler2D tOld; layout(set = 0, binding = 2) uniform sampler2D tND;
layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o;
layout(push_constant) uniform P { mat4 prev; vec4 cam, r0, rx, ry; } p; // world to last frame; view ray at uv (0,0) and its change over the picture. cam.w = history weight, r0.w = 1 when the camera cut
vec3 Y(vec3 c) { return vec3(dot(c, vec3(.25, .5, .25)), dot(c, vec3(.5, 0, -.5)), dot(c, vec3(-.25, .5, -.25))); }
vec3 R(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 squash(vec3 c) { return c / (1.0 + max(c.r, max(c.g, c.b))); } vec3 grow(vec3 c) { return c / max(1.0 - max(c.r, max(c.g, c.b)), 1e-3); }
void main() {
    vec2 sz = vec2(textureSize(tNow, 0)), px = 1.0 / sz; vec3 c = squash(texture(tNow, uv).rgb), m = vec3(0), s = vec3(0), lo = vec3(9), hi = vec3(-9); float near = 1e9; vec2 at = uv;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 q = uv + vec2(x, y) * px; vec3 v = Y(squash(texture(tNow, q).rgb)); m += v; s += v * v; lo = min(lo, v); hi = max(hi, v); float d = texture(tND, q).w; if (d < near) { near = d; at = q; } }
    m /= 9.0; s = sqrt(max(s / 9.0 - m * m, 0.0)); lo = max(lo, m - 1.25 * s); hi = min(hi, m + 1.25 * s);
    // the nearest surface around the pixel decides the motion, so that edges move as one
    vec3 w = p.cam.xyz + normalize(p.r0.xyz + p.rx.xyz * at.x + p.ry.xyz * at.y) * min(near, 900.0); vec4 h = p.prev * vec4(w, 1.0); vec2 u = vec2(h.x, -h.y) / h.w * 0.5 + 0.5; u += uv - at;
    if (p.r0.w > 0.5 || h.w <= 0.0 || any(lessThan(u, vec2(0))) || any(greaterThan(u, vec2(1)))) { o = vec4(grow(c), 1.0); return; }
    // sharp (Catmull-Rom, 5 taps) read of the last frame
    vec2 t = u * sz, t1 = floor(t - 0.5) + 0.5, f = t - t1, w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), w12 = w1 + w2, a = (t1 - 1.0) * px, b = (t1 + w2 / w12) * px, d = (t1 + 2.0) * px;
    vec4 z = vec4(texture(tOld, vec2(b.x, a.y)).rgb, 1) * (w12.x * w0.y) + vec4(texture(tOld, vec2(a.x, b.y)).rgb, 1) * (w0.x * w12.y) + vec4(texture(tOld, b).rgb, 1) * (w12.x * w12.y) + vec4(texture(tOld, vec2(d.x, b.y)).rgb, 1) * (w3.x * w12.y) + vec4(texture(tOld, vec2(b.x, d.y)).rgb, 1) * (w12.x * w3.y);
    vec3 old = Y(squash(max(z.rgb / z.a, vec3(0)))), e = (hi - lo) * 0.5 + 1e-4, k = (old - (hi + lo) * 0.5) / e; float far = max(abs(k.x), max(abs(k.y), abs(k.z))); if (far > 1.0) old = (hi + lo) * 0.5 + k * e / far;
    float keep = p.cam.w * mix(1.0, 0.86, clamp(far - 1.0, 0.0, 1.0)); o = vec4(max(grow(mix(c, R(old), keep)), vec3(0)), 1.0);
}
