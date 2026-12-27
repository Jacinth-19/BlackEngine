// Black Engine - terrain (see terrain.h).
#include "runtime/terrain.h"
#include <random> // Batch FI grass
#include <cmath>
#include <cstring>
namespace blk {
static const int RESN[6] = {33, 65, 97, 129, 193, 257};
int terrainResN(int resIdx) { return RESN[std::clamp(resIdx, 0, 5)]; }

// ---- base64 for the persisted heights ----
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static std::string b64enc(const std::vector<uint8_t>& d) {
    std::string r; r.reserve((d.size() + 2) / 3 * 4);
    for (size_t i = 0; i < d.size(); i += 3) {
        uint32_t v = (uint32_t)d[i] << 16; int n = 1;
        if (i + 1 < d.size()) { v |= (uint32_t)d[i + 1] << 8; n++; }
        if (i + 2 < d.size()) { v |= d[i + 2]; n++; }
        r += B64[(v >> 18) & 63]; r += B64[(v >> 12) & 63];
        r += n > 1 ? B64[(v >> 6) & 63] : '='; r += n > 2 ? B64[v & 63] : '=';
    }
    return r;
}
static bool b64dec(const std::string& s, std::vector<uint8_t>& d) {
    d.clear(); int val = 0, bits = -8;
    for (char c : s) {
        if (c == '=') break;
        int v = -1;
        for (int i = 0; i < 64; i++) if (B64[i] == c) { v = i; break; }
        if (v < 0) { if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue; return false; }
        val = (val << 6) | v; bits += 6;
        if (bits >= 0) { d.push_back((uint8_t)((val >> bits) & 255)); bits -= 8; }
    }
    return true;
}

// ---- deterministic value noise ----
static uint32_t thash(int x, int y, uint32_t s) { uint32_t h = s + 0x9E3779B9u * (uint32_t)(x * 374761393 + y * 668265263); h ^= h >> 13; h *= 1274126177u; h ^= h >> 16; return h % 100000u; }
static float vnoise(float x, float y, uint32_t s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float xf = x - xi, yf = y - yi, u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
    float a = thash(xi, yi, s) / 100000.f, b = thash(xi + 1, yi, s) / 100000.f, c = thash(xi, yi + 1, s) / 100000.f, d = thash(xi + 1, yi + 1, s) / 100000.f;
    return lerp(lerp(a, b, u), lerp(c, d, u), v);
}
static float fbm(float x, float y, uint32_t s) { float sum = 0, amp = .5f, tot = 0; for (int o = 0; o < 4; o++) { sum += amp * vnoise(x, y, s + (uint32_t)o * 101u); tot += amp; x *= 2.03f; y *= 2.03f; amp *= .5f; } return sum / tot; }

void terrainEncode(CTerrain& t) {
    std::vector<uint8_t> d; d.reserve(t.h.size() * 2);
    for (float y : t.h) { int16_t v = (int16_t)std::clamp((float)std::lround(y * 100.f), -32767.f, 32767.f); uint8_t b[2]; std::memcpy(b, &v, 2); d.push_back(b[0]); d.push_back(b[1]); }
    t.heights = b64enc(d);
}
void terrainGrassMaskDecode(CTerrain& t) { // Batch FJ grass density mask (uint8 grid at res N, like heights)
    int n = terrainResN(t.res);
    if ((int)t.gmask.size() == n * n) return;
    t.gmask.assign((size_t)n * n, 255);
    std::vector<uint8_t> d;
    if (!t.grassMask.empty() && b64dec(t.grassMask, d) && d.size() == (size_t)n * n) t.gmask = d;
}
void terrainGrassEncode(CTerrain& t) { terrainGrassMaskDecode(t); t.grassMask = b64enc(t.gmask); }
float terrainGrassAt(CTerrain& t, float lx, float lz) {
    terrainGrassMaskDecode(t);
    int n = terrainResN(t.res); if (n < 2) return 1;
    float gx = std::clamp((lx / t.size + .5f) * (n - 1), 0.f, float(n - 1)), gz = std::clamp((lz / t.size + .5f) * (n - 1), 0.f, float(n - 1));
    int x0 = int(gx), z0 = int(gz), x1 = std::min(x0 + 1, n - 1), z1 = std::min(z0 + 1, n - 1);
    float fx = gx - x0, fz = gz - z0;
    auto M = [&](int ix, int iz) { return float(t.gmask[(size_t)iz * n + ix]) / 255.f; };
    return lerp(lerp(M(x0, z0), M(x1, z0), fx), lerp(M(x0, z1), M(x1, z1), fx), fz);
}
void terrainGrassPaint(CTerrain& t, float lx, float lz, float radius, float amt) {
    terrainGrassMaskDecode(t);
    int n = terrainResN(t.res);
    float rCells = std::max(.5f, radius / t.size * (n - 1));
    float gx = (lx / t.size + .5f) * (n - 1), gz = (lz / t.size + .5f) * (n - 1);
    int x0 = std::max(0, int(gx - rCells)), x1 = std::min(n - 1, int(gx + rCells) + 1), z0 = std::max(0, int(gz - rCells)), z1 = std::min(n - 1, int(gz + rCells) + 1);
    for (int iz = z0; iz <= z1; iz++) for (int ix = x0; ix <= x1; ix++) {
        float d = std::sqrt(float(ix - gx) * float(ix - gx) + float(iz - gz) * float(iz - gz)) / rCells;
        if (d >= 1) continue;
        float fall = (1 - d) * (1 - d);
        uint8_t& m = t.gmask[(size_t)iz * n + ix];
        m = (uint8_t)std::clamp(float(m) + amt * fall * 255.f, 0.f, 255.f);
    }
}
void terrainRegen(CTerrain& t) {
    int n = terrainResN(t.res);
    uint32_t s = (uint32_t)std::lround(std::fabs(t.seed)) * 747796405u + 2891336453u;
    float amp = std::max(0.f, t.heightScale);
    t.h.assign((size_t)n * n, 0);
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        float u = i / float(n - 1), v = j / float(n - 1);
        float f = fbm(u * 3.f, v * 3.f, s);
        float edge = std::min(std::min(u, v), std::min(1 - u, 1 - v));
        float ef = std::clamp(edge / .12f, 0.f, 1.f); ef = ef * ef * (3 - 2 * ef);
        t.h[(size_t)j * n + i] = (f - .5f) * 2 * amp * ef;
    }
    terrainEncode(t);
}
bool terrainHeights(CTerrain& t) {
    int n = terrainResN(t.res);
    if ((int)t.h.size() == n * n) return true;
    std::vector<uint8_t> d;
    if (b64dec(t.heights, d) && d.size() == (size_t)n * n * 2) {
        t.h.resize((size_t)n * n);
        for (int i = 0; i < n * n; i++) { int16_t v; std::memcpy(&v, &d[(size_t)i * 2], 2); t.h[i] = v / 100.f; }
        return true;
    }
    terrainRegen(t);
    return (int)t.h.size() == n * n;
}
static uint64_t terrainSig(const CTerrain& t) { uint64_t g = (uint64_t)std::hash<float>{}(t.grassDensity * 1000.f) ^ (uint64_t)std::hash<float>{}(t.grassHeight * 1000.f) ^ (uint64_t)(uint32_t)(t.grassColorA.x * 1e5f) ^ (uint64_t)(uint32_t)(t.grassColorB.y * 1e5f) << 13 ^ (uint64_t)std::hash<std::string>{}(t.grassMask) ^ (uint64_t)std::hash<float>{}(t.ao * 1000.f) << 7; return (uint64_t)std::hash<std::string>{}(t.heights) ^ (uint64_t)(terrainResN(t.res) + 1) * 0x9E3779B97F4A7C15ull ^ (uint64_t)std::hash<float>{}(t.size) ^ g; } // Batch FI: grass params in sig
static void buildTerrainMesh(Entity& e, CTerrain& t) {
    auto* cm = e.get<CMesh>(); if (!cm) return;
    int n = terrainResN(t.res);
    float step = t.size / float(n - 1), uvrep = 8.f / t.size;
    auto H = [&](int i, int j) { return t.h[(size_t)std::clamp(j, 0, n - 1) * n + std::clamp(i, 0, n - 1)]; };
    std::vector<Vertex> v; v.reserve((size_t)n * n);
    std::vector<uint32_t> idx; idx.reserve((size_t)(n - 1) * (n - 1) * 6);
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
        float x = -t.size * .5f + i * step, z = -t.size * .5f + j * step, y = H(i, j);
        float dhdx = (H(i + 1, j) - H(i - 1, j)) / (2 * step), dhdz = (H(i, j + 1) - H(i, j - 1)) / (2 * step);
        vec3 nn = normalize(vec3(-dhdx, 1, -dhdz));
        vec3 tg = vec3(1, 0, 0) - nn * nn.x; float tl = length(tg); tg = tl > 1e-4f ? tg / tl : vec3(0, 0, 1);
        Vertex vtx{}; float pp[3] = {x, y, z}; std::memcpy(vtx.p, pp, 12);
        for (int k = 0; k < 3; k++) { vtx.n[k] = (int8_t)std::clamp(nn[k] * 127, -127.f, 127.f); vtx.t[k] = (int8_t)std::clamp(tg[k] * 127, -127.f, 127.f); }
        vtx.t[3] = 127;
        vtx.uv[0] = x * uvrep; vtx.uv[1] = z * uvrep;
        float rock = std::clamp(((1 - nn.y) - .35f) / .35f, 0.f, 1.f); rock = rock * rock * (3 - 2 * rock);
        vec3 tint = lerp(vec3(1), vec3(.6f, .56f, .52f), rock);
        if (t.ao > 0) { float occ = 0; const int dirs[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}}; for (auto& d : dirs) { int ni = std::clamp(i + d[0], 0, n - 1), nj = std::clamp(j + d[1], 0, n - 1); float rise = H(ni, nj) - y; if (rise > 0) occ += rise / (2 * step); } float af = std::clamp(1.f - t.ao * std::clamp(occ * .18f, 0.f, .85f), .15f, 1.f); tint = tint * af; }
        for (int k = 0; k < 3; k++) vtx.c[k] = (uint8_t)un8(tint[k]);
        vtx.c[3] = 255; vtx.mr[0] = vtx.mr[1] = vtx.mr[2] = 255; vtx.mr[3] = 0;
        v.push_back(vtx);
    }
    for (int j = 0; j < n - 1; j++) for (int i = 0; i < n - 1; i++) { uint32_t a = (uint32_t)(j * n + i), b = a + 1, c = a + n, d = c + 1; idx.insert(idx.end(), {a, c, b, b, c, d}); }
    size_t terrV = v.size(), terrI = idx.size(); // Batch FI: GI/nav collision soup excludes grass blades
    t.grassTris = 0; // Batch FI: grass blades baked into the terrain mesh (seeded scatter, slope-checked)
    if (t.grassDensity > 0) {
        std::mt19937 rng((uint32_t)(t.seed * 1000.f) + 7u); std::uniform_real_distribution<float> U(0.f, 1.f);
        int tries = (int)std::clamp(t.grassDensity * t.size * t.size * 1.6f, 0.f, 120000.f);
        auto gvert = [&](vec3 P, vec3 C, vec3 N) { Vertex q{}; float pp[3] = {P.x, P.y, P.z}; std::memcpy(q.p, pp, 12); for (int k = 0; k < 3; k++) q.n[k] = (int8_t)std::clamp(N[k] * 127, -127.f, 127.f); q.t[0] = 127; q.t[3] = 127; q.uv[0] = P.x * uvrep; q.uv[1] = P.z * uvrep; for (int k = 0; k < 3; k++) q.c[k] = (uint8_t)un8(std::clamp(C[k], 0.f, 1.f)); q.c[3] = 255; q.mr[0] = q.mr[1] = q.mr[2] = 255; v.push_back(q); }; // Batch FI: blade normals = side dir (up-normals flip black on backfaces)
        for (int i = 0; i < tries; i++) {
            float x = (U(rng) - .5f) * t.size, z = (U(rng) - .5f) * t.size;
            float e2 = step * .5f; float sx = (terrainHeightAt(t, x + e2, z) - terrainHeightAt(t, x - e2, z)) / (2 * e2), sz2 = (terrainHeightAt(t, x, z + e2) - terrainHeightAt(t, x, z - e2)) / (2 * e2);
            if (sx * sx + sz2 * sz2 > 1.7f) continue;
            if (terrainGrassAt(t, x, z) < U(rng)) continue; // Batch FJ painted grass mask (1 = unpainted)
            float y = terrainHeightAt(t, x, z);
            float hgt = t.grassHeight * (.65f + .7f * U(rng)); float yaw = U(rng) * 6.28318f; float wdt = .045f * (.7f + U(rng) * .6f);
            vec3 dir{std::cos(yaw), 0, std::sin(yaw)}, side{-dir.z, 0, dir.x};
            vec3 base{x, y - .02f, z}, top = base + vec3(dir.x * .18f * hgt, hgt, dir.z * .18f * hgt);
            vec3 colTop = lerp(t.grassColorA, t.grassColorB, U(rng)), colBot = colTop * .4f;
            uint32_t b0 = (uint32_t)v.size();
            gvert(base - side * wdt, colBot, side); gvert(base + side * wdt, colBot, side); gvert(top - side * wdt * .15f, colTop, side); gvert(top + side * wdt * .15f, colTop, side);
            idx.insert(idx.end(), {b0, b0 + 1, b0 + 2, b0, b0 + 2, b0 + 3}); t.grassTris += 2;
        }
    }
    GiMesh col; col.p.reserve(terrV);
    for (size_t vi = 0; vi < terrV; vi++) col.p.push_back({v[vi].p[0], v[vi].p[1], v[vi].p[2]});
    col.f.assign(idx.begin(), idx.begin() + terrI); // Batch FI: terrain-only soup for GI/nav
    cm->gen = renderer.generated(v, idx, std::move(col));
    t.tris = (int)idx.size() / 3;
}
void terrainEnsure(Entity& e, bool force) {
    auto* t = e.get<CTerrain>(); if (!t) return;
    auto* cm = e.get<CMesh>();
    if (!force && cm && cm->gen && terrainSig(*t) == t->sig) return;
    if (!terrainHeights(*t)) return;
    uint64_t h = terrainSig(*t);
    if (!force && cm && cm->gen && h == t->sig) return;
    buildTerrainMesh(e, *t);
    t->sig = h;
}
float terrainHeightAt(CTerrain& t, float lx, float lz) {
    if (!terrainHeights(t)) return 0;
    int n = terrainResN(t.res); float step = t.size / float(n - 1);
    float gx = std::clamp((lx + t.size * .5f) / step, 0.f, n - 1.f), gz = std::clamp((lz + t.size * .5f) / step, 0.f, n - 1.f);
    int i = std::min((int)gx, n - 2), j = std::min((int)gz, n - 2), fu = 0, fv = 0;
    float ux = gx - i, uz = gz - j; (void)fu; (void)fv;
    auto H = [&](int ii, int jj) { return t.h[(size_t)jj * n + ii]; };
    return lerp(lerp(H(i, j), H(i + 1, j), ux), lerp(H(i, j + 1), H(i + 1, j + 1), ux), uz);
}
void terrainBrush(CTerrain& t, float lx, float lz, float radius, int mode, float amt, bool invert, float flatY) {
    if (!terrainHeights(t)) return;
    int n = terrainResN(t.res); float step = t.size / float(n - 1);
    float gx = (lx + t.size * .5f) / step, gz = (lz + t.size * .5f) / step, gr = std::max(radius / step, .5f);
    int i0 = std::max(0, (int)std::floor(gx - gr)), i1 = std::min(n - 1, (int)std::ceil(gx + gr));
    int j0 = std::max(0, (int)std::floor(gz - gr)), j1 = std::min(n - 1, (int)std::ceil(gz + gr));
    float a = amt;
    if (mode == 0 && invert) a = -a;
    if (mode == 1) a = invert ? amt : -amt;
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) {
        float dx = i - gx, dz = j - gz, d2 = (dx * dx + dz * dz) / (gr * gr);
        if (d2 >= 1) continue;
        float fall = (1 - d2) * (1 - d2);
        float& h = t.h[(size_t)j * n + i];
        if (mode == 0 || mode == 1) h += a * fall;
        else if (mode == 2) { float avg = (t.h[(size_t)j * n + std::max(i - 1, 0)] + t.h[(size_t)j * n + std::min(i + 1, n - 1)] + t.h[(size_t)std::max(j - 1, 0) * n + i] + t.h[(size_t)std::min(j + 1, n - 1) * n + i]) * .25f; h = lerp(h, avg, std::clamp(amt * fall * 6, 0.f, 1.f)); }
        else h = lerp(h, flatY, std::clamp(amt * fall * 3, 0.f, 1.f));
    }
}
void terrainFlattenAll(CTerrain& t, float y) { if (!terrainHeights(t)) return; for (auto& q : t.h) q = y; }
}
