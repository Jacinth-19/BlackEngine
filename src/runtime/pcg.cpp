// Black Engine - procedural buildings: a seeded, editable generator (footprint -> walls/openings -> floors/stairs -> roof -> scatter)
#include "runtime/world.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
namespace blk {
const char* PCGROOFS[4] = {"Flat", "Gable", "Hip", "Pyramid"};

static const char* PCGLAYOUTS[3] = {"Single building", "Street row", "Village ring"};
void CPCG::visit(Visitor& v) {
    v.f("Enabled", enabled);
    v.f("Seed", seed, 0, 999999, 1);
    v.f("Width", width, 3, 60, .1f); v.f("Depth", depth, 3, 60, .1f); v.f("Floors", floors, 1, 12, 1); v.f("Floor height", floorHeight, 1.8f, 6, .05f);
    v.f("Foundation", foundation, 0, 2, .05f); v.f("Wall thickness", wallThickness, .06f, 1, .01f);
    v.f("Rooms across", roomsX, 1, 6, 1); v.f("Rooms deep", roomsZ, 1, 6, 1); v.f("Variation", variation, 0, 1, .01f);
    v.f("Roof", roof, PCGROOFS, 4); v.f("Roof height", roofHeight, 0, 8, .05f); v.f("Overhang", overhang, 0, 2, .05f);
    v.f("Floor slabs", buildFloors); v.f("Interior walls", interiorWalls); v.f("Stairs", stairs); v.f("Roof on", buildRoof);
    v.f("Windows", windows); v.f("Doors", doors); v.f("Front path", path); v.f("Scatter", scatter); v.f("Collision triangles", collision);
    v.f("Wall texture", wallTexture, "tex"); v.f("Roof texture", roofTexture, "tex"); v.f("Floor texture", floorTexture, "tex");
    v.f("Wall color", wallColor, true); v.f("Roof color", roofColor, true); v.f("Floor color", floorColor, true); v.f("Trim color", trimColor, true); v.f("Door color", doorColor, true);
    v.f("Roughness", roughness, 0, 1); v.f("Metallic", metallic, 0, 1); v.f("Normal strength", normalStrength, 0, 3, .05f);
    v.f("Door width", doorWidth, .6f, 2.5f, .05f); v.f("Door height", doorHeight, 1.6f, 3, .05f); v.f("Door angle", doorAngle, -120, 120, 1);
    v.f("Window width", windowWidth, .4f, 3, .05f); v.f("Window height", windowHeight, .4f, 3, .05f); v.f("Window sill", windowSill, 0, 2, .05f);
    v.f("Scatter count", scatterCount, 0, 200, 1); v.f("Scatter radius", scatterRadius, 2, 80, .5f); v.f("Trees share", treeAmount, 0, 1, .01f);
    v.f("Layout", layout, PCGLAYOUTS, 3); v.f("Layout buildings", layoutCount, 1, 24, 1); v.f("Layout gap (m)", layoutSpacing, 0, 20, .25f);
}

int pcgTriangles(const CPCG& c) { int n = 0; for (auto& g : c.gen) if (g && !g->mesh.subs.empty()) n += (int)g->mesh.subs[0].count[0] / 3; return n; }

void pcgBounds(const CPCG& c, vec3& lo, vec3& hi) {
    if (!c.enabled) { lo = hi = {}; return; }
    float W = std::max(.5f, c.width), D = std::max(.5f, c.depth), fl = std::max(1.f, std::round(c.floors));
    float top = std::max(0.f, c.foundation) + fl * std::max(.5f, c.floorHeight) + (c.buildRoof ? (c.roof == 0 ? .35f : std::max(0.f, c.roofHeight)) : 0);
    float ex = W * .5f + (c.buildRoof ? std::max(0.f, c.overhang) : 0), ez = D * .5f + (c.buildRoof ? std::max(0.f, c.overhang) : 0);
    if (c.scatter) { float r = std::max(0.f, c.scatterRadius); ex = std::max(ex, r); ez = std::max(ez, r); top = std::max(top, 6.f); }
    { int n = std::clamp(int(std::round(c.layoutCount)), 1, 24); float gap = std::max(0.f, c.layoutSpacing);
      if (c.layout == 1) { float span = (n - 1) * (W + gap) + W + 8; ex = std::max(ex, span * .5f); ez = std::max(ez, D + 8); }
      if (c.layout == 2) { float r = std::clamp(c.scatterRadius, 11.f, 60.f) + W; ex = std::max(ex, r); ez = std::max(ez, r); } }
    lo = {-ex, 0, -ez}; hi = {ex, top, ez};
}

namespace {
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 1) : s(seed ? seed : 0x9e3779b97f4a7c15ULL) {}
    uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    float f() { return float(next() >> 40) * (1.f / 16777216.f); }
    float range(float a, float b) { return a + (b - a) * f(); }
    bool chance(float p) { return f() < std::clamp(p, 0.f, 1.f); }
    int ri(int n) { return n <= 0 ? 0 : int(next() % uint64_t(n)); }
};
uint64_t mixU(uint64_t h, uint64_t x) { h ^= x + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2); return h; }
uint64_t mixF(uint64_t h, float f) { uint32_t u; std::memcpy(&u, &f, 4); return mixU(h, u); }
uint64_t mixV(uint64_t h, vec3 v) { return mixU(mixU(mixU(h, 0), uint32_t(v.x * 10000.f)), uint32_t(v.y * 10000.f) * 2654435761u ^ uint32_t(v.z * 10000.f)); }
uint64_t pcgHash(const CPCG& c) {
    uint64_t h = 1469598103934665603ULL;
    auto B = [&](bool b) { h = mixU(h, b ? 1 : 0); };
    auto S = [&](const std::string& s) { for (unsigned char ch : s) h = mixU(h, ch); h = mixU(h, 0xff); };
    B(c.enabled);
    for (float f : {c.seed, c.width, c.depth, c.floors, c.floorHeight, c.foundation, c.wallThickness, c.roofHeight, c.overhang, c.roomsX, c.roomsZ, c.variation, c.roughness, c.metallic, c.normalStrength, c.doorWidth, c.doorHeight, c.doorAngle, c.windowWidth, c.windowHeight, c.windowSill, c.scatterCount, c.scatterRadius, c.treeAmount, c.layoutCount, c.layoutSpacing}) h = mixF(h, f);
    h = mixU(h, (uint32_t)c.roof); h = mixU(h, (uint32_t)c.layout);
    B(c.buildFloors); B(c.interiorWalls); B(c.stairs); B(c.buildRoof); B(c.windows); B(c.doors); B(c.scatter); B(c.collision); B(c.path);
    S(c.wallTexture); S(c.roofTexture); S(c.floorTexture);
    for (vec3 v : {c.wallColor, c.roofColor, c.floorColor, c.trimColor, c.doorColor}) h = mixV(h, v);
    return h;
}
vec3 clampCol(vec3 c) { return {clamp01(c.x), clamp01(c.y), clamp01(c.z)}; }
vec3 mixCol(vec3 a, vec3 b, float t) { return clampCol(lerp(a, b, clamp01(t))); }
vec3 rotY(vec3 v, float deg) { return rotate(axisAngle({0, 1, 0}, deg * DEG), v); }

