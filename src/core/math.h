// Black Engine - math. Right handed, Y up, column major, clip depth 0..1.
#pragma once
#include <cmath>
#include <algorithm>
#include <cstring>
#include <cstdint>
namespace blk {
constexpr float PI = 3.14159265358979f; constexpr float DEG = PI / 180.f;
struct vec2 { float x = 0, y = 0; vec2() = default; vec2(float a, float b) : x(a), y(b) {} };
struct vec3 {
    float x = 0, y = 0, z = 0; vec3() = default; explicit vec3(float s) : x(s), y(s), z(s) {} vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    float& operator[](int i) { return (&x)[i]; } float operator[](int i) const { return (&x)[i]; }
};
inline vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec3 operator*(vec3 a, vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline vec3 operator*(vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline vec3 operator*(float s, vec3 a) { return a * s; }
inline vec3 operator/(vec3 a, float s) { return a * (1.f / s); }
inline vec3 operator-(vec3 a) { return {-a.x, -a.y, -a.z}; }
inline vec3& operator+=(vec3& a, vec3 b) { return a = a + b; }
inline vec3& operator-=(vec3& a, vec3 b) { return a = a - b; }
inline float dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline vec3 cross(vec3 a, vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(vec3 a) { return std::sqrt(dot(a, a)); }
inline vec3 normalize(vec3 a) { float l = length(a); return l > 1e-12f ? a / l : vec3(0, 1, 0); }
inline vec3 vmin(vec3 a, vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline vec3 vmax(vec3 a, vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline vec3 lerp(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
inline float clamp01(float x) { return std::clamp(x, 0.f, 1.f); }
inline float damp(float a, float b, float k, float dt) { return lerp(a, b, 1.f - std::exp(-k * dt)); }
inline vec3 damp(vec3 a, vec3 b, float k, float dt) { return lerp(a, b, 1.f - std::exp(-k * dt)); }
inline float wrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }
struct vec4 { float x = 0, y = 0, z = 0, w = 0; vec4() = default; vec4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {} vec4(vec3 v, float d) : x(v.x), y(v.y), z(v.z), w(d) {} vec3 xyz() const { return {x, y, z}; } };
struct quat { float x = 0, y = 0, z = 0, w = 1; quat() = default; quat(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {} };
inline quat operator*(quat a, quat b) { return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z}; }
inline quat conj(quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline quat normalize(quat q) { float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (l < 1e-12f) return {}; l = 1 / l; return {q.x * l, q.y * l, q.z * l, q.w * l}; }
inline vec3 rotate(quat q, vec3 v) { vec3 u{q.x, q.y, q.z}; vec3 t = cross(u, v) * 2.f; return v + t * q.w + cross(u, t); }
inline quat axisAngle(vec3 a, float r) { a = normalize(a); float s = std::sin(r * .5f); return {a.x * s, a.y * s, a.z * s, std::cos(r * .5f)}; }
inline quat fromTo(vec3 a, vec3 b) { a = normalize(a); b = normalize(b); float d = dot(a, b); if (d < -0.9999f) { vec3 o = std::fabs(a.x) < .8f ? cross(a, {1, 0, 0}) : cross(a, {0, 1, 0}); return axisAngle(o, PI); } vec3 c = cross(a, b); return normalize(quat{c.x, c.y, c.z, 1 + d}); }
inline quat nlerp(quat a, quat b, float t) { float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; float s = d < 0 ? -1.f : 1.f; return normalize(quat{lerp(a.x, b.x * s, t), lerp(a.y, b.y * s, t), lerp(a.z, b.z * s, t), lerp(a.w, b.w * s, t)}); }
// Euler in degrees, applied Y * X * Z (yaw, pitch, roll)
inline quat fromEuler(vec3 d) { return axisAngle({0, 1, 0}, d.y * DEG) * axisAngle({1, 0, 0}, d.x * DEG) * axisAngle({0, 0, 1}, d.z * DEG); }
struct mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float& at(int c, int r) { return m[c * 4 + r]; } float at(int c, int r) const { return m[c * 4 + r]; }
    vec3 pos() const { return {m[12], m[13], m[14]}; } vec3 col(int c) const { return {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]}; }
};
inline mat4 operator*(const mat4& a, const mat4& b) { mat4 r; for (int c = 0; c < 4; c++) for (int i = 0; i < 4; i++) r.m[c * 4 + i] = a.m[i] * b.m[c * 4] + a.m[4 + i] * b.m[c * 4 + 1] + a.m[8 + i] * b.m[c * 4 + 2] + a.m[12 + i] * b.m[c * 4 + 3]; return r; }
inline vec4 operator*(const mat4& a, vec4 v) { return {a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12] * v.w, a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13] * v.w, a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14] * v.w, a.m[3] * v.x + a.m[7] * v.y + a.m[11] * v.z + a.m[15] * v.w}; }
inline vec3 xfPoint(const mat4& m, vec3 p) { return (m * vec4(p, 1)).xyz(); }
inline vec3 xfDir(const mat4& m, vec3 p) { return (m * vec4(p, 0)).xyz(); }
inline mat4 trs(vec3 t, quat q, vec3 s) { mat4 r; vec3 x = rotate(q, {s.x, 0, 0}), y = rotate(q, {0, s.y, 0}), z = rotate(q, {0, 0, s.z}); float v[16] = {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, t.x, t.y, t.z, 1}; std::memcpy(r.m, v, 64); return r; }
inline mat4 translation(vec3 t) { return trs(t, {}, vec3(1)); }
inline quat matQuat(const mat4& M) {
    vec3 a = normalize(M.col(0)), b = normalize(M.col(1)), c = normalize(M.col(2)); if (dot(cross(a, b), c) < 0) a = -a;
    float t = a.x + b.y + c.z; quat q;
    if (t > 0) { float s = std::sqrt(t + 1) * 2; q = {(b.z - c.y) / s, (c.x - a.z) / s, (a.y - b.x) / s, s / 4}; }
    else if (a.x > b.y && a.x > c.z) { float s = std::sqrt(1 + a.x - b.y - c.z) * 2; q = {s / 4, (b.x + a.y) / s, (c.x + a.z) / s, (b.z - c.y) / s}; }
    else if (b.y > c.z) { float s = std::sqrt(1 + b.y - a.x - c.z) * 2; q = {(b.x + a.y) / s, s / 4, (c.y + b.z) / s, (c.x - a.z) / s}; }
    else { float s = std::sqrt(1 + c.z - a.x - b.y) * 2; q = {(c.x + a.z) / s, (c.y + b.z) / s, s / 4, (a.y - b.x) / s}; }
    return normalize(q);
}
inline vec3 matEuler(const mat4& M) { quat q = matQuat(M); vec3 f = rotate(q, {0, 0, 1}), r = rotate(q, {1, 0, 0}), u = rotate(q, {0, 1, 0}); float p = std::asin(std::clamp(-f.y, -1.f, 1.f)); return {p / DEG, std::atan2(f.x, f.z) / DEG, std::atan2(r.y, u.y) / DEG}; }
inline mat4 inverse(const mat4& a) {
    const float* m = a.m; float inv[16];
    inv[0] = m[5]*m[10]*m[15]-m[5]*m[11]*m[14]-m[9]*m[6]*m[15]+m[9]*m[7]*m[14]+m[13]*m[6]*m[11]-m[13]*m[7]*m[10];
    inv[4] = -m[4]*m[10]*m[15]+m[4]*m[11]*m[14]+m[8]*m[6]*m[15]-m[8]*m[7]*m[14]-m[12]*m[6]*m[11]+m[12]*m[7]*m[10];
    inv[8] = m[4]*m[9]*m[15]-m[4]*m[11]*m[13]-m[8]*m[5]*m[15]+m[8]*m[7]*m[13]+m[12]*m[5]*m[11]-m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]+m[4]*m[10]*m[13]+m[8]*m[5]*m[14]-m[8]*m[6]*m[13]-m[12]*m[5]*m[10]+m[12]*m[6]*m[9];
    inv[1] = -m[1]*m[10]*m[15]+m[1]*m[11]*m[14]+m[9]*m[2]*m[15]-m[9]*m[3]*m[14]-m[13]*m[2]*m[11]+m[13]*m[3]*m[10];
    inv[5] = m[0]*m[10]*m[15]-m[0]*m[11]*m[14]-m[8]*m[2]*m[15]+m[8]*m[3]*m[14]+m[12]*m[2]*m[11]-m[12]*m[3]*m[10];
    inv[9] = -m[0]*m[9]*m[15]+m[0]*m[11]*m[13]+m[8]*m[1]*m[15]-m[8]*m[3]*m[13]-m[12]*m[1]*m[11]+m[12]*m[3]*m[9];
    inv[13] = m[0]*m[9]*m[14]-m[0]*m[10]*m[13]-m[8]*m[1]*m[14]+m[8]*m[2]*m[13]+m[12]*m[1]*m[10]-m[12]*m[2]*m[9];
    inv[2] = m[1]*m[6]*m[15]-m[1]*m[7]*m[14]-m[5]*m[2]*m[15]+m[5]*m[3]*m[14]+m[13]*m[2]*m[7]-m[13]*m[3]*m[6];
    inv[6] = -m[0]*m[6]*m[15]+m[0]*m[7]*m[14]+m[4]*m[2]*m[15]-m[4]*m[3]*m[14]-m[12]*m[2]*m[7]+m[12]*m[3]*m[6];
    inv[10] = m[0]*m[5]*m[15]-m[0]*m[7]*m[13]-m[4]*m[1]*m[15]+m[4]*m[3]*m[13]+m[12]*m[1]*m[7]-m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]+m[0]*m[6]*m[13]+m[4]*m[1]*m[14]-m[4]*m[2]*m[13]-m[12]*m[1]*m[6]+m[12]*m[2]*m[5];
    inv[3] = -m[1]*m[6]*m[11]+m[1]*m[7]*m[10]+m[5]*m[2]*m[11]-m[5]*m[3]*m[10]-m[9]*m[2]*m[7]+m[9]*m[3]*m[6];
    inv[7] = m[0]*m[6]*m[11]-m[0]*m[7]*m[10]-m[4]*m[2]*m[11]+m[4]*m[3]*m[10]+m[8]*m[2]*m[7]-m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]+m[0]*m[7]*m[9]+m[4]*m[1]*m[11]-m[4]*m[3]*m[9]-m[8]*m[1]*m[7]+m[8]*m[3]*m[5];
    inv[15] = m[0]*m[5]*m[10]-m[0]*m[6]*m[9]-m[4]*m[1]*m[10]+m[4]*m[2]*m[9]+m[8]*m[1]*m[6]-m[8]*m[2]*m[5];
    float d = m[0]*inv[0]+m[1]*inv[4]+m[2]*inv[8]+m[3]*inv[12]; mat4 r; d = d != 0 ? 1.f / d : 0; for (int i = 0; i < 16; i++) r.m[i] = inv[i] * d; return r;
}
inline mat4 perspective(float fovy, float aspect, float n, float f) { mat4 r; std::memset(r.m, 0, 64); float t = 1.f / std::tan(fovy * .5f); r.m[0] = t / aspect; r.m[5] = t; r.m[10] = f / (n - f); r.m[11] = -1; r.m[14] = n * f / (n - f); return r; }
inline mat4 ortho(float l, float r, float b, float t, float n, float f) { mat4 m; m.m[0] = 2 / (r - l); m.m[5] = 2 / (t - b); m.m[10] = 1 / (n - f); m.m[12] = -(r + l) / (r - l); m.m[13] = -(t + b) / (t - b); m.m[14] = n / (n - f); return m; }
inline mat4 lookAt(vec3 e, vec3 c, vec3 up) { vec3 f = normalize(c - e), s = normalize(cross(f, up)), u = cross(s, f); mat4 r; float v[16] = {s.x, u.x, -f.x, 0, s.y, u.y, -f.y, 0, s.z, u.z, -f.z, 0, -dot(s, e), -dot(u, e), dot(f, e), 1}; std::memcpy(r.m, v, 64); return r; }
}
