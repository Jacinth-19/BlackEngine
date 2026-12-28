// Black Engine - data driven locomotion blending, two-bone IK (aim, feet), sockets, blinking
#include "runtime/world.h"
#include <functional>
#include <map>
#include <tuple>
#include <cctype>
namespace blk {
struct Rig { const Model& m; CAnimator& a; std::vector<quat> G; std::vector<vec3> P;
    Rig(const Model& m_, CAnimator& a_) : m(m_), a(a_), G(m_.joints.size()), P(m_.joints.size()) {}
    void fk() { for (size_t i = 0; i < G.size(); i++) { int p = m.joints[i].parent; if (p < 0) { G[i] = a.local[i]; P[i] = a.pos[i]; } else { G[i] = normalize(G[p] * a.local[i]); P[i] = P[p] + rotate(G[p], a.pos[i]); } } }
    void rot(int j, quat q) { if (j < 0) return; int p = m.joints[j].parent; quat g = p < 0 ? quat() : G[p]; a.local[j] = normalize(conj(g) * q * g * a.local[j]); fk(); }
    void setGlobal(int j, quat q, float w) { if (j < 0) return; int p = m.joints[j].parent; quat g = p < 0 ? quat() : G[p]; a.local[j] = normalize(conj(g) * nlerp(G[j], q, w)); fk(); }
    void ik(int A, int B, int C, vec3 t, vec3 pole, float w) { if (A < 0 || B < 0 || C < 0 || w < .001f) return; t = lerp(P[C], t, w); float l1 = length(P[B] - P[A]), l2 = length(P[C] - P[B]); vec3 d = t - P[A]; float L = std::clamp(length(d), std::fabs(l1 - l2) + .001f, (l1 + l2) * .999f); d = normalize(d); float x = (l1 * l1 - l2 * l2 + L * L) / (2 * L), h = std::sqrt(std::max(0.f, l1 * l1 - x * x)); vec3 pl = pole - d * dot(pole, d); if (length(pl) < 1e-4f) pl = {0, 0, 1}; vec3 mid = P[A] + d * x + normalize(pl) * h, end = P[A] + d * L; rot(A, fromTo(P[B] - P[A], mid - P[A])); rot(B, fromTo(P[C] - P[B], end - P[B])); } };
static mat4 restWorld(const Model& m, int j) { mat4 ib; memcpy(ib.m, m.joints[j].ibm, 64); return inverse(ib); }
// Hand frame measured from the rest pose: z = fingers, y = thumb side, x completes. Lets weapons and grips work on any rig.
static quat handBasis(const Model& m, int hand, bool left) { const char* s = left ? "Left" : "Right"; int mid = m.joint(std::string(s) + "HandMiddle1"), th = m.joint(std::string(s) + "HandThumb1"); if (mid < 0 || th < 0) return {}; vec3 h = restWorld(m, hand).pos(), z = normalize(restWorld(m, mid).pos() - h), y = restWorld(m, th).pos() - h; y = normalize(y - z * dot(y, z)); vec3 x = cross(y, z); mat4 b; float v[16] = {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, 0, 0, 0, 1}; memcpy(b.m, v, 64); return matQuat(b); }
static quat basis(vec3 z, vec3 up) { z = normalize(z); vec3 x = normalize(cross(up, z)), y = cross(z, x); mat4 b; float v[16] = {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, 0, 0, 0, 1}; memcpy(b.m, v, 64); return matQuat(b); }
// The bone, with axes that match the character's own (X right, Y up, Z front) in the rest pose
// ---- Animation retargeting -------------------------------------------------
// Maps source-skeleton clips onto this skeleton with the bind-pose delta
// method: for each mapped bone, dstWorld = dstBind * conj(srcBind) * srcWorld,
// so differing bind poses (T-pose vs A-pose, bone axes) are absorbed by the
// delta. Unmapped bones inherit their parent's delta (bind pose relative to
// it). Root translation is scaled by the hips-height ratio. Results are
// cached per (source model, target model, bone map).
static std::string normBone(const std::string& s) { std::string r; size_t p = s.rfind(':'); std::string b = p == std::string::npos ? s : s.substr(p + 1); for (char c : b) { if (c == '_' || c == '-' || c == ' ') continue; r.push_back((char)std::tolower((unsigned char)c)); } return r; }
// Batch ER: authored pose files ({"Joint": {"q": [x,y,z,w]}}) blended over the
// sampled clip pose by joint name, resolved against the current model.
static void poseLoad(CAnimator& a, const Model& m) {
    if (a.poseLoaded == a.pose && a.poseModel == &m) return;
    a.poseLoaded = a.pose; a.poseModel = &m; a.poseCache.clear();
    if (a.pose.empty()) return;
    json j = json::parse(readText(a.pose), nullptr, false);
    if (!j.is_object()) return;
    for (auto& [name, v] : j.items()) {
        if (!v.is_object() || !v.contains("q") || !v["q"].is_array() || v["q"].size() != 4) continue;
        int idx = m.joint(name);
        if (idx < 0) continue;
        quat q((float)v["q"][0], (float)v["q"][1], (float)v["q"][2], (float)v["q"][3]);
        if (sqrtf(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w) < 1e-6f) continue;
        a.poseCache.push_back({idx, normalize(q)});
    }
}
static float restY(const Model& m, int j) { return (j >= 0 && (size_t)j < m.joints.size()) ? restWorld(m, j).pos().y : 0; }
static std::vector<Clip> buildRetargeted(const Model& src, const Model& dst, const json& boneMap) {
    int ns = (int)src.joints.size(), nd = (int)dst.joints.size();
    std::vector<int> dstToSrc(nd, -1);
    if (boneMap.is_object()) for (auto& [sn, dv] : boneMap.items()) { if (!dv.is_string()) continue; int s = src.joint(sn), d = dst.joint(dv.get<std::string>()); if (s >= 0 && d >= 0) dstToSrc[d] = s; }
    std::unordered_map<std::string, int> byNorm;
    for (int j = 0; j < ns; j++) byNorm.emplace(normBone(src.joints[j].name), j);
    for (int d = 0; d < nd; d++) if (dstToSrc[d] < 0) { auto it = byNorm.find(normBone(dst.joints[d].name)); if (it != byNorm.end()) dstToSrc[d] = it->second; }
    std::vector<quat> srcBindW(ns), dstBindW(nd);
    for (int j = 0; j < ns; j++) srcBindW[j] = matQuat(restWorld(src, j));
    for (int j = 0; j < nd; j++) dstBindW[j] = matQuat(restWorld(dst, j));
    float rootScale = 1;
    { float sy = restY(src, 0), dy = 0; for (int d = 0; d < nd; d++) if (dstToSrc[d] == 0) { dy = restY(dst, d); break; } if (sy > .05f && dy > .05f) rootScale = std::clamp(dy / sy, .4f, 2.5f); }
    std::vector<Clip> out;
    std::vector<quat> srcW(ns), dstW(nd);
    for (auto& sc : src.clips) {
        Clip c; c.name = sc.name; c.duration = sc.duration; c.frames = sc.frames;
        c.root.resize(sc.frames); c.q.resize((size_t)sc.frames * nd);
        for (uint32_t f = 0; f < sc.frames; f++) {
            const quat* sq = &sc.q[(size_t)f * ns];
            for (int j = 0; j < ns; j++) { int p = src.joints[j].parent; srcW[j] = normalize((p >= 0 && p < j) ? srcW[p] * sq[j] : sq[j]); }
            for (int j = 0; j < nd; j++) {
                int p = dst.joints[j].parent, s = dstToSrc[j];
                quat want;
                if (s >= 0) want = normalize(dstBindW[j] * conj(srcBindW[s]) * srcW[s]);
                else if (p >= 0 && p < j) want = normalize(dstW[p] * conj(dstBindW[p]) * dstBindW[j]);
                else want = dstBindW[j];
                dstW[j] = want;
                c.q[(size_t)f * nd + j] = normalize((p >= 0 && p < j) ? conj(dstW[p]) * want : want);
            }
            c.root[f] = sc.root[f] * rootScale;
        }
        out.push_back(std::move(c));
    }
    int mapped = 0; for (int v : dstToSrc) mapped += v >= 0;
    LOGI("[anim] retargeted %zu clips from %s (%d/%d bones mapped, root x%.2f)", out.size(), src.path.c_str(), mapped, nd, rootScale);
    return out;
}
static const std::vector<Clip>* retargetClipsFor(const Model& dst, const CAnimator& a) {
    if (a.retargetFrom.empty()) return nullptr;
    Model* src = renderer.model(a.retargetFrom);
    if (!src || src == &dst || src->joints.empty() || dst.joints.empty()) return nullptr;
    json bm = a.retargetMap.empty() ? json::object() : json::parse(a.retargetMap, nullptr, false);
    if (bm.is_discarded()) { LOGE("[anim] bad retarget bone map"); bm = json::object(); }
    static std::map<std::tuple<const Model*, const Model*, std::string>, std::vector<Clip>> cache;
    auto key = std::make_tuple((const Model*)src, (const Model*)&dst, a.retargetMap);
    auto it = cache.find(key);
    if (it != cache.end()) return &it->second;
    auto built = buildRetargeted(*src, dst, bm);
    auto [ins, inserted] = cache.emplace(key, std::move(built));
    (void)inserted;
    return &ins->second;
}
bool World::boneAxes(const Entity& e, const std::string& bone, mat4& out) const { auto mo = e.get<CModel>(); auto an = e.get<CAnimator>(); auto m = mo ? renderer.model(mo->path) : nullptr; int j = m ? m->joint(bone) : -1; if (j < 0) return false; mat4 r = restWorld(*m, j), g = an && an->global.size() == m->joints.size() ? an->global[j] : r; out = e.world * trs(g.pos(), matQuat(g) * conj(matQuat(r)), vec3(1)); return true; }
bool World::sockets(const Entity& e, const std::string& bone, mat4& out) const { auto mo = e.get<CModel>(); auto an = e.get<CAnimator>(); if (!mo) return false; auto m = renderer.model(mo->path); if (!m) return false; int j = m->joint(bone); if (j < 0) return false; mat4 g = an && an->global.size() == m->joints.size() ? an->global[j] : restWorld(*m, j); if (bone == "RightHand" || bone == "LeftHand") { quat r = matQuat(restWorld(*m, j)); quat b = conj(r) * handBasis(*m, j, bone[0] == 'L'); quat q = matQuat(g) * b; out = e.world * trs(g.pos() + rotate(q, {0, 0, .075f}), q, vec3(1)); } else out = e.world * g; return true; }
static float prand(float s) { float x = std::sin(s * 127.1f) * 43758.5453f; return x - std::floor(x); }
std::vector<float> wavEnvelope(const std::string& path, float& dur) { dur = 0; std::vector<uint8_t> f; if (!readFile(path, f) || f.size() < 44) return {};
    auto u16 = [&](size_t o) { return (uint16_t)(f[o] | f[o + 1] << 8); }; auto u32 = [&](size_t o) { return (uint32_t)f[o] | (uint32_t)f[o + 1] << 8 | (uint32_t)f[o + 2] << 16 | (uint32_t)f[o + 3] << 24; };
    if (memcmp(f.data(), "RIFF", 4) || memcmp(f.data() + 8, "WAVE", 4)) return {}; uint32_t rate = 0; int ch = 0, bits = 0; size_t dataAt = 0, dataN = 0;
    for (size_t o = 12; o + 8 <= f.size();) { std::string id((const char*)f.data() + o, 4); uint32_t n = u32(o + 4); if (id == "fmt ") { ch = u16(o + 10); rate = u32(o + 12); bits = u16(o + 22); } if (id == "data") { dataAt = o + 8; dataN = std::min<size_t>(n, f.size() - dataAt); break; } o += 8 + n + (n & 1); }
    if (!rate || !ch || bits != 16 || !dataN) return {}; int win = std::max(1, (int)std::lround(rate * ch * .02)); std::vector<float> env; const int16_t* smp = (const int16_t*)(f.data() + dataAt); size_t total = dataN / 2;
    for (size_t i = 0; i + (size_t)win <= total; i += win) { float mx = 0; for (int k = 0; k < win; k++) mx = std::max(mx, std::fabs((float)smp[i + k]) / 32768.f); env.push_back(mx); }
    dur = env.size() * .02f; return env; }

// ---- face graphs + Audio2Face-style clips -------------------------------------------------------
// A face graph (content/face/*.face.json) is a node list: text nodes generate a viseme envelope,
// audio nodes contribute the wav amplitude envelope, emotion nodes bias the brow. The merged 50 Hz
// jaw/lip envelopes feed the same solver as anim.faceAudio. An A2F clip (tools/a2f_import.py output)
// carries per-frame ARKit-52 weights, reduced to jaw/lip/brow here at load.
static bool faceEmotion(const std::string& n, float& j, float& l, float& b) {
    j = l = b = 0;
    if (n == "neutral") return true;
    if (n == "warm") { j = .05f; l = .05f; b = .25f; return true; }
    if (n == "joy" || n == "happy") { j = .18f; l = .12f; b = .45f; return true; }
    if (n == "sad") { j = .02f; l = .08f; b = .7f; return true; }
    if (n == "angry") { j = .04f; l = .25f; b = 1.f; return true; }
    if (n == "fearful") { j = .38f; l = .3f; b = .85f; return true; }
    if (n == "surprised") { j = .5f; l = .15f; b = .15f; return true; }
    if (n == "disgust") { j = .12f; l = .5f; b = .55f; return true; }
    if (n == "tired") { j = .3f; l = .05f; b = .5f; return true; }
    return false;
}
static void textFaceEnv(const std::string& text, std::vector<float>& jawE, std::vector<float>& lipE) {
    const float step = .085f; int per = std::max(1, (int)std::lround(step / .02f));
    for (char ch0 : text) { char c = (char)std::tolower((unsigned char)ch0);
        float jaw = .18f, lip = .05f;
        if (c == 'a') jaw = .95f; else if (c == 'e') jaw = .78f; else if (c == 'i') jaw = .5f;
        else if (c == 'o') { jaw = .88f; lip = .55f; } else if (c == 'u') { jaw = .72f; lip = .8f; }
        else if (c == 'y') jaw = .48f; else if (c == 'm' || c == 'b' || c == 'p') { jaw = .08f; lip = 1.f; }
        else if (c == 'f' || c == 'v') { jaw = .3f; lip = .5f; } else if (c == 'w') { jaw = .5f; lip = .85f; }
        else if (c == ' ' || c == '.' || c == ',' || c == '!' || c == '?') { jaw = .04f; lip = .08f; }
        for (int k = 0; k < per; k++) { jawE.push_back(jaw); lipE.push_back(lip); } }
}
static void mergeEnvMax(std::vector<float>& dst, const std::vector<float>& src, float w) {
    if (dst.size() < src.size()) dst.resize(src.size(), 0.f);
    for (size_t i = 0; i < src.size(); i++) dst[i] = std::max(dst[i], std::clamp(src[i] * w, 0.f, 1.f));
}
bool faceLoadGraph(CAnimator& a, const std::string& path) {
    json g = json::parse(readText(path), nullptr, false);
    if (!g.is_object() || !g.contains("nodes") || !g["nodes"].is_array()) { LOGE("face graph %s: missing nodes array", path.c_str()); return false; }
    std::vector<float> jawE, lipE; float brow = 0; bool any = false;
    for (auto& n : g["nodes"]) { if (!n.is_object()) continue; std::string type = n.value("type", std::string(""));
        float w = std::clamp(n.value("weight", 1.f), 0.f, 2.f);
        if (type == "text") { std::vector<float> tj, tl; textFaceEnv(n.value("text", std::string("")), tj, tl); mergeEnvMax(jawE, tj, w); mergeEnvMax(lipE, tl, w); any = true; }
        else if (type == "audio") { float dur = 0; auto env = wavEnvelope(n.value("path", std::string("")), dur); if (!env.empty()) { mergeEnvMax(jawE, env, w * 1.7f); std::vector<float> le(env.size()); for (size_t i = 0; i < env.size(); i++) le[i] = env[i] < .04f ? 0.f : env[i] * .8f; mergeEnvMax(lipE, le, w); any = true; } }
        else if (type == "emotion") { float j, l, b; if (faceEmotion(n.value("name", std::string("neutral")), j, l, b)) { brow = std::max(brow, b * w); any = true; } }
    }
    if (!any) return false;
    a.faceEnv = jawE; a.faceLipEnv = lipE; a.faceDur = (float)jawE.size() * .02f; a.faceT = 0; a.browT = std::clamp(brow, 0.f, 1.f);
    a.faceGraph = path; a.faceLoaded = path; a.faceClipOn = false;
    LOGI("face graph %s: %.2f s, brow %.2f", path.c_str(), (double)a.faceDur, (double)a.browT);
    return true;
}
bool faceLoadClip(CAnimator& a, const std::string& path) {
    json g = json::parse(readText(path), nullptr, false);
    if (!g.is_object() || !g.contains("frames") || !g["frames"].is_array() || g["frames"].empty()) { LOGE("face clip %s: no frames", path.c_str()); return false; }
    std::vector<std::string> ch;
    if (g.contains("channels") && g["channels"].is_array()) for (auto& c : g["channels"]) if (c.is_string()) ch.push_back(c.get<std::string>());
    auto chanIdx = [&](const char* n) { for (int i = 0; i < (int)ch.size(); i++) if (ch[i] == n) return i; return -1; };
    int iJaw = chanIdx("jawOpen"), iClose = chanIdx("mouthClose"), iFunnel = chanIdx("mouthFunnel"), iPucker = chanIdx("mouthPucker"),
        iSmL = chanIdx("mouthSmileLeft"), iSmR = chanIdx("mouthSmileRight"), iUp = chanIdx("browInnerUp"), iDnL = chanIdx("browDownLeft"), iDnR = chanIdx("browDownRight");
    std::vector<vec3> data;
    for (auto& fr : g["frames"]) {
        float jaw = 0, lip = 0, brow = 0;
        if (fr.is_array()) { auto at = [&](int i) { return (i >= 0 && i < (int)fr.size() && fr[i].is_number()) ? fr[i].get<float>() : 0.f; };
            jaw = at(iJaw); lip = std::max(std::max(at(iFunnel), at(iPucker)), std::max(at(iSmL), at(iSmR))); brow = at(iUp) + .5f * std::max(at(iDnL), at(iDnR));
            if (iClose >= 0) jaw *= (1.f - at(iClose));
        } else if (fr.is_object()) { auto at = [&](const char* n) { return fr.value(n, 0.f); };
            jaw = at("jawOpen"); lip = std::max(std::max(at("mouthFunnel"), at("mouthPucker")), std::max(at("mouthSmileLeft"), at("mouthSmileRight"))); brow = at("browInnerUp") + .5f * std::max(at("browDownLeft"), at("browDownRight")); }
        else continue;
        data.push_back({std::clamp(jaw * 1.15f, 0.f, 1.f), std::clamp(lip, 0.f, 1.f), std::clamp(brow, 0.f, 1.f)});
    }
    if (data.empty()) return false;
    a.faceClipData = data; a.faceClipFps = std::clamp(g.value("fps", 30.f), 1.f, 240.f); a.faceClipT = 0; a.faceClipOn = true;
    a.faceClip = path; a.faceClipLoaded = path;
    LOGI("face clip %s: %zu frames @ %.0f fps", path.c_str(), data.size(), (double)a.faceClipFps);
    return true;
}
// ---- motion matching -------------------------------------------------------
// Holden-style: per-frame features (future trajectory positions/directions,
// foot positions+velocities, hip velocity) precomputed over the locomotion
// clips. Every ~0.12 s the database frame best matching the desired velocity
// and current pose is found by brute-force search; playback jumps there and
// inertialization (blending from the previous frame's locals) hides the seam.
struct MmDb {
    struct E { int clip = -1; float t = 0, spd = 0; vec3 tp[3], td[3], fl{}, fr{}, flv{}, frv{}, hv{}; };
    std::vector<E> es; int fl = -1, fr = -1, hips = -1;
};
static vec3 rotYv(vec3 v, float a) { float c = std::cos(a), s = std::sin(a); return {v.x * c + v.z * s, v.y, -v.x * s + v.z * c}; }
static const MmDb* mmDatabase(const Model& m, const std::vector<Clip>& clips, const std::string& key, const std::vector<std::string>& names) {
    static std::map<std::string, MmDb> cache;
    auto it = cache.find(key); if (it != cache.end()) return &it->second;
    MmDb db; db.fl = m.joint("LeftFoot"); db.fr = m.joint("RightFoot"); db.hips = m.joint("Hips");
    int n = (int)m.joints.size(); if (db.hips < 0) { auto [ins0, d0] = cache.emplace(key, std::move(db)); (void)d0; return &ins0->second; }
    std::vector<quat> G(n); std::vector<vec3> P(n);
    auto evalFrame = [&](const Clip& k, int f, float& yaw, vec3& hipP, vec3& footL, vec3& footR) {
        for (int j = 0; j < n; j++) { int p = m.joints[j].parent; vec3 lp{m.joints[j].t[0], m.joints[j].t[1], m.joints[j].t[2]};
            if (p < 0 || p >= j) { G[j] = k.q[(size_t)f * n + j]; P[j] = lp + k.root[f]; }
            else { G[j] = normalize(G[p] * k.q[(size_t)f * n + j]); P[j] = P[p] + rotate(G[p], lp); } }
        hipP = P[db.hips]; vec3 fv = rotate(G[db.hips], {0, 0, 1}); yaw = std::atan2(fv.x, fv.z);
        footL = db.fl >= 0 ? P[db.fl] : hipP; footR = db.fr >= 0 ? P[db.fr] : hipP; };
    for (int ci = 0; ci < (int)clips.size(); ci++) { const Clip& k = clips[ci]; if (k.frames < 8 || k.duration < .3f) continue; bool named = false; for (auto& nm : names) if (k.name == nm) named = true; if (!named) continue;
        float fps = (k.frames - 1) / std::max(.01f, k.duration);
        for (int f = 0; f < (int)k.frames; f++) { float yaw; vec3 hipP, fL, fR; evalFrame(k, f, yaw, hipP, fL, fR);
            MmDb::E e; e.clip = ci; e.t = k.frames > 1 ? k.duration * f / (k.frames - 1) : 0;
            float toff[3] = {.33f, .66f, 1.f};
            for (int q = 0; q < 3; q++) { int g = std::min((int)k.frames - 1, f + (int)std::lround(toff[q] * fps)); int g0 = std::max(0, g - 1);
                vec3 d = rotYv(k.root[g] - k.root[f], -yaw); e.tp[q] = {d.x, 0, d.z};
                vec3 dd = k.root[g] - k.root[g0]; float dl = length(dd); vec3 dn = rotYv(dl > 1e-6f ? dd * (1.f / dl) : vec3{0, 0, 1}, -yaw); e.td[q] = {dn.x, 0, dn.z}; }
            e.fl = rotYv(fL - hipP, -yaw); e.fr = rotYv(fR - hipP, -yaw);
            int f0 = std::max(0, f - 1), f1 = std::min((int)k.frames - 1, f + 1); float idt = std::max(1e-4f, (f1 - f0) / fps); float y2, y0; vec3 h2, l2, r2, h0, l0, r0;
            evalFrame(k, f1, y2, h2, l2, r2); evalFrame(k, f0, y0, h0, l0, r0);
            e.flv = rotYv((l2 - l0) / idt, -yaw); e.frv = rotYv((r2 - r0) / idt, -yaw); e.hv = rotYv((h2 - h0) / idt, -yaw);
            e.spd = length(vec3{e.hv.x, 0, e.hv.z});
            db.es.push_back(e); } }
    auto [ins, dummy] = cache.emplace(key, std::move(db)); (void)dummy;
    LOGI("[mm] database '%s': %zu frames", key.c_str(), ins->second.es.size());
    return &ins->second;
}

void World::animate(Entity& e, float dt) {
    auto& a = *e.get<CAnimator>(); auto mo = e.get<CModel>(); auto m = mo ? renderer.model(mo->path) : nullptr; if (!m || m->joints.empty()) return; size_t n = m->joints.size(); if (a.loaded != a.graph) { a.loaded = a.graph; a.g = json::parse(a.graph.empty() ? "{}" : readText(a.graph), nullptr, false); if (a.g.is_discarded()) { LOGE("bad animation graph %s", a.graph.c_str()); a.g = json::object(); } }
    dt *= a.speed; a.local.resize(n); a.pos.resize(n); auto J = [&](const char* s) { return m->joint(s); }; auto loco = a.g.value("locomotion", json::object()); auto cl = [&](const char* st, const char* def) { return loco.contains(st) ? loco[st].value("clip", std::string(def)) : std::string(def); }; auto sp = [&](const char* st, float d) { return loco.contains(st) ? loco[st].value("speed", d) : d; }; float vw = sp("walk", 1.5f), vr = sp("run", 4.4f);
    a.sF = damp(a.sF, a.mvF, 1.f / std::max(.02f, a.recover * .25f), dt); a.sR = damp(a.sR, a.mvR, 1.f / std::max(.02f, a.recover * .25f), dt); float s = std::sqrt(a.sF * a.sF + a.sR * a.sR), wi, ww, wr; if (s < vw) { ww = s / vw; wi = 1 - ww; wr = 0; } else { wr = clamp01((s - vw) / (vr - vw)); ww = 1 - wr; wi = 0; }
    float ang = s > .15f ? std::atan2(-a.sR, a.sF) : 0, dirS = 1; if (std::fabs(ang) > 1.75f) { ang = wrapAngle(ang + PI); dirS = -1; } ang = std::clamp(ang, -1.45f, 1.45f); const std::vector<Clip>* rc = retargetClipsFor(*m, a); const std::vector<Clip>& clips = rc ? *rc : m->clips; auto clipOf = [&](const std::string& n) { for (size_t i = 0; i < clips.size(); i++) if (clips[i].name == n) return (int)i; return -1; }; int ci = clipOf(cl("idle", "idle")), cw = clipOf(cl("walk", "walk")), cr = clipOf(cl("run", "run")); bool hasStates = a.g.value("states", json::array()).is_array() && !a.g["states"].empty(); if (ci < 0 && !hasStates && !clips.empty()) ci = 0; /* Batch FK: models without idle/walk/run clips (arbitrary FBX stacks) idle on clip 0 instead of freezing in bind pose */ if (cw < 0) cw = ci; if (cr < 0) cr = cw; /* a character that only stands or dances */ if (ci < 0 && !hasStates) { a.global.resize(n); a.palette.assign(n, mat4()); return; }
    const MmDb* mmdb = nullptr;
    if (a.mmOn || a.g.value("motionMatching", false)) { std::string key = m->path + "|" + cl("idle", "idle") + cl("walk", "walk") + cl("run", "run") + (rc ? ":rt" : ""); const MmDb* d = mmDatabase(*m, clips, key, {cl("idle", "idle"), cl("walk", "walk"), cl("run", "run")}); if (!d->es.empty()) mmdb = d; }
    if (mmdb) {
        float desired = std::min(s, 6.f);
        vec3 dv{a.sR, 0, a.sF}; float dl = length(dv); vec3 dn = dl > 1e-4f ? dv * (1.f / dl) : vec3{0, 0, 1};
        a.mmTimer -= dt;
        if (a.mmClip < 0 || a.mmTimer <= 0) { a.mmTimer = .18f;
            auto costOf = [&](const MmDb::E& e) { float c = 0;
                for (int q = 0; q < 3; q++) { float tt = .33f * (q + 1); vec3 want{dn.x * desired * tt, 0, dn.z * desired * tt}; vec3 dp = e.tp[q] - want; c += (dp.x * dp.x + dp.z * dp.z) * 1.2f; vec3 dd = e.td[q] - dn; c += (dd.x * dd.x + dd.z * dd.z) * 1.5f; }
                vec3 d1 = e.fl - a.mmFootL, d2 = e.fr - a.mmFootR; c += (d1.x * d1.x + d1.y * d1.y + d1.z * d1.z) * 1.1f + (d2.x * d2.x + d2.y * d2.y + d2.z * d2.z) * 1.1f;
                vec3 v1 = e.flv - a.mmFootLv, v2 = e.frv - a.mmFootRv; c += ((v1.x * v1.x + v1.z * v1.z) + (v2.x * v2.x + v2.z * v2.z)) * .25f;
                vec3 hv = e.hv - a.mmHipV; c += (hv.x * hv.x + hv.z * hv.z) * .8f + e.spd * e.spd * .02f; return c; };
            float best = 1e30f; const MmDb::E* be = nullptr;
            for (auto& e : mmdb->es) { float c = costOf(e); if (c < best) { best = c; be = &e; } }
            if (be && a.mmClip < 0) { a.mmClip = be->clip; a.mmT = be->t; a.mmScale = be->spd > .05f ? std::clamp(desired / be->spd, .85f, 1.15f) : 1.f; }
            else if (be) { float cur = 1e30f; for (auto& e : mmdb->es) if (e.clip == a.mmClip) cur = std::min(cur, costOf(e) + std::fabs(e.t - a.mmT) * 2.f);
                bool far = be->clip != a.mmClip || std::fabs(be->t - a.mmT) > .25f;
                if (far && best < cur * .65f) { a.mmBlend = 0; a.mmClip = be->clip; a.mmT = be->t; a.mmScale = be->spd > .05f ? std::clamp(desired / be->spd, .85f, 1.15f) : 1.f; } } }
        if (a.mmClip >= 0) { a.mmT += dt * a.mmScale; const Clip& mc = clips[a.mmClip]; if (mc.duration > 0 && a.mmT >= mc.duration) { a.mmT -= mc.duration; a.mmTimer = 0; } a.phase = mc.duration > 0 ? a.mmT / mc.duration : 0; cw = cr = a.mmClip; wi = 0; ww = 1; wr = 0; } }
    float rate = (mmdb || cw < 0) ? 0.f : lerp(s / vw / clips[cw].duration, s / vr / clips[cr].duration, wr); if (wi > 0 && cw >= 0) rate = std::max(rate, .5f / clips[cw].duration * ww); a.phase += rate * dt * dirS; a.phase -= std::floor(a.phase); a.idleT += dt; a.airW = damp(a.airW, a.grounded ? 0.f : 1.f, a.grounded ? 14.f : 10.f, dt);
    struct S { int c; float t, w; };
    std::vector<S> stv;
    auto statesJ = a.g.value("states", json::array());
    if (statesJ.is_array() && !statesJ.empty()) { /* ---- animation controller: states + parameter transitions ---- */
        a.params["Speed"] = s; a.params["Grounded"] = a.grounded ? 1.f : 0.f;
        auto stateDef = [&](const std::string& nm) { for (auto& sj : statesJ) if (sj.value("name", std::string("")) == nm) return sj; return json::object(); };
        auto phaseOf = [&](const json& def, float tt) { int cc = clipOf(def.value("clip", std::string(""))); if (cc < 0 || clips[cc].duration <= 0) return 0.f; float p = tt * def.value("speed", 1.f) / clips[cc].duration; return def.value("loop", true) ? p - std::floor(p) : std::min(p, 1.f); };
        if (a.ctrlCur.empty()) a.ctrlCur = a.g.value("start", statesJ[0].value("name", std::string("Idle")));
        json curDef = stateDef(a.ctrlCur);
        a.ctrlFade = std::min(1.f, a.ctrlFade + dt / std::max(.01f, a.ctrlDur));
        if (a.ctrlFade >= 1) {
            float ph = phaseOf(curDef, a.ctrlT);
            for (auto& tr : a.g.value("transitions", json::array())) {
                std::string from = tr.value("from", std::string("*")), to = tr.value("to", std::string(""));
                if (to.empty() || to == a.ctrlCur || (from != "*" && from != a.ctrlCur)) continue;
                bool ok = false;
                if (tr.contains("exitTime")) ok = ph >= tr.value("exitTime", 1.f);
                else { std::string pn = tr.value("param", std::string("Speed")); float pv = a.params.count(pn) ? a.params[pn] : 0, tv = tr.value("value", 0.f); std::string op = tr.value("op", std::string(">"));
                    ok = op == ">" ? pv > tv : op == "<" ? pv < tv : op == ">=" ? pv >= tv : op == "<=" ? pv <= tv : std::fabs(pv - tv) < 1e-4f; }
                if (ok) { a.ctrlFrom = a.ctrlCur; a.ctrlFromT = a.ctrlT; a.ctrlCur = to; a.ctrlT = 0; a.ctrlFade = 0; a.ctrlDur = std::max(.01f, tr.value("fade", .2f)); curDef = stateDef(to); break; }
            }
        }
        float kk = a.ctrlFade >= 1 ? 1.f : a.ctrlFade * a.ctrlFade * (3 - 2 * a.ctrlFade);
        int ccCur = clipOf(curDef.value("clip", a.ctrlCur));
        bool fading = a.ctrlFade < 1 && !a.ctrlFrom.empty();
        if (fading) { json defF = stateDef(a.ctrlFrom); int ccF = clipOf(defF.value("clip", a.ctrlFrom));
            if (ccF >= 0) stv.push_back({ccF, phaseOf(defF, a.ctrlFromT + dt), 1 - kk}); }
        if (a.varState != a.state) { a.varState = a.state; if (a.randomVar > 0) { uint32_t hsh = (uint32_t)std::hash<std::string>{}(a.state + std::to_string(e.id)) ^ (uint32_t)(a.idleT * 1000.f); float r1 = ((hsh % 10000u) / 10000.f); a.varSpeed = 1.f + (r1 - .5f) * 2.f * a.randomVar * .35f; a.ctrlT += r1 * a.randomVar * .25f; } else a.varSpeed = 1; } // Batch FI random variation
        a.ctrlT += dt * a.varSpeed; /* phaseOf applies the per-state speed */
        if (ccCur >= 0) stv.push_back({ccCur, phaseOf(curDef, a.ctrlT), fading ? kk : 1.f});
        a.layers.clear(); a.layers.push_back({a.ctrlCur, 1.f, stv.empty() ? 0.f : stv.back().t}); a.state = a.ctrlCur;
    } else {
        float D = clips[ci].duration, fade = std::min(.5f, D * .1f), it = std::fmod(a.idleT, D - fade), over = a.idleT > D && it < fade ? 1 - it / fade : 0;
        stv = {{ci, it / D, wi * (1 - over)}, {cw, a.phase, ww}, {cr, a.phase, wr}, {cr, a.g.contains("air") ? a.g["air"].value("time", .27f) : .27f, 0}, {ci, (it + D - fade) / D, wi * over}};
        for (auto& x : stv) x.w *= 1 - a.airW; stv[3].w = a.airW; a.layers.clear(); const char* nm[] = {"Idle", "Walk", "Run", "Air"}; int bi = 0; for (int i = 0; i < 4; i++) { a.layers.push_back({nm[i], stv[i].w, stv[i].t}); if (stv[i].w > stv[bi].w) bi = i; } a.state = nm[bi];
    }
    bool travel = loco.contains("idle") && loco["idle"].value("travel", false); /* the end of the idle clip fades into its start */
    std::vector<quat> q(n, quat(0, 0, 0, 0)); vec3 root; auto sample = [&](int c, float t, auto fn, vec3& r) { auto& k = clips[c]; float f = t * (k.frames - 1); uint32_t f0 = std::min((uint32_t)f, k.frames - 1), f1 = std::min(f0 + 1, k.frames - 1); float u = f - f0; for (size_t j = 0; j < n; j++) fn(j, nlerp(k.q[f0 * n + j], k.q[f1 * n + j], u)); r = lerp(k.root[f0], k.root[f1], u); };
    float tw = 0; for (auto& x : stv) if (x.w > .001f) { vec3 r; tw += x.w; sample(x.c, x.t, [&](size_t j, quat v) { float sgn = q[j].x * v.x + q[j].y * v.y + q[j].z * v.z + q[j].w * v.w < 0 ? -1.f : 1.f; q[j] = {q[j].x + v.x * sgn * x.w, q[j].y + v.y * sgn * x.w, q[j].z + v.z * sgn * x.w, q[j].w + v.w * sgn * x.w}; }, r); root += vec3(r.x, r.y, travel && x.c == ci ? r.z : 0) * x.w; } for (size_t j = 0; j < n; j++) { a.local[j] = normalize(q[j]); a.pos[j] = {m->joints[j].t[0], m->joints[j].t[1], m->joints[j].t[2]}; } if (mmdb && a.mmBlend < 1 && a.mmPrev.size() == n) { a.mmBlend = std::min(1.f, a.mmBlend + dt / .18f); float k = a.mmBlend * a.mmBlend * (3 - 2 * a.mmBlend); for (size_t j = 0; j < n; j++) a.local[j] = nlerp(a.mmPrev[j], a.local[j], k); }
    if (a.actT >= 0) { int c = clipOf(a.action); if (c < 0) a.actT = -1; else { a.actT += dt; float d = clips[c].duration, w = clamp01(a.actT * 5) * clamp01((d - a.actT) * 5); if (a.actT >= d) a.actT = -1; else { vec3 r; std::vector<char> up(n); int sp1 = J("Spine1"); sample(c, a.actT / d, [&](size_t j, quat v) { int p = m->joints[j].parent; up[j] = (int)j == sp1 || (p >= 0 && up[p]); if (up[j]) a.local[j] = nlerp(a.local[j], v, w); }, r); } } }
    int hips = J("Hips"); if (hips >= 0) { a.pos[hips] += root; if (dot(a.rootBump, a.rootBump) > 0) a.pos[hips] += a.rootBump; a.landK = damp(a.landK, 0, 9, dt); a.pos[hips].y -= a.landK * .16f; } /* Batch FK: guard missing-Hips rigs (was UB) */ Rig R(*m, a); R.fk();
    if (!a.pose.empty() && a.poseW > 0.001f) { poseLoad(a, *m); if (!a.poseCache.empty()) { for (auto& [j, pq] : a.poseCache) a.local[j] = normalize(nlerp(a.local[j], pq, a.poseW)); R.fk(); } }
    if (!a.maskPath.empty()) { /* Batch FH avatar mask: scale joint influence toward rest by body-part weight */
        if (a.maskLoaded != a.maskPath) { a.maskLoaded = a.maskPath; a.maskW.clear(); std::string mt = readText(a.maskPath); if (!mt.empty()) try { json mj = json::parse(mt); if (mj.is_object()) for (auto& [k, v] : mj.items()) if (v.is_number()) a.maskW[k] = v.get<float>(); } catch (...) {} }
        if (!a.maskW.empty()) {
            auto partOf = [](const std::string& nm) -> std::string {
                auto has = [&](const char* k) { return nm.find(k) != std::string::npos; };
                if (has("Head") || has("Neck")) return "Head";
                if (has("LeftArm") || has("LeftHand") || has("LeftShoulder") || has("LeftForeArm")) return "LeftArm";
                if (has("RightArm") || has("RightHand") || has("RightShoulder") || has("RightForeArm")) return "RightArm";
                if (has("LeftUpLeg") || has("LeftLeg") || has("LeftFoot") || has("LeftToe")) return "LeftLeg";
                if (has("RightUpLeg") || has("RightLeg") || has("RightFoot") || has("RightToe")) return "RightLeg";
                if (has("Spine") || has("Chest") || has("Hips") || has("Waist")) return "Torso";
                return "";
            };
            for (size_t j = 0; j < n; j++) {
                std::string part = partOf(m->joints[j].name);
                float wgt = 1.f;
                auto itw = a.maskW.find(part); if (itw != a.maskW.end()) wgt = itw->second;
                auto ita = a.maskW.find("All"); if (ita != a.maskW.end()) wgt *= ita->second;
                wgt = std::clamp(wgt, 0.f, 1.f);
                if (wgt < .999f) { quat rest{m->joints[j].q[0], m->joints[j].q[1], m->joints[j].q[2], m->joints[j].q[3]}; a.local[j] = normalize(nlerp(rest, a.local[j], wgt)); }
            }
            R.fk();
        }
    }
    if (std::fabs(ang) > .01f) { quat y = axisAngle({0, 1, 0}, ang * (1 - a.airW)); R.rot(hips, y); quat b = axisAngle({0, 1, 0}, -ang * (1 - a.airW) / 3); for (auto x : {"Spine", "Spine1", "Spine2"}) R.rot(J(x), b); }
    if ((a.pushT -= dt) < 0) a.pushF = a.pushF * std::exp(-8 * dt); if (length(a.pushF) > .05f || length(a.lean) > 1e-4f) { vec3 f = xfDir(inverse(e.world), a.pushF); f.y = 0; float l = length(f), k = std::min(.4f, l * .004f); vec3 t = l > 1e-4f ? f * (k / l) : vec3(); a.lean = a.lean + (t - a.lean) * std::min(1.f, dt * 6); float g = length(a.lean); if (g > 1e-4f) { quat q = axisAngle(normalize(cross({0, 1, 0}, a.lean)), g / 3); for (auto x : {"Spine", "Spine1", "Spine2"}) R.rot(J(x), q); } }
    if (s > .1f && a.aimW < .5f) R.rot(J("Spine"), axisAngle({1, 0, 0}, .05f * wr)); a.aimW = damp(a.aimW, a.aimT, 16, dt); a.kick = damp(a.kick, 0, 14, dt); float aw = a.aimW;
    if (aw > .01f) { float py = a.aimYaw * aw, pp = -a.aimPitch * aw; for (auto& [b, k] : {std::pair{"Spine", .2f}, std::pair{"Spine1", .25f}, std::pair{"Spine2", .25f}, std::pair{"Neck", .15f}, std::pair{"Head", .15f}}) R.rot(J(b), axisAngle({0, 1, 0}, py * k) * axisAngle({1, 0, 0}, pp * k)); vec3 D = {std::sin(a.aimYaw) * std::cos(a.aimPitch), std::sin(a.aimPitch), std::cos(a.aimYaw) * std::cos(a.aimPitch)}; vec3 right = normalize(cross(D, {0, 1, 0})), up = cross(right, D); int nk = J("Neck"), ra = J("RightArm"), rf = J("RightForeArm"), rh = J("RightHand"), la = J("LeftArm"), lf = J("LeftForeArm"), lh = J("LeftHand"); float reach = length(R.P[rf] - R.P[ra]) + length(R.P[rh] - R.P[rf]);
        vec3 T = R.P[nk] + up * (.03f + a.kick * .05f) + D * (reach * .86f - a.kick * .07f) + right * .035f; quat kq = axisAngle(right, a.kick * .28f); R.ik(ra, rf, rh, T, right * .7f - up, aw); quat hb = matQuat(restWorld(*m, rh)); quat want = kq * basis(D, up) * conj(handBasis(*m, rh, false)) * hb; R.setGlobal(rh, want, aw); vec3 Tl = R.P[rh] - right * .035f - up * .035f + D * .01f; R.ik(la, lf, lh, Tl, right * -.8f - up, aw); quat lw = basis(normalize(D + right * .55f), up) * conj(handBasis(*m, lh, true)) * matQuat(restWorld(*m, lh)); R.setGlobal(lh, lw, aw); }
    for (int side = 0; side < 2; side++) { float c = side ? aw * 48 : a.hold * 58; if (c < 1) continue; std::string S = side ? "LeftHand" : "RightHand"; int h = J(S.c_str()); quat hq = R.G[h] * conj(matQuat(restWorld(*m, h))) * handBasis(*m, h, side); vec3 ax = rotate(hq, {0, side ? 1.f : -1.f, 0}); for (auto f : {"Index", "Middle", "Ring", "Pinky"}) for (int k = 1; k <= 3; k++) { bool trig = !side && f[0] == 'I'; int j = m->joint(S + f + std::to_string(k)); if (j >= 0) R.rot(j, axisAngle(ax, c * DEG * (trig ? .45f : 1.f))); } }
    if (auto ik = e.get<CFootIK>(); ik && playing) { float w = (1 - a.airW) * lerp(1.f, .35f, clamp01(s / vr)); mat4 W = e.world; float base = W.pos().y, mn = 0; int th[2] = {J(ik->lThigh.c_str()), J(ik->rThigh.c_str())}, cf[2] = {J(ik->lCalf.c_str()), J(ik->rCalf.c_str())}, ft[2] = {J(ik->lFoot.c_str()), J(ik->rFoot.c_str())}; if (th[0] >= 0 && th[1] >= 0 && cf[0] >= 0 && cf[1] >= 0 && ft[0] >= 0 && ft[1] >= 0) { for (int i = 0; i < 2; i++) { vec3 p = xfPoint(W, R.P[ft[i]]); auto h = ray({p.x, base + ik->reach, p.z}, {0, -1, 0}, ik->reach * 2, false); float o = 0; vec3 nn{0, 1, 0}; if (h.hit && std::acos(clamp01(h.n.y)) < ik->maxSlope * DEG) { o = std::clamp(h.p.y - base, -ik->reach, ik->reach); nn = h.n; } ik->off[i] = damp(ik->off[i], o * w, 16, dt); ik->nrm[i] = normalize(damp(ik->nrm[i], nn, 14, dt)); mn = std::min(mn, ik->off[i]); } { float swy = std::sin(a.idleT * .45f); float b0 = s < .1f ? .5f + .2f * swy : (a.phase < .5f ? .9f : .25f), b1 = s < .1f ? .5f - .2f * swy : (a.phase >= .5f ? .9f : .25f); ik->load[0] = damp(ik->load[0], b0 * (1 - a.airW) * w, 8, dt); ik->load[1] = damp(ik->load[1], b1 * (1 - a.airW) * w, 8, dt); } /* planted-foot pressure: idle weight sway, or whichever foot is in stance */
            ik->drop = damp(ik->drop, mn, 14, dt); a.pos[hips].y += ik->drop - (ik->load[0] + ik->load[1]) * .0022f; /* soft tissue: heel/ball compression settles the body a touch */ vec3 anim[2] = {R.P[ft[0]], R.P[ft[1]]}; R.fk(); for (int i = 0; i < 2; i++) { vec3 t = anim[i]; t.y = std::max(t.y + ik->off[i], ik->off[i] + ik->footHeight * w); quat keep = R.G[ft[i]]; if (std::fabs(t.y - R.P[ft[i]].y) > .002f) R.ik(th[i], cf[i], ft[i], t, rotate(axisAngle({0, 1, 0}, ang), {0, 0, 1}), 1); vec3 ln = normalize(xfDir(inverse(W), ik->nrm[i])); R.setGlobal(ft[i], ik->align ? nlerp(quat(), fromTo({0, 1, 0}, ln), w) * keep : keep, 1); int toeJ = J(i ? ik->rToe.c_str() : ik->lToe.c_str()); if (toeJ >= 0 && ik->load[i] > .02f) { float out = R.P[ft[i]].x >= 0 ? 1.f : -1.f; R.rot(toeJ, axisAngle({0, 1, 0}, out * ik->load[i] * .14f) * axisAngle({1, 0, 0}, ik->load[i] * .06f)); } } } } /* toes splay + press flat under load */
    // face solver: audio envelope (Audio2Face-lite) or Lua viseme targets -> jaw/head motion
    if (!a.faceGraph.empty() && a.faceLoaded != a.faceGraph) { a.faceLoaded = a.faceGraph; faceLoadGraph(a, a.faceGraph); }
    if (!a.faceClip.empty() && a.faceClipLoaded != a.faceClip) { a.faceClipLoaded = a.faceClip; faceLoadClip(a, a.faceClip); }
    { float jT = a.jawT, lT = a.lipT;
      if (!a.faceEnv.empty()) { a.faceT += dt; int idx = (int)(a.faceT / .02f); float env = idx >= 0 && idx < (int)a.faceEnv.size() ? a.faceEnv[idx] : 0; jT = clamp01(env * (a.faceLipEnv.empty() ? 1.7f : 1.f)); lT = env < .04f ? 0.f : clamp01(env * .8f); if (!a.faceLipEnv.empty()) lT = idx >= 0 && idx < (int)a.faceLipEnv.size() ? clamp01(a.faceLipEnv[idx]) : 0.f; if (a.faceT > a.faceDur) a.faceEnv.clear(); }
      if (a.faceClipOn && !a.faceClipData.empty()) { a.faceClipT += dt; int fci = (int)(a.faceClipT * a.faceClipFps); if (fci >= (int)a.faceClipData.size()) a.faceClipOn = false; else { jT = a.faceClipData[fci].x; lT = a.faceClipData[fci].y; a.browT = a.faceClipData[fci].z; } }
      a.jaw = damp(a.jaw, jT, 20, dt); a.lip = damp(a.lip, lT, 16, dt); a.brow = damp(a.brow, a.browT, 8, dt); a.talk = a.jaw;
      int hdF = J("Head"), nkF = J("Neck");
      if (a.jaw > .01f && hdF >= 0) R.rot(hdF, axisAngle({1, 0, 0}, a.jaw * .055f));
      if (a.lip > .01f && nkF >= 0) R.rot(nkF, axisAngle({0, 1, 0}, a.lip * .02f * std::sin(a.idleT * 9.f)));
      if (a.brow > .01f && hdF >= 0) R.rot(hdF, axisAngle({1, 0, 0}, -a.brow * .03f)); }
    // idle neck sway: a whisper of life when standing still
    if (s < .1f) { int nk = J("Neck"); if (nk >= 0) R.rot(nk, axisAngle({0, 1, 0}, std::sin(a.idleT * .7f) * .018f)); }
    // foot IK targets (Lua anim.ikFoot): scripted steps - shoe fitting, stepping onto ledges
    { mat4 inv = inverse(e.world); if (a.footWL > .01f) R.ik(J("LeftUpLeg"), J("LeftLeg"), J("LeftFoot"), xfPoint(inv, a.footL), {0, .15f, 1}, a.footWL); if (a.footWR > .01f) R.ik(J("RightUpLeg"), J("RightLeg"), J("RightFoot"), xfPoint(inv, a.footR), {0, .15f, 1}, a.footWR); }
    // hand/environment IK targets (Lua anim.ikHand): graceful wall/ledge contact
    { mat4 inv = inverse(e.world); if (a.handWL > .01f) R.ik(J("LeftArm"), J("LeftForeArm"), J("LeftHand"), xfPoint(inv, a.handL), {-0.4f, -1, -0.6f}, a.handWL); if (a.handWR > .01f) R.ik(J("RightArm"), J("RightForeArm"), J("RightHand"), xfPoint(inv, a.handR), {0.4f, -1, -0.6f}, a.handWR); }
    // spring bones + body sway (CSprings) and verlet hair (CHair)
    if (auto sp = e.get<CSprings>()) {
        std::string sig = sp->fxGroups + "|" + sp->fxBaked + "|" + sp->bones + "|" + std::to_string((uintptr_t)(const void*)m);
        if (sig != sp->sig) { /* (re)build spring chains from groups (Batch FG SpringFX model) */
            sp->sig = sig; sp->rt.clear(); sp->swayInit = false; sp->bakeJoints.clear(); sp->bakeFrames.clear(); sp->bakeT = 0;
            springsParse(*sp);
            int nj = (int)m->joints.size();
            std::vector<std::vector<int>> kids(nj);
            for (int j = 0; j < nj; j++) { int par = m->joints[j].parent; if (par >= 0 && par < nj) kids[par].push_back(j); }
            std::vector<int> subD(nj, 0);
            for (int pass = 0; pass < nj; pass++) { bool changed = false; for (int j = nj - 1; j >= 0; j--) { int d = 0; for (int k : kids[j]) d = std::max(d, subD[k] + 1); if (d != subD[j]) { subD[j] = d; changed = true; } } if (!changed) break; }
            std::vector<char> usedj(nj, 0); std::vector<int> rtOf(nj, -1);
            auto restLen = [&](int j, int par) { float L = par >= 0 ? length(restWorld(*m, j).pos() - restWorld(*m, par).pos()) : 0.f; return L < 1e-4f ? .05f : L; };
            auto splitNames = [](const std::string& txt) { std::vector<std::string> out; size_t at = 0; while (at <= txt.size()) { size_t c = txt.find(',', at); std::string nm = txt.substr(at, c == std::string::npos ? std::string::npos : c - at); while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin()); while (!nm.empty() && nm.back() == ' ') nm.pop_back(); if (!nm.empty()) out.push_back(nm); if (c == std::string::npos) break; at = c + 1; } return out; };
            bool legacy = sp->fxGroups.empty();
            struct ChainItem { int joint, parentJoint; bool pinnedRoot; };
            for (int gi = 0; gi < (int)sp->groups.size(); gi++) {
                auto& g = sp->groups[gi]; if (!g.enabled) continue;
                std::vector<int> roots;
                if (legacy) { /* old semantics: each listed/auto bone is its own 1-bone spring vs its animated parent */
                    if (!g.roots.empty()) for (auto& nm : splitNames(g.roots)) { int j = m->joint(nm); if (j >= 0) roots.push_back(j); }
                    else for (int j = 0; j < nj; j++) { const std::string& nm = m->joints[j].name; if (nm.find("Hair") != std::string::npos || nm.find("Breast") != std::string::npos || nm.find("Skirt") != std::string::npos || nm.find("Scarf") != std::string::npos || nm.find("Tie") != std::string::npos || (nm.size() > 4 && nm.compare(nm.size() - 4, 4, "_End") == 0)) roots.push_back(j); }
                    for (int j : roots) { if (usedj[j]) continue; int par = m->joints[j].parent; if (par < 0) continue; usedj[j] = 1; CSprings::RT r; r.joint = j; r.parent = par; r.parentRt = -1; r.group = gi; r.depth = 0; r.chainLen = 1; r.len = restLen(j, par); rtOf[j] = (int)sp->rt.size(); sp->rt.push_back(r); }
                    continue;
                }
                for (auto& nm : splitNames(g.roots)) { int j = m->joint(nm); if (j >= 0 && !usedj[j]) roots.push_back(j); }
                std::vector<ChainItem> stack;
                for (int rj : roots) stack.push_back({rj, m->joints[rj].parent, true});
                while (!stack.empty()) {
                    ChainItem it = stack.back(); stack.pop_back();
                    if (usedj[it.joint]) continue;
                    std::vector<int> chain; std::vector<ChainItem> branches;
                    int cur = it.joint;
                    while (true) {
                        chain.push_back(cur);
                        int cont = -1; for (int k : kids[cur]) { if (usedj[k]) continue; if (cont < 0 || subD[k] > subD[cont]) cont = k; }
                        for (int k : kids[cur]) if (k != cont && !usedj[k]) branches.push_back({k, cur, false});
                        if (cont < 0 || (int)chain.size() > 80) break;
                        cur = cont;
                    }
                    int simCount = (int)chain.size() - (it.pinnedRoot ? 1 : 0);
                    for (int ci2 = 0; ci2 < (int)chain.size(); ci2++) {
                        int j = chain[ci2]; if (usedj[j]) continue; usedj[j] = 1;
                        CSprings::RT r; r.joint = j; r.parent = m->joints[j].parent; r.group = gi;
                        r.pinned = ci2 == 0 && it.pinnedRoot;
                        r.depth = r.pinned ? -1 : ci2 - (it.pinnedRoot ? 1 : 0);
                        r.chainLen = std::max(1, simCount);
                        r.parentRt = ci2 == 0 ? (it.pinnedRoot ? -1 : (it.parentJoint >= 0 ? rtOf[it.parentJoint] : -1)) : rtOf[chain[ci2 - 1]];
                        r.len = restLen(j, r.parent);
                        rtOf[j] = (int)sp->rt.size(); sp->rt.push_back(r);
                    }
                    for (auto& br : branches) stack.push_back(br);
                }
            }
            sp->bakeSig.clear(); /* force baked-clip parse below */
            sp->colBoneIdx.assign(sp->colliders.size(), -1); sp->colTris.clear(); sp->colTriRange.assign(sp->colliders.size() * 2, 0);
            for (size_t ci3 = 0; ci3 < sp->colliders.size(); ci3++) {
                auto& c3 = sp->colliders[ci3]; if (c3.type != 3) continue;
                int bj = c3.bone.empty() ? -1 : m->joint(c3.bone); sp->colBoneIdx[ci3] = bj; sp->colTriRange[ci3 * 2] = (int)(sp->colTris.size() / 3);
                if (bj < 0 || m->mesh.cpuV.empty() || m->mesh.cpuI.empty()) continue;
                auto dominant = [&](uint32_t vi) { const Vertex& v = m->mesh.cpuV[vi]; int bk = -1; float bw = 0; for (int k = 0; k < 4; k++) if (v.w[k] > bw) { bw = v.w[k]; bk = v.j[k]; } return bw > 127 ? bk : -2; };
                size_t trisN = 0;
                for (size_t ti = 0; ti + 2 < m->mesh.cpuI.size() && trisN < 20000; ti += 3) {
                    uint32_t i0 = m->mesh.cpuI[ti], i1 = m->mesh.cpuI[ti + 1], i2 = m->mesh.cpuI[ti + 2];
                    if (i0 >= m->mesh.cpuV.size() || i1 >= m->mesh.cpuV.size() || i2 >= m->mesh.cpuV.size()) continue;
                    if (dominant(i0) != bj && dominant(i1) != bj && dominant(i2) != bj) continue;
                    for (uint32_t ii : {i0, i1, i2}) { const Vertex& v = m->mesh.cpuV[ii]; sp->colTris.push_back(vec3(v.p[0], v.p[1], v.p[2])); }
                    trisN++;
                }
                sp->colTriRange[ci3 * 2 + 1] = (int)(sp->colTris.size() / 3);
            }
        }
        // body sway: damped soft-tissue lag driven by spine velocity, as a gentle tilt
        if (sp->sway > .01f) { int s2 = J("Spine2");
            if (s2 >= 0) { vec3 anchor = R.P[s2]; if (!sp->swayInit) { sp->swayA = anchor; sp->swayInit = true; }
                vec3 av = (anchor - sp->swayA) / std::max(dt, 1e-4f); sp->swayA = anchor;
                vec3 want = -av * .012f * sp->sway; float wl = length(want); if (wl > .03f) want = want * (.03f / wl);
                sp->swayV += (want - sp->swayO) * (16.f) * dt - sp->swayV * (7.f * dt); sp->swayO += sp->swayV * dt;
                float ang = std::clamp(length(sp->swayO) * 2.2f, 0.f, .07f) * sp->sway;
                if (ang > 1e-4f) { vec3 ax = normalize(cross({0, 1, 0}, sp->swayO)); R.rot(s2, axisAngle(ax, ang)); int hd = J("Head"); if (hd >= 0) R.rot(hd, axisAngle(ax, -ang * .6f)); } } }
        sp->simT += dt;
        std::vector<vec3> animP = R.P; std::vector<quat> animG = R.G;
        /* baked keyframes (editor Bake): rotations only, deterministic playback */
        if (sp->bakeSig != sp->fxBaked) {
            sp->bakeSig = sp->fxBaked; sp->bakeJoints.clear(); sp->bakeFrames.clear(); sp->bakeFps = 60;
            if (!sp->fxBaked.empty()) try {
                json bj = json::parse(sp->fxBaked);
                sp->bakeFps = std::max(1, bj.value("fps", 60));
                if (bj.contains("bones") && bj.contains("frames")) {
                    for (auto& bn : bj["bones"]) { int j = m->joint(bn.get<std::string>()); if (j >= 0) sp->bakeJoints.push_back(j); }
                    if (!sp->bakeJoints.empty()) for (auto& fr : bj["frames"]) { if (!fr.is_array() || (int)fr.size() < (int)sp->bakeJoints.size() * 4) { sp->bakeFrames.clear(); break; } for (size_t bi2 = 0; bi2 < sp->bakeJoints.size(); bi2++) sp->bakeFrames.push_back(quat{fr[bi2 * 4].get<float>(), fr[bi2 * 4 + 1].get<float>(), fr[bi2 * 4 + 2].get<float>(), fr[bi2 * 4 + 3].get<float>()}); }
                }
            } catch (...) { sp->bakeJoints.clear(); sp->bakeFrames.clear(); }
            if (sp->bakeFrames.empty() || sp->bakeFrames.size() % sp->bakeJoints.size() != 0) { sp->bakeJoints.clear(); sp->bakeFrames.clear(); }
        }
        if (!sp->bakeFrames.empty()) {
            int nb2 = (int)sp->bakeJoints.size(), nf = (int)sp->bakeFrames.size() / std::max(1, nb2);
            float dur = nf / float(std::max(1, sp->bakeFps));
            sp->bakeT += dt; float tt = sp->bakeT;
            if (tt >= dur) { if (sp->bakeLoop && dur > 0) { tt = std::fmod(tt, dur); sp->bakeT = tt; } else tt = dur; }
            int fi = std::clamp((int)(tt * sp->bakeFps), 0, std::max(0, nf - 1));
            for (int bi2 = 0; bi2 < nb2; bi2++) R.setGlobal(sp->bakeJoints[bi2], normalize(sp->bakeFrames[(size_t)fi * nb2 + bi2]), 1);
        } else {
            struct ColX { int type; vec3 a, b2, n; float rad; int tri0 = 0, tri1 = 0; };
            std::vector<vec3> colTrisAnim = sp->colTris;
            { /* Batch FH: transform mesh-collider triangles from rest space into this frame's animated model space */
                bool hasMesh = false; for (auto& c9 : sp->colliders) if (c9.type == 3) { hasMesh = true; break; }
                if (hasMesh && !sp->colTris.empty()) {
                    int nj9 = (int)m->joints.size();
                    std::vector<quat> restG(nj9); std::vector<vec3> restP(nj9);
                    for (int pass = 0; pass < nj9; pass++) { bool ch = false; for (int j = 0; j < nj9; j++) { int par = m->joints[j].parent; quat qj{m->joints[j].q[0], m->joints[j].q[1], m->joints[j].q[2], m->joints[j].q[3]}; vec3 tj{m->joints[j].t[0], m->joints[j].t[1], m->joints[j].t[2]}; quat ng = par >= 0 && par < nj9 && pass > 0 ? normalize(restG[par] * qj) : qj; vec3 np = par >= 0 && par < nj9 && pass > 0 ? restP[par] + rotate(restG[par], tj) : tj; if (ng.x != restG[j].x || np.x != restP[j].x) ch = true; restG[j] = ng; restP[j] = np; } if (!ch) break; }
                    for (size_t ci9 = 0; ci9 < sp->colliders.size() && ci9 * 2 + 1 < sp->colTriRange.size(); ci9++) {
                        if (sp->colliders[ci9].type != 3) continue;
                        int bj9 = sp->colBoneIdx[ci9]; if (bj9 < 0 || bj9 >= nj9) continue;
                        quat dq = normalize(animG[bj9] * conj(restG[bj9]));
                        for (int tt9 = sp->colTriRange[ci9 * 2] * 3; tt9 < sp->colTriRange[ci9 * 2 + 1] * 3 && tt9 < (int)colTrisAnim.size(); tt9++) colTrisAnim[tt9] = animP[bj9] + rotate(dq, sp->colTris[tt9] - restP[bj9]);
                    }
                }
            }
            std::vector<ColX> cols;
            for (auto& c : sp->colliders) {
                auto bonePos = [&](const std::string& bn, vec3 off) -> vec3 { int j = bn.empty() ? -1 : m->joint(bn); return j >= 0 && j < (int)animP.size() ? animP[j] + rotate(animG[j], off) : off; };
                ColX cx; cx.type = c.type; cx.rad = c.rad; cx.n = {0, 1, 0}; cx.a = cx.b2 = {};
                if (c.type == 0) cx.a = bonePos(c.bone, c.off);
                else if (c.type == 1) { cx.a = bonePos(c.bone, c.off); cx.b2 = bonePos(c.bone2.empty() ? c.bone : c.bone2, c.off2); }
                else { cx.a = bonePos(c.bone, c.off); int j = c.bone.empty() ? -1 : m->joint(c.bone); cx.n = normalize(j >= 0 && j < (int)animG.size() ? rotate(animG[j], c.nrm) : c.nrm); if (dot(cx.n, cx.n) < 1e-8f) cx.n = {0, 1, 0}; }
                if (c.type == 3) { size_t cidx = &c - &sp->colliders[0]; if (cidx * 2 + 1 < sp->colTriRange.size()) { cx.tri0 = sp->colTriRange[cidx * 2]; cx.tri1 = sp->colTriRange[cidx * 2 + 1]; } }
                cols.push_back(cx);
            }
            auto segSeg = [](vec3 p1, vec3 q1, vec3 p2, vec3 q2, vec3& c1, vec3& c2, float& t1) {
                vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
                float aa = dot(d1, d1), ee = dot(d2, d2), f = dot(d2, r);
                float t = 0, ss = 0;
                if (aa <= 1e-12f && ee <= 1e-12f) { c1 = p1; c2 = p2; t1 = 0; return; }
                if (aa <= 1e-12f) ss = std::clamp(f / ee, 0.f, 1.f);
                else { float cc = dot(d1, r); if (ee <= 1e-12f) t = std::clamp(-cc / aa, 0.f, 1.f); else { float bb = dot(d1, d2); float den = aa * ee - bb * bb; t = den > 1e-12f ? std::clamp((bb * f - cc * ee) / den, 0.f, 1.f) : 0.f; ss = (bb * t + f) / ee; if (ss < 0) { ss = 0; t = std::clamp(-cc / aa, 0.f, 1.f); } else if (ss > 1) { ss = 1; t = std::clamp((bb - cc) / aa, 0.f, 1.f); } } }
                t1 = t; c1 = p1 + d1 * t; c2 = p2 + d2 * ss;
            };
            for (int gi = 0; gi < (int)sp->groups.size(); gi++) {
                auto& g = sp->groups[gi]; if (!g.enabled) continue;
                int subs = std::clamp(g.subs, 1, 8), iters = std::clamp(g.iters, 1, 8);
                float h = dt / subs;
                vec3 windBase = wind * g.wind;
                float windLen = length(windBase);
                for (int ssub = 0; ssub < subs; ssub++) {
                    float dampK = std::exp(-g.damping * h);
                    for (auto& r : sp->rt) { /* verlet integration (once per substep) */
                        if (r.group != gi || r.joint < 0) continue;
                        vec3 anchorCur = (r.parentRt >= 0 && r.parentRt < (int)sp->rt.size()) ? sp->rt[r.parentRt].cur : animP[r.parent];
                        if (r.pinned) { r.cur = animP[r.joint]; r.prev = r.cur; r.prevA = anchorCur; r.init = true; continue; }
                        if (!r.init) { r.cur = animP[r.joint]; r.prev = r.cur; r.prevA = anchorCur; r.init = true; }
                        float t01 = r.chainLen > 1 ? std::clamp(r.depth / float(r.chainLen - 1), 0.f, 1.f) : 0.f;
                        float stiffF = std::max(.05f, 1.f - g.falloff * t01);
                        vec3 windV = windBase;
                        if (windLen > 1e-6f) windV += vec3{std::sin(sp->simT * 2.7f + r.cur.x * 3.1f + r.depth * 1.93f), std::sin(sp->simT * 3.3f + r.cur.y * 2.6f + r.depth * 1.31f), std::sin(sp->simT * 2.3f + r.cur.z * 2.9f + r.depth * 2.37f)} * (windLen * .45f);
                        vec3 vel = (r.cur - r.prev) * dampK;
                        r.prev = r.cur; r.cur = r.cur + vel + (anchorCur - r.prevA) * (g.stiffness * stiffF) + (vec3{0, -9.8f, 0} * g.gravity + windV) * (h * h);
                        r.prevA = anchorCur;
                    }
                    for (int it2 = 0; it2 < iters; it2++) { /* constraint relaxation: distance, angular limit, colliders, self-collision */
                        for (auto& r : sp->rt) {
                            if (r.group != gi || r.pinned || !r.init || r.joint < 0) continue;
                            vec3 anchorCur = (r.parentRt >= 0 && r.parentRt < (int)sp->rt.size()) ? sp->rt[r.parentRt].cur : animP[r.parent];
                            float t01 = r.chainLen > 1 ? std::clamp(r.depth / float(r.chainLen - 1), 0.f, 1.f) : 0.f;
                            float segRad = g.radius * std::max(.05f, 1.f - .7f * g.falloff * t01);
                            { vec3 d = r.cur - anchorCur; float L = length(d); if (L > 1e-6f) r.cur = anchorCur + d * (r.len / L); }
                            if (g.limit < 179.f) { vec3 ad = animP[r.joint] - animP[r.parent]; vec3 sd = r.cur - anchorCur; float la = length(ad), ls = length(sd); if (la > 1e-5f && ls > 1e-5f) { ad = ad * (1.f / la); sd = sd * (1.f / ls); float ang = std::acos(std::clamp(dot(ad, sd), -1.f, 1.f)); float lim = g.limit * DEG; if (ang > lim && ang > 1e-5f) { quat qq = fromTo(ad, sd); quat ql = nlerp(quat(), qq, lim / ang); r.cur = anchorCur + rotate(ql, ad) * r.len; } } }
                            for (auto& cx : cols) {
                                if (cx.type == 0) { vec3 ab = r.cur - anchorCur; float tt2 = dot(ab, ab) > 1e-12f ? std::clamp(dot(cx.a - anchorCur, ab) / dot(ab, ab), 0.f, 1.f) : 1.f; vec3 cp = anchorCur + ab * tt2; vec3 dv = cp - cx.a; float L = length(dv); float need = cx.rad + segRad; if (L > 1e-6f && L < need) r.cur += dv * ((need - L) / L) * std::min(1.f, tt2 + .25f); }
                                else if (cx.type == 1) { vec3 c1, c2; float tt2; segSeg(anchorCur, r.cur, cx.a, cx.b2, c1, c2, tt2); vec3 dv = c1 - c2; float L = length(dv); float need = cx.rad + segRad; if (L > 1e-6f && L < need) r.cur += dv * ((need - L) / L) * std::min(1.f, tt2 + .25f); }
                                else if (cx.type == 3) { /* mesh collider: push segment samples out of the bone's triangles (animated model space) */
                                    for (int tt3 = cx.tri0 * 3; tt3 + 2 < cx.tri1 * 3 && tt3 + 2 < (int)colTrisAnim.size(); tt3 += 3) {
                                        vec3 t0 = colTrisAnim[tt3], t1 = colTrisAnim[tt3 + 1], t2 = colTrisAnim[tt3 + 2];
                                        vec3 tn = normalize(cross(t1 - t0, t2 - t0)); if (dot(tn, tn) < 1e-8f) continue;
                                        for (float ft3 : {0.f, .5f, 1.f}) {
                                            vec3 pp3 = anchorCur + (r.cur - anchorCur) * ft3;
                                            vec3 pq = pp3 - t0; float dn3 = dot(pq, tn);
                                            vec3 proj = pp3 - tn * dn3;
                                            vec3 e0 = t1 - t0, e1 = t2 - t0, ep = proj - t0;
                                            float d00 = dot(e0, e0), d01 = dot(e0, e1), d11 = dot(e1, e1), d20 = dot(ep, e0), d21 = dot(ep, e1);
                                            float den3 = d00 * d11 - d01 * d01; if (std::fabs(den3) < 1e-12f) continue;
                                            float vv3 = (d11 * d20 - d01 * d21) / den3, ww3 = (d00 * d21 - d01 * d20) / den3;
                                            if (vv3 < 0 || ww3 < 0 || vv3 + ww3 > 1) continue;
                                            if (std::fabs(dn3) < segRad) { vec3 push3 = tn * (segRad - dn3) * (dn3 >= 0 ? 1.f : -1.f); r.cur += push3 * std::min(1.f, ft3 + .25f); }
                                        }
                                    }
                                }
                                else { float dpl = dot(r.cur - cx.a, cx.n); if (dpl < segRad) r.cur += cx.n * (segRad - dpl); }
                            }
                            { vec3 d = r.cur - anchorCur; float L = length(d); if (L > 1e-6f) r.cur = anchorCur + d * (r.len / L); }
                        }
                        if (g.selfCol) for (size_t ii = 0; ii < sp->rt.size(); ii++) { auto& r1 = sp->rt[ii]; if (r1.group != gi || r1.pinned || !r1.init) continue; vec3 a1 = (r1.parentRt >= 0 && r1.parentRt < (int)sp->rt.size()) ? sp->rt[r1.parentRt].cur : animP[r1.parent];
                            for (size_t jj = ii + 1; jj < sp->rt.size(); jj++) { auto& r2 = sp->rt[jj]; if (r2.group != gi || r2.pinned || !r2.init) continue; if (r2.parentRt == (int)ii || r1.parentRt == (int)jj) continue;
                                vec3 a2 = (r2.parentRt >= 0 && r2.parentRt < (int)sp->rt.size()) ? sp->rt[r2.parentRt].cur : animP[r2.parent];
                                vec3 c1, c2; float t1, t2; segSeg(a1, r1.cur, a2, r2.cur, c1, c2, t1); segSeg(a2, r2.cur, a1, r1.cur, c1, c2, t2);
                                vec3 dv = c1 - c2; float L = length(dv); float need = g.radius * 2.f;
                                if (L > 1e-6f && L < need) { vec3 push = dv * ((need - L) / L) * .5f; r1.cur += push * std::min(1.f, t1 + .25f); r2.cur -= push * std::min(1.f, t2 + .25f); } } }
                    }
                }
            }
            bool anyLoc = false; for (auto& r : sp->rt) if (!r.pinned && r.group >= 0 && r.group < (int)sp->groups.size() && sp->groups[r.group].enabled && sp->groups[r.group].loc > .001f) { anyLoc = true; break; }
            if (anyLoc) {
                for (auto& r : sp->rt) { if (r.pinned || r.joint < 0 || r.group < 0 || r.group >= (int)sp->groups.size()) continue; auto& g = sp->groups[r.group]; if (!g.enabled || g.loc <= .001f || !r.init) continue;
                    float t01 = r.chainLen > 1 ? std::clamp(r.depth / float(r.chainLen - 1), 0.f, 1.f) : 0.f;
                    vec3 off = (r.cur - animP[r.joint]) * g.loc * (1.f - .5f * g.falloff * t01);
                    int par = r.parent; a.pos[r.joint] += rotate(par >= 0 && par < (int)animG.size() ? conj(animG[par]) : quat(), off); }
                R.fk();
            }
            for (auto& r : sp->rt) {
                if (r.pinned || !r.init || r.joint < 0 || r.group < 0 || r.group >= (int)sp->groups.size()) continue;
                auto& g = sp->groups[r.group]; if (!g.enabled) continue;
                vec3 anchAnim = animP[r.parent];
                vec3 anchSim = (r.parentRt >= 0 && r.parentRt < (int)sp->rt.size()) ? sp->rt[r.parentRt].cur : anchAnim;
                vec3 dn = animP[r.joint] - anchAnim, dw = r.cur - anchSim;
                if (length(dn) > 1e-6f && length(dw) > 1e-6f) R.setGlobal(r.joint, normalize(fromTo(normalize(dn), normalize(dw)) * animG[r.joint]), std::clamp(g.blend, 0.f, 1.f));
            }
        }
    }
    if (auto h = e.get<CHair>()) { mat4 hm; int SG = std::clamp(h->segments, 2, 8), S = std::clamp(h->strands, 1, 64);
        if (sockets(e, "Head", hm)) { vec3 hc = xfPoint(hm, {0, .11f, 0});
            if (!h->init || (int)h->rt.size() != S) { h->rt.assign(S, {}); h->init = true;
                for (int i = 0; i < S; i++) { float th = 6.2831853f * i / std::max(1, S); vec3 off{std::sin(th) * .075f, .13f, std::cos(th) * .075f}; if (off.z > .02f) off.y += .035f; h->rt[i].anchor = off; vec3 aw = xfPoint(hm, off); float seg = h->len / (SG - 1); for (int k = 0; k < SG; k++) { h->rt[i].p[k] = aw + vec3{off.x * 1.6f, -1, off.z * 1.6f} * (seg * k * .9f); h->rt[i].q[k] = h->rt[i].p[k]; } } }
            float segL = h->len / (SG - 1), dt2 = dt * dt;
            for (auto& st : h->rt) { vec3 aw = xfPoint(hm, st.anchor); st.p[0] = aw; st.q[0] = aw;
                for (int k = 1; k < SG; k++) { vec3 v = (st.p[k] - st.q[k]) * .94f; st.q[k] = st.p[k]; st.p[k] += v + vec3{0, -9.8f * dt2, 0}; }
                for (int it = 0; it < 3; it++) { st.p[0] = aw; for (int k = 1; k < SG; k++) { vec3 d = st.p[k] - st.p[k - 1]; float L = length(d); if (L < 1e-7f) continue; float diff = (L - segL) / L; vec3 corr = d * diff; if (k == 1) st.p[k] -= corr; else { st.p[k] -= corr * .5f; st.p[k - 1] += corr * .5f; } } }
                for (int k = 1; k < SG; k++) { vec3 d = st.p[k] - hc; float L = length(d); if (L > 1e-6f && L < h->radius) st.p[k] = hc + d * (h->radius / L); } } } }
    if (auto rg = e.get<CRagdoll>(); rg && rg->blend > .001f && (int)rg->wpos.size() == n && (int)rg->wquat.size() == n) { mat4 iw = inverse(e.world); quat iq = matQuat(iw); for (int j = 0; j < n; j++) { R.P[j] = lerp(R.P[j], xfPoint(iw, rg->wpos[j]), rg->blend); R.G[j] = nlerp(R.G[j], iq * rg->wquat[j], rg->blend); } } // ragdoll bodies override the animated pose
    a.blinkT -= dt; if (a.blinkT < 0) a.blinkT = 1.6f + 3.4f * prand(a.idleT); a.blink = a.blinkT < .16f ? std::sin(a.blinkT / .16f * PI) : 0; a.global.resize(n); a.palette.resize(n); quat mcorr(0, 0, 0, 1); if (a.meshSpaceRot && hips >= 0 && hips < n) { vec3 hfwd = rotate(R.G[hips], {0, 0, 1}); float yaw = std::atan2(hfwd.x, hfwd.z); mcorr = axisAngle({0, 1, 0}, -yaw); } // Batch FI mesh-space rotation: counter-rotate root yaw
    for (size_t j = 0; j < n; j++) { a.global[j] = trs(a.meshSpaceRot ? rotate(mcorr, R.P[j]) : R.P[j], a.meshSpaceRot ? normalize(mcorr * R.G[j]) : R.G[j], vec3(1)); mat4 ib; memcpy(ib.m, m->joints[j].ibm, 64); a.palette[j] = a.global[j] * ib; }
    if (mmdb && mmdb->hips >= 0) { vec3 hp = R.P[mmdb->hips]; float yaw = a.mmYaw;
        vec3 nfl = mmdb->fl >= 0 ? rotYv(R.P[mmdb->fl] - hp, -yaw) : vec3{}, nfr = mmdb->fr >= 0 ? rotYv(R.P[mmdb->fr] - hp, -yaw) : vec3{};
        if (!a.mmInit) { a.mmPrevFootL = nfl; a.mmPrevFootR = nfr; a.mmPrevHip = hp; a.mmInit = true; }
        float idt = std::max(dt, 1e-4f);
        a.mmFootLv = (nfl - a.mmPrevFootL) / idt; a.mmFootRv = (nfr - a.mmPrevFootR) / idt; a.mmHipV = rotYv((hp - a.mmPrevHip) / idt, -yaw);
        a.mmFootL = nfl; a.mmFootR = nfr; a.mmPrevFootL = nfl; a.mmPrevFootR = nfr; a.mmPrevHip = hp;
        vec3 fv = rotate(R.G[mmdb->hips], {0, 0, 1}); a.mmYaw = std::atan2(fv.x, fv.z); a.mmPrev = a.local; }
}
}
