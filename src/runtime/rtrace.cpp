// Black Engine - software BVH ray tracer (see rtrace.h).
// Build/traversal adapted from the light-grid bake in gi.cpp (same algorithm,
// promoted here so GI, AO and Lua queries share one implementation).
#include "runtime/rtrace.h"
#include "runtime/terrain.h"
#include "runtime/voxel.h"
#include "runtime/world.h"
#include "runtime/renderer.h"
#include <cmath>
#include <functional>
namespace blk {
void RtBvh::build(std::vector<RtTri>&& in) {
    t = std::move(in); n.clear();
    if (t.empty()) return;
    n.reserve(t.size());
    n.push_back({});
    split(0, 0, (uint32_t)t.size());
}
void RtBvh::split(uint32_t i, uint32_t a, uint32_t b) {
    vec3 lo(1e9f), hi(-1e9f), cl(1e9f), ch(-1e9f);
    for (uint32_t k = a; k < b; k++) {
        vec3 q[3] = {t[k].a, t[k].a + t[k].e1, t[k].a + t[k].e2};
        for (auto& x : q) { lo = vmin(lo, x); hi = vmax(hi, x); }
        vec3 c = (q[0] + q[1] + q[2]) / 3;
        cl = vmin(cl, c); ch = vmax(ch, c);
    }
    n[i].lo = lo; n[i].hi = hi;
    if (b - a <= 4) { n[i].first = a; n[i].n = b - a; return; }
    vec3 d = ch - cl;
    int ax = d.x > d.y && d.x > d.z ? 0 : d.y > d.z ? 1 : 2;
    uint32_t m = (a + b) / 2;
    std::nth_element(t.begin() + a, t.begin() + m, t.begin() + b, [&](const RtTri& x, const RtTri& y) { return x.a[ax] * 3 + x.e1[ax] + x.e2[ax] < y.a[ax] * 3 + y.e1[ax] + y.e2[ax]; });
    uint32_t c = (uint32_t)n.size();
    n[i].first = c; n[i].n = 0;
    n.push_back({}); n.push_back({});
    split(c, a, m); split(c + 1, m, b);
}
// nearest triangle along the ray (any=true: first hit, for shadow rays)
int RtBvh::trace(vec3 o, vec3 d, float& best, bool any) const {
    if (n.empty()) return -1;
    vec3 iv{1 / (std::fabs(d.x) < 1e-9f ? 1e-9f : d.x), 1 / (std::fabs(d.y) < 1e-9f ? 1e-9f : d.y), 1 / (std::fabs(d.z) < 1e-9f ? 1e-9f : d.z)};
    auto box = [&](const Node& b) {
        float x0 = (b.lo.x - o.x) * iv.x, x1 = (b.hi.x - o.x) * iv.x, y0 = (b.lo.y - o.y) * iv.y, y1 = (b.hi.y - o.y) * iv.y, z0 = (b.lo.z - o.z) * iv.z, z1 = (b.hi.z - o.z) * iv.z;
        float a = std::max(std::max(std::min(x0, x1), std::min(y0, y1)), std::max(std::min(z0, z1), 0.f));
        float c = std::min(std::min(std::max(x0, x1), std::max(y0, y1)), std::min(std::max(z0, z1), best));
        return a <= c ? a : 1e30f;
    };
    uint32_t st[48]; int sp = 0, r = -1;
    if (box(n[0]) > 1e29f) return -1;
    st[sp++] = 0;
    while (sp) {
        auto& b = n[st[--sp]];
        if (b.n) {
            for (uint32_t k = b.first; k < b.first + b.n; k++) {
                auto& q = t[k];
                vec3 pv = cross(d, q.e2);
                float det = dot(q.e1, pv);
                if (std::fabs(det) < 1e-12f) continue;
                float id = 1 / det;
                vec3 tv = o - q.a;
                float u = dot(tv, pv) * id;
                if (u < 0 || u > 1) continue;
                vec3 qv = cross(tv, q.e1);
                float v = dot(d, qv) * id;
                if (v < 0 || u + v > 1) continue;
                float l = dot(q.e2, qv) * id;
                if (l > 1e-4f && l < best) { best = l; r = (int)k; if (any) return r; }
            }
        } else {
            float a = box(n[b.first]), c = box(n[b.first + 1]);
            bool s = a > c;
            if (sp < 46) {
                if (std::max(a, c) < 1e29f) st[sp++] = b.first + (s ? 0 : 1);
                if (std::min(a, c) < 1e29f) st[sp++] = b.first + (s ? 1 : 0);
            }
        }
    }
    return r;
}
bool RtBvh::closest(vec3 o, vec3 d, float maxT, RtHit& hit) const {
    float best = maxT;
    int r = trace(o, d, best, false);
    hit = RtHit{};
    if (r < 0) return false;
    hit.found = true; hit.t = best; hit.tri = (uint32_t)r; hit.slot = t[r].m;
    hit.point = o + d * best;
    hit.normal = t[r].n;
    return true;
}
bool RtBvh::anyHit(vec3 o, vec3 d, float maxT) const { float best = maxT; return trace(o, d, best, true) >= 0; }
float RtBvh::hemisphereAO(vec3 o, vec3 normal, float radius, int samples) const {
    if (n.empty() || samples < 1) return 1;
    vec3 nrm = normalize(normal);
    vec3 up = fabsf(nrm.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 tan = normalize(cross(up, nrm)), bit = cross(nrm, tan);
    float open = 0;
    for (int i = 0; i < samples; i++) {
        float y = 1 - (i + .5f) * 2 / samples, r = std::sqrt(std::max(0.f, 1 - y * y)), a = i * 2.39996323f;
        vec3 d = tan * (r * std::cos(a)) + nrm * y + bit * (r * std::sin(a));
        if (!anyHit(o + nrm * .02f, d, radius)) open += y;
    }
    return std::clamp(open / samples * .5f + .5f, 0.f, 1.f);
}
// ------------------------------------------------------------------ level scene
static RtScene gScene;
RtScene& rtScene() { return gScene; }
bool rtHardwareAvailable() { return false; }
static uint64_t mixHash(uint64_t h, const void* d, size_t n) { auto p = (const uint8_t*)d; for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 1099511628211ull; return h; }
static uint64_t sceneHash(World& w) {
    uint64_t h = 1469598103934665603ull;
    for (auto& e : w.ents) {
        h = mixHash(h, &e->id, 4);
        uint8_t vis = e->visible && !e->dead && !e->isTemplate ? 1 : 0;
        h = mixHash(h, &vis, 1);
        if (vis) h = mixHash(h, e->world.m, 64);
    }
    return h;
}
bool rtBuild(World& w, RtScene& s) {
    uint64_t h = sceneHash(w);
    if (h == s.key && s.triCount() > 0) return false;
    s.key = h;
    s.slotEntity.clear();
    std::vector<RtTri> tris;
    auto put = [&](const mat4& M, const std::vector<vec3>& p, const std::vector<uint32_t>& f, uint32_t slot) {
        if (p.empty() || f.size() < 3) return;
        std::vector<vec3> q; q.reserve(p.size());
        for (auto& v : p) q.push_back(xfPoint(M, v));
        bool flip = dot(cross(M.col(0), M.col(1)), M.col(2)) < 0;
        for (size_t i = 0; i + 2 < f.size(); i += 3) {
            RtTri t; t.a = q[f[i]]; t.e1 = q[f[i + 1]] - t.a; t.e2 = q[f[i + 2]] - t.a;
            vec3 n = cross(t.e1, t.e2); float l = length(n);
            if (l < 1e-7f) continue;
            t.n = n / (flip ? -l : l); t.m = slot;
            tris.push_back(t);
        }
    };
    std::function<void(Entity&)> rec = [&](Entity& e) {
        if (!e.visible || e.dead || e.isTemplate) return;
        uint32_t slot = (uint32_t)s.slotEntity.size();
        bool hasSlot = false;
        auto useSlot = [&]() { if (!hasSlot) { slot = (uint32_t)s.slotEntity.size(); s.slotEntity.push_back(e.id); hasSlot = true; } return slot; };
        if (auto m = e.get<CMesh>()) {
            if (e.get<CTerrain>()) terrainEnsure(e); if (e.get<CVoxel>()) voxelEnsure(e);
            if (m->gen) put(e.world, m->gen->mesh.cpuP, m->gen->mesh.cpuI, useSlot());
            else { auto* g = renderer.shape(m->shape); if (g) put(e.world, g->cpuP, g->cpuI, useSlot()); }
        }
        if (auto pc = e.get<CPCG>(); pc && pc->enabled) for (int b = 0; b < PCG_BUCKETS; b++) if (pc->gen[b]) put(e.world, pc->gen[b]->mesh.cpuP, pc->gen[b]->mesh.cpuI, useSlot());
        if (auto md = e.get<CModel>()) { std::vector<vec3> P; std::vector<uint32_t> F; if (modelTriangles(md->path, P, F)) put(e.world, P, F, useSlot()); }
        for (int k : e.kids) if (auto c = w.get(k)) rec(*c);
    };
    for (auto& e : w.ents) if (!w.get(e->parent)) rec(*e);
    s.bvh.build(std::move(tris));
    return true;
}
bool rtRaycast(World& w, vec3 o, vec3 d, float maxT, RtHit& hit, int& entityId) {
    rtBuild(w, gScene);
    if (!gScene.bvh.closest(o, d, maxT, hit)) return false;
    entityId = hit.slot < gScene.slotEntity.size() ? gScene.slotEntity[hit.slot] : -1;
    return true;
}
bool rtShadow(World& w, vec3 o, vec3 d, float maxT) { rtBuild(w, gScene); return gScene.bvh.anyHit(o, d, maxT); }
float rtAO(World& w, vec3 o, vec3 normal, float radius) { rtBuild(w, gScene); return gScene.bvh.hemisphereAO(o, normal, radius); }
}