struct GB { std::vector<Vertex> v; std::vector<uint32_t> i; };
struct Opening { float u0 = 0, u1 = 0, v0 = 0, v1 = 0; int kind = 0; }; // 0 window, 1 door; u along the wall, v up from its base

struct Builder {
    CPCG& c; Rng rng; GB g[PCG_BUCKETS]; int parts = 0;
    float W = 12, D = 9, wallT = .18f, found = .45f, floorH = 3;
    int floorsN = 2, roomsXN = 2, roomsZN = 2;
    float doorWorldX = 0; bool hasFrontDoor = false;
    vec3 tOff{}; float tRot = 0, tScale = 1; // layout placement transform, applied in tri()
    // stairwell layout, shared by the floor holes and the flights
    float stX0 = 0, stRun = 0, stTread = .26f, stZ0 = 0, stZC = 0, stW = 1, stLanding = .85f; int stSteps = 12;
    explicit Builder(CPCG& cc) : c(cc), rng((uint64_t(std::max(1, int(std::round(cc.seed)))) * 2654435761ULL) ^ 0x51ab3f9eULL) {
        W = std::clamp(cc.width, 2.f, 80.f); D = std::clamp(cc.depth, 2.f, 80.f); wallT = std::clamp(cc.wallThickness, .06f, 1.f);
        found = std::max(0.f, cc.foundation); floorH = std::clamp(cc.floorHeight, 1.2f, 8.f);
        floorsN = std::clamp(int(std::round(cc.floors)), 1, 16); roomsXN = std::clamp(int(std::round(cc.roomsX)), 1, 8); roomsZN = std::clamp(int(std::round(cc.roomsZ)), 1, 8);
        stW = std::clamp(D * .16f, .7f, 1.25f); stZ0 = -D * .5f + wallT + .3f; stZC = stZ0 + stW * .5f;
        stX0 = -W * .5f + wallT + .35f;
        float avail = std::max(1.2f, (W * .5f - wallT - .35f) - stLanding - stX0);
        stSteps = std::max(4, int(std::ceil(floorH / .18f)));
        stTread = std::clamp(avail / stSteps, .16f, .34f); stRun = stTread * stSteps;
        if (stRun > avail) { stTread = avail / stSteps; stRun = avail; }
    }
    vec3 baseColor(int b) const {
        switch (b) {
            case PCG_WALL: return c.wallColor; case PCG_ROOF: return c.roofColor; case PCG_FLOOR: return c.floorColor;
            case PCG_TRIM: return c.trimColor; case PCG_GLASS: return {.62f, .8f, .88f}; case PCG_WOOD: return c.doorColor;
            default: return {.32f, .52f, .24f};
        }
    }
    vec3 vary(vec3 col, float amt) { float f = 1.f + rng.range(-amt, amt) * std::clamp(c.variation, 0.f, 1.f); return clampCol(col * f); }
    void tri(int b, vec3 a, vec3 p2, vec3 p3, vec3 col, vec3 want = {}) {
        if (tScale != 1.f || tRot != 0.f || length(tOff) > 1e-6f) { auto xf = [&](vec3 q) { q = q * tScale; if (tRot) q = rotY(q, tRot); return q + tOff; }; a = xf(a); p2 = xf(p2); p3 = xf(p3); if (length(want) > 1e-6f) want = normalize(rotY(want, tRot)); }
        vec3 e1 = p2 - a, e2 = p3 - a; vec3 n = cross(e1, e2); float l = length(n); if (l < 1e-9f) return;
        if (length(want) > 1e-6f && dot(n, want) < 0) { std::swap(p2, p3); e1 = p2 - a; e2 = p3 - a; n = -n; l = length(n); }
        n = n / l;
        int ax = std::fabs(n.x) > std::fabs(n.y) && std::fabs(n.x) > std::fabs(n.z) ? 0 : std::fabs(n.y) > std::fabs(n.z) ? 1 : 2;
        auto pr = [&](vec3 p) { return ax == 0 ? vec2(p.z, p.y) : ax == 1 ? vec2(p.x, p.z) : vec2(p.x, p.y); };
        vec2 pa = pr(a), pb = pr(p2), pc = pr(p3); vec2 d1{pb.x - pa.x, pb.y - pa.y}, d2{pc.x - pa.x, pc.y - pa.y}; float denom = d1.x * d2.y - d2.x * d1.y;
        vec3 T = e1; float sign = 1;
        if (std::fabs(denom) > 1e-9f) { T = (e1 * d2.y - e2 * d1.y) / denom; vec3 B = (e2 * d1.x - e1 * d2.x) / denom; if (dot(cross(n, T), B) < 0) sign = -1; }
        T = T - n * dot(T, n); if (length(T) < 1e-6f) T = std::fabs(n.y) < .9f ? cross({0, 1, 0}, n) : cross({1, 0, 0}, n);
        if (length(T) < 1e-6f) T = {1, 0, 0}; T = normalize(T);
        uint32_t base = (uint32_t)g[b].v.size();
        for (vec3 p : {a, p2, p3}) {
            Vertex v{}; std::memcpy(v.p, &p, 12);
            for (int i = 0; i < 3; i++) { v.n[i] = int8_t(std::clamp(n[i], -1.f, 1.f) * 127); v.t[i] = int8_t(std::clamp(T[i], -1.f, 1.f) * 127); }
            v.t[3] = int8_t(sign * 127);
            vec2 q = pr(p); v.uv[0] = q.x; v.uv[1] = q.y;
            vec3 cc = clampCol(col); for (int i = 0; i < 3; i++) v.c[i] = un8(cc[i]); v.c[3] = 255;
            v.mr[0] = v.mr[1] = v.mr[2] = 255; v.mr[3] = 0;
            g[b].v.push_back(v);
        }
        for (int i = 0; i < 3; i++) g[b].i.push_back(base + i);
    }
    void quad(int b, vec3 a, vec3 p2, vec3 p3, vec3 p4, vec3 col, vec3 want = {}) { tri(b, a, p2, p3, col, want); tri(b, a, p3, p4, col, want); }
    void boxBasis(int b, vec3 cen, vec3 A, vec3 B, vec3 C, vec3 col) {
        if (length(A) < 1e-6f || length(B) < 1e-6f || length(C) < 1e-6f) return;
        vec3 p[8];
        for (int i = 0; i < 8; i++) p[i] = cen + A * (i & 1 ? 1.f : -1.f) + B * (i & 2 ? 1.f : -1.f) + C * (i & 4 ? 1.f : -1.f);
        auto F = [&](int x, int y, int z, vec3 w) { tri(b, p[x], p[y], p[z], col, w); };
        F(1, 0, 3, -C); F(1, 3, 2, -C); F(4, 5, 6, C); F(4, 6, 7, C);
        F(0, 4, 7, -A); F(0, 7, 3, -A); F(1, 2, 6, A); F(1, 6, 5, A);
        F(0, 1, 5, -B); F(0, 5, 4, -B); F(3, 7, 6, B); F(3, 6, 2, B);
    }
    void box(int b, vec3 cen, vec3 size, vec3 col, float yaw = 0) { boxBasis(b, cen, rotY({size.x * .5f, 0, 0}, yaw), {0, size.y * .5f, 0}, rotY({0, 0, size.z * .5f}, yaw), col); }
    void cyl(int b, vec3 base, float r0, float r1, float h, int sides, vec3 col) {
        std::vector<vec3> lo, hi;
        for (int i = 0; i < sides; i++) { float a = i / float(sides) * 2 * PI; lo.push_back(base + vec3(std::sin(a) * r0, 0, std::cos(a) * r0)); hi.push_back(base + vec3(std::sin(a) * r1, h, std::cos(a) * r1)); }
        for (int i = 0; i < sides; i++) { int j = (i + 1) % sides; float a = (i + .5f) / sides * 2 * PI; quad(b, lo[i], lo[j], hi[j], hi[i], col, {std::sin(a), 0, std::cos(a)}); }
        if (r1 > .01f) for (int i = 0; i < sides; i++) { int j = (i + 1) % sides; tri(b, base + vec3(0, h, 0), hi[j], hi[i], col, {0, 1, 0}); }
        for (int i = 0; i < sides; i++) { int j = (i + 1) % sides; tri(b, base, lo[i], lo[j], col, {0, -1, 0}); }
    }
    void sphere(int b, vec3 cen, vec3 rad, vec3 col, int seg = 10, int rings = 7, float jitter = 0) {
        std::vector<std::vector<vec3>> p;
        for (int j = 0; j <= rings; j++) { float phi = j / float(rings) * PI; std::vector<vec3> row;
            for (int i = 0; i <= seg; i++) { float th = i / float(seg) * 2 * PI; vec3 off{std::sin(phi) * std::cos(th) * rad.x, std::cos(phi) * rad.y, std::sin(phi) * std::sin(th) * rad.z};
                if (j > 0 && j < rings && jitter > 0) off = off * rng.range(1 - jitter, 1 + jitter);
                row.push_back(cen + off); }
            p.push_back(row); }
        for (int j = 0; j < rings; j++) for (int i = 0; i < seg; i++) { vec3 mid = (p[j][i] + p[j + 1][i + 1]) * .5f - cen; quad(b, p[j][i], p[j][i + 1], p[j + 1][i + 1], p[j + 1][i], col, mid); }
    }
    // One straight wall from S to E with rectangular holes cut through it (front and back skins, jambs, outer edges).
    void wall(vec3 S, vec3 E, float y0, float y1, const std::vector<Opening>& ops, vec3 col, int bucket = PCG_WALL) {
        vec3 U = E - S; float L = length(U); if (L < .05f || y1 - y0 < .05f) return; U = U / L;
        vec3 O = cross({0, 1, 0}, U); O.y = 0; if (length(O) < 1e-6f) O = {0, 0, 1}; O = normalize(O);
        float H = y1 - y0, t = wallT * .5f;
        auto P = [&](float u, float v, float side) { return S + U * u + vec3(0, v, 0) + O * side; };
        std::vector<float> us{0, L}, vs{0, H};
        for (auto& o : ops) { us.push_back(std::clamp(o.u0, 0.f, L)); us.push_back(std::clamp(o.u1, 0.f, L)); vs.push_back(std::clamp(o.v0, 0.f, H)); vs.push_back(std::clamp(o.v1, 0.f, H)); }
        auto uniq = [](std::vector<float>& a) { std::sort(a.begin(), a.end()); a.erase(std::unique(a.begin(), a.end(), [](float x, float y) { return std::fabs(x - y) < 1e-4f; }), a.end()); };
        uniq(us); uniq(vs);
        for (size_t i = 0; i + 1 < us.size(); i++) for (size_t j = 0; j + 1 < vs.size(); j++) {
            float cu = (us[i] + us[i + 1]) * .5f, cv = (vs[j] + vs[j + 1]) * .5f; bool hole = false;
            for (auto& o : ops) if (cu > o.u0 && cu < o.u1 && cv > o.v0 && cv < o.v1) hole = true;
            if (hole) continue;
            vec3 cc = vary(col, .03f);
            quad(bucket, P(us[i], vs[j], t), P(us[i], vs[j + 1], t), P(us[i + 1], vs[j + 1], t), P(us[i + 1], vs[j], t), cc, O);
            quad(bucket, P(us[i], vs[j], -t), P(us[i + 1], vs[j], -t), P(us[i + 1], vs[j + 1], -t), P(us[i], vs[j + 1], -t), cc, -O);
        }
        auto edge = [&](float u0, float v0, float u1, float v1, vec3 w) {
            quad(bucket, P(u0, v0, t), P(u0, v0, -t), P(u1, v1, -t), P(u1, v1, t), vary(col, .02f), w);
        };
        edge(0, H, L, H, {0, 1, 0}); edge(0, 0, L, 0, {0, -1, 0});
        quad(bucket, P(0, 0, t), P(0, 0, -t), P(0, H, -t), P(0, H, t), col, -U);
        quad(bucket, P(L, 0, t), P(L, H, t), P(L, H, -t), P(L, 0, -t), col, U);
        for (auto& o : ops) {
            float u0 = std::clamp(o.u0, 0.f, L), u1 = std::clamp(o.u1, 0.f, L), v0 = std::clamp(o.v0, 0.f, H), v1 = std::clamp(o.v1, 0.f, H);
            if (u1 - u0 < .03f || v1 - v0 < .03f) continue;
            quad(bucket, P(u0, v0, t), P(u0, v0, -t), P(u0, v1, -t), P(u0, v1, t), col, -U);
            quad(bucket, P(u1, v0, t), P(u1, v1, t), P(u1, v1, -t), P(u1, v0, -t), col, U);
            quad(bucket, P(u0, v1, t), P(u1, v1, t), P(u1, v1, -t), P(u0, v1, -t), col, {0, -1, 0});
            if (v0 > .02f) quad(bucket, P(u0, v0, t), P(u0, v0, -t), P(u1, v0, -t), P(u1, v0, t), col, {0, 1, 0});
        }
        parts++;
    }
    void windowUnit(vec3 S, vec3 U, vec3 O, float y0, const Opening& o) {
        float w = o.u1 - o.u0, h = o.v1 - o.v0, cu = (o.u0 + o.u1) * .5f, cv = (o.v0 + o.v1) * .5f;
        vec3 cen = S + U * cu + vec3(0, cv, 0);
        boxBasis(PCG_GLASS, cen, U * (w * .5f), {0, h * .5f, 0}, O * (wallT * .18f), vary(baseColor(PCG_GLASS), .08f));
        vec3 ext = cen + O * (wallT * .5f + .045f), tc = c.trimColor;
        boxBasis(PCG_TRIM, S + U * cu + vec3(0, o.v1 + .05f, 0) + O * (wallT * .5f + .03f), U * (w * .5f + .08f), {0, .05f, 0}, O * .045f, vary(tc, .02f));
        boxBasis(PCG_TRIM, S + U * cu + vec3(0, o.v0 - .06f, 0) + O * (wallT * .5f + .07f), U * (w * .5f + .13f), {0, .055f, 0}, O * .09f, vary(tc, .02f));
        boxBasis(PCG_TRIM, S + U * o.u0 + vec3(0, cv, 0) + O * (wallT * .5f + .03f), U * .05f, {0, h * .5f + .08f, 0}, O * .045f, vary(tc, .02f));
        boxBasis(PCG_TRIM, S + U * o.u1 + vec3(0, cv, 0) + O * (wallT * .5f + .03f), U * .05f, {0, h * .5f + .08f, 0}, O * .045f, vary(tc, .02f));
        boxBasis(PCG_TRIM, ext, U * .028f, {0, h * .5f, 0}, O * .03f, vary(tc, .02f));
        boxBasis(PCG_TRIM, ext, U * (w * .5f), {0, .028f, 0}, O * .03f, vary(tc, .02f));
        if (rng.chance(.35f * c.variation)) for (int s = -1; s <= 1; s += 2) {
            vec3 sc = S + U * (cu + s * (w * .5f + .3f)) + vec3(0, cv, 0) + O * (wallT * .5f + .05f);
            boxBasis(PCG_WOOD, sc, U * .19f, {0, h * .5f, 0}, O * .025f, vary(c.doorColor, .1f));
        }
        parts++;
    }
    void doorUnit(vec3 S, vec3 U, vec3 O, float y0, const Opening& o, float angleDeg, bool canopy) {
        float w = o.u1 - o.u0, h = o.v1 - o.v0, cu = (o.u0 + o.u1) * .5f, cv = (o.v0 + o.v1) * .5f;
        vec3 hinge = S + U * o.u0 + vec3(0, o.v0, 0);
        vec3 D = normalize(rotY(U, angleDeg)), N = cross({0, 1, 0}, D); if (length(N) < 1e-6f) N = O; N = normalize(N);
        vec3 cen = hinge + D * (w * .5f) + vec3(0, h * .5f, 0);
        vec3 col = vary(c.doorColor, .06f);
        boxBasis(PCG_WOOD, cen, D * (w * .5f), {0, h * .5f, 0}, N * .035f, col);
        vec3 off = N * (.05f * (dot(N, O) < 0 ? -1.f : 1.f));
        for (float fr : {.28f, .72f}) boxBasis(PCG_WOOD, hinge + D * (w * .5f) + vec3(0, h * fr, 0) + off, D * (w * .36f), {0, h * .17f, 0}, N * .018f, vary(col * .82f, .05f));
        vec3 hc = hinge + D * (w - .14f) + vec3(0, std::min(1.05f, h * .48f), 0) + off * 1.8f;
        boxBasis(PCG_TRIM, hc, D * .04f, {0, .04f, 0}, N * .04f, {.75f, .75f, .72f});
        vec3 tc = c.trimColor;
        boxBasis(PCG_TRIM, S + U * o.u0 + vec3(0, cv, 0) + O * (wallT * .5f + .03f), U * .055f, {0, h * .5f + .03f, 0}, O * .045f, vary(tc, .02f));
        boxBasis(PCG_TRIM, S + U * o.u1 + vec3(0, cv, 0) + O * (wallT * .5f + .03f), U * .055f, {0, h * .5f + .03f, 0}, O * .045f, vary(tc, .02f));
        boxBasis(PCG_TRIM, S + U * cu + vec3(0, o.v1 + .05f, 0) + O * (wallT * .5f + .03f), U * (w * .5f + .06f), {0, .05f, 0}, O * .045f, vary(tc, .02f));
        box(PCG_TRIM, S + U * cu + vec3(0, .035f, 0) + O * (wallT * .5f + .3f), {w + .5f, .07f, .7f}, vary(baseColor(PCG_FLOOR), .05f), std::atan2(U.x, U.z) / DEG);
        if (canopy) {
            vec3 cc = S + U * cu + vec3(0, o.v1 + .32f, 0) + O * (wallT * .5f + .5f);
            boxBasis(PCG_ROOF, cc, U * (w * .5f + .35f), {0, .045f, 0}, O * .55f + vec3(0, -.07f, 0), vary(c.roofColor, .05f));
            for (int s = -1; s <= 1; s += 2) {
                vec3 a = S + U * (cu + s * (w * .5f + .2f)) + vec3(0, o.v1 + .02f, 0) + O * (wallT * .5f + .05f);
                vec3 b = a + O * .75f + vec3(0, .22f, 0);
                boxBasis(PCG_TRIM, (a + b) * .5f, U * .035f, (b - a) * .5f, O * .035f, vary(tc, .02f));
            }
        }
        parts++;
    }
    void facade(vec3 S, vec3 E, float y0, float y1, int kind, int floor) {
        vec3 U = E - S; float L = length(U); if (L < .05f) return; U = U / L;
        vec3 O = normalize(cross({0, 1, 0}, U)); vec3 mid = (S + E) * .5f;
        if (dot(O, mid) < 0) O = -O;
        std::vector<Opening> ops;
        bool doorHere = c.doors && floor == 0 && (kind == 0 || (kind == 1 && rng.chance(.12f + .3f * c.variation)));
        float doorW = std::min(c.doorWidth, L * .3f), doorU = L * .5f + rng.range(-1.f, 1.f) * L * .17f * c.variation;
        doorU = std::clamp(doorU, doorW * .5f + .3f, L - doorW * .5f - .3f);
        float doorH = std::min(c.doorHeight, y1 - y0 - .3f);
        if (doorHere && doorH > .8f) ops.push_back({doorU - doorW * .5f, doorU + doorW * .5f, 0, doorH, 1});
        if (c.windows) {
            int bays = std::clamp(int(std::round(L / 3.2f)), 1, 12);
            for (int i = 0; i < bays; i++) {
                float cen = (i + .5f) * L / bays + rng.range(-.25f, .25f) * c.variation;
                float w = std::min(c.windowWidth, L / bays * .64f), h = std::min(c.windowHeight, (y1 - y0) - c.windowSill - .45f);
                if (w < .3f || h < .35f) continue;
                float v0 = std::clamp(c.windowSill + rng.range(-.06f, .06f) * c.variation, .15f, std::max(.15f, y1 - y0 - h - .2f));
                if (doorHere && std::fabs(cen - doorU) < (w + doorW) * .5f + .35f) continue;
                if (rng.chance(.06f)) continue;
                ops.push_back({cen - w * .5f, cen + w * .5f, v0, v0 + h, 0});
            }
        }
        wall(S, E, y0, y1, ops, c.wallColor, PCG_WALL);
        for (auto& o : ops) {
            if (o.kind == 0) windowUnit(S, U, O, y0, o);
            else {
                doorUnit(S, U, O, y0, o, c.doorAngle, kind == 0);
                if (kind == 0) { hasFrontDoor = true; doorWorldX = S.x + U.x * ((o.u0 + o.u1) * .5f); }
            }
        }
    }
    void partition(vec3 S, vec3 E, float y0, float y1) {
        vec3 U = E - S; float L = length(U); if (L < .6f) return; U = U / L;
        vec3 O = normalize(cross({0, 1, 0}, U));
        float dw = std::min(.95f, L * .3f), dh = std::min(2.15f, y1 - y0 - .35f);
        float cen = std::clamp(L * .5f + rng.range(-1.f, 1.f) * L * .22f * c.variation, dw * .5f + .25f, L - dw * .5f - .25f);
        std::vector<Opening> ops;
        if (c.doors && dh > .8f) ops.push_back({cen - dw * .5f, cen + dw * .5f, 0, dh, 1});
        wall(S, E, y0, y1, ops, mixCol(c.wallColor, c.trimColor, .22f), PCG_WALL);
        if (!ops.empty() && rng.chance(.6f)) doorUnit(S, U, O, y0, ops[0], rng.range(-65.f, 65.f), false);
    }
    void perimeterTrim(float y, float h, float proud) {
        vec3 tc = vary(c.trimColor, .02f);
        box(PCG_TRIM, {0, y, -D * .5f - wallT * .5f - proud}, {W + wallT + proud * 2, h, .08f}, tc);
        box(PCG_TRIM, {0, y, D * .5f + wallT * .5f + proud}, {W + wallT + proud * 2, h, .08f}, tc);
        box(PCG_TRIM, {-W * .5f - wallT * .5f - proud, y, 0}, {.08f, h, D + wallT + proud * 2}, tc);
        box(PCG_TRIM, {W * .5f + wallT * .5f + proud, y, 0}, {.08f, h, D + wallT + proud * 2}, tc);
    }
    void floorSlab(float topY, bool hole) {
        float th = .22f, y = topY - th * .5f; vec3 col = vary(c.floorColor, .02f);
        if (!hole || !c.stairs) { box(PCG_FLOOR, {0, y, 0}, {W - .04f, th, D - .04f}, col); parts++; return; }
        float hx0 = stX0 - .08f, hx1 = stX0 + stRun + stLanding + .08f, hz0 = stZ0 - .08f, hz1 = stZ0 + stW + .18f;
        auto slab = [&](float x0, float x1, float z0, float z1) { if (x1 - x0 > .04f && z1 - z0 > .04f) box(PCG_FLOOR, {(x0 + x1) * .5f, y, (z0 + z1) * .5f}, {x1 - x0, th, z1 - z0}, vary(col, .03f)); };
        slab(-W * .5f, hx0, -D * .5f, D * .5f); slab(hx1, W * .5f, -D * .5f, D * .5f);
        slab(hx0, hx1, -D * .5f, hz0); slab(hx0, hx1, hz1, D * .5f);
        parts++;
    }
    void stairsFlight(float lower) {
        float riser = floorH / stSteps, upper = lower + floorH, zr = stZ0 + stW - .09f;
        vec3 col = vary(mixCol(c.doorColor, c.floorColor, .35f), .06f);
        for (int i = 0; i < stSteps; i++) {
            float top = lower + (i + 1) * riser;
            box(PCG_WOOD, {stX0 + (i + .5f) * stTread, (lower + top) * .5f, stZC}, {stTread + .04f, std::max(.05f, top - lower), stW}, vary(col, .05f));
        }
        box(PCG_WOOD, {stX0 + stRun + stLanding * .5f, upper - .11f, stZC}, {stLanding, .22f, stW}, vary(col, .05f));
        vec3 s0{stX0, lower + .18f, stZC}, s1{stX0 + stRun, upper - .18f, stZC};
        vec3 perp = normalize(vec3(-(upper - lower), stRun, 0)) * .1f;
        boxBasis(PCG_WOOD, (s0 + s1) * .5f, (s1 - s0) * .5f, perp, {0, 0, stW * .32f}, vary(col * .8f, .05f));
        for (int i : {0, stSteps / 2, stSteps - 1}) {
            float x = stX0 + (i + .5f) * stTread, top = lower + (i + 1) * riser;
            box(PCG_TRIM, {x, top + .45f, zr}, {.07f, .95f, .07f}, vary(c.trimColor, .02f));
        }
        vec3 r0{stX0 + .08f, lower + 1.02f, zr}, r1{stX0 + stRun - .04f, upper + .97f, zr};
        vec3 rp = normalize(vec3(-(upper - lower), stRun, 0)) * .04f;
        boxBasis(PCG_TRIM, (r0 + r1) * .5f, (r1 - r0) * .5f, rp, {0, 0, .04f}, vary(c.trimColor, .02f));
        parts++;
    }
    void roofBuild(float base) {
        float ov = std::max(0.f, c.overhang), hx = W * .5f + ov, hz = D * .5f + ov, rh = std::max(.2f, c.roofHeight);
        vec3 rc = vary(c.roofColor, .04f), rd = c.roofColor * .78f;
        auto underside = [&]() { quad(PCG_ROOF, {-hx, base + .02f, -hz}, {hx, base + .02f, -hz}, {hx, base + .02f, hz}, {-hx, base + .02f, hz}, vary(rd, .03f), {0, -1, 0}); };
        if (c.roof == 0) {
            box(PCG_ROOF, {0, base + .13f, 0}, {W + ov * 2, .26f, D + ov * 2}, rc);
            float ph = .38f;
            box(PCG_ROOF, {0, base + .26f + ph * .5f, -hz + .07f}, {W + ov * 2, ph, .14f}, vary(rc, .03f));
            box(PCG_ROOF, {0, base + .26f + ph * .5f, hz - .07f}, {W + ov * 2, ph, .14f}, vary(rc, .03f));
            box(PCG_ROOF, {-hx + .07f, base + .26f + ph * .5f, 0}, {.14f, ph, D + ov * 2}, vary(rc, .03f));
            box(PCG_ROOF, {hx - .07f, base + .26f + ph * .5f, 0}, {.14f, ph, D + ov * 2}, vary(rc, .03f));
        } else if (c.roof == 1) {
            float ry = base + rh;
            underside();
            quad(PCG_ROOF, {-hx, base, -hz}, {hx, base, -hz}, {hx, ry, 0}, {-hx, ry, 0}, rc, normalize(vec3(0, hz, -rh)));
            quad(PCG_ROOF, {hx, base, hz}, {-hx, base, hz}, {-hx, ry, 0}, {hx, ry, 0}, rc, normalize(vec3(0, hz, rh)));
            tri(PCG_WALL, {-W * .5f, base, -D * .5f}, {-W * .5f, base, D * .5f}, {-W * .5f, ry, 0}, vary(c.wallColor, .03f), {-1, 0, 0});
            tri(PCG_WALL, {W * .5f, base, D * .5f}, {W * .5f, base, -D * .5f}, {W * .5f, ry, 0}, vary(c.wallColor, .03f), {1, 0, 0});
            box(PCG_ROOF, {0, ry + .04f, 0}, {W + ov * 2 + .15f, .1f, .24f}, vary(rd, .03f));
            box(PCG_TRIM, {0, base + .03f, -hz}, {W + ov * 2, .1f, .07f}, vary(c.trimColor, .02f));
            box(PCG_TRIM, {0, base + .03f, hz}, {W + ov * 2, .1f, .07f}, vary(c.trimColor, .02f));
        } else if (c.roof == 2) {
            float ry = base + rh; underside();
            if (W >= D) {
                float rx = std::max(.25f, hx - hz);
                quad(PCG_ROOF, {-hx, base, -hz}, {hx, base, -hz}, {rx, ry, 0}, {-rx, ry, 0}, rc, normalize(vec3(0, hz, -rh)));
                quad(PCG_ROOF, {hx, base, hz}, {-hx, base, hz}, {-rx, ry, 0}, {rx, ry, 0}, rc, normalize(vec3(0, hz, rh)));
                tri(PCG_ROOF, {-hx, base, -hz}, {-rx, ry, 0}, {-hx, base, hz}, rc, normalize(vec3(-hz, hx - rx, 0)));
                tri(PCG_ROOF, {hx, base, -hz}, {hx, base, hz}, {rx, ry, 0}, rc, normalize(vec3(hz, hx - rx, 0)));
                box(PCG_ROOF, {0, ry + .03f, 0}, {rx * 2 + .2f, .09f, .22f}, vary(rd, .03f));
            } else {
                float rz = std::max(.25f, hz - hx);
                quad(PCG_ROOF, {-hx, base, -hz}, {hx, base, -hz}, {0, ry, -rz}, {0, ry, rz}, rc, normalize(vec3(-hz, 0, -rh)));
                quad(PCG_ROOF, {hx, base, hz}, {-hx, base, hz}, {0, ry, rz}, {0, ry, -rz}, rc, normalize(vec3(hz, 0, -rh)));
                // the two side trapezoids and two end triangles, written out so the normals stay honest on tall plans
                quad(PCG_ROOF, {-hx, base, hz}, {-hx, base, -hz}, {0, ry, -rz}, {0, ry, rz}, rc, normalize(vec3(-hx, 0, rh)));
                tri(PCG_ROOF, {hx, base, -hz}, {hx, base, hz}, {0, ry, rz}, rc, normalize(vec3(hx, 0, rh)));
                tri(PCG_ROOF, {hx, base, -hz}, {0, ry, -rz}, {hx, base, hz}, rc, normalize(vec3(hx, 0, rh)));
                box(PCG_ROOF, {0, ry + .03f, 0}, {.22f, .09f, rz * 2 + .2f}, vary(rd, .03f));
            }
        } else {
            float ry = base + rh; underside(); vec3 ap{0, ry, 0};
            quad(PCG_ROOF, {-hx, base, -hz}, {hx, base, -hz}, {hx, base, hz}, {-hx, base, hz}, rc, {0, 1, 0});
            tri(PCG_ROOF, {-hx, base, -hz}, {hx, base, -hz}, ap, rc, normalize(vec3(0, hz, -rh)));
            tri(PCG_ROOF, {hx, base, -hz}, {hx, base, hz}, ap, rc, normalize(vec3(hx, hz, 0)));
            tri(PCG_ROOF, {hx, base, hz}, {-hx, base, hz}, ap, rc, normalize(vec3(0, hz, rh)));
            tri(PCG_ROOF, {-hx, base, hz}, {-hx, base, -hz}, ap, rc, normalize(vec3(-hx, hz, 0)));
        }
        if (c.roof != 0 && c.variation > .12f && rng.chance(.65f)) {
            float cx = rng.range(-W * .3f, W * .3f), cz = rng.range(-D * .18f, D * .18f);
            float top = base + rh + rng.range(.3f, .6f), h = top - base;
            box(PCG_WALL, {cx, base + h * .5f, cz}, {.55f, h, .55f}, vary(c.wallColor * .85f, .06f));
            box(PCG_TRIM, {cx, top + .06f, cz}, {.75f, .12f, .75f}, vary(c.trimColor, .02f));
            parts++;
        }
        parts++;
    }
    void scatterBuild() {
        if (!c.scatter) return;
        int want = std::clamp(int(std::round(c.scatterCount)), 0, 400); float rad = std::max(1.f, c.scatterRadius);
        std::vector<vec3> placed;
        auto clear = [&](vec3 p) {
            if (std::fabs(p.x) < W * .5f + 1.5f && std::fabs(p.z) < D * .5f + 1.5f) return false;
            if (hasFrontDoor && std::fabs(p.x - doorWorldX) < 1.3f && p.z < -D * .5f && p.z > -D * .5f - 7.f) return false;
            for (auto& q : placed) if (length(vec3(p.x - q.x, 0, p.z - q.z)) < 1.35f) return false;
            return true;
        };
        for (int n = 0, tries = 0; n < want && tries < want * 30 + 30; tries++) {
            float a = rng.f() * 2 * PI, r = rad * std::sqrt(rng.f());
            vec3 p{std::cos(a) * r, 0, std::sin(a) * r};
            if (!clear(p)) continue;
            placed.push_back(p); float t = rng.f();
            if (t < c.treeAmount) {
                float th = rng.range(1.7f, 3.f), tr = rng.range(.1f, .2f);
                cyl(PCG_LANDSCAPE, p, tr, tr * .7f, th, 7, vary({.28f, .18f, .10f}, .15f));
                if (rng.chance(.45f)) {
                    cyl(PCG_LANDSCAPE, p + vec3(0, th * .35f, 0), rng.range(.95f, 1.35f), .05f, rng.range(1.9f, 2.8f), 8, vary({.11f, .23f, .10f}, .18f));
                    cyl(PCG_LANDSCAPE, p + vec3(0, th * .35f + .9f, 0), rng.range(.7f, 1.f), .05f, rng.range(1.4f, 2.f), 8, vary({.12f, .25f, .11f}, .18f));
                } else {
                    int blobs = 2 + rng.ri(3);
                    for (int i = 0; i < blobs; i++) {
                        vec3 cen = p + vec3(rng.range(-.55f, .55f), th + rng.range(.15f, .95f), rng.range(-.55f, .55f));
                        float s = rng.range(.75f, 1.35f);
                        sphere(PCG_LANDSCAPE, cen, {s, s * rng.range(.7f, .95f), s}, vary({.14f, .28f, .12f}, .22f), 9, 6, .12f);
                    }
                }
            } else if (t < c.treeAmount + .18f) {
                float s = rng.range(.35f, .95f);
                sphere(PCG_LANDSCAPE, p + vec3(0, s * .45f, 0), {s, s * .7f, s * rng.range(.75f, 1.1f)}, vary({.38f, .37f, .33f}, .18f), 8, 5, .32f);
            } else if (t < c.treeAmount + .3f) {
                for (int i = 0; i < 2 + rng.ri(2); i++) { float s = rng.range(.3f, .55f); sphere(PCG_LANDSCAPE, p + vec3(rng.range(-.4f, .4f), s * .55f, rng.range(-.4f, .4f)), {s, s * .8f, s}, vary({.15f, .30f, .13f}, .2f), 8, 5, .2f); }
            } else {
                float s = rng.range(.45f, .8f), yaw = rng.range(0.f, 180.f);
                box(PCG_WOOD, p + vec3(0, s * .5f, 0), {s, s, s}, vary(mixCol(c.doorColor, {.6f, .5f, .36f}, .5f), .12f), yaw);
                if (rng.chance(.4f)) box(PCG_WOOD, p + vec3(0, s + s * .22f, 0), {s * .62f, s * .45f, s * .62f}, vary(c.doorColor, .12f), yaw + rng.range(-18.f, 18.f));
            }
            parts++;
        }
    }
    void buildHouse(bool main) {
        float yTop = found + floorsN * floorH;
        if (found > .04f) { box(PCG_FLOOR, {0, found * .5f, 0}, {W + .4f, found, D + .4f}, vary(c.floorColor * .8f, .04f)); parts++; }
        if (c.buildFloors) { box(PCG_FLOOR, {0, found - .09f, 0}, {W - .04f, .18f, D - .04f}, vary(c.floorColor, .03f)); parts++; }
        if (found > .04f) perimeterTrim(found - .03f, .13f, .05f);
        for (int f = 0; f < floorsN; f++) {
            float y0 = found + f * floorH, y1 = y0 + floorH;
            if (f > 0 && c.buildFloors) floorSlab(y0, true);
            facade({-W * .5f, y0, -D * .5f}, {W * .5f, y0, -D * .5f}, y0, y1, 0, f);
            facade({W * .5f, y0, D * .5f}, {-W * .5f, y0, D * .5f}, y0, y1, 1, f);
            facade({-W * .5f, y0, D * .5f}, {-W * .5f, y0, -D * .5f}, y0, y1, 2, f);
            facade({W * .5f, y0, -D * .5f}, {W * .5f, y0, D * .5f}, y0, y1, 3, f);
            perimeterTrim(y0 + .09f, .14f, .035f);
            if (f == floorsN - 1) perimeterTrim(y1 - .1f, .16f, .05f);
            for (float sx : {-1.f, 1.f}) for (float sz : {-1.f, 1.f}) box(PCG_TRIM, {sx * (W * .5f + wallT * .5f), (y0 + y1) * .5f, sz * (D * .5f + wallT * .5f)}, {.2f, floorH, .2f}, vary(c.trimColor, .03f));
            if (c.interiorWalls) {
                for (int i = 1; i < roomsXN; i++) { float x = -W * .5f + W * i / roomsXN; partition({x, y0, -D * .5f + wallT}, {x, y0, D * .5f - wallT}, y0, y1); }
                for (int i = 1; i < roomsZN; i++) { float z = -D * .5f + D * i / roomsZN; partition({-W * .5f + wallT, y0, z}, {W * .5f - wallT, y0, z}, y0, y1); }
            }
            if (c.stairs && c.buildFloors && f + 1 < floorsN) stairsFlight(y0);
        }
        if (c.buildRoof) {
            if (c.buildFloors && c.roof != 0) { box(PCG_FLOOR, {0, yTop - .09f, 0}, {W - .04f, .18f, D - .04f}, vary(c.floorColor, .03f)); parts++; }
            roofBuild(yTop);
        }
        if (c.path && hasFrontDoor) {
            float z = -D * .5f - wallT - .5f, far = z - std::clamp(c.scatterRadius * .38f, 2.5f, 8.f);
            for (float zz = z; zz > far; zz -= .78f) box(PCG_FLOOR, {doorWorldX, .045f, zz}, {1.45f, .09f, .58f}, vary(mixCol(c.floorColor, c.trimColor, .3f), .08f), rng.range(-4.f, 4.f));
            parts++;
        }
        if (main) scatterBuild();
    }
    void build() {
        int n = std::clamp(int(std::round(c.layoutCount)), 1, 24);
        float gap = std::max(0.f, c.layoutSpacing);
        if (c.layout == 1) { // street row: fronts face -Z onto a road with sidewalks
            float step = W + gap, total = step * (n - 1), roadZ = -(D * .5f + 3.4f);
            for (int i = 0; i < n; i++) { tOff = {i * step - total * .5f, 0, 0}; tRot = i ? rng.range(-1.5f, 1.5f) : 0; tScale = i ? rng.range(.88f, 1.12f) : 1.f; buildHouse(i == 0); }
            tOff = {}; tRot = 0; tScale = 1;
            float roadLen = total + W + 12;
            box(PCG_FLOOR, {0, .06f, roadZ}, {roadLen, .12f, 5.4f}, vary(mixCol(c.floorColor, {.30f, .30f, .33f}, .75f), .05f));
            box(PCG_FLOOR, {0, .11f, -D * .5f - 1.15f}, {roadLen, .22f, 1.7f}, vary(mixCol(c.floorColor, c.trimColor, .35f), .05f));
            box(PCG_FLOOR, {0, .11f, roadZ - 3.55f}, {roadLen, .22f, 1.7f}, vary(mixCol(c.floorColor, c.trimColor, .35f), .05f));
            parts += 3;
        } else if (c.layout == 2) { // village ring around a plaza, fronts facing the centre
            float R = std::clamp(c.scatterRadius, 11.f, 60.f);
            box(PCG_FLOOR, {0, .07f, 0}, {13, .14f, 13}, vary(mixCol(c.floorColor, c.trimColor, .3f), .05f)); parts++;
            for (int i = 0; i < n; i++) {
                float a = float(i) / std::max(1, n) * 2 * PI + (i ? rng.range(-.05f, .05f) : 0.f);
                tOff = {std::cos(a) * R, 0, std::sin(a) * R};
                tRot = atan2f(std::cos(a), std::sin(a)) * (180.f / PI) + (i ? rng.range(-5.f, 5.f) : 0.f);
                tScale = i ? rng.range(.85f, 1.15f) : 1.f;
                buildHouse(i == 0);
            }
            tOff = {}; tRot = 0; tScale = 1;
        } else buildHouse(true);
    }
};
GiMesh compactCol(const GB& g) {
    GiMesh out; std::map<std::array<int, 3>, uint32_t> seen;
    auto key = [](vec3 p) { return std::array<int, 3>{int(std::llround(p.x * 2000.f)), int(std::llround(p.y * 2000.f)), int(std::llround(p.z * 2000.f))}; };
    for (uint32_t ix : g.i) {
        auto& vtx = g.v[ix]; vec3 p{vtx.p[0], vtx.p[1], vtx.p[2]}; auto k = key(p);
        auto it = seen.find(k); uint32_t id;
        if (it == seen.end()) { id = (uint32_t)out.p.size(); seen[k] = id; out.p.push_back(p); } else id = it->second;
        out.f.push_back(id);
    }
    return out;
}
} // namespace

