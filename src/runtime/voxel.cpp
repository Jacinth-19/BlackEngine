// Black Engine - voxel volumes (see voxel.h).
#include "runtime/voxel.h"
#include <cmath>
#include <cstring>
namespace blk {

// ---- base64 for the persisted cells (same codec as terrain heights) ----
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

// ---- deterministic value noise (2D for the surface, 3D for caves) ----
static uint32_t vhash2(int x, int y, uint32_t s) { uint32_t h = s + 0x9E3779B9u * (uint32_t)(x * 374761393 + y * 668265263); h ^= h >> 13; h *= 1274126177u; h ^= h >> 16; return h % 100000u; }
static uint32_t vhash3(int x, int y, int z, uint32_t s) { uint32_t h = s + 0x9E3779B9u * (uint32_t)(x * 374761393 + y * 668265263 + z * 1274126177); h ^= h >> 13; h *= 1274126177u; h ^= h >> 16; return h % 100000u; }
static float vnoise2(float x, float y, uint32_t s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float xf = x - xi, yf = y - yi, u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
    float a = vhash2(xi, yi, s) / 100000.f, b = vhash2(xi + 1, yi, s) / 100000.f, c = vhash2(xi, yi + 1, s) / 100000.f, d = vhash2(xi + 1, yi + 1, s) / 100000.f;
    return lerp(lerp(a, b, u), lerp(c, d, u), v);
}
static float vnoise3(float x, float y, float z, uint32_t s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y), zi = (int)std::floor(z);
    float xf = x - xi, yf = y - yi, zf = z - zi, u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf), w = zf * zf * (3 - 2 * zf);
    auto H = [&](int a, int b, int c) { return vhash3(a, b, c, s) / 100000.f; };
    return lerp(lerp(lerp(H(xi, yi, zi), H(xi + 1, yi, zi), u), lerp(H(xi, yi + 1, zi), H(xi + 1, yi + 1, zi), u), v),
                lerp(lerp(H(xi, yi, zi + 1), H(xi + 1, yi, zi + 1), u), lerp(H(xi, yi + 1, zi + 1), H(xi + 1, yi + 1, zi + 1), u), v), w);
}
static float fbm2(float x, float y, uint32_t s) { float sum = 0, amp = .5f, tot = 0; for (int o = 0; o < 4; o++) { sum += amp * vnoise2(x, y, s + (uint32_t)o * 101u); tot += amp; x *= 2.03f; y *= 2.03f; amp *= .5f; } return sum / tot; }
static float fbm3(float x, float y, float z, uint32_t s) { float sum = 0, amp = .5f, tot = 0; for (int o = 0; o < 3; o++) { sum += amp * vnoise3(x, y, z, s + (uint32_t)o * 101u); tot += amp; x *= 2.03f; y *= 2.03f; z *= 2.03f; amp *= .5f; } return sum / tot; }

static size_t vidx(const CVoxel& v, int x, int y, int z) { return (size_t)x + (size_t)v.gx * ((size_t)z + (size_t)v.gz * (size_t)y); }
static void clampDims(CVoxel& v) { v.gx = std::clamp(v.gx, 1, 256); v.gy = std::clamp(v.gy, 1, 128); v.gz = std::clamp(v.gz, 1, 256); }

void voxelEncode(CVoxel& v) { v.data = b64enc(v.vox); }

