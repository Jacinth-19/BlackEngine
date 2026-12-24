#version 450
// GGX pre-filter / cosine convolution of the procedural sky. Face basis comes from a push constant.
layout(set = 0, binding = 0) uniform samplerCube tSky; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o;
layout(push_constant) uniform P { vec4 right, up, fwd; } p; // right.w = roughness (<0: irradiance), up.w = sample count
float ri(uint b) { b = (b << 16u) | (b >> 16u); b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u); b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u); b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u); b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u); return float(b) * 2.3283064365386963e-10; }
vec3 sky(vec3 d, float lod) { vec3 c = min(textureLod(tSky, d, lod).rgb, vec3(4.0)); return c * mix(1.0, 0.30, smoothstep(0.05, -0.25, d.y)); } // the ground bounces only ~30% back up
void main() {
    vec2 q = uv * 2.0 - 1.0; vec3 N = normalize(p.fwd.xyz + p.right.xyz * q.x + p.up.xyz * q.y), T = normalize(cross(abs(N.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0), N)), B = cross(N, T); int n = int(p.up.w); vec3 s = vec3(0); float w = 0.0;
    for (int i = 0; i < n; i++) { vec2 x = vec2((float(i) + 0.5) / float(n), ri(uint(i))); float ph = 6.2831853 * x.x;
        if (p.right.w < 0.0) { float r = sqrt(x.y); s += sky(T * r * cos(ph) + B * r * sin(ph) + N * sqrt(1.0 - x.y), 2.0); w += 1.0; }
        else { float a = p.right.w * p.right.w, ct = sqrt((1.0 - x.y) / (1.0 + (a * a - 1.0) * x.y)), st = sqrt(1.0 - ct * ct); vec3 H = T * st * cos(ph) + B * st * sin(ph) + N * ct, L = 2.0 * dot(N, H) * H - N; float nl = dot(N, L); if (nl > 0.0) { s += sky(L, p.right.w * 3.0) * nl; w += nl; } } }
    o = vec4(s / max(w, 1e-4), 1.0);
}