void pcgEnsure(Entity& e, bool force) {
    auto c = e.get<CPCG>(); if (!c) return;
    uint64_t h = pcgHash(*c);
    if (!force && h == c->sig && (c->gen[PCG_WALL] || !c->enabled)) return;
    if (!c->enabled || !gpu.dev) { if (!c->enabled) { for (auto& g : c->gen) g.reset(); c->sig = h; c->tris = c->parts = 0; } return; }
    Builder b(*c); b.build();
    auto texPath = [](const std::string& n, const char* suf) { return n.empty() ? std::string() : "tex/" + n + "_" + suf + ".btex"; };
    auto mk = [&](int bucket, const std::string& alb, float rough, float metal, float tile, uint32_t shading, uint32_t flags, float alpha) {
        MaterialPush p; p.base = {1, 1, 1, alpha}; p.emissive = {0, 0, 0, bucket == PCG_GLASS ? 0 : c->normalStrength};
        p.mr = {std::clamp(rough, 0.f, 1.f), std::clamp(metal, 0.f, 1.f), tile, 0}; p.shading = shading; p.flags = flags;
        std::string nrm = alb.empty() ? std::string() : texPath(alb.empty() ? std::string() : (bucket == PCG_WALL ? c->wallTexture : bucket == PCG_ROOF ? c->roofTexture : bucket == PCG_FLOOR ? c->floorTexture : c->wallTexture), "nrm");
        std::string orm = nrm.empty() ? std::string() : texPath(alb.empty() ? std::string() : (bucket == PCG_WALL ? c->wallTexture : bucket == PCG_ROOF ? c->roofTexture : bucket == PCG_FLOOR ? c->floorTexture : c->wallTexture), "orm");
        c->mat[bucket] = renderer.material(alb, nrm, orm, p);
    };
    mk(PCG_WALL, texPath(c->wallTexture, "col"), c->roughness, c->metallic, 1, SH_STANDARD, 0, 1);
    mk(PCG_ROOF, texPath(c->roofTexture, "col"), std::max(c->roughness, .7f), c->metallic, 1, SH_STANDARD, 0, 1);
    mk(PCG_FLOOR, texPath(c->floorTexture, "col"), std::max(c->roughness, .65f), c->metallic * .5f, 1, SH_STANDARD, 0, 1);
    mk(PCG_TRIM, texPath(c->wallTexture, "col"), std::max(c->roughness - .1f, .35f), c->metallic, 1, SH_STANDARD, 0, 1);
    mk(PCG_WOOD, "", std::max(c->roughness, .55f), 0, 0, SH_STANDARD, 0, 1);
    mk(PCG_LANDSCAPE, "", 1, 0, 0, SH_STANDARD, 0, 1);
    mk(PCG_GLASS, "", .08f, 0, 0, SH_GLASS, MF_BLEND, .38f);
    c->tris = 0; c->parts = b.parts;
    for (int k = 0; k < PCG_BUCKETS; k++) {
        c->gen[k].reset();
        if (b.g[k].i.empty()) continue;
        GiMesh col = c->collision ? compactCol(b.g[k]) : GiMesh{};
        c->gen[k] = renderer.generated(b.g[k].v, b.g[k].i, std::move(col));
        c->tris += (int)b.g[k].i.size() / 3;
    }
    c->sig = h;
}
}