void voxelRegen(CVoxel& v) {
    clampDims(v);
    uint32_t s = (uint32_t)std::lround(std::fabs(v.seed)) * 747796405u + 2891336453u;
    v.vox.assign((size_t)v.gx * v.gy * v.gz, 0);
    float base = v.gy * .38f;
    for (int z = 0; z < v.gz; z++) for (int x = 0; x < v.gx; x++) {
        float u = v.gx > 1 ? x / float(v.gx - 1) : .5f, w = v.gz > 1 ? z / float(v.gz - 1) : .5f;
        float f = fbm2(u * 3.f, w * 3.f, s);
        int top = std::clamp(int(std::floor(base + (f - .5f) * 2 * v.heightScale)), 0, v.gy - 1);
        bool beach = top < v.gy * .34f;
        for (int y = 0; y <= top; y++) {
            int d = top - y;
            int m = y == 0 ? 2 : d == 0 ? (beach ? 4 : 3) : d <= 2 ? 1 : 2;
            if (y > 0 && y < top - 1 && v.caveAmt > 0.01f) {
                float n3 = fbm3(x * .09f, y * .13f, z * .09f, s + 777u);
                if (n3 > 1.f - v.caveAmt * .45f) m = 0;
            }
            v.vox[vidx(v, x, y, z)] = (uint8_t)m;
        }
    }
    voxelEncode(v);
}

bool voxelData(CVoxel& v) {
    clampDims(v);
    size_t n = (size_t)v.gx * v.gy * v.gz;
    if (v.vox.size() == n) return true;
    std::vector<uint8_t> d;
    if (b64dec(v.data, d) && d.size() == n) { v.vox = std::move(d); return true; }
    voxelRegen(v);
    return v.vox.size() == n;
}

int voxelAt(const CVoxel& v, int x, int y, int z) {
    if (x < 0 || y < 0 || z < 0 || x >= v.gx || y >= v.gy || z >= v.gz || v.vox.size() != (size_t)v.gx * v.gy * v.gz) return -1;
    return v.vox[vidx(v, x, y, z)];
}
bool voxelSet(CVoxel& v, int x, int y, int z, int mat) {
    if (x < 0 || y < 0 || z < 0 || x >= v.gx || y >= v.gy || z >= v.gz || v.vox.size() != (size_t)v.gx * v.gy * v.gz) return false;
    v.vox[vidx(v, x, y, z)] = (uint8_t)std::clamp(mat, 0, 255);
    return true;
}
int voxelSolids(const CVoxel& v) { int n = 0; for (uint8_t c : v.vox) if (c) n++; return n; }
bool voxelCellAt(const CVoxel& v, vec3 local, int out[3]) {
    out[0] = int(std::floor((local.x + v.gx * v.cell * .5f) / v.cell));
    out[1] = int(std::floor(local.y / v.cell));
    out[2] = int(std::floor((local.z + v.gz * v.cell * .5f) / v.cell));
    return out[0] >= 0 && out[1] >= 0 && out[2] >= 0 && out[0] < v.gx && out[1] < v.gy && out[2] < v.gz;
}
vec3 voxelCellCenter(const CVoxel& v, int x, int y, int z) {
    return {-v.gx * v.cell * .5f + (x + .5f) * v.cell, (y + .5f) * v.cell, -v.gz * v.cell * .5f + (z + .5f) * v.cell};
}
float voxelTopAt(const CVoxel& v, float lx, float lz) {
    int c[3];
    if (!voxelCellAt(v, {lx, 0, lz}, c)) return -1;
    for (int y = v.gy - 1; y >= 0; y--) if (voxelAt(v, c[0], y, c[2]) > 0) return (y + 1) * v.cell;
    return -1;
}

