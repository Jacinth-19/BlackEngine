// Black Engine - interactive fabric (FabricPlay-style): worn cloth state, fitting, garments.
// The cloth mesh is generated at runtime from base64 state stored on CFabric, so the editor,
// the player and undo all share one representation.
#include "runtime/world.h"
#include <cmath>
#include <cstring>
namespace blk {
const char* FABRICNAMES[11] = {"Nylon", "Denim", "Latex", "Fishnet", "Lace", "Knit", "Silk", "Leather", "Stretch film", "Puffer", "Cotton"};
const char* LIQUIDNAMES[9] = {"Water", "Blood", "Ink", "Milk", "Coffee", "Crude oil", "Honey", "Slime", "Custom colour"};
const char* FINENAMES[2] = {"Low", "High"};
const char* GARMENTNAMES[13] = {"Fit to object", "Tights", "Stockings", "Knee socks", "Socks", "Trousers", "Skirt", "Slip dress", "Sweater", "Jacket", "T-shirt", "Tank top", "Arm warmers"};

static std::string fabB64Enc(const std::vector<uint8_t>& d) {
    static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o; o.reserve(d.size() * 4 / 3 + 4);
    for (size_t i = 0; i < d.size(); i += 3) {
        int rem = (int)std::min<size_t>(3, d.size() - i); uint32_t v = d[i] << 16; if (rem > 1) v |= d[i + 1] << 8; if (rem > 2) v |= d[i + 2];
        o += T[(v >> 18) & 63]; o += T[(v >> 12) & 63]; o += rem > 1 ? T[(v >> 6) & 63] : '='; o += rem > 2 ? T[v & 63] : '=';
    }
    return o;
}
static bool fabB64Dec(const std::string& s, std::vector<uint8_t>& d) {
    auto val = [](char c) -> int { if (c >= 'A' && c <= 'Z') return c - 'A'; if (c >= 'a' && c <= 'z') return c - 'a' + 26; if (c >= '0' && c <= '9') return c - '0' + 52; if (c == '+') return 62; if (c == '/') return 63; return -1; };
    d.clear();
    for (size_t i = 0; i + 3 < s.size() + 1 && i + 3 <= s.size(); i += 4) {
        int a = val(s[i]), b = val(s[i + 1]); if (a < 0 || b < 0) return false;
        int c = s[i + 2] == '=' ? 0 : val(s[i + 2]), e = s[i + 3] == '=' ? 0 : val(s[i + 3]);
        if (s[i + 2] != '=' && c < 0) return false; if (s[i + 3] != '=' && e < 0) return false;
        uint32_t v = (a << 18) | (b << 12) | (c << 6) | e;
        d.push_back((v >> 16) & 255); if (s[i + 2] != '=') d.push_back((v >> 8) & 255); if (s[i + 3] != '=') d.push_back(v & 255);
    }
    return true;
}
std::string fabricEncode(const FabricState& s) {
    std::vector<uint8_t> b;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((v >> (8 * i)) & 255); };
    auto f32 = [&](float v) { uint32_t x; memcpy(&x, &v, 4); u32(x); };
    u32((uint32_t)s.pos.size()); u32((uint32_t)s.faces.size());
    for (auto& f : s.faces) for (int k = 0; k < 3; k++) u32(f[k]);
    for (auto& u : s.uv) { f32(u.x); f32(u.y); }
    for (auto& p : s.pos) { f32(p.x); f32(p.y); f32(p.z); }
    for (auto& d : s.dmg) for (int k = 0; k < 3; k++) b.push_back(d[k]);
    for (uint8_t a : s.alive) b.push_back(a);
    return fabB64Enc(b);
}
bool fabricDecode(const std::string& b64, FabricState& s) {
    std::vector<uint8_t> b; if (!fabB64Dec(b64, b) || b.size() < 8) return false;
    size_t o = 0; auto u32 = [&]() { uint32_t v = 0; for (int i = 0; i < 4; i++) v |= (uint32_t)b[o++] << (8 * i); return v; };
    auto f32 = [&]() { uint32_t x = u32(); float v; memcpy(&v, &x, 4); return v; };
    uint32_t nv = u32(), nf = u32();
    if (nv == 0 || nf == 0 || nv > 200000 || nf > 400000) return false;
    if (b.size() < 8 + (size_t)nf * 12 + (size_t)nv * 8 + (size_t)nv * 12 + (size_t)nv * 3 + nf) return false;
    s.faces.resize(nf); for (auto& f : s.faces) for (int k = 0; k < 3; k++) f[k] = u32();
    s.uv.resize(nv); for (auto& u : s.uv) { u.x = f32(); u.y = f32(); }
    s.pos.resize(nv); for (auto& p : s.pos) { p.x = f32(); p.y = f32(); p.z = f32(); }
    s.dmg.resize(nv); for (auto& d : s.dmg) for (int k = 0; k < 3; k++) d[k] = b[o++];
    s.alive.resize(nf); for (auto& a : s.alive) a = b[o++];
    return s.valid();
}
vec3 fabricLiquidColor(int liquid, const vec3& tint) {
    switch (liquid) {
        case 0: return {0.45f, 0.5f, 0.55f}; case 1: return {0.35f, 0.05f, 0.05f}; case 2: return {0.07f, 0.07f, 0.15f};
        case 3: return {0.92f, 0.9f, 0.84f}; case 4: return {0.3f, 0.17f, 0.08f}; case 5: return {0.045f, 0.04f, 0.035f};
        case 6: return {0.72f, 0.45f, 0.1f}; case 7: return {0.35f, 0.65f, 0.25f}; default: return tint;
    }
}
static void fabSmoothNormals(const std::vector<vec3>& P, const std::vector<std::array<uint32_t, 3>>& F, std::vector<vec3>& N, std::vector<vec3>* T = nullptr, const std::vector<vec2>* UV = nullptr) {
    N.assign(P.size(), vec3{});
    if (T) T->assign(P.size(), vec3{});
    std::vector<vec3> tan(P.size());
    for (auto& f : F) {
        if (f[0] >= P.size() || f[1] >= P.size() || f[2] >= P.size()) continue;
        vec3 e1 = P[f[1]] - P[f[0]], e2 = P[f[2]] - P[f[0]]; vec3 fn = cross(e1, e2);
        for (int k = 0; k < 3; k++) N[f[k]] += fn;
        if (T && UV && UV->size() == P.size()) { vec2 d1{(*UV)[f[1]].x - (*UV)[f[0]].x, (*UV)[f[1]].y - (*UV)[f[0]].y}, d2{(*UV)[f[2]].x - (*UV)[f[0]].x, (*UV)[f[2]].y - (*UV)[f[0]].y}; float det = d1.x * d2.y - d2.x * d1.y; if (std::fabs(det) > 1e-9f) { vec3 tj = (e1 * d2.y - e2 * d1.y) / det; for (int k = 0; k < 3; k++) tan[f[k]] += tj; } }
    }
    for (size_t i = 0; i < P.size(); i++) { float l = length(N[i]); N[i] = l > 1e-9f ? N[i] / l : vec3(0, 1, 0); if (T) { vec3 t = tan[i] - N[i] * dot(tan[i], N[i]); float tl = length(t); (*T)[i] = tl > 1e-9f ? t / tl : normalize(cross(N[i], std::fabs(N[i].y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0))); } }
}
static void fabSubdivide(std::vector<vec3>& P, std::vector<std::array<uint32_t, 3>>& F) {
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> mid;
    auto getMid = [&](uint32_t a, uint32_t b) -> uint32_t {
        auto key = std::minmax(a, b); auto it = mid.find(key); if (it != mid.end()) return it->second;
        uint32_t n = (uint32_t)P.size(); P.push_back((P[a] + P[b]) * .5f); mid[key] = n; return n;
    };
    std::vector<std::array<uint32_t, 3>> out; out.reserve(F.size() * 4);
    for (auto& f : F) { uint32_t ab = getMid(f[0], f[1]), bc = getMid(f[1], f[2]), ca = getMid(f[2], f[0]); out.push_back({f[0], ab, ca}); out.push_back({ab, f[1], bc}); out.push_back({ca, bc, f[2]}); out.push_back({ab, bc, ca}); }
    F.swap(out);
}
static bool fabWeldShape(int shape, std::vector<vec3>& P, std::vector<std::array<uint32_t, 3>>& F) {
    auto* m = renderer.shape(shape); if (!m || m->cpuP.empty() || m->cpuI.empty()) return false;
    std::map<std::tuple<int, int, int>, uint32_t> seen; P.clear();
    auto vert = [&](uint32_t vi) -> uint32_t {
        vec3 p = m->cpuP[vi]; auto key = std::make_tuple((int)std::lround(p.x * 10000.f), (int)std::lround(p.y * 10000.f), (int)std::lround(p.z * 10000.f));
        auto it = seen.find(key); if (it != seen.end()) return it->second;
        uint32_t n = (uint32_t)P.size(); P.push_back(p); seen[key] = n; return n;
    };
    for (size_t i = 0; i + 2 < m->cpuI.size(); i += 3) F.push_back({vert(m->cpuI[i]), vert(m->cpuI[i + 1]), vert(m->cpuI[i + 2])});
    return !P.empty();
}
static std::string fabLower(const std::string& s) { std::string o = s; for (char& c : o) c = (char)tolower((unsigned char)c); return o; }
static bool fabHas(const std::string& n, const char* sub) { return n.find(sub) != std::string::npos; }
static int fabJoint(Model* md, std::initializer_list<const char*> subs, std::initializer_list<const char*> nots, int side) {
    for (int i = 0; i < (int)md->joints.size(); i++) {
        std::string n = fabLower(md->joints[i].name);
        bool left = fabHas(n, "left") || fabHas(n, ".l") || fabHas(n, "_l");
        if (side == 1 && !left) continue; if (side == 0 && left) continue;
        bool ok = false; for (auto* s : subs) if (fabHas(n, s)) { ok = true; break; }
        if (!ok) continue;
        bool bad = false; for (auto* s : nots) if (fabHas(n, s)) { bad = true; break; }
        if (!bad) return i;
    }
    return -1;
}
static vec3 fabJointPos(Model* md, int i) { mat4 b; memcpy(b.m, md->joints[i].ibm, 64); return inverse(b).pos(); }
static vec3 fabMix(const vec3& a, const vec3& b, float t) { return a + (b - a) * t; }
static void fabTube(const std::vector<vec3>& pin, const std::vector<float>& rin, int radial, std::vector<vec3>& P, std::vector<std::array<uint32_t, 3>>& F) {
    std::vector<vec3> pts; std::vector<float> rs;
    for (size_t i = 0; i + 1 < pin.size(); i++) {
        float len = length(pin[i + 1] - pin[i]); int steps = std::max(1, (int)std::ceil(len / .06f));
        for (int s2 = 0; s2 < steps; s2++) { float t = s2 / (float)steps; pts.push_back(fabMix(pin[i], pin[i + 1], t)); rs.push_back(fabMix(vec3(rin[i]), vec3(rin[i + 1]), t).x); }
    }
    pts.push_back(pin.back()); rs.push_back(rin.back());
    uint32_t base0 = (uint32_t)P.size();
    for (size_t i = 0; i < pts.size(); i++) {
        vec3 tg = i + 1 < pts.size() ? pts[i + 1] - pts[i] : pts[i] - pts[i - 1]; float l = length(tg); tg = l > 1e-9f ? tg / l : vec3(0, 1, 0);
        vec3 arb = std::fabs(tg.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0); vec3 u = normalize(cross(tg, arb)), v = cross(tg, u);
        for (int j = 0; j < radial; j++) { float a = j * 2 * PI / radial; P.push_back(pts[i] + (u * std::cos(a) + v * std::sin(a)) * rs[i]); }
    }
    for (size_t i = 0; i + 1 < pts.size(); i++) for (int j = 0; j < radial; j++) {
        uint32_t a = base0 + (uint32_t)(i * radial + j), b = base0 + (uint32_t)(i * radial + (j + 1) % radial), c = a + radial, d = b + radial;
        F.push_back({a, c, b}); F.push_back({b, c, d});
    }
}
static bool fabGarment(const CFabric& f, std::vector<vec3>& P, std::vector<std::array<uint32_t, 3>>& F) {
    auto* md = renderer.model(f.source); if (!md || md->joints.empty()) return false;
    int hips = fabJoint(md, {"hips"}, {}, -1);
    if (hips < 0) for (int i = 0; i < (int)md->joints.size(); i++) if (md->joints[i].parent < 0) { hips = i; break; }
    if (hips < 0) return false;
    int spine = -1, chest = -1, neck = fabJoint(md, {"neck"}, {}, -1);
    for (int i = 0; i < (int)md->joints.size(); i++) { std::string n = fabLower(md->joints[i].name); if (fabHas(n, "spine") && fabJointPos(md, i).y > fabJointPos(md, hips).y) { if (spine < 0) spine = i; else if (chest < 0) chest = i; } }
    int chest2 = fabJoint(md, {"chest"}, {}, -1); if (chest2 >= 0) chest = chest2;
    if (spine < 0) spine = hips; if (chest < 0) chest = spine;
    vec3 pHips = fabJointPos(md, hips), pSpine = fabJointPos(md, spine), pChest = fabJointPos(md, chest), pNeck = neck >= 0 ? fabJointPos(md, neck) : pChest + vec3(0, .18f, 0);
    float hs = std::clamp((pNeck.y - std::min(pHips.y, 0.f)) / 1.65f, .7f, 1.35f);
    vec3 down = pHips - pSpine; down = length(down) > 1e-5f ? normalize(down) : vec3(0, -1, 0);
    auto leg = [&](int side, float rTop, float rMid, float rLow, float rEnd, float startMix) {
        int th = fabJoint(md, {"upleg", "upperleg", "thigh"}, {}, side), sh = fabJoint(md, {"leg", "calf", "shin", "lowerleg"}, {"upleg", "upperleg", "thigh", "foot", "ankle", "toe"}, side), ft = fabJoint(md, {"foot", "ankle"}, {"toe"}, side);
        if (th < 0 || sh < 0) return;
        vec3 pT = fabJointPos(md, th), pS = fabJointPos(md, sh), pF = ft >= 0 ? fabJointPos(md, ft) : pS + vec3(0, -.4f, 0);
        fabTube({fabMix(pHips, pT, startMix), pT, pS, pF}, {rTop * hs, rMid * hs, rLow * hs, rEnd * hs}, 10, P, F);
    };
    auto arm = [&](int side, float rB, float rM, float rE, float endMix) {
        int ua = fabJoint(md, {"arm"}, {"fore", "hand", "wrist"}, side), fa2 = fabJoint(md, {"forearm", "lowerarm", "fore"}, {"hand"}, side), ha = fabJoint(md, {"hand", "wrist"}, {}, side);
        if (ua < 0 || fa2 < 0) return;
        vec3 pU = fabJointPos(md, ua), pFA = fabJointPos(md, fa2), pH = ha >= 0 ? fabJointPos(md, ha) : pFA + (pFA - pU);
        fabTube({fabMix(pChest, pU, .18f), pU, pFA, fabMix(pFA, pH, endMix)}, {rB * hs, rB * hs, rM * hs, rE * hs}, 10, P, F);
    };
    auto torso = [&](float r0, float r1, float r2, float r3, float below) {
        fabTube({pHips + down * below, pSpine, pChest, pNeck}, {r0 * hs, r1 * hs, r2 * hs, r3 * hs}, 12, P, F);
    };
    auto skirt = [&](float lenScale) {
        vec3 arb = std::fabs(down.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0); vec3 u = normalize(cross(down, arb)), v = cross(down, u);
        uint32_t base0 = (uint32_t)P.size(); const int rings = 6, radial = 16;
        for (int i = 0; i < rings; i++) {
            float t = i / (float)(rings - 1); vec3 c = pHips + down * (t * .48f * lenScale - .03f); float r = (.155f + t * .21f) * hs;
            for (int j = 0; j < radial; j++) { float a = j * 2 * PI / radial; P.push_back(c + (u * std::cos(a) + v * std::sin(a)) * r); }
        }
        for (int i = 0; i + 1 < rings; i++) for (int j = 0; j < radial; j++) {
            uint32_t a = base0 + i * radial + j, b = base0 + i * radial + (j + 1) % radial, c = a + radial, d = b + radial;
            F.push_back({a, b, c}); F.push_back({b, d, c});
        }
    };
    switch (f.garment) {
        case 1: leg(1, .088f, .082f, .064f, .05f, .3f); leg(0, .088f, .082f, .064f, .05f, .3f); break;
        case 2: leg(1, .08f, .068f, .052f, .045f, 1.4f); leg(0, .08f, .068f, .052f, .045f, 1.4f); break; /* startMix>1 = below thigh toward shin */
        case 3: leg(1, .072f, .066f, .058f, .05f, .55f); leg(0, .072f, .066f, .058f, .05f, .55f); break;
        case 4: leg(1, .062f, .058f, .05f, .045f, 1.85f); leg(0, .062f, .058f, .05f, .045f, 1.85f); break;
        case 5: leg(1, .105f, .098f, .078f, .06f, .3f); leg(0, .105f, .098f, .078f, .06f, .3f); break;
        case 6: skirt(1); break;
        case 7: torso(.165f, .172f, .168f, .15f, 0); skirt(1); break;
        case 8: torso(.185f, .19f, .185f, .1f, 0); arm(1, .072f, .068f, .05f, .85f); arm(0, .072f, .068f, .05f, .85f); break;
        case 9: torso(.2f, .205f, .2f, .16f, .14f); arm(1, .078f, .072f, .05f, .85f); arm(0, .078f, .072f, .05f, .85f); break;
        case 10: torso(.175f, .178f, .172f, .12f, 0); arm(1, .07f, .068f, .055f, .5f); arm(0, .07f, .068f, .055f, .5f); break;
        case 11: torso(.168f, .172f, .168f, .15f, 0); break;
        case 12: arm(1, .066f, .064f, .055f, .85f); arm(0, .066f, .064f, .055f, .85f); break;
        default: return false;
    }
    return !P.empty() && !F.empty();
}
static bool fabModelFit(const std::string& path, std::vector<vec3>& P, std::vector<std::array<uint32_t, 3>>& F) {
    auto* md = renderer.model(path); if (!md || md->mesh.cpuI.size() < 3) return false;
    auto& MI = md->mesh.cpuI;
    std::vector<vec3> MP;
    if (!md->mesh.cpuV.empty()) { MP.resize(md->mesh.cpuV.size()); for (size_t i = 0; i < MP.size(); i++) MP[i] = {md->mesh.cpuV[i].p[0], md->mesh.cpuV[i].p[1], md->mesh.cpuV[i].p[2]}; }
    else MP = md->mesh.cpuP;
    if (MP.empty()) return false;
    vec3 mn(1e9f), mx(-1e9f); for (auto& p : MP) { mn = vmin(mn, p); mx = vmax(mx, p); }
    float diag = length(mx - mn); if (diag < 1e-6f) return false;
    for (int pass = 0; pass < 9; pass++) {
        float cell = diag * 0.004f * std::pow(2.f, pass);
        std::map<std::tuple<int, int, int>, uint32_t> seen; P.clear(); F.clear();
        std::vector<vec3> sums; std::vector<int> cnts;
        auto vert = [&](uint32_t vi) -> uint32_t {
            vec3 p = MP[vi];
            auto key = std::make_tuple((int)std::floor(p.x / cell), (int)std::floor(p.y / cell), (int)std::floor(p.z / cell));
            auto it = seen.find(key);
            if (it != seen.end()) { sums[it->second] = sums[it->second] + p; cnts[it->second]++; return it->second; }
            uint32_t n = (uint32_t)P.size(); P.push_back(p); sums.push_back(p); cnts.push_back(1); seen[key] = n; return n;
        };
        std::set<std::array<uint32_t, 3>> seenF;
        for (size_t i = 0; i + 2 < MI.size(); i += 3) { if (MI[i] >= MP.size() || MI[i + 1] >= MP.size() || MI[i + 2] >= MP.size()) continue; uint32_t a = vert(MI[i]), b = vert(MI[i + 1]), c = vert(MI[i + 2]); if (a != b && b != c && a != c) { auto key = std::array<uint32_t, 3>{a, b, c}; std::sort(key.begin(), key.end()); if (seenF.insert(key).second) F.push_back({a, b, c}); } }
        for (size_t i = 0; i < P.size(); i++) if (cnts[i] > 0) P[i] = sums[i] * (1.f / cnts[i]);
        if ((P.size() <= 3200 && F.size() <= 16000) || pass == 8) break;
    }
    return !P.empty() && !F.empty();
}
bool fabricFitState(const CFabric& f, FabricState& s) {
    std::vector<vec3> P; std::vector<std::array<uint32_t, 3>> F;
    const char* how = nullptr; bool fitted = false;
    if (f.garment > 0 && fabGarment(f, P, F)) { how = "garment"; fitted = true; }
    if (!fitted && !f.source.empty()) {
        std::vector<uint32_t> fi; P.clear(); F.clear();
        if (modelTriangles(f.source, P, fi)) { for (size_t i = 0; i + 2 < fi.size(); i += 3) F.push_back({fi[i], fi[i + 1], fi[i + 2]}); how = "model"; fitted = !P.empty() && !F.empty(); }
        if (!fitted && fabModelFit(f.source, P, F)) { how = "model (clustered)"; fitted = true; }
    }
    if (!fitted && f.srcShape >= 0) { P.clear(); F.clear(); if (fabWeldShape(f.srcShape, P, F)) { how = "shape"; fitted = !P.empty() && !F.empty(); } }
    if (!fitted) { LOGI("FabricPlay fit failed (garment=%d source=%s srcShape=%d)", f.garment, f.source.c_str(), f.srcShape); return false; }
    { std::vector<std::array<uint32_t, 3>> clean; for (auto& fc : F) if (fc[0] < P.size() && fc[1] < P.size() && fc[2] < P.size()) clean.push_back(fc); if (clean.size() != F.size()) LOGI("FabricPlay fit: dropped %d bad faces", (int)(F.size() - clean.size())); F.swap(clean); }
    if (F.empty() || P.empty()) return false;
    LOGI("FabricPlay fit via %s: %d verts, %d faces", how, (int)P.size(), (int)F.size());
    if (f.fineMesh && F.size() * 4 <= 14000) fabSubdivide(P, F);
    std::vector<vec3> N; fabSmoothNormals(P, F, N);
    s.pos = P; for (auto& p : s.pos) {} // offset below
    for (size_t i = 0; i < P.size(); i++) s.pos[i] = P[i] + N[i] * f.offset;
    s.faces = F; s.dmg.assign(P.size(), {0, 0, 0}); s.alive.assign(F.size(), 1);
    vec3 mn(1e9f), mx(-1e9f); for (auto& p : s.pos) { mn = vmin(mn, p); mx = vmax(mx, p); }
    vec3 ext = mx - mn; int ax = ext.x; ax = ext.y < ext.x && ext.y < ext.z ? 1 : ax; ax = ext.z < std::min(ext.x, ext.y) ? 2 : ax;
    int u1 = (ax + 1) % 3, u2 = (ax + 2) % 3;
    s.uv.resize(P.size());
    for (size_t i = 0; i < P.size(); i++) s.uv[i] = {(s.pos[i][u1] - mn[u1]) / std::max(1e-5f, ext[u1]), (s.pos[i][u2] - mn[u2]) / std::max(1e-5f, ext[u2])};
    return s.valid();
}
void fabricEnsure(Entity& e) {
    auto* f = e.get<CFabric>(); if (!f) return;
    if (f->srcShape < 0 && f->source.empty() && f->garment == 0) { if (auto* m = e.get<CMesh>()) f->srcShape = m->shape; }
    auto& cm = e.add<CMesh>();
    if (cm.gen && !f->dirty) return;
    FabricState s;
    if (!fabricDecode(f->state, s)) { if (!fabricFitState(*f, s)) return; f->state = fabricEncode(s); }
    std::vector<vec3> N, T; fabSmoothNormals(s.pos, s.faces, N, &T, &s.uv); T.resize(s.pos.size());
    auto sn = [](float v) { return (int8_t)std::lround(std::clamp(v, -1.f, 1.f) * 127); };
    auto un = [](float v) { return (uint8_t)std::lround(clamp01(v) * 255); };
    vec3 lc = fabricLiquidColor(f->liquid, f->liquidTint);
    std::vector<Vertex> V; V.resize(s.pos.size());
    for (size_t i = 0; i < s.pos.size(); i++) {
        auto& o = V[i]; o = {};
        memcpy(o.p, &s.pos[i].x, 12);
        o.n[0] = sn(N[i].x); o.n[1] = sn(N[i].y); o.n[2] = sn(N[i].z); o.n[3] = 127;
        o.t[0] = sn(T[i].x); o.t[1] = sn(T[i].y); o.t[2] = sn(T[i].z); o.t[3] = 127;
        o.uv[0] = s.uv[i].x; o.uv[1] = s.uv[i].y;
        float ch = s.dmg[i][0] / 255.f, so = s.dmg[i][1] / 255.f, fa = s.dmg[i][2] / 255.f;
        float weave = .5f + .5f * std::sin((s.uv[i].x + s.uv[i].y) * 36.f);
        vec3 m = f->colorA + (f->colorB - f->colorA) * (weave * .35f);
        vec3 soakMul = lc * .55f + vec3(.45f);
        m = m + (soakMul - m) * (so * .85f);
        m = m * (1 - ch * .96f);
        float lum = m.x * .3f + m.y * .59f + m.z * .11f; vec3 grey{lum * 1.15f, lum * 1.15f, lum * 1.15f};
        m = m + (grey - m) * (fa * .35f);
        o.c[0] = un(std::sqrt(clamp01(m.x))); o.c[1] = un(std::sqrt(clamp01(m.y))); o.c[2] = un(std::sqrt(clamp01(m.z))); o.c[3] = 255;
        o.mr[0] = un(1.f - f->shine * .75f); o.mr[1] = 0; o.mr[2] = 255; o.mr[3] = 0;
    }
    std::vector<uint32_t> I; GiMesh col; col.p = s.pos;
    for (size_t i = 0; i < s.faces.size(); i++) if (s.alive[i]) { for (int k = 0; k < 3; k++) { I.push_back(s.faces[i][k]); col.f.push_back(s.faces[i][k]); } }
    if (I.empty()) return;
    cm.gen = renderer.generated(V, I, std::move(col));
    f->dirty = false;
}
} // namespace blk
