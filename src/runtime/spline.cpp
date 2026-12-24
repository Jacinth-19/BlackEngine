// Black Engine - Catmull-Rom splines over child-entity control points (CPath).
#include "runtime/spline.h"
#include "runtime/world.h"
#include <algorithm>
namespace blk {
std::vector<vec3> splineControlPoints(const Entity& root) {
    std::vector<int> kids = root.kids;
    std::sort(kids.begin(), kids.end());
    std::vector<vec3> out;
    for (int id : kids) if (auto k = world.get(id)) out.push_back(k->world.pos());
    return out;
}
Spline splineOf(const Entity& root) {
    Spline s;
    s.p = splineControlPoints(root);
    if (auto cp = root.get<CPath>()) s.closed = cp->closed;
    s.build();
    return s;
}
namespace {
vec3 catmull(const vec3& p0, const vec3& p1, const vec3& p2, const vec3& p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return (p1 * 2.f + (p2 - p0) * t + (p0 * 2.f - p1 * 5.f + p2 * 4.f - p3) * t2 + (p3 - p0 + (p1 - p2) * 3.f) * t3) * .5f;
}
}
void Spline::build() {
    samples.clear(); sampleDist.clear(); totalLen = 0;
    if (p.size() < 2) return;
    int segs = closed ? (int)p.size() : (int)p.size() - 1;
    const int per = 24;
    for (int i = 0; i <= segs * per; i++) {
        float t = float(i) / float(segs * per);
        samples.push_back(pointAt(t));
    }
    float acc = 0;
    for (size_t i = 0; i < samples.size(); i++) {
        if (i) acc += length(samples[i] - samples[i - 1]);
        sampleDist.push_back(acc);
    }
    totalLen = acc;
}
vec3 Spline::pointAt(float t) const {
    if (p.empty()) return {};
    if (p.size() == 1) return p[0];
    int n = (int)p.size();
    int segs = closed ? n : n - 1;
    t = std::clamp(t, 0.f, 1.f);
    float f = t * segs;
    int i = std::min(int(f), segs - 1);
    float lt = f - i;
    auto P = [&](int k) -> vec3 {
        if (closed) return p[(k % n + n) % n];
        return p[std::clamp(k, 0, n - 1)];
    };
    return catmull(P(i - 1), P(i), P(i + 1), P(i + 2), lt);
}
vec3 Spline::tangentAt(float t) const {
    float e = .002f;
    vec3 a = pointAt(std::max(0.f, t - e)), b = pointAt(std::min(1.f, t + e));
    return normalize(b - a + vec3(1e-6f));
}
vec3 Spline::pointAtDist(float d) const {
    if (samples.empty()) return p.empty() ? vec3{} : p[0];
    d = std::clamp(d, 0.f, totalLen);
    auto it = std::upper_bound(sampleDist.begin(), sampleDist.end(), d);
    size_t i = std::max<size_t>(1, std::min(samples.size() - 1, size_t(it - sampleDist.begin())));
    float d0 = sampleDist[i - 1], d1 = sampleDist[i];
    float f = d1 > d0 ? (d - d0) / (d1 - d0) : 0;
    return samples[i - 1] * (1 - f) + samples[i] * f;
}
vec3 Spline::tangentAtDist(float d) const {
    float e = .05f;
    vec3 a = pointAtDist(std::max(0.f, d - e)), b = pointAtDist(std::min(totalLen, d + e));
    return normalize(b - a + vec3(1e-6f));
}
}