// ---- meshing: one quad per exposed cell face, baked directional shading ----
static const int VXDIR[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
// corner offsets (cell units), wound so (v1-v0)x(v2-v0) = face normal
static const float VXFACE[6][4][3] = {
    {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}}, // +X
    {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}, // -X
    {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}}, // +Y
    {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, // -Y
    {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}, // +Z
    {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}}, // -Z
};
static vec3 voxColor(int m, int dir) {
    vec3 c;
    switch (m) {
        case 1: c = {0.55f, 0.42f, 0.30f}; break;                                    // dirt
        case 2: c = {0.56f, 0.56f, 0.60f}; break;                                    // rock
        case 3: c = dir == 2 ? vec3{0.38f, 0.68f, 0.32f} : vec3{0.50f, 0.40f, 0.28f}; break; // grass
        case 4: c = {0.86f, 0.79f, 0.56f}; break;                                    // sand
        case 5: c = {0.64f, 0.47f, 0.29f}; break;                                    // wood
        default: c = {0.8f, 0.8f, 0.8f}; break;
    }
    float sh = dir == 2 ? 1.f : dir == 3 ? .55f : (dir < 2 ? .8f : .68f);
    return c * sh;
}
static void buildVoxelMesh(Entity& e, CVoxel& v) {
    auto* cm = e.get<CMesh>(); if (!cm) return;
    float ox = -v.gx * v.cell * .5f, oz = -v.gz * v.cell * .5f;
    std::vector<Vertex> verts; std::vector<uint32_t> idx;
    int solids = 0;
    for (int y = 0; y < v.gy; y++) for (int z = 0; z < v.gz; z++) for (int x = 0; x < v.gx; x++) {
        int m = voxelAt(v, x, y, z); if (m <= 0) continue;
        solids++;
        float bx = ox + x * v.cell, by = y * v.cell, bz = oz + z * v.cell;
        for (int d = 0; d < 6; d++) {
            if (voxelAt(v, x + VXDIR[d][0], y + VXDIR[d][1], z + VXDIR[d][2]) > 0) continue;
            uint32_t base = (uint32_t)verts.size();
            vec3 nor{(float)VXDIR[d][0], (float)VXDIR[d][1], (float)VXDIR[d][2]};
            vec3 tan = d < 2 ? vec3{0, 0, 1} : vec3{1, 0, 0};
            vec3 col = voxColor(m, d);
            for (int k = 0; k < 4; k++) {
                float cx = bx + VXFACE[d][k][0] * v.cell, cy = by + VXFACE[d][k][1] * v.cell, cz = bz + VXFACE[d][k][2] * v.cell;
                Vertex vtx{}; float pp[3] = {cx, cy, cz}; std::memcpy(vtx.p, pp, 12);
                for (int q = 0; q < 3; q++) { vtx.n[q] = (int8_t)std::clamp(nor[q] * 127, -127.f, 127.f); vtx.t[q] = (int8_t)std::clamp(tan[q] * 127, -127.f, 127.f); }
                vtx.n[3] = 0; vtx.t[3] = 127;
                float uu = (d >= 2 && d < 4) ? cx : (d < 2 ? cz : cx), vv = (d >= 2 && d < 4) ? cz : cy;
                vtx.uv[0] = uu / v.cell; vtx.uv[1] = vv / v.cell;
                for (int q = 0; q < 3; q++) vtx.c[q] = (uint8_t)un8(col[q]);
                vtx.c[3] = 255; vtx.mr[0] = vtx.mr[1] = vtx.mr[2] = 255; vtx.mr[3] = 0;
                verts.push_back(vtx);
            }
            idx.insert(idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
    }
    v.solids = solids;
    if (verts.empty()) { cm->gen.reset(); v.tris = 0; return; }
    GiMesh col; col.p.reserve(verts.size());
    for (auto& q : verts) col.p.push_back({q.p[0], q.p[1], q.p[2]});
    col.f = idx;
    cm->gen = renderer.generated(verts, idx, std::move(col));
    v.tris = (int)idx.size() / 3;
}
static uint64_t voxelSig(const CVoxel& v) { return (uint64_t)std::hash<std::string>{}(v.data) ^ (uint64_t)((uint32_t)v.gx * 73856093u ^ (uint32_t)v.gy * 19349663u ^ (uint32_t)v.gz * 83492791u) ^ (uint64_t)std::hash<float>{}(v.cell) * 2654435761ull; }
void voxelEnsure(Entity& e, bool force) {
    auto* v = e.get<CVoxel>(); if (!v) return;
    auto* cm = e.get<CMesh>();
    if (!voxelData(*v)) return;
    if (!force && cm && cm->gen && voxelSig(*v) == v->sig) return;
    buildVoxelMesh(e, *v);
    v->sig = voxelSig(*v);
}
void voxelRebuild(Entity& e) {
    auto* v = e.get<CVoxel>(); if (!v) return;
    voxelEncode(*v);
    voxelEnsure(e, true);
}
}
