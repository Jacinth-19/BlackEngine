// blackcook - turns DCC assets (glTF/GLB, PNG, JPG) into mobile-ready .bmdl / .btex
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include "ufbx.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "meshoptimizer.h"
#include "astcenc.h"
#include "json.hpp"
#ifdef BLACK_HAS_ZLIB
#include <zlib.h>
#endif
#include "core/formats.h"
#include <vector>
#include <array>
#include <string>
#include <map>
#include <set>
#include <unordered_map>
#include <thread>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdint>
using namespace blk; using std::vector; using std::string; namespace fs = std::filesystem;
static string S(const char* s) { return s ? s : ""; }
static uint64_t fnv(const void* d, size_t n, uint64_t h = 1469598103934665603ull) { auto p = (const uint8_t*)d; for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 1099511628211ull; return h; }

// ---------------------------------------------------------------- textures
struct Img { int w = 0, h = 0; vector<uint8_t> px; };
static Img decode(const void* d, size_t n) { Img i; int c; auto p = stbi_load_from_memory((const uint8_t*)d, (int)n, &i.w, &i.h, &c, 4); if (!p) { printf("  ! cannot decode image: %s\n", stbi_failure_reason()); return i; } i.px.assign(p, p + i.w * i.h * 4); stbi_image_free(p); return i; }
static Img half(const Img& a, bool srgb, bool nrm) {
    Img r; r.w = std::max(1, a.w / 2); r.h = std::max(1, a.h / 2); r.px.resize(r.w * r.h * 4);
    static float lin[256]; if (lin[255] == 0) for (int i = 0; i < 256; i++) lin[i] = std::pow(i / 255.f, 2.2f);
    for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
        float s[4] = {}, wa = 0; for (int k = 0; k < 4; k++) { const uint8_t* p = &a.px[(std::min(y * 2 + (k >> 1), a.h - 1) * a.w + std::min(x * 2 + (k & 1), a.w - 1)) * 4]; float al = srgb ? p[3] / 255.f + 1e-3f : 1.f; wa += al; for (int c = 0; c < 3; c++) s[c] += (srgb ? lin[p[c]] : p[c] / 255.f) * al; s[3] += p[3] / 255.f; }
        for (int c = 0; c < 3; c++) s[c] /= wa; s[3] *= .25f; if (nrm) { vec3 v = normalize(vec3(s[0] * 2 - 1, s[1] * 2 - 1, s[2] * 2 - 1)); s[0] = v.x * .5f + .5f; s[1] = v.y * .5f + .5f; s[2] = v.z * .5f + .5f; }
        for (int c = 0; c < 4; c++) r.px[(y * r.w + x) * 4 + c] = (uint8_t)std::clamp((srgb && c < 3 ? std::pow(s[c], 1 / 2.2f) : s[c]) * 255.f + .5f, 0.f, 255.f);
    } return r;
}
static void writeTex(const fs::path& out, Img im, bool srgb, bool nrm, int maxDim, unsigned block = 6) {
    if (!im.w) return; while (std::max(im.w, im.h) > maxDim) im = half(im, srgb, nrm);
    vector<Img> mips{im}; while (mips.back().w > 4 || mips.back().h > 4) mips.push_back(half(mips.back(), srgb, nrm));
    // Alpha-tested cards thin out in the mips; boost alpha to keep their coverage.
    astcenc_config cfg; astcenc_config_init(srgb ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, block, block, 1, ASTCENC_PRE_FAST, nrm ? 0 : 0, &cfg);
    unsigned nt = std::max(1u, std::thread::hardware_concurrency()); astcenc_context* ctx; if (astcenc_context_alloc(&cfg, nt, &ctx)) { printf("astc ctx failed\n"); exit(1); }
    if (!out.parent_path().empty()) fs::create_directories(out.parent_path()); FILE* f = fopen(out.string().c_str(), "wb"); BtexHeader h{{'B', 'T', 'E', 'X'}, (uint32_t)im.w, (uint32_t)im.h, (uint32_t)mips.size(), srgb, block}; fwrite(&h, sizeof h, 1, f);
    astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    for (auto& m : mips) { vector<uint8_t> o(((m.w + block - 1) / block) * ((m.h + block - 1) / block) * 16); void* sl = m.px.data(); astcenc_image ai{(unsigned)m.w, (unsigned)m.h, 1, ASTCENC_TYPE_U8, &sl};
        vector<std::thread> th; for (unsigned t = 0; t < nt; t++) th.emplace_back([&, t] { astcenc_compress_image(ctx, &ai, &sw, o.data(), o.size(), t); }); for (auto& t : th) t.join(); astcenc_compress_reset(ctx); fwrite(o.data(), 1, o.size(), f); }
    fclose(f); astcenc_context_free(ctx);
}
static void writeKtx2(const fs::path& out, Img im, bool srgb, bool nrm, int maxDim) {
    if (!im.w) return; while (std::max(im.w, im.h) > maxDim) im = half(im, srgb, nrm);
    vector<Img> mips{im}; while (mips.back().w > 4 || mips.back().h > 4) mips.push_back(half(mips.back(), srgb, nrm));
    const unsigned block = 6;
    astcenc_config cfg; astcenc_config_init(srgb ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, block, block, 1, ASTCENC_PRE_FAST, 0, &cfg);
    unsigned nt = std::max(1u, std::thread::hardware_concurrency()); astcenc_context* ctx; if (astcenc_context_alloc(&cfg, nt, &ctx)) { printf("astc ctx failed\n"); exit(1); }
    vector<vector<uint8_t>> enc(mips.size());
    astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    for (size_t i = 0; i < mips.size(); i++) { auto& m = mips[i]; enc[i].resize(((m.w + block - 1) / block) * ((m.h + block - 1) / block) * 16); void* sl = m.px.data(); astcenc_image ai{(unsigned)m.w, (unsigned)m.h, 1, ASTCENC_TYPE_U8, &sl};
        vector<std::thread> th; for (unsigned t = 0; t < nt; t++) th.emplace_back([&, t] { astcenc_compress_image(ctx, &ai, &sw, enc[i].data(), enc[i].size(), t); }); for (auto& t : th) t.join(); astcenc_compress_reset(ctx); }
    astcenc_context_free(ctx);
    // KTX2 layout: 80-byte header, level index (entry 0 = base mip), DFD, then level
    // data smallest-mip-first (spec section 3.7), 16-byte aligned for ASTC.
    uint32_t dfd[11] = {44, 0, 2 | (40u << 16), 162 | (1u << 8) | ((srgb ? 2u : 1u) << 16), 5 | (5u << 8), 16, 0, 127u << 16, 0, 0, 0xFFFFFFFFu};
    uint64_t dataStart = 80 + 24ull * mips.size() + 44; dataStart = (dataStart + 15) & ~15ull;
    vector<std::array<uint64_t, 3>> idx(mips.size()); uint64_t cur = dataStart;
    for (int i = (int)mips.size() - 1; i >= 0; i--) { idx[i] = {cur, enc[i].size(), enc[i].size()}; cur += enc[i].size(); }
    if (!out.parent_path().empty()) fs::create_directories(out.parent_path()); FILE* f = fopen(out.string().c_str(), "wb");
    static const uint8_t ID[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, 0x0D, 0x0A, 0x1A, 0x0A};
    fwrite(ID, 1, 12, f);
    uint32_t hdr[9] = {srgb ? 166u : 165u, 1, (uint32_t)im.w, (uint32_t)im.h, 0, 0, 1, (uint32_t)mips.size(), 0};
    fwrite(hdr, 4, 9, f);
    uint32_t dfdOff = (uint32_t)(80 + 24 * mips.size());
    uint32_t tail[4] = {dfdOff, 44, 0, 0}; fwrite(tail, 4, 4, f);
    uint64_t sgd = 0; fwrite(&sgd, 8, 1, f);
    uint64_t pad80 = 0; fwrite(&pad80, 8, 1, f); // fixed header is 80 bytes; level index follows
    for (auto& e : idx) fwrite(e.data(), 8, 3, f);
    fwrite(dfd, 4, 11, f);
    static const uint8_t zero = 0; long pos = ftell(f); while ((uint64_t)pos < dataStart) { fputc(zero, f); pos++; }
    for (int i = (int)mips.size() - 1; i >= 0; i--) fwrite(enc[i].data(), 1, enc[i].size(), f);
    fclose(f);
}
static void writeBvid(const fs::path& out, const vector<vector<uint8_t>>& frames, const vector<uint32_t>& delays, uint32_t w, uint32_t h) {
    if (!out.parent_path().empty()) fs::create_directories(out.parent_path()); FILE* f = fopen(out.string().c_str(), "wb");
    fwrite("BVID", 1, 4, f); uint32_t hdr[3] = {w, h, (uint32_t)frames.size()}; fwrite(hdr, 4, 3, f); uint32_t zero = 0; fwrite(&zero, 4, 1, f);
    for (size_t i = 0; i < frames.size(); i++) { uint32_t len = (uint32_t)frames[i].size(), d = delays[i]; fwrite(&len, 4, 1, f); fwrite(&d, 4, 1, f); }
    for (auto& fr : frames) fwrite(fr.data(), 1, fr.size(), f);
    fclose(f);
}
static int cookVideo(int c, char** v) {
    fs::path in = v[2], out = v[3]; int fps = c > 4 ? atoi(v[4]) : 12; if (fps < 1) fps = 12;
    vector<vector<uint8_t>> frames; vector<uint32_t> delays; uint32_t W = 0, H = 0;
    auto readAll = [&](const fs::path& p) { vector<uint8_t> b(fs::file_size(p)); FILE* f = fopen(p.string().c_str(), "rb"); if (f) { fread(b.data(), 1, b.size(), f); fclose(f); } return b; };
    auto addFrame = [&](const vector<uint8_t>& bytes, uint32_t delay) {
        int w = 0, h = 0; if (!stbi_info_from_memory(bytes.data(), (int)bytes.size(), &w, &h, nullptr)) { printf("  ! unreadable frame\n"); return; }
        if (!W) { W = w; H = h; } if ((uint32_t)w != W || (uint32_t)h != H) { printf("  ! frame size mismatch, skipped\n"); return; }
        frames.push_back(bytes); delays.push_back(delay);
    };
    string ext = in.extension().string();
    if (fs::is_directory(in)) {
        vector<fs::path> files; for (auto& e : fs::directory_iterator(in)) { string x = e.path().extension().string(); if (x == ".png" || x == ".PNG" || x == ".jpg" || x == ".jpeg") files.push_back(e.path()); }
        sort(files.begin(), files.end());
        for (auto& f : files) addFrame(readAll(f), 1000 / fps);
    } else if (ext == ".gif" || ext == ".GIF") {
        auto b = readAll(in); int w = 0, h = 0, comp = 0, n = 0; int* dl = nullptr;
        uint8_t* px = stbi_load_gif_from_memory(b.data(), (int)b.size(), &dl, &w, &h, &n, &comp, 4);
        if (!px || !n) { printf("cannot decode gif\n"); return 1; }
        W = w; H = h;
        for (int i = 0; i < n; i++) { int len = 0; unsigned char* png = stbi_write_png_to_mem(px + (size_t)i * w * h * 4, w * 4, w, h, 4, &len); if (!png) continue; frames.emplace_back(png, png + len); free(png); int d = dl ? dl[i] : 100; delays.push_back(d > 0 ? d : 100); }
        if (dl) free(dl);
        stbi_image_free(px);
    } else if (ext == ".mp4" || ext == ".MP4" || ext == ".webm" || ext == ".WEBM" || ext == ".mov" || ext == ".MOV" || ext == ".mkv" || ext == ".MKV" || ext == ".avi" || ext == ".AVI" || ext == ".m4v" || ext == ".M4V" || ext == ".mpg" || ext == ".mpeg") {
        // Real video (MP4/H.264, WebM/VP8-9, MOV, MKV, ...): frames are
        // extracted with ffmpeg at cook time, so playback stays a portable
        // .bvid on every platform with no runtime codec dependency. The
        // first audio stream, if any, is written to <out>.wav as a sidecar
        // for the Video Screen Audio field.
        if (system("ffmpeg -hide_banner -loglevel panic -version >/dev/null 2>&1") != 0) { printf("ffmpeg not found on PATH: install ffmpeg to cook video files (frame folders and .gif work without it)\n"); return 1; }
        int maxW = c > 5 ? atoi(v[5]) : 0;
        std::error_code ec; fs::path tmp = fs::temp_directory_path() / ("blackcook_video_" + std::to_string((long long)time(nullptr)) + "_" + std::to_string(rand()));
        fs::create_directories(tmp, ec); if (ec) { printf("cannot create temp dir %s\n", tmp.string().c_str()); return 1; }
        std::string vf = "fps=" + std::to_string(fps);
        if (maxW > 0) vf += ",scale='min(" + std::to_string(maxW) + ",iw)':-2";
        std::string cmd = "ffmpeg -y -v error -i \"" + in.string() + "\" -vf \"" + vf + "\" \"" + (tmp / "%06d.png").string() + "\"";
        if (system(cmd.c_str()) != 0) { printf("ffmpeg frame extraction failed for %s\n", in.string().c_str()); fs::remove_all(tmp, ec); return 1; }
        if (out.has_parent_path()) fs::create_directories(out.parent_path(), ec);
        std::string wav = out.string() + ".wav";
        std::string acmd = "ffmpeg -y -v error -i \"" + in.string() + "\" -map 0:a:0 -c:a pcm_s16le \"" + wav + "\" >/dev/null 2>&1";
        if (system(acmd.c_str()) == 0 && fs::exists(wav) && fs::file_size(wav) > 44) printf("  audio -> %s\n", wav.c_str()); else fs::remove(wav, ec);
        vector<fs::path> files; for (auto& e : fs::directory_iterator(tmp)) files.push_back(e.path());
        sort(files.begin(), files.end());
        for (auto& f : files) addFrame(readAll(f), 1000 / fps);
        fs::remove_all(tmp, ec);
    } else {
        addFrame(readAll(in), 1000 / fps);
    }
    if (!frames.size() || !W) { printf("no frames cooked\n"); return 1; }
    writeBvid(out, frames, delays, W, H);
    printf("%s -> %s (%u frames, %ux%u, %.1f KB)\n", in.string().c_str(), out.string().c_str(), (unsigned)frames.size(), W, H, fs::file_size(out) / 1e3);
    return 0;
}
// ---------------------------------------------------------------- mesh
struct V { vec3 p, n; vec4 t; vec2 uv; vec4 c{1, 1, 1, 1}; float rough = 1, metal = 0; uint8_t j[4] = {}; float w[4] = {1, 0, 0, 0}; vec3 blink; };
struct Group { BmdlMat mat{}; vector<V> v; vector<uint32_t> i; bool strands = false, body = false, garment = false, flat = false; std::map<std::string, std::vector<vec3>> morphs; };
static mat4 nodeWorld(const cgltf_node* n) { mat4 m; cgltf_node_transform_world(n, m.m); return m; }
static string cleanJoint(const char* n) { string s = S(n); if (s.rfind("mixamorig", 0) == 0) s = s.substr(9); if (!s.empty() && s[0] == ':') s = s.substr(1); return s; }
static cgltf_data* load(const char* p) { cgltf_options o{}; cgltf_data* d = nullptr; if (cgltf_parse_file(&o, p, &d) || cgltf_load_buffers(&o, d, p)) { printf("cannot load %s\n", p); exit(1); } return d; }

struct Clip { string name; float dur; vector<vec3> root; vector<vector<quat>> q; };
struct Joint { string name; int parent; const cgltf_node* node; mat4 world; };

static void sampleChannel(const cgltf_animation_sampler* s, float t, float* out, int n) {
    size_t c = s->input->count; float a, b; size_t k = 0; while (k + 1 < c) { cgltf_accessor_read_float(s->input, k + 1, &b, 1); if (b >= t) break; k++; }
    cgltf_accessor_read_float(s->input, k, &a, 1); size_t k2 = std::min(k + 1, c - 1); cgltf_accessor_read_float(s->input, k2, &b, 1); float u = b > a ? clamp01((t - a) / (b - a)) : 0;
    float x[4], y[4]; cgltf_accessor_read_float(s->output, k, x, n); cgltf_accessor_read_float(s->output, k2, y, n);
    if (n == 4) { quat q = nlerp(quat(x[0], x[1], x[2], x[3]), quat(y[0], y[1], y[2], y[3]), u); memcpy(out, &q, 16); } else for (int i = 0; i < n; i++) out[i] = blk::lerp(x[i], y[i], u);
}
// Retarget through world-space rotation deltas, first aligning each target bone's rest direction to the source's.
static vector<Clip> retarget(const char* path, vector<Joint>& J, const std::set<string>& only = {}) {
    cgltf_data* d = load(path); vector<Clip> out; std::map<string, cgltf_node*> src; for (size_t i = 0; i < d->nodes_count; i++) src[cleanJoint(d->nodes[i].name)] = &d->nodes[i];
    vector<cgltf_node*> S_(J.size()); vector<quat> srcRest(J.size()), tgtRest(J.size()), align(J.size()); vector<vec3> restPos(J.size());
    std::map<string, int> idx; for (size_t i = 0; i < J.size(); i++) { idx[J[i].name] = (int)i; S_[i] = src.count(J[i].name) ? src[J[i].name] : nullptr; if (S_[i]) srcRest[i] = matQuat(nodeWorld(S_[i])); tgtRest[i] = matQuat(J[i].world); }
    for (size_t i = 0; i < J.size(); i++) { if (!S_[i]) continue; int ch = -1; for (size_t k = i + 1; k < J.size(); k++) if (J[k].parent == (int)i && S_[k]) { if (ch < 0 || J[k].name.find("Spine") != string::npos || J[k].name.find("Middle1") != string::npos || J[k].name == "Neck") ch = (int)k; }
        if (ch < 0 || J[i].name == "Hips" || J[i].name.find("Foot") != string::npos) continue; vec3 a = J[ch].world.pos() - J[i].world.pos(), b = nodeWorld(S_[ch]).pos() - nodeWorld(S_[i]).pos(); if (length(a) > 1e-5f && length(b) > 1e-5f) align[i] = fromTo(a, b); }
    int hips = idx["Hips"]; float hs = J[hips].world.pos().y / nodeWorld(S_[hips]).pos().y; vec3 hSrc = nodeWorld(S_[hips]).pos();
    vector<cgltf_node> saved(d->nodes, d->nodes + d->nodes_count);
    for (size_t a = 0; a < d->animations_count; a++) {
        auto& an = d->animations[a]; Clip c; c.name = S(an.name); if (!only.empty() && !only.count(c.name)) { printf("  clip %-12s skipped (--clips filter)\n", c.name.c_str()); continue; } float dur = 0; for (size_t i = 0; i < an.samplers_count; i++) { float t; cgltf_accessor_read_float(an.samplers[i].input, an.samplers[i].input->count - 1, &t, 1); dur = std::max(dur, t); }
        c.dur = dur; int fr = std::max(2, (int)std::ceil(dur * 30) + 1);
        for (int f = 0; f < fr; f++) { float t = dur * f / (fr - 1);
            for (size_t i = 0; i < an.channels_count; i++) { auto& ch = an.channels[i]; if (!ch.target_node) continue; auto n = ch.target_node; if (ch.target_path == cgltf_animation_path_type_rotation) { sampleChannel(ch.sampler, t, n->rotation, 4); n->has_rotation = 1; } else if (ch.target_path == cgltf_animation_path_type_translation) { sampleChannel(ch.sampler, t, n->translation, 3); n->has_translation = 1; } }
            vector<quat> W(J.size()), L(J.size()); for (size_t i = 0; i < J.size(); i++) { quat pw = J[i].parent >= 0 ? W[J[i].parent] : quat(); if (S_[i]) W[i] = normalize(matQuat(nodeWorld(S_[i])) * conj(srcRest[i]) * align[i] * tgtRest[i]); else W[i] = pw * conj(J[i].parent >= 0 ? tgtRest[J[i].parent] : quat()) * tgtRest[i]; L[i] = normalize(conj(pw) * W[i]); }
            vec3 h = nodeWorld(S_[hips]).pos() - hSrc; c.root.push_back(h * hs); c.q.push_back(L); }
        memcpy(d->nodes, saved.data(), saved.size() * sizeof(cgltf_node)); printf("  clip %-12s %.2fs %d frames\n", c.name.c_str(), dur, fr); out.push_back(c);
    } cgltf_free(d); return out;
}
static vector<uint32_t> simplify(const Group& g, const vector<uint32_t>& idx, size_t tris, float err) {
    if (idx.size() / 3 <= tris) return idx; vector<uint32_t> o(idx.size());
    if (g.strands) { // hair cards / brow strands: drop whole connected components, decimating them would tear them
        vector<uint32_t> par(g.v.size()); for (size_t i = 0; i < par.size(); i++) par[i] = (uint32_t)i; auto find = [&](uint32_t a) { while (par[a] != a) a = par[a] = par[par[a]]; return a; };
        for (size_t i = 0; i < idx.size(); i += 3) { uint32_t a = find(idx[i]); par[find(idx[i + 1])] = a; par[find(idx[i + 2])] = a; }
        float keep = float(tris) / (idx.size() / 3); o.clear(); for (size_t i = 0; i < idx.size(); i += 3) { uint32_t r = find(idx[i]); if ((r * 2654435761u >> 8) % 10000 < keep * 10000) o.insert(o.end(), {idx[i], idx[i + 1], idx[i + 2]}); } return o;
    }
    vector<float> at; at.reserve(g.v.size() * 5); for (auto& v : g.v) at.insert(at.end(), {v.n.x, v.n.y, v.n.z, v.uv.x, v.uv.y}); float uvw = g.garment ? 0.0f : .4f; float w[5] = {.5f, .5f, .5f, uvw, uvw};
    size_t n = meshopt_simplifyWithAttributes(o.data(), idx.data(), idx.size(), &g.v[0].p.x, g.v.size(), sizeof(V), at.data(), 20, w, 5, nullptr, tris * 3, err, 0, nullptr); o.resize(n); return o;
}
static int8_t sn(float f) { return (int8_t)std::lround(std::clamp(f, -1.f, 1.f) * 127); } static uint8_t un(float f) { return (uint8_t)std::lround(clamp01(f) * 255); }

static int cookModel(int argc, char** argv) {
    string in = argv[2], outp = argv[3], anim; size_t budget = 20000; int texmax = 1024; float scale = 1; std::set<string> skip, clipOnly; string onlyNode;
    for (int i = 4; i < argc; i++) { string a = argv[i]; if (a == "--tris") budget = atoi(argv[++i]); else if (a == "--texmax") texmax = atoi(argv[++i]); else if (a == "--anim") anim = argv[++i]; else if (a == "--scale") scale = atof(argv[++i]); else if (a == "--skip") skip.insert(argv[++i]); else if (a == "--node") onlyNode = argv[++i]; else if (a == "--clips") { string v = argv[++i]; size_t p = 0; while (p <= v.size()) { size_t q = v.find(',', p); if (q == string::npos) q = v.size(); if (q > p) clipOnly.insert(v.substr(p, q - p)); if (q >= v.size()) break; p = q + 1; } } }
    printf("%s\n", in.c_str()); cgltf_data* d = load(in.c_str()); fs::path out = outp; string stem = out.stem().string(); fs::path texdir = out.parent_path() / "tex";
    vector<Joint> J; std::map<const cgltf_node*, int> jmap; bool skinned = d->skins_count > 0;
    if (skinned) { std::set<const cgltf_node*> js; for (size_t i = 0; i < d->skins[0].joints_count; i++) js.insert(d->skins[0].joints[i]); auto rec = [&](auto& self, const cgltf_node* n, int parent) -> void { int me = parent; if (js.count(n)) { me = (int)J.size(); jmap[n] = me; J.push_back({cleanJoint(n->name), parent, n, nodeWorld(n)}); } for (size_t i = 0; i < n->children_count; i++) self(self, n->children[i], me); }; for (size_t i = 0; i < d->nodes_count; i++) if (!d->nodes[i].parent) rec(rec, &d->nodes[i], -1); if (scale != 1) for (auto& j : J) for (int k = 12; k < 15; k++) j.world.m[k] *= scale; }
    // textures, de-duplicated by content
    std::map<string, string> texDone; size_t texBytes = 0;
    auto bytes = [&](const cgltf_image* im) -> vector<uint8_t> { if (im->buffer_view) { auto p = (const uint8_t*)im->buffer_view->buffer->data + im->buffer_view->offset; return {p, p + im->buffer_view->size}; } string u = S(im->uri); cgltf_decode_uri(u.data()); fs::path p = fs::path(in).parent_path() / u.c_str(); FILE* f = fopen(p.string().c_str(), "rb"); if (!f) { printf("missing %s\n", p.c_str()); return {}; } vector<uint8_t> b(fs::file_size(p)); fread(b.data(), 1, b.size(), f); fclose(f); return b; };
    auto tex = [&](const cgltf_texture_view& tv, const char* kind, int cap, bool keepAO) -> string {
        if (!tv.texture || !tv.texture->image) return ""; auto b = bytes(tv.texture->image); if (b.empty()) return ""; char key[64]; snprintf(key, 64, "%s_%s_%08x", stem.c_str(), kind, (uint32_t)fnv(b.data(), b.size())); if (texDone.count(key)) return texDone[key];
        Img im = decode(b.data(), b.size()); if (!im.w) return ""; string k = kind; bool srgb = k == "col", nrm = k == "nrm"; if (k == "orm" && !keepAO) for (size_t i = 0; i < im.px.size(); i += 4) im.px[i] = 255; if (k == "col") { bool flat = im.w <= 128; (void)flat; }
        string file = string(key) + ".btex"; writeTex(texdir / file, im, srgb, nrm, cap); texBytes += fs::file_size(texdir / file); printf("  tex %-34s %dx%d\n", file.c_str(), im.w, im.h); return texDone[key] = "tex/" + file; };
    std::map<string, Group> groups; vector<string> order;
    for (size_t ni = 0; ni < d->nodes_count; ni++) { auto& n = d->nodes[ni]; if (!n.mesh || skip.count(S(n.name))) continue; if (!onlyNode.empty() && S(n.name).find(onlyNode) == string::npos) continue; mat4 W = nodeWorld(&n);
        int rigid = -1; if (skinned && !n.skin) for (auto p = n.parent; p; p = p->parent) if (jmap.count(p)) { rigid = jmap[p]; break; }
        vector<mat4> pal; if (n.skin) { pal.resize(n.skin->joints_count); for (size_t k = 0; k < pal.size(); k++) { mat4 ib; if (n.skin->inverse_bind_matrices) cgltf_accessor_read_float(n.skin->inverse_bind_matrices, k, ib.m, 16); pal[k] = nodeWorld(n.skin->joints[k]) * ib; } }
        for (size_t pi = 0; pi < n.mesh->primitives_count; pi++) { auto& pr = n.mesh->primitives[pi]; auto* m = pr.material; if (pr.type != cgltf_primitive_type_triangles) continue; static cgltf_material defMat = {}; static bool defReady = false; if (!defReady) { defReady = true; static char defMatName[] = "Default"; defMat.name = defMatName; for (int q = 0; q < 4; q++) defMat.pbr_metallic_roughness.base_color_factor[q] = 1.f; defMat.pbr_metallic_roughness.roughness_factor = 1.f; } if (!m) m = &defMat; auto& pbr = m->pbr_metallic_roughness; string mn = S(m->name), nn = S(n.name);
            Group tmp; auto& M = tmp.mat; bool skin = mn.find("Character surface") != string::npos, hair = mn.find("Fitted cards") != string::npos, brow = mn.find("Eyebrow") != string::npos, lash = mn.find("Eyelash") != string::npos, eye = mn.find("Cornea") != string::npos, lens = mn.find("lens") != string::npos;
            bool garment = skinned && n.skin && !skin && !eye && !hair && !brow && !lash && !lens && mn.find("eyelets") == string::npos && mn.find("snaps") == string::npos; /* worn cloth on a skinned body: sheen/weave shading */
            M.shading = skin ? SH_SKIN : hair || brow || lash ? SH_HAIR : eye ? SH_EYE : lens ? SH_GLASS : garment ? SH_FABRIC : SH_STANDARD; if (m->alpha_mode == cgltf_alpha_mode_blend) M.flags |= hair || brow || lash ? MF_CUTOUT : MF_BLEND; if (m->alpha_mode == cgltf_alpha_mode_mask) M.flags |= MF_CUTOUT; if (m->double_sided) M.flags |= MF_DOUBLE;
            int cap = skin ? texmax * 2 : texmax; string a = tex(pbr.base_color_texture, "col", eye ? 512 : cap, false), nr = tex(m->normal_texture, "nrm", cap, false), mr = tex(pbr.metallic_roughness_texture, "orm", cap, m->occlusion_texture.texture && m->occlusion_texture.texture->image == pbr.metallic_roughness_texture.texture->image);
            snprintf(M.name, 48, "%s", skinned ? (nn + "/" + mn).substr(0, 47).c_str() : mn.c_str()); snprintf(M.albedo, 64, "%s", a.c_str()); snprintf(M.normal, 64, "%s", nr.c_str()); snprintf(M.orm, 64, "%s", mr.c_str()); for (float& f : M.base) f = 1; M.mr[0] = M.mr[1] = 1;
            char kb[64]; snprintf(kb, 64, "|%u|%u", M.shading, M.flags); string key = a + "|" + nr + "|" + mr + kb + (brow ? "b" : lash ? "l" : hair ? "h" : ""); if (!groups.count(key)) { groups[key] = tmp; order.push_back(key); } auto& g = groups[key]; g.strands |= hair || brow; g.body |= skin; g.garment |= garment;
            const cgltf_accessor *P = 0, *N = 0, *T = 0, *U = 0, *C = 0, *JA = 0, *WA = 0; for (size_t k = 0; k < pr.attributes_count; k++) { auto& at = pr.attributes[k]; if (at.type == cgltf_attribute_type_position) P = at.data; if (at.type == cgltf_attribute_type_normal) N = at.data; if (at.type == cgltf_attribute_type_tangent) T = at.data; if (at.type == cgltf_attribute_type_texcoord && at.index == 0) U = at.data; if (at.type == cgltf_attribute_type_color && at.index == 0) C = at.data; if (at.type == cgltf_attribute_type_joints && at.index == 0) JA = at.data; if (at.type == cgltf_attribute_type_weights && at.index == 0) WA = at.data; }
            vector<const cgltf_accessor*> bl; for (size_t k = 0; k < pr.targets_count; k++) { const char* tn = k < n.mesh->target_names_count ? n.mesh->target_names[k] : ""; if (S(tn).rfind("eyeBlink", 0) == 0) for (size_t q = 0; q < pr.targets[k].attributes_count; q++) if (pr.targets[k].attributes[q].type == cgltf_attribute_type_position) bl.push_back(pr.targets[k].attributes[q].data); }
            struct MTgt { std::string name; const cgltf_accessor* acc; }; vector<MTgt> mts;
            for (size_t k = 0; k < pr.targets_count; k++) { const char* tn = k < n.mesh->target_names_count ? n.mesh->target_names[k] : ""; std::string mn2 = tn[0] ? tn : ("morph" + std::to_string(k)); bool dup = false; for (auto& x : mts) dup = dup || x.name == mn2; if (dup) continue; for (size_t q = 0; q < pr.targets[k].attributes_count; q++) if (pr.targets[k].attributes[q].type == cgltf_attribute_type_position) mts.push_back({mn2, pr.targets[k].attributes[q].data}); }
            float us = 1, vs = 1, uo = 0, vo = 0; auto& tv = pbr.base_color_texture.texture ? pbr.base_color_texture : m->normal_texture; if (tv.has_transform) { us = tv.transform.scale[0]; vs = tv.transform.scale[1]; uo = tv.transform.offset[0]; vo = tv.transform.offset[1]; }
            uint32_t base = (uint32_t)g.v.size(); vector<int> remap(P->count, -1);
            size_t ic = pr.indices ? pr.indices->count : P->count; for (size_t k = 0; k < ic; k++) { size_t vi = pr.indices ? cgltf_accessor_read_index(pr.indices, k) : k; if (remap[vi] < 0) { V v; float f[4] = {}; cgltf_accessor_read_float(P, vi, &v.p.x, 3); if (N) cgltf_accessor_read_float(N, vi, &v.n.x, 3); if (T) cgltf_accessor_read_float(T, vi, &v.t.x, 4); if (U) cgltf_accessor_read_float(U, vi, &v.uv.x, 2); v.uv = {v.uv.x * us + uo, v.uv.y * vs + vo};
                    for (float& q : f) q = 1; if (C) cgltf_accessor_read_float(C, vi, f, C->type == cgltf_type_vec3 ? 3 : 4); v.c = {f[0] * pbr.base_color_factor[0], f[1] * pbr.base_color_factor[1], f[2] * pbr.base_color_factor[2], f[3] * pbr.base_color_factor[3]}; v.rough = pbr.roughness_factor; v.metal = pbr.metallic_factor;
                    for (auto b : bl) { vec3 dv; cgltf_accessor_read_float(b, vi, &dv.x, 3); v.blink += dv; }
                    mat4 X = W; if (n.skin) { cgltf_uint ju[4] = {}; float w[4] = {}; cgltf_accessor_read_uint(JA, vi, ju, 4); cgltf_accessor_read_float(WA, vi, w, 4); float s = w[0] + w[1] + w[2] + w[3]; if (s < 1e-6f) { w[0] = s = 1; } std::memset(X.m, 0, 64); for (int q = 0; q < 4; q++) { v.w[q] = w[q] / s; v.j[q] = (uint8_t)jmap[n.skin->joints[ju[q]]]; for (int e = 0; e < 16; e++) X.m[e] += pal[ju[q]].m[e] * v.w[q]; } } else if (rigid >= 0) v.j[0] = (uint8_t)rigid;
                    v.p = xfPoint(X, v.p) * scale; v.n = normalize(xfDir(X, v.n)); vec3 tt = xfDir(X, v.t.xyz()); if (length(tt) > 1e-6f) tt = normalize(tt); v.t = vec4(tt, v.t.w); remap[vi] = (int)g.v.size(); g.v.push_back(v); for (auto& mt : mts) { vec3 dv{}; cgltf_accessor_read_float(mt.acc, vi, &dv.x, 3); dv = xfDir(X, dv) * scale; auto& mv = g.morphs[mt.name]; if (mv.size() < g.v.size()) mv.resize(g.v.size(), vec3{}); mv[remap[vi]] = dv; } } g.i.push_back(remap[vi]); }
            if (!U) g.flat = true; if (!T && !nr.empty()) { vector<vec3> ta(g.v.size() - base), tb(g.v.size() - base); for (size_t k = g.i.size() - ic; k < g.i.size(); k += 3) { V *A = &g.v[g.i[k]], *B = &g.v[g.i[k + 1]], *Cc = &g.v[g.i[k + 2]]; vec3 e1 = B->p - A->p, e2 = Cc->p - A->p; float x1 = B->uv.x - A->uv.x, x2 = Cc->uv.x - A->uv.x, y1 = B->uv.y - A->uv.y, y2 = Cc->uv.y - A->uv.y, r = x1 * y2 - x2 * y1; if (std::fabs(r) < 1e-14f) continue; r = 1 / r; vec3 t = (e1 * y2 - e2 * y1) * r, bt = (e2 * x1 - e1 * x2) * r; for (int q = 0; q < 3; q++) { ta[g.i[k + q] - base] += t; tb[g.i[k + q] - base] += bt; } } for (size_t k = 0; k < ta.size(); k++) { V& v = g.v[base + k]; vec3 t = ta[k] - v.n * dot(v.n, ta[k]); if (length(t) < 1e-9f) t = cross(v.n, std::fabs(v.n.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0)); t = normalize(t); v.t = vec4(t, dot(cross(v.n, t), tb[k]) < 0 ? 1.f : -1.f); /* glTF V runs down */ } }
        } }
    // remove body surface that is covered by clothing (invisible, and would poke through when decimated)
    if (skinned) { std::unordered_map<uint64_t, vector<vec3>> grid; const float C = .012f; auto key = [&](int x, int y, int z) { return (uint64_t(x + 100000) << 42) ^ (uint64_t(y + 100000) << 21) ^ uint64_t(z + 100000); }; for (auto& [k, g] : groups) if (g.garment && !(g.mat.flags & MF_BLEND)) for (auto& v : g.v) grid[key((int)std::floor(v.p.x / C), (int)std::floor(v.p.y / C), (int)std::floor(v.p.z / C))].push_back(v.p);
        for (auto& [k, g] : groups) if (g.body) { vector<uint8_t> cov(g.v.size()); for (size_t i = 0; i < g.v.size(); i++) { vec3 p = g.v[i].p; int x = (int)std::floor(p.x / C), y = (int)std::floor(p.y / C), z = (int)std::floor(p.z / C); for (int a = -1; a < 2 && !cov[i]; a++) for (int b = -1; b < 2 && !cov[i]; b++) for (int c = -1; c < 2 && !cov[i]; c++) { auto it = grid.find(key(x + a, y + b, z + c)); if (it != grid.end()) for (auto& q : it->second) { vec3 e = q - p; float l = length(e); if (l < C && dot(e, g.v[i].n) > l * .35f) { cov[i] = 1; break; } } } }
            // erode by welding on position so borders stay underneath the hem
            std::map<std::tuple<int, int, int>, uint32_t> weld; vector<uint32_t> w(g.v.size()); for (size_t i = 0; i < g.v.size(); i++) { auto t = std::make_tuple((int)std::lround(g.v[i].p.x * 2e4f), (int)std::lround(g.v[i].p.y * 2e4f), (int)std::lround(g.v[i].p.z * 2e4f)); w[i] = weld.emplace(t, (uint32_t)i).first->second; }
            for (int it = 0; it < 5; it++) { auto c2 = cov; for (size_t i = 0; i < g.i.size(); i += 3) if (!cov[w[g.i[i]]] || !cov[w[g.i[i + 1]]] || !cov[w[g.i[i + 2]]]) for (int q = 0; q < 3; q++) c2[w[g.i[i + q]]] = 0; cov = c2; }
            vector<uint32_t> ni; for (size_t i = 0; i < g.i.size(); i += 3) if (!(cov[w[g.i[i]]] && cov[w[g.i[i + 1]]] && cov[w[g.i[i + 2]]])) ni.insert(ni.end(), {g.i[i], g.i[i + 1], g.i[i + 2]}); printf("  body under clothing removed: %zu -> %zu tris\n", g.i.size() / 3, ni.size() / 3); g.i = ni; } }
    size_t srcTris = 0; for (auto& [k, g] : groups) srcTris += g.i.size() / 3;
    vector<Vertex> VB; vector<uint32_t> IB; vector<BmdlSub> SB; vector<BmdlMat> MB; vec3 mn(1e9f), mx(-1e9f); size_t lt[3] = {};
    std::map<std::string, int> morphIdx; std::vector<std::string> morphNames; std::vector<std::pair<uint32_t, std::vector<uint32_t>>> morphMap;
    for (auto& k : order) for (auto& kv : groups[k].morphs) if (!morphIdx.count(kv.first)) { morphIdx[kv.first] = (int)morphNames.size(); morphNames.push_back(kv.first); }
    for (auto& k : order) { auto& g = groups[k]; size_t t = g.i.size() / 3; if (!t) continue; bool brow = strstr(g.mat.name, "Eyebrow"); double share = double(t) / srcTris; if (g.strands) share *= brow ? .35 : 1.6; if (g.body) share *= 1.5; size_t want = std::max<size_t>((size_t)(budget * share), std::min<size_t>(t, 300)); if (g.strands && !brow) want = std::max<size_t>(want, std::min<size_t>(t, 16000));
        BmdlSub s{(uint32_t)MB.size()}; vector<uint32_t> L[3]; L[0] = simplify(g, g.i, want, g.garment ? .03f : .01f); L[1] = simplify(g, L[0], L[0].size() / 3 * 45 / 100, .05f); L[2] = simplify(g, L[1], L[1].size() / 3 * 40 / 100, .15f); if (brow) L[2].clear();
        vector<uint32_t> rm(g.v.size(), ~0u); vector<uint32_t> all; for (auto& l : L) { if (l.size()) meshopt_optimizeVertexCache(l.data(), l.data(), l.size(), g.v.size()); all.insert(all.end(), l.begin(), l.end()); } size_t uq = meshopt_optimizeVertexFetchRemap(rm.data(), all.data(), all.size(), g.v.size()); uint32_t base = (uint32_t)VB.size(); VB.resize(base + uq); morphMap.push_back({base, rm});
        for (size_t i = 0; i < g.v.size(); i++) if (rm[i] != ~0u) { auto& v = g.v[i]; if (length(v.t.xyz()) < .1f) { vec3 t = normalize(cross(std::fabs(v.n.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0), v.n)); v.t = vec4(t, 1); } if (g.flat) v.uv = {v.p.x + v.p.z, v.p.y}; /* no texture coordinates: never all the same, or picking a mip level divides 0 by 0 */ auto& o = VB[base + rm[i]]; o = {}; memcpy(o.p, &v.p, 12); for (int q = 0; q < 3; q++) { o.n[q] = sn(v.n[q]); o.t[q] = sn((&v.t.x)[q]); o.c[q] = un(std::sqrt((&v.c.x)[q])); o.blink[q] = sn(v.blink[q] / BLINK_SCALE); } o.t[3] = v.t.w < 0 ? -127 : 127; o.uv[0] = v.uv.x; o.uv[1] = v.uv.y; o.c[3] = un(v.c.w); o.mr[0] = un(v.rough); o.mr[1] = un(v.metal); o.mr[2] = 255; int sum = 0; for (int q = 0; q < 4; q++) { o.j[q] = v.j[q]; o.w[q] = un(v.w[q]); sum += o.w[q]; } int big = 0; for (int q = 1; q < 4; q++) if (o.w[q] > o.w[big]) big = q; o.w[big] = (uint8_t)(o.w[big] + 255 - sum); mn = vmin(mn, v.p); mx = vmax(mx, v.p); }
        for (int l = 0; l < 3; l++) { s.first[l] = (uint32_t)IB.size(); s.count[l] = (uint32_t)L[l].size(); lt[l] += L[l].size() / 3; for (auto i : L[l]) IB.push_back(base + rm[i]); } printf("  sub %-40s %7zu -> %6zu / %6zu / %6zu tris\n", g.mat.name, t, L[0].size() / 3, L[1].size() / 3, L[2].size() / 3); SB.push_back(s); MB.push_back(g.mat); }
    vector<Clip> clips; if (!anim.empty() && skinned) clips = retarget(anim.c_str(), J, clipOnly);
    std::vector<vec3> morphFlat(morphNames.size() * VB.size(), vec3{});
    { size_t gi2 = 0; for (auto& k : order) { auto& g = groups[k]; size_t t = g.i.size() / 3; if (!t) continue; auto& mm = morphMap[gi2++]; for (auto& kv : g.morphs) { vec3* dst = &morphFlat[(size_t)morphIdx[kv.first] * VB.size() + mm.first]; for (size_t i = 0; i < g.v.size() && i < kv.second.size(); i++) if (mm.second[i] != ~0u) dst[mm.second[i]] = kv.second[i]; } } }
    if (!out.parent_path().empty()) fs::create_directories(out.parent_path()); FILE* f = fopen(out.string().c_str(), "wb"); BmdlHeader h{{'B', 'M', 'D', 'L'}, (uint32_t)(morphNames.empty() ? 1 : 2), (uint32_t)VB.size(), (uint32_t)IB.size(), (uint32_t)SB.size(), (uint32_t)MB.size(), (uint32_t)J.size(), (uint32_t)clips.size(), {mn.x, mn.y, mn.z}, {mx.x, mx.y, mx.z}};
    fwrite(&h, sizeof h, 1, f); fwrite(VB.data(), sizeof(Vertex), VB.size(), f); fwrite(IB.data(), 4, IB.size(), f); fwrite(SB.data(), sizeof(BmdlSub), SB.size(), f); fwrite(MB.data(), sizeof(BmdlMat), MB.size(), f);
    for (auto& j : J) { BmdlJoint o{}; snprintf(o.name, 40, "%s", j.name.c_str()); o.parent = j.parent; mat4 l = j.parent >= 0 ? inverse(J[j.parent].world) * j.world : j.world; vec3 t = l.pos(); quat q = matQuat(l); memcpy(o.t, &t, 12); memcpy(o.q, &q, 16); mat4 ib = inverse(j.world); memcpy(o.ibm, ib.m, 64); fwrite(&o, sizeof o, 1, f); }
    for (auto& c : clips) { BmdlClip o{}; snprintf(o.name, 32, "%s", c.name.c_str()); o.duration = c.dur; o.frames = (uint32_t)c.q.size(); fwrite(&o, sizeof o, 1, f); for (size_t k = 0; k < c.q.size(); k++) { fwrite(&c.root[k], 12, 1, f); for (auto& q : c.q[k]) { int16_t s[4] = {(int16_t)(q.x * 32767), (int16_t)(q.y * 32767), (int16_t)(q.z * 32767), (int16_t)(q.w * 32767)}; fwrite(s, 8, 1, f); } } }
    if (!morphNames.empty()) { uint32_t nm_ = (uint32_t)morphNames.size(); fwrite(&nm_, 4, 1, f); for (size_t mi = 0; mi < morphNames.size(); mi++) { char nb[32] = {}; snprintf(nb, 32, "%s", morphNames[mi].c_str()); fwrite(nb, 1, 32, f); fwrite(&morphFlat[mi * VB.size()], sizeof(vec3), VB.size(), f); } }
    fclose(f); printf("  => %s: %zu verts, tris %zu -> LOD %zu/%zu/%zu, %zu draws, %.1f MB + %.1f MB textures (source %.1f MB)\n", outp.c_str(), VB.size(), srcTris, lt[0], lt[1], lt[2], SB.size(), fs::file_size(out) / 1e6, texBytes / 1e6, fs::file_size(in) / 1e6); cgltf_free(d); return 0;
}
// ---------------------------------------------------------------- FBX/USD (ASCII, geometry only)
// ASCII FBX and USDA meshes -> .bmdl. No skinning/animation/material textures:
// one Group per (geometry, material), vertex colors carry the diffuse color.
// Binary FBX and USDC are rejected with guidance (re-export as ASCII or glTF).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <tuple>
using std::map; using std::set;
static double toD(const string& s) { char* e = nullptr; double d = strtod(s.c_str(), &e); return e == s.c_str() ? 0 : d; }
static long long toLL(const string& s) { return strtoll(s.c_str(), nullptr, 10); }
static string cleanName(string s) { string o; for (char ch : s) { if ((unsigned char)ch < 32) break; o += ch; } return o.empty() ? s : o; }
struct FbxJointW { string name; int parent; mat4 world; const ufbx_node* node = nullptr; }; // Batch FI: binary FBX joints
static int writeSimpleBmdl(const string& in, const string& outp, vector<Group> groups, size_t budget, const vector<FbxJointW>& fbxJoints = {}, const vector<Clip>& fbxClips = {}, float scale = 1.f) { /* Batch FK: scale must reach joints too */
    vector<Vertex> VB; vector<uint32_t> IB; vector<BmdlSub> SB; vector<BmdlMat> MB; vec3 mn(1e9f), mx(-1e9f); size_t lt[3] = {};
    size_t srcTris = 0; for (auto& g : groups) srcTris += g.i.size() / 3;
    if (!srcTris) { printf("no triangles found in %s\n", in.c_str()); return 1; }
    for (auto& g : groups) {
        size_t t = g.i.size() / 3; if (!t) continue;
        size_t want = std::max<size_t>((size_t)((double)budget * (double)t / (double)srcTris), std::min<size_t>(t, 300));
        BmdlSub sb{(uint32_t)MB.size()}; vector<uint32_t> L[3];
        L[0] = simplify(g, g.i, want, .02f); L[1] = simplify(g, L[0], L[0].size() / 3 * 45 / 100, .06f); L[2] = simplify(g, L[1], L[1].size() / 3 * 40 / 100, .18f);
        vector<uint32_t> rm(g.v.size(), ~0u); vector<uint32_t> all;
        for (auto& l : L) { if (l.size()) meshopt_optimizeVertexCache(l.data(), l.data(), l.size(), g.v.size()); all.insert(all.end(), l.begin(), l.end()); }
        size_t uq = meshopt_optimizeVertexFetchRemap(rm.data(), all.data(), all.size(), g.v.size()); uint32_t base = (uint32_t)VB.size(); VB.resize(base + uq);
        for (size_t i = 0; i < g.v.size(); i++) if (rm[i] != ~0u) { auto& v = g.v[i]; if (length(v.t.xyz()) < .1f) { vec3 tt = normalize(cross(std::fabs(v.n.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0), v.n)); v.t = vec4(tt, 1); } if (g.flat) v.uv = {v.p.x + v.p.z, v.p.y}; auto& o = VB[base + rm[i]]; o = {}; memcpy(o.p, &v.p, 12); for (int q = 0; q < 3; q++) { o.n[q] = sn(v.n[q]); o.t[q] = sn((&v.t.x)[q]); o.c[q] = un(std::sqrt((&v.c.x)[q])); o.blink[q] = sn(v.blink[q] / BLINK_SCALE); } o.t[3] = 127; o.uv[0] = v.uv.x; o.uv[1] = v.uv.y; o.c[3] = un(v.c.w); o.mr[0] = un(v.rough); o.mr[1] = un(v.metal); o.mr[2] = 255; int sum = 0; for (int q = 0; q < 4; q++) { o.j[q] = v.j[q]; o.w[q] = un(v.w[q]); sum += o.w[q]; } int big = 0; for (int q = 1; q < 4; q++) if (o.w[q] > o.w[big]) big = q; o.w[big] = (uint8_t)(o.w[big] + 255 - sum); mn = vmin(mn, v.p); mx = vmax(mx, v.p); }
        for (int l = 0; l < 3; l++) { sb.first[l] = (uint32_t)IB.size(); sb.count[l] = (uint32_t)L[l].size(); lt[l] += L[l].size() / 3; for (auto ix : L[l]) IB.push_back(base + rm[ix]); }
        printf("  sub %-40s %7zu -> %6zu / %6zu / %6zu tris\n", g.mat.name, t, L[0].size() / 3, L[1].size() / 3, L[2].size() / 3);
        SB.push_back(sb); MB.push_back(g.mat);
    }
    if (!fs::path(outp).parent_path().empty()) fs::create_directories(fs::path(outp).parent_path()); /* Batch FK: bare filename crashed with invalid_argument */
    FILE* f = fopen(outp.c_str(), "wb"); if (!f) { printf("cannot write %s\n", outp.c_str()); return 1; }
    BmdlHeader h{{'B', 'M', 'D', 'L'}, 1, (uint32_t)VB.size(), (uint32_t)IB.size(), (uint32_t)SB.size(), (uint32_t)MB.size(), (uint32_t)fbxJoints.size(), (uint32_t)fbxClips.size(), {mn.x, mn.y, mn.z}, {mx.x, mx.y, mx.z}};
    fwrite(&h, sizeof h, 1, f); fwrite(VB.data(), sizeof(Vertex), VB.size(), f); fwrite(IB.data(), 4, IB.size(), f); fwrite(SB.data(), sizeof(BmdlSub), SB.size(), f); fwrite(MB.data(), sizeof(BmdlMat), MB.size(), f);
    for (auto& j : fbxJoints) { BmdlJoint o{}; snprintf(o.name, 40, "%s", j.name.c_str()); o.parent = j.parent; mat4 l = j.parent >= 0 ? inverse(fbxJoints[j.parent].world) * j.world : j.world; vec3 jt = l.pos() * scale; quat jq = matQuat(l); memcpy(o.t, &jt, 12); memcpy(o.q, &jq, 16); mat4 w = j.world; w.m[12] *= scale; w.m[13] *= scale; w.m[14] *= scale; mat4 ib = inverse(w); memcpy(o.ibm, ib.m, 64); /* Batch FK: bind translations/IBM scaled like vertices (uniform D*M*D^-1) */ fwrite(&o, sizeof o, 1, f); }
    for (auto& c : fbxClips) { BmdlClip o{}; snprintf(o.name, 32, "%s", c.name.c_str()); o.duration = c.dur; o.frames = (uint32_t)c.q.size(); fwrite(&o, sizeof o, 1, f); for (size_t k = 0; k < c.q.size(); k++) { fwrite(&c.root[k], 12, 1, f); for (auto& q : c.q[k]) { int16_t sv[4] = {(int16_t)(q.x * 32767), (int16_t)(q.y * 32767), (int16_t)(q.z * 32767), (int16_t)(q.w * 32767)}; fwrite(sv, 8, 1, f); } } }
    fclose(f);
    printf("  => %s: %zu verts, tris %zu -> LOD %zu/%zu/%zu, %zu draws, %.1f MB (source %.1f MB)\n", outp.c_str(), VB.size(), srcTris, lt[0], lt[1], lt[2], SB.size(), fs::file_size(outp) / 1e6, fs::file_size(in) / 1e6);
    return 0;
}
// ---- ASCII FBX ------------------------------------------------------------
struct FTok { string s; int line = 1; bool quoted = false; };
static vector<FTok> fbxTokens(const string& text) {
    vector<FTok> out; int line = 1; size_t i = 0, n = text.size();
    while (i < n) {
        char ch = text[i];
        if (ch == '\n') { line++; i++; continue; }
        if (ch == ';') { while (i < n && text[i] != '\n') i++; continue; }
        if (isspace((unsigned char)ch)) { i++; continue; }
        if (ch == '"') { string s; int ln = line; i++; while (i < n && text[i] != '"') { if (text[i] == '\n') line++; s += text[i++]; } if (i < n) i++; out.push_back({s, ln, true}); continue; }
        if (ch == ',' || ch == ':' || ch == '{' || ch == '}' || ch == '*') { out.push_back({string(1, ch), line, false}); i++; continue; }
        string s; while (i < n) { char c2 = text[i]; if (isspace((unsigned char)c2) || c2 == ',' || c2 == ':' || c2 == '{' || c2 == '}' || c2 == '*' || c2 == '"') break; s += c2; i++; }
        out.push_back({s, line, false});
    }
    return out;
}
struct FNode {
    string name; vector<string> props; vector<double> arr; vector<FNode> kids;
    const FNode* find(const string& n) const { for (auto& k : kids) if (k.name == n) return &k; return nullptr; }
};
struct FParser {
    const vector<FTok>& t; size_t i = 0;
    FNode node() {
        FNode nd; if (i >= t.size()) return nd;
        nd.name = t[i].s; int line = t[i].line; i++;
        if (i < t.size() && t[i].s == ":" && !t[i].quoted) i++;
        while (i < t.size()) {
            const FTok& tk = t[i];
            if (!tk.quoted && (tk.s == "{" || tk.s == "}")) break;
            if (tk.line != line) break;
            if (nd.name == "a") { if (tk.s != "*") { char* e = nullptr; double d = strtod(tk.s.c_str(), &e); if (e && e != tk.s.c_str()) nd.arr.push_back(d); } }
            else if (tk.s != ",") nd.props.push_back(tk.s);
            i++;
        }
        if (i < t.size() && t[i].s == "{" && !t[i].quoted) {
            i++;
            while (i < t.size() && t[i].s != "}") nd.kids.push_back(node());
            if (i < t.size()) i++;
        }
        return nd;
    }
};
struct FLayer { vector<double> data, index; string mapType = "ByPolygonVertex", refType = "Direct"; bool present = false; };
// FBX stores numeric arrays in a child "a:" node (Vertices { a: ... })
static const vector<double>& fArr(const FNode* n) {
    static const vector<double> empty;
    if (!n) return empty;
    if (!n->arr.empty()) return n->arr;
    if (auto* a = n->find("a")) return a->arr;
    return empty;
}
static FLayer fLayer(const FNode* geo, const string& elem, const string& dataName, const string& indexName) {
    FLayer L; auto* le = geo->find(elem); if (!le) return L; L.present = true;
    if (auto* d = le->find(dataName)) L.data = fArr(d);
    if (auto* ix = le->find(indexName)) L.index = fArr(ix);
    if (auto* m = le->find("MappingInformationType"); m && !m->props.empty()) L.mapType = m->props[0];
    if (auto* r = le->find("ReferenceInformationType"); r && !r->props.empty()) L.refType = r->props[0];
    return L;
}
static int fResolve(const FLayer& L, int corner, int vi, int face) {
    if (L.mapType == "ByVertex") return L.refType == "IndexToDirect" && vi >= 0 && vi < (int)L.index.size() ? (int)llround(L.index[vi]) : vi;
    if (L.mapType == "ByPolygon") return L.refType == "IndexToDirect" && face < (int)L.index.size() ? (int)llround(L.index[face]) : face;
    if (L.mapType == "AllSame") return 0;
    return L.refType == "IndexToDirect" && corner < (int)L.index.size() ? (int)llround(L.index[corner]) : corner;
}
static vector<Group> parseFbx(const string& text, float scale) {
    vector<Group> groups;
    vector<FTok> toks = fbxTokens(text);
    FParser p{toks};
    vector<FNode> roots;
    while (p.i < toks.size()) { if (toks[p.i].s == "}") { p.i++; continue; } roots.push_back(p.node()); }
    const FNode* objects = nullptr; const FNode* conns = nullptr;
    for (auto& r : roots) { if (r.name == "Objects") objects = &r; if (r.name == "Connections") conns = &r; }
    if (!objects) { printf("FBX: no Objects node found (%zu roots)\n", roots.size()); return groups; }
    printf("FBX: objects with %zu children\n", objects->kids.size());
    struct MatInfo { string name; vec3 rgb{.8f, .8f, .8f}; bool dbl = false; };
    map<long long, MatInfo> mats;
    set<long long> geomIds;
    for (auto& o : objects->kids) {
        if (o.name == "Geometry" && !o.props.empty()) geomIds.insert(toLL(o.props[0]));
        if (o.name == "Material" && o.props.size() >= 2) {
            MatInfo mi; mi.name = cleanName(o.props[1]);
            if (auto* pr = o.find("Properties70")) for (auto& pn : pr->kids) if (pn.name == "P" && pn.props.size() >= 4) {
                // values follow name/type/label strings: take the first run of numeric props
                auto isNum = [](const string& t) { char* e = nullptr; strtod(t.c_str(), &e); return e && e != t.c_str() && *e == 0; };
                int vi = -1;
                for (int i = 3; i < (int)pn.props.size(); i++) if (isNum(pn.props[i])) { vi = i; break; }
                if (vi < 0) continue;
                if (pn.props[0] == "DiffuseColor" || pn.props[0] == "Diffuse") { if (vi + 2 < (int)pn.props.size()) mi.rgb = {(float)toD(pn.props[vi]), (float)toD(pn.props[vi + 1]), (float)toD(pn.props[vi + 2])}; }
                if (pn.props[0] == "DoubleSided") mi.dbl = pn.props[vi] == "1";
            }
            mats[toLL(o.props[0])] = mi;
        }
    }
    map<long long, long long> geomMat;
    if (conns) {
        map<long long, long long> modelGeom, modelMat;
        for (auto& cn : conns->kids) if (cn.name == "C" && cn.props.size() >= 3 && cn.props[0] == "OO") {
            long long src = toLL(cn.props[1]), dst = toLL(cn.props[2]);
            if (geomIds.count(src)) modelGeom[dst] = src;
            if (mats.count(src)) modelMat[dst] = src;
        }
        for (auto& [model, mat] : modelMat) { auto it = modelGeom.find(model); if (it != modelGeom.end()) geomMat[it->second] = mat; }
    }
    for (auto& geo : objects->kids) {
        if (geo.name != "Geometry" || geo.props.size() < 3 || geo.props[2] != "Mesh") continue;
        long long gid = toLL(geo.props[0]);
        string gname = cleanName(geo.props[1]);
        auto* vnode = geo.find("Vertices");
        auto* pnode = geo.find("PolygonVertexIndex");
        if (!vnode || !pnode) continue;
        const vector<double>& verts = fArr(vnode);
        vector<vector<int>> polys;
        { vector<int> cur; for (double dv : fArr(pnode)) { long long raw = llround(dv); bool end = raw < 0; cur.push_back((int)(end ? -raw - 1 : raw)); if (end) { if (cur.size() >= 3) polys.push_back(cur); cur.clear(); } } }
        printf("FBX geometry '%s': verts=%zu polys=%zu\n", gname.c_str(), verts.size(), polys.size());
        if (polys.empty()) continue;
        FLayer normals = fLayer(&geo, "LayerElementNormal", "Normals", "NormalsIndex");
        FLayer uvs = fLayer(&geo, "LayerElementUV", "UV", "UVIndex");
        FLayer colors = fLayer(&geo, "LayerElementColor", "Colors", "ColorIndex");
        struct Corner { int vi, ni, ui, ci; };
        vector<Corner> corners; corners.reserve(1024);
        int face = 0, maxCi = -1;
        for (auto& poly : polys) for (int vi : poly) {
            int corner = (int)corners.size();
            Corner c{vi, -1, -1, -1};
            if (normals.present) c.ni = fResolve(normals, corner, vi, face);
            if (uvs.present) c.ui = fResolve(uvs, corner, vi, face);
            if (colors.present) { c.ci = fResolve(colors, corner, vi, face); maxCi = std::max(maxCi, c.ci); }
            corners.push_back(c);
        }
        int cStride = 3;
        if (colors.present && maxCi >= 0 && colors.data.size() >= (size_t)(maxCi + 1) * 4 && colors.data.size() % 4 == 0) cStride = 4;
        MatInfo mi;
        auto mit = mats.find(gid);
        auto gm = geomMat.find(gid);
        if (gm != geomMat.end()) mit = mats.find(gm->second);
        if (mit != mats.end()) mi = mit->second;
        Group g; g.flat = !uvs.present;
        snprintf(g.mat.name, 48, "%s", (mit != mats.end() ? mi.name : gname).substr(0, 47).c_str());
        g.mat.base[0] = g.mat.base[1] = g.mat.base[2] = g.mat.base[3] = 1; g.mat.mr[0] = 1; g.mat.mr[1] = 1;
        if (mi.dbl) g.mat.flags |= MF_DOUBLE;
        map<std::tuple<int, int, int, int>, uint32_t> dedup;
        auto cornerPos = [&](int vi) { return vec3((float)verts[vi * 3], (float)verts[vi * 3 + 1], (float)verts[vi * 3 + 2]) * scale; };
        size_t base = 0;
        for (size_t fi = 0; fi < polys.size(); fi++) {
            auto& poly = polys[fi];
            for (size_t j = 1; j + 1 < poly.size(); j++) {
                int triIdx[3] = {0, (int)j, (int)j + 1};
                vec3 fn = normalize(cross(cornerPos(poly[triIdx[1]]) - cornerPos(poly[triIdx[0]]), cornerPos(poly[triIdx[2]]) - cornerPos(poly[triIdx[0]])) + vec3(1e-9f));
                for (int t = 0; t < 3; t++) {
                    const Corner& c = corners[base + triIdx[t]];
                    int ni = c.ni, ui = c.ui, ci = c.ci;
                    auto key = std::make_tuple(c.vi, normals.present ? ni : -(1 + (int)fi), ui, ci);
                    auto dit = dedup.find(key);
                    if (dit == dedup.end()) {
                        V v;
                        v.p = cornerPos(c.vi);
                        if (normals.present && ni * 3 + 2 < (int)normals.data.size()) v.n = normalize(vec3((float)normals.data[ni * 3], (float)normals.data[ni * 3 + 1], (float)normals.data[ni * 3 + 2]));
                        else v.n = fn;
                        if (uvs.present && ui * 2 + 1 < (int)uvs.data.size()) v.uv = {(float)uvs.data[ui * 2], (float)uvs.data[ui * 2 + 1]};
                        v.c = {mi.rgb.x, mi.rgb.y, mi.rgb.z, 1};
                        if (colors.present && ci >= 0 && (ci * cStride + 2) < (int)colors.data.size()) { v.c.x = (float)colors.data[ci * cStride]; v.c.y = (float)colors.data[ci * cStride + 1]; v.c.z = (float)colors.data[ci * cStride + 2]; if (cStride == 4) v.c.w = (float)colors.data[ci * cStride + 3]; }
                        dit = dedup.emplace(key, (uint32_t)g.v.size()).first;
                        g.v.push_back(v);
                    }
                    g.i.push_back(dit->second);
                }
            }
            base += poly.size();
        }
        if (!g.i.empty()) groups.push_back(std::move(g));
    }
    return groups;
}
// ---- USD (ASCII USDA) -----------------------------------------------------
static size_t matchBrace(const string& s, size_t open) {
    int depth = 0; bool inStr = false;
    for (size_t i = open; i < s.size(); i++) { char ch = s[i]; if (inStr) { if (ch == '\\') i++; else if (ch == '"') inStr = false; } else if (ch == '"') inStr = true; else if (ch == '{') depth++; else if (ch == '}' && --depth == 0) return i; }
    return string::npos;
}
static vector<double> usdArray(const string& block, const string& key) {
    vector<double> out;
    size_t k = block.find(key); if (k == string::npos) return out;
    size_t a = block.find('[', k); if (a == string::npos) return out;
    size_t b = block.find(']', a); if (b == string::npos) return out;
    const char* p = block.c_str() + a + 1; const char* end = block.c_str() + b;
    while (p < end) { while (p < end && (isspace((unsigned char)*p) || *p == ',' || *p == '(' || *p == ')')) p++; if (p >= end) break; char* e = nullptr; double d = strtod(p, &e); if (e == p) break; out.push_back(d); p = e; }
    return out;
}
static bool usdNumAfter(const string& block, const string& key, double& val) {
    size_t k = block.find(key); if (k == string::npos) return false;
    size_t a = block.find_first_of("=(0123456789.-", k);
    if (a == string::npos) return false;
    const char* p = block.c_str() + a; if (*p == '=' || *p == '(') p++;
    char* e = nullptr; double d = strtod(p, &e);
    if (e == p) return false;
    val = d; return true;
}
struct UsdPrim { string kind, name, body; };
static vector<UsdPrim> usdPrims(const string& text) {
    vector<UsdPrim> out; size_t pos = 0;
    while (true) {
        size_t d = text.find("def ", pos); if (d == string::npos) break;
        size_t p = d + 4;
        while (p < text.size() && isspace((unsigned char)text[p])) p++;
        size_t ks = p; while (p < text.size() && (isalnum((unsigned char)text[p]) || text[p] == '_')) p++;
        string kind = text.substr(ks, p - ks);
        while (p < text.size() && isspace((unsigned char)text[p])) p++;
        string name;
        if (p < text.size() && text[p] == '"') { size_t e = text.find('"', p + 1); if (e == string::npos) break; name = text.substr(p + 1, e - p - 1); p = e + 1; }
        size_t open = text.find('{', p); if (open == string::npos) break;
        size_t close = matchBrace(text, open); if (close == string::npos) break;
        out.push_back({kind, name, text.substr(open + 1, close - open - 1)});
        pos = open + 1;  // descend: USD prims nest inside Xform prims
    }
    return out;
}
static vector<Group> parseUsd(const string& text, float scale) {
    vector<Group> groups;
    auto prims = usdPrims(text);
    map<string, vec3> matColor;
    for (auto& pr : prims) if (pr.kind == "Material") {
        vec3 c{.8f, .8f, .8f}; double v;
        size_t k = pr.body.find("diffuseColor");
        if (k != string::npos && usdNumAfter(pr.body.substr(k), "", v)) {
            // parse (r, g, b) following the '=' after diffuseColor
            size_t a = pr.body.find('(', k);
            if (a != string::npos) { const char* p = pr.body.c_str() + a + 1; char* e = nullptr; double r = strtod(p, &e); if (e != p) { p = e; while (*p == ',' || isspace((unsigned char)*p)) p++; double g2 = strtod(p, &e); if (e != p) { p = e; while (*p == ',' || isspace((unsigned char)*p)) p++; double b2 = strtod(p, &e); c = {(float)r, (float)g2, (float)b2}; } } }
        }
        matColor[pr.name] = c;
    }
    for (auto& pr : prims) {
        if (pr.kind != "Mesh") continue;
        vector<double> pts = usdArray(pr.body, "points");
        vector<double> fvi = usdArray(pr.body, "faceVertexIndices");
        vector<double> fvc = usdArray(pr.body, "faceVertexCounts");
        printf("USD mesh '%s': points=%zu indices=%zu counts=%zu\n", pr.name.c_str(), pts.size(), fvi.size(), fvc.size());
        if (pts.size() < 9 || fvi.empty() || fvc.empty()) continue;
        vector<double> nrms = usdArray(pr.body, "normals");
        vector<double> st = usdArray(pr.body, "primvars:st");
        if (st.empty()) st = usdArray(pr.body, "st");
        int nVerts = (int)pts.size() / 3;
        int nCorners = (int)fvi.size();
        bool nByCorner = (int)nrms.size() == nCorners * 3;
        bool stByCorner = (int)st.size() == nCorners * 2;
        bool stByVert = (int)st.size() == nVerts * 2 && !stByCorner;
        string matName = pr.name;
        size_t bk = pr.body.find("material:binding");
        if (bk != string::npos) { size_t a = pr.body.find('<', bk), b = pr.body.find('>', bk); if (a != string::npos && b != string::npos && b > a) { string path = pr.body.substr(a + 1, b - a - 1); size_t sl = path.find_last_of('/'); matName = sl == string::npos ? path : path.substr(sl + 1); } }
        vec3 dc{.8f, .8f, .8f};
        auto mc = matColor.find(matName); if (mc != matColor.end()) dc = mc->second;
        Group g; g.flat = st.empty();
        snprintf(g.mat.name, 48, "%s", matName.substr(0, 47).c_str());
        g.mat.base[0] = g.mat.base[1] = g.mat.base[2] = g.mat.base[3] = 1; g.mat.mr[0] = 1; g.mat.mr[1] = 1;
        map<std::tuple<int, int, int>, uint32_t> dedup;
        auto pos3 = [&](int vi) { return vec3((float)pts[vi * 3], (float)pts[vi * 3 + 1], (float)pts[vi * 3 + 2]) * scale; };
        size_t cursor = 0;
        for (size_t fi = 0; fi < fvc.size(); fi++) {
            int cnt = (int)llround(fvc[fi]);
            if (cnt < 3 || cursor + cnt > fvi.size()) break;
            vec3 fn = normalize(cross(pos3((int)fvi[cursor + 1]) - pos3((int)fvi[cursor]), pos3((int)fvi[cursor + 2]) - pos3((int)fvi[cursor])) + vec3(1e-9f));
            for (int j = 1; j + 1 < cnt; j++) {
                int tri[3] = {0, j, j + 1};
                for (int t = 0; t < 3; t++) {
                    int corner = (int)(cursor + tri[t]);
                    int vi = (int)llround(fvi[corner]);
                    int ni = nByCorner ? corner : (!nrms.empty() && (int)nrms.size() == nVerts * 3 ? vi : -1);
                    int si = stByCorner ? corner : stByVert ? vi : -1;
                    auto key = std::make_tuple(vi, ni < 0 ? -(1 + (int)fi) : ni, si);
                    auto dit = dedup.find(key);
                    if (dit == dedup.end()) {
                        V v; v.p = pos3(vi);
                        v.n = ni >= 0 ? normalize(vec3((float)nrms[ni * 3], (float)nrms[ni * 3 + 1], (float)nrms[ni * 3 + 2])) : fn;
                        if (si >= 0) v.uv = {(float)st[si * 2], (float)st[si * 2 + 1]};
                        v.c = {dc.x, dc.y, dc.z, 1};
                        dit = dedup.emplace(key, (uint32_t)g.v.size()).first;
                        g.v.push_back(v);
                    }
                    g.i.push_back(dit->second);
                }
            }
            cursor += cnt;
        }
        if (!g.i.empty()) groups.push_back(std::move(g));
    }
    return groups;
}

// ---- Binary FBX via vendored ufbx (Batch FI): geometry + skinning + anim stacks ----------
static mat4 u2m(const ufbx_matrix& u) { mat4 r; for (int c = 0; c < 4; c++) { r.m[c * 4] = (float)u.v[c * 3]; r.m[c * 4 + 1] = (float)u.v[c * 3 + 1]; r.m[c * 4 + 2] = (float)u.v[c * 3 + 2]; r.m[c * 4 + 3] = c == 3 ? 1.f : 0.f; } return r; } // ufbx_matrix: column-major affine 3x4
static string u2s(const ufbx_string& s) { return s.data ? string(s.data, s.length) : string(); }
static string baseNameOf(string p) { size_t b = p.find_last_of("/\\"); return b == string::npos ? p : p.substr(b + 1); }
static int cookFbxUfbx(const string& in, const string& outp, size_t budget, float scale) {
    ufbx_load_opts opts{}; opts.generate_missing_normals = true; opts.load_external_files = false;
    ufbx_error err{}; ufbx_scene* sc = ufbx_load_file(in.c_str(), &opts, &err);
    if (!sc) { printf("ufbx: %s\n", u2s(err.description).c_str()); return 1; }
    // joint set: every skin cluster bone plus its ancestors (parents first)
    std::map<const ufbx_node*, int> jidx; vector<FbxJointW> joints;
    std::function<int(const ufbx_node*)> addJ = [&](const ufbx_node* n) -> int {
        auto it = jidx.find(n); if (it != jidx.end()) return it->second;
        int par = n->parent ? addJ(n->parent) : -1;
        int id = (int)joints.size(); jidx[n] = id;
        joints.push_back({cleanName(u2s(n->name)) + "", par, u2m(n->node_to_world), n});
        if (joints[id].name.empty()) joints[id].name = "Joint" + std::to_string(id);
        return id;
    };
    for (size_t mi = 0; mi < sc->meshes.count; mi++) { auto* m = sc->meshes.data[mi]; if (!m) continue;
        for (size_t di = 0; di < m->skin_deformers.count; di++) { auto* d = m->skin_deformers.data[di]; if (!d) continue;
            for (size_t ci = 0; ci < d->clusters.count; ci++) { auto* cl = d->clusters.data[ci]; if (!cl || !cl->bone_node) continue;
                int id = addJ(cl->bone_node);
                joints[id].world = u2m(cl->bind_to_world); } } }
    int rootJoint = -1; for (size_t j = 0; j < joints.size(); j++) if (joints[j].parent < 0) { rootJoint = (int)j; break; }
    // groups per (mesh node, material)
    vector<Group> groups;
    for (size_t ni = 0; ni < sc->nodes.count; ni++) { auto* node = sc->nodes.data[ni]; if (!node || !node->mesh) continue;
        auto* mesh = node->mesh;
        // vertex xform: skinned -> bind-world matrix (bone-invariant), rigid -> node world * geometry
        const ufbx_skin_deformer* skin = (mesh->skin_deformers.count && mesh->skin_deformers.data[0]) ? mesh->skin_deformers.data[0] : nullptr;
        mat4 vm;
        if (skin && skin->clusters.count && skin->clusters.data[0]) { auto* cl0 = skin->clusters.data[0]; ufbx_matrix mb = ufbx_matrix_mul(&cl0->bind_to_world, &cl0->geometry_to_bone); vm = u2m(mb); }
        else { ufbx_matrix gm = ufbx_transform_to_matrix(&node->geometry_transform); ufbx_matrix gw = ufbx_matrix_mul(&node->node_to_world, &gm); vm = u2m(gw); }
        std::map<int, Group> byMat;
        auto matOf = [&](int fi) -> ufbx_material* {
            if (node->materials.count && fi >= 0 && (size_t)fi < node->materials.count) return node->materials.data[fi];
            if (mesh->materials.count && fi >= 0 && (size_t)fi < mesh->materials.count) return mesh->materials.data[fi];
            return nullptr; };
        auto fillMat = [&](BmdlMat& bm, ufbx_material* mt) {
            snprintf(bm.name, 48, "%s", mt ? u2s(mt->name).c_str() : "Default");
            bm.base[0] = bm.base[1] = bm.base[2] = 1.f; bm.base[3] = 1.f; bm.mr[0] = 1.f; bm.mr[1] = 0.f;
            if (!mt) return;
            auto& dc = mt->fbx.diffuse_color;
            if (dc.has_value) { if (dc.value_components >= 4) { bm.base[0] = (float)dc.value_vec4.x; bm.base[1] = (float)dc.value_vec4.y; bm.base[2] = (float)dc.value_vec4.z; bm.base[3] = (float)dc.value_vec4.w; } else if (dc.value_components >= 3) { bm.base[0] = (float)dc.value_vec3.x; bm.base[1] = (float)dc.value_vec3.y; bm.base[2] = (float)dc.value_vec3.z; } }
            if (dc.texture) { string fn = baseNameOf(u2s(dc.texture->relative_filename.length ? dc.texture->relative_filename : dc.texture->filename)); snprintf(bm.albedo, 64, "%s", fn.c_str()); }
            if (mt->pbr.roughness.has_value) bm.mr[0] = (float)mt->pbr.roughness.value_real;
            if (mt->pbr.metalness.has_value) bm.mr[1] = (float)mt->pbr.metalness.value_real; };
        for (size_t fi2 = 0; fi2 < mesh->faces.count; fi2++) {
            auto& fc = mesh->faces.data[fi2]; if (fc.num_indices < 3) continue;
            int mi2 = mesh->face_material.count > fi2 ? (int)mesh->face_material.data[fi2] : 0;
            Group& g = byMat[mi2]; if (g.v.empty() && g.i.empty()) fillMat(g.mat, matOf(mi2));
            size_t base = g.v.size();
            for (uint32_t c = 0; c < fc.num_indices; c++) {
                uint32_t ci = fc.index_begin + c;
                uint32_t logical = ci < mesh->vertex_indices.count ? mesh->vertex_indices.data[ci] : ci;
                uint32_t pi = mesh->vertex_position.indices.count > ci ? mesh->vertex_position.indices.data[ci] : logical;
                if (pi >= mesh->vertex_position.values.count) continue;
                auto& pv = mesh->vertex_position.values.data[pi];
                V vtx; vec3 P((float)pv.x, (float)pv.y, (float)pv.z);
                vtx.p = xfPoint(vm, P) * scale;
                if (mesh->vertex_normal.exists) { uint32_t ni2 = mesh->vertex_normal.indices.count > ci ? mesh->vertex_normal.indices.data[ci] : logical; if (ni2 < mesh->vertex_normal.values.count) { auto& nv = mesh->vertex_normal.values.data[ni2]; vec3 N((float)nv.x, (float)nv.y, (float)nv.z); vtx.n = length(N) > 1e-9f ? normalize((vm * vec4(N, 0)).xyz()) : N; } }
                if (mesh->vertex_uv.exists) { uint32_t ui2 = mesh->vertex_uv.indices.count > ci ? mesh->vertex_uv.indices.data[ci] : logical; if (ui2 < mesh->vertex_uv.values.count) { auto& uv2 = mesh->vertex_uv.values.data[ui2]; vtx.uv = {(float)uv2.x, 1.f - (float)uv2.y}; } }
                if (skin && logical < skin->vertices.count) {
                    auto& sv = skin->vertices.data[logical];
                    float wsum[4] = {}; uint8_t jid[4] = {}; int nw = 0;
                    for (uint32_t wi = 0; wi < sv.num_weights && wi < 4; wi++) { auto& sw = skin->weights.data[sv.weight_begin + wi]; if (sw.cluster_index >= skin->clusters.count) continue; auto* cl = skin->clusters.data[sw.cluster_index]; if (!cl || !cl->bone_node) continue; auto jt = jidx.find(cl->bone_node); if (jt == jidx.end()) continue; jid[nw] = (uint8_t)jt->second; wsum[nw] = (float)sw.weight; nw++; }
                    float tot = wsum[0] + wsum[1] + wsum[2] + wsum[3];
                    if (nw && tot > 1e-9f) { for (int k = 0; k < 4; k++) { vtx.j[k] = jid[k]; vtx.w[k] = wsum[k] / tot; } }
                } else if (rootJoint >= 0) { vtx.j[0] = (uint8_t)rootJoint; }
                g.v.push_back(vtx);
            }
            size_t vc = g.v.size() - base; if (vc < 3) { g.v.resize(base); continue; }
            for (size_t c = 1; c + 1 < vc; c++) { g.i.push_back((uint32_t)base); g.i.push_back((uint32_t)base + (uint32_t)c); g.i.push_back((uint32_t)base + (uint32_t)c + 1); } // FBX corners are CCW (verified vs stored normals)
        }
        for (auto& kv : byMat) if (!kv.second.i.empty()) groups.push_back(kv.second);
    }
    if (groups.empty()) { printf("ufbx: no triangles in %s\n", in.c_str()); ufbx_free_scene(sc); return 1; }
    // animation stacks -> clips at 30 fps
    vector<Clip> clips;
    for (size_t si = 0; si < sc->anim_stacks.count; si++) { auto* st = sc->anim_stacks.data[si]; if (!st || !st->anim || joints.empty()) continue;
        double dur = st->time_end - st->time_begin; if (dur <= 0) continue;
        Clip clip; clip.name = cleanName(u2s(st->name)); if (clip.name.empty()) clip.name = "Stack" + std::to_string(si);
        clip.dur = (float)dur;
        int nf = (int)std::clamp(dur * 30.0, 1.0, 900.0);
        for (int fi3 = 0; fi3 < nf; fi3++) {
            double t = st->time_begin + dur * (nf > 1 ? fi3 / (double)(nf - 1) : 0);
            vector<quat> qs(joints.size()); vector<mat4> ws(joints.size());
            for (size_t j = 0; j < joints.size(); j++) { ufbx_transform lt2 = ufbx_evaluate_transform(st->anim, joints[j].node, t); quat q((float)lt2.rotation.x, (float)lt2.rotation.y, (float)lt2.rotation.z, (float)lt2.rotation.w); qs[j] = normalize(q); vec3 tt((float)lt2.translation.x, (float)lt2.translation.y, (float)lt2.translation.z); mat4 lm = trs(tt, qs[j], {(float)lt2.scale.x, (float)lt2.scale.y, (float)lt2.scale.z}); ws[j] = joints[j].parent >= 0 ? ws[joints[j].parent] * lm : lm; }
            clip.q.push_back(qs);
            vec3 rp = rootJoint >= 0 ? ws[rootJoint].pos() : vec3{};
            clip.root.push_back(rp * scale);
        }
        if (!clip.q.empty()) clips.push_back(clip);
    }
    printf("ufbx: %zu mesh group(s), %zu joints, %zu clip(s) from %s\n", groups.size(), joints.size(), clips.size(), in.c_str());
    int rc = writeSimpleBmdl(in, outp, groups, budget, joints, clips, scale);
    ufbx_free_scene(sc);
    return rc;
}
static int cookFbxUsd(int c, char** v) {
    string in = v[2], outp = v[3]; size_t budget = 200000; float scale = 1.f;
    for (int i = 4; i < c; i++) { string a = v[i]; if (a == "--tris" && i + 1 < c) budget = (size_t)strtoull(v[++i], nullptr, 10); else if (a == "--scale" && i + 1 < c) scale = (float)strtod(v[++i], nullptr); }
    string text;
    { FILE* f = fopen(in.c_str(), "rb"); if (!f) { printf("cannot open %s\n", in.c_str()); return 1; } fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); text.resize(std::max<long>(sz, 0)); if (sz > 0 && fread(text.data(), 1, sz, f) != (size_t)sz) {} fclose(f); }
    string low = in; for (char& ch : low) ch = (char)tolower((unsigned char)ch);
    auto ends = [&](const string& suf) { return low.size() >= suf.size() && low.compare(low.size() - suf.size(), suf.size(), suf) == 0; };
    if (ends(".fbx") && text.size() >= 21 && text.compare(0, 18, "Kaydara FBX Binary") == 0) return cookFbxUfbx(in, outp, budget, scale); // Batch FI: binary FBX via vendored ufbx
    if (text.size() >= 8 && text.compare(0, 8, "PXR-USDC") == 0) { printf("binary USD (USDC) is not supported: save as USDA text, or use glTF\n"); return 1; }
    vector<Group> groups;
    if (ends(".fbx")) groups = parseFbx(text, scale);
    else if (ends(".usda") || ends(".usd")) groups = parseUsd(text, scale);
    else { printf("expected .fbx (ASCII) or .usda input\n"); return 1; }
    if (!groups.empty()) printf("parsed %zu mesh group(s) from %s\n", groups.size(), in.c_str());
    return writeSimpleBmdl(in, outp, groups, budget);
}

static void writeMeta(const string& src, const string& out, const char* kind) {
    vector<uint8_t> b; FILE* f = fopen(src.c_str(), "rb"); if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n > 0) { b.resize(n); if (fread(b.data(), 1, n, f) != (size_t)n) b.clear(); } fclose(f); }
    unsigned long long h = 1469598103934665603ULL; for (uint8_t x : b) { h ^= x; h *= 1099511628211ULL; }
    char hb[32]; snprintf(hb, sizeof hb, "%llx", h);
    auto esc = [](const string& t) { string o; for (char c : t) { if (c == '"' || c == '\\') o += '\\'; o += c; } return o; };
    FILE* m = fopen((out + ".meta.json").c_str(), "wb"); if (!m) return;
    fprintf(m, "{\n  \"tool\": \"blackcook\",\n  \"version\": 1,\n  \"kind\": \"%s\",\n  \"source\": \"%s\",\n  \"sourceSize\": %zu,\n  \"sourceFnv1a\": \"%s\",\n  \"output\": \"%s\"\n}\n", kind, esc(src).c_str(), b.size(), hb, esc(fs::path(out).filename().string()).c_str());
    fclose(m);
}

// ------------------------------------------------------------------ Batch U: sprite normals, Aseprite import, check
static bool readBytes(const string& path, vector<uint8_t>& out) {
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0) { fclose(f); return false; }
    out.resize((size_t)n); if (n > 0 && fread(out.data(), 1, (size_t)n, f) != (size_t)n) { fclose(f); out.clear(); return false; }
    fclose(f); return true;
}
static string jsonEsc(const string& t) { string o; for (char c : t) { if (c == '"' || c == '\\') o += '\\'; if (c == '\n') { o += "\\n"; continue; } o += c; } return o; }
static string aseSanitize(const string& s) {
    string o; for (char c : s) { unsigned char u = (unsigned char)c;
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || c == '_' || c == '-') o += c; else o += '_'; }
    if (o.empty()) o = "frame"; return o;
}
// Sobel height -> tangent-space normal. Height = luminance * alpha (transparent texels are flat surroundings).
static Img spriteNormals(const Img& a, float strength) {
    if (!a.w || !a.h) return a;
    Img r = a;
    vector<float> hgt((size_t)a.w * a.h, 0.f);
    for (size_t i = 0; i < (size_t)a.w * a.h; i++) {
        const uint8_t* p = &a.px[i * 4];
        float lum = (0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]) / 255.f;
        hgt[i] = lum * (p[3] / 255.f);
    }
    auto H = [&](int x, int y) -> float {
        x = std::clamp(x, 0, a.w - 1); y = std::clamp(y, 0, a.h - 1);
        return hgt[(size_t)y * a.w + x]; };
    for (int y = 0; y < a.h; y++) for (int x = 0; x < a.w; x++) {
        uint8_t* d = &r.px[((size_t)y * a.w + x) * 4];
        if (a.px[((size_t)y * a.w + x) * 4 + 3] == 0) { d[0] = 128; d[1] = 128; d[2] = 255; d[3] = 0; continue; }
        float gx = (H(x+1,y-1) + 2*H(x+1,y) + H(x+1,y+1) - (H(x-1,y-1) + 2*H(x-1,y) + H(x-1,y+1))) / 8.f;
        float gy = (H(x-1,y+1) + 2*H(x,y+1) + H(x+1,y+1) - (H(x-1,y-1) + 2*H(x,y-1) + H(x+1,y-1))) / 8.f; // dh/dy downward; GL tangent B is up-screen, so ny = +gy
        float nx = -gx * strength, ny = gy * strength, nz = 1.f;
        float len = std::sqrt(nx*nx + ny*ny + nz*nz); if (len < 1e-6f) len = 1.f;
        d[0] = (uint8_t)std::clamp((nx/len*.5f+.5f)*255.f+.5f, 0.f, 255.f);
        d[1] = (uint8_t)std::clamp((ny/len*.5f+.5f)*255.f+.5f, 0.f, 255.f);
        d[2] = (uint8_t)std::clamp((nz/len*.5f+.5f)*255.f+.5f, 0.f, 255.f);
        d[3] = a.px[((size_t)y * a.w + x) * 4 + 3];
    }
    return r;
}
static bool decodeBtex0(const vector<uint8_t>& b, Img& out, bool& srgbOut) {
    srgbOut = false;
    if (b.size() < sizeof(BtexHeader) || memcmp(b.data(), "BTEX", 4)) return false;
    BtexHeader hdr; memcpy(&hdr, b.data(), sizeof hdr);
    uint32_t w = hdr.w, h = hdr.h, bw = hdr.block, bh = hdr.block; srgbOut = hdr.srgb != 0;
    if (!w || !h || w > 16384 || h > 16384 || !bw || !bh || bw > 12 || bh > 12) return false;
    size_t need = (size_t)((w + bw - 1) / bw) * ((h + bh - 1) / bh) * 16;
    if (b.size() < sizeof hdr + need) return false;
    astcenc_config cfg; astcenc_config_init(srgbOut ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, bw, bh, 1, ASTCENC_PRE_FASTEST, ASTCENC_FLG_DECOMPRESS_ONLY, &cfg);
    astcenc_context* ctx = nullptr; if (astcenc_context_alloc(&cfg, 1, &ctx)) return false;
    out.w = (int)w; out.h = (int)h; out.px.assign((size_t)w * h * 4, 0);
    void* sl = out.px.data(); astcenc_image ai{w, h, 1, ASTCENC_TYPE_U8, &sl};
    astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
    astcenc_decompress_image(ctx, b.data() + sizeof hdr, need, &ai, &sw, 0);
    astcenc_decompress_reset(ctx); astcenc_context_free(ctx);
    return true;
}
struct NormStats { int n = 0; float meanLen = 0, dev = 0, bad = 0, zpos = 0, meanZ = 0; };
static NormStats analyzeNormals(const Img& im) {
    NormStats s; double sLen = 0, sDev = 0, sZ = 0; int bad = 0, zp = 0;
    for (size_t i = 0; i + 3 < im.px.size(); i += 4) {
        if (im.px[i + 3] <= 8) continue;
        float x = im.px[i] / 255.f * 2 - 1, y = im.px[i + 1] / 255.f * 2 - 1, z = im.px[i + 2] / 255.f * 2 - 1;
        float len = std::sqrt(x*x + y*y + z*z);
        sLen += len; sDev += std::fabs(len - 1.f); sZ += z; s.n++;
        if (len < .55f || len > 1.45f) bad++;
        if (z > 0) zp++;
    }
    if (s.n) { s.meanLen = (float)(sLen / s.n); s.dev = (float)(sDev / s.n); s.bad = (float)bad / s.n; s.zpos = (float)zp / s.n; s.meanZ = (float)(sZ / s.n); }
    return s;
}
static int cookCheck(int c, char** v) {
    bool normals = false; vector<string> files;
    for (int i = 2; i < c; i++) { string a = v[i];
        if (a == "--normals") normals = true;
        else if (a.rfind("--", 0) == 0) { printf("check: unknown option %s\n", a.c_str()); return 1; }
        else files.push_back(a); }
    if (files.empty()) { printf("usage: blackcook check [--normals] file.png|file.btex [...]\n"); return 1; }
    int fails = 0;
    for (auto& path : files) {
        vector<uint8_t> b; Img im; bool srgb = false; string kind;
        if (!readBytes(path, b)) { printf("%s: ! cannot read file\n", path.c_str()); fails++; continue; }
        string low = path; for (char& ch : low) ch = (char)tolower((unsigned char)ch);
        auto endsSuf = [&](const char* suf) { size_t n = strlen(suf); return low.size() >= n && low.compare(low.size() - n, n, suf) == 0; };
        bool ok = false;
        if (endsSuf(".btex")) { ok = decodeBtex0(b, im, srgb); kind = srgb ? "btex(srgb)" : "btex(linear)"; }
        else { im = decode(b.data(), b.size()); ok = im.w > 0; kind = "image"; }
        if (!ok || !im.w) { printf("%s: ! cannot decode\n", path.c_str()); fails++; continue; }
        if (!normals) { printf("%s: %s %dx%d ok\n", path.c_str(), kind.c_str(), im.w, im.h); continue; }
        NormStats st = analyzeNormals(im);
        bool pass = st.n >= 100 && st.dev <= .20f && st.bad <= .12f && st.zpos >= .80f && !srgb;
        printf("%s: %s %dx%d normals%s len=%.3f dev=%.3f bad=%.1f%% z+=%.1f%% meanZ=%+.2f %s\n", path.c_str(), kind.c_str(), im.w, im.h,
            srgb ? " [srgb-flagged!]" : "", st.meanLen, st.dev, st.bad * 100.f, st.zpos * 100.f, st.meanZ, pass ? "PASS" : "FAIL");
        if (!pass) fails++;
    }
    return fails ? 1 : 0;
}
// --- aseprite import -------------------------------------------------------
struct AseFrame { string name; Img im; int durationMs = 0; int x = 0, y = 0; };
struct AseClip { string name; int from = 0, to = -1, dir = 0, repeat = 0; }; // dir: 0 fwd 1 rev 2 pingpong 3 pingpong-reverse
static vector<int> aseClipSeq(const AseClip& cl, int nframes) {
    vector<int> seq; if (nframes <= 0) return seq;
    int f0 = std::clamp(cl.from, 0, nframes - 1), f1 = std::clamp(cl.to < 0 ? nframes - 1 : cl.to, 0, nframes - 1);
    int a = std::min(f0, f1), b = std::max(f0, f1); // Aseprite stores from<=to; direction picks playback order
    if (cl.dir == 1) { for (int i = b; i >= a; i--) seq.push_back(i); }
    else if (cl.dir == 2) { for (int i = a; i <= b; i++) seq.push_back(i); for (int i = b - 1; i > a; i--) seq.push_back(i); }
    else if (cl.dir == 3) { for (int i = b; i >= a; i--) seq.push_back(i); for (int i = a + 1; i < b; i++) seq.push_back(i); }
    else { for (int i = a; i <= b; i++) seq.push_back(i); }
    return seq;
}
static const char* aseDirName(int d) { return d == 1 ? "reverse" : d == 2 ? "pingpong" : d == 3 ? "pingpong_reverse" : "forward"; }
static int writeSpriteAtlas(const string& outp, const string& srcDesc, vector<AseFrame>& frames, vector<AseClip> clips, int pad, int fixedSize, bool wantNormals, float nrmStrength) {
    if (frames.empty()) { printf("aseprite: no frames\n"); return 1; }
    if (clips.empty()) clips.push_back({fs::path(srcDesc).stem().string(), 0, (int)frames.size() - 1, 0, 0});
    vector<int> order(frames.size()); for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
    std::sort(order.begin(), order.end(), [&](int a2, int b2) { return frames[a2].im.h > frames[b2].im.h; });
    auto pow2 = [](int n) { int p = 1; while (p < n) p <<= 1; return p; };
    long long area = 0; int maxW = 0;
    for (auto& f : frames) { area += (long long)(f.im.w + pad) * (f.im.h + pad); maxW = std::max(maxW, f.im.w + pad); }
    int W = fixedSize ? fixedSize : pow2(std::max((int)ceil(sqrt((double)area)), maxW));
    Img atlas; int H = 0;
    while (true) {
        int x = 0, y = 0, rowH = 0;
        for (int id : order) { auto& f = frames[id]; int fw = f.im.w + pad, fh = f.im.h + pad;
            if (x + fw > W) { x = 0; y += rowH; rowH = 0; }
            f.x = x; f.y = y; x += fw; rowH = std::max(rowH, fh); }
        int Hused = y + rowH;
        if (Hused > W && !fixedSize) { W <<= 1; if (W > 16384) { printf("aseprite: atlas too large\n"); return 1; } continue; }
        if (fixedSize && Hused > fixedSize) { printf("aseprite: frames overflow fixed size %d\n", fixedSize); return 1; }
        H = fixedSize ? fixedSize : pow2(std::max(Hused, 1));
        atlas.w = W; atlas.h = H; atlas.px.assign((size_t)W * H * 4, 0);
        for (auto& f : frames) for (int dy = -pad; dy < f.im.h + pad; dy++) for (int dx = -pad; dx < f.im.w + pad; dx++) {
            int sx = std::min(std::max(dx, 0), f.im.w - 1), sy = std::min(std::max(dy, 0), f.im.h - 1);
            int tx = f.x + dx, ty = f.y + dy;
            if (tx < 0 || ty < 0 || tx >= W || ty >= H) continue;
            memcpy(&atlas.px[((size_t)ty * W + tx) * 4], &f.im.px[((size_t)sy * f.im.w + sx) * 4], 4); }
        break;
    }
    if (!fs::path(outp).parent_path().empty()) fs::create_directories(fs::path(outp).parent_path());
    writeTex(outp, atlas, true, false, 32768);
    string man = outp; if (man.size() > 5 && man.substr(man.size() - 5) == ".btex") man = man.substr(0, man.size() - 5) + ".bspr"; else man += ".bspr";
    FILE* m = fopen(man.c_str(), "wb"); if (!m) { printf("aseprite: cannot write %s\n", man.c_str()); return 1; }
    fprintf(m, "{\n  \"version\": 1,\n  \"source\": \"aseprite\",\n  \"sourceFile\": \"%s\",\n  \"texture\": \"%s\",\n  \"width\": %d,\n  \"height\": %d,\n  \"frames\": [", jsonEsc(srcDesc).c_str(), jsonEsc(outp).c_str(), W, H);
    for (size_t i = 0; i < frames.size(); i++) { auto& f = frames[i];
        fprintf(m, "%s\n    {\"name\": \"%s\", \"x\": %d, \"y\": %d, \"w\": %d, \"h\": %d, \"duration\": %d}", i ? "," : "", jsonEsc(f.name).c_str(), f.x, f.y, f.im.w, f.im.h, f.durationMs); }
    fprintf(m, "\n  ],\n  \"clips\": {");
    vector<vector<int>> seqs;
    for (size_t ci = 0; ci < clips.size(); ci++) seqs.push_back(aseClipSeq(clips[ci], (int)frames.size()));
    for (size_t ci = 0; ci < clips.size(); ci++) {
        fprintf(m, "%s\n    \"%s\": [", ci ? "," : "", jsonEsc(clips[ci].name).c_str());
        for (size_t k = 0; k < seqs[ci].size(); k++) fprintf(m, "%s\"%s\"", k ? ", " : "", jsonEsc(frames[seqs[ci][k]].name).c_str());
        fprintf(m, "]"); }
    fprintf(m, "\n  },\n  \"clipInfo\": {");
    for (size_t ci = 0; ci < clips.size(); ci++) {
        double durSum = 0; int durN = 0; for (int fi : seqs[ci]) if (frames[fi].durationMs > 0) { durSum += frames[fi].durationMs; durN++; }
        float fps = durN ? (float)(1000.0 / (durSum / durN)) : 0.f;
        fprintf(m, "%s\n    \"%s\": {\"direction\": \"%s\", \"repeat\": %d, \"from\": %d, \"to\": %d, \"fps\": %.3g}", ci ? "," : "", jsonEsc(clips[ci].name).c_str(), aseDirName(clips[ci].dir), clips[ci].repeat, clips[ci].from, clips[ci].to < 0 ? (int)frames.size() - 1 : clips[ci].to, fps); }
    fprintf(m, "\n  }\n}\n"); fclose(m);
    printf("aseprite %s -> %s (%dx%d, %zu frames, %zu clips) + %s\n", srcDesc.c_str(), outp.c_str(), W, H, frames.size(), clips.size(), man.c_str());
    if (wantNormals) {
        string np = outp; if (np.size() > 5 && np.substr(np.size() - 5) == ".btex") np = np.substr(0, np.size() - 5) + "_n.btex"; else np += "_n.btex";
        writeTex(np, spriteNormals(atlas, nrmStrength), false, true, 32768);
        printf("aseprite normals -> %s (strength %.2f)\n", np.c_str(), nrmStrength);
    }
    return 0;
}
static void blitOver(Img& dst, const Img& src, int ox, int oy, float opacity) {
    for (int sy = 0; sy < src.h; sy++) for (int sx = 0; sx < src.w; sx++) {
        int dx = ox + sx, dy = oy + sy; if (dx < 0 || dy < 0 || dx >= dst.w || dy >= dst.h) continue;
        const uint8_t* s = &src.px[((size_t)sy * src.w + sx) * 4]; uint8_t* d = &dst.px[((size_t)dy * dst.w + dx) * 4];
        float sa = (s[3] / 255.f) * opacity; if (sa <= 0) continue;
        float da = d[3] / 255.f, oa = sa + da * (1 - sa); if (oa <= 0) { d[0] = d[1] = d[2] = d[3] = 0; continue; }
        for (int c = 0; c < 3; c++) d[c] = (uint8_t)std::clamp((((s[c] / 255.f) * sa + (d[c] / 255.f) * da * (1 - sa)) / oa) * 255.f + .5f, 0.f, 255.f);
        d[3] = (uint8_t)std::clamp(oa * 255.f + .5f, 0.f, 255.f);
    }
}
static Img rotate90ccw(const Img& a) { // undo a 90-degree clockwise store (TexturePacker "rotated")
    Img r; r.w = a.h; r.h = a.w; r.px.assign((size_t)r.w * r.h * 4, 0);
    for (int y = 0; y < a.h; y++) for (int x = 0; x < a.w; x++)
        memcpy(&r.px[((size_t)x * r.w + (a.h - 1 - y)) * 4], &a.px[((size_t)y * a.w + x) * 4], 4);
    return r;
}
static int cookAsepriteJson(const string& in, const string& outp, int pad, int fixedSize, bool wantNormals, float nrmStrength) {
    vector<uint8_t> b; if (!readBytes(in, b)) { printf("aseprite: cannot read %s\n", in.c_str()); return 1; }
    using OJ = nlohmann::ordered_json;
    OJ j = OJ::parse(b.begin(), b.end(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) { printf("aseprite: %s is not a valid JSON export\n", in.c_str()); return 1; }
    OJ meta = j.contains("meta") && j["meta"].is_object() ? j["meta"] : OJ::object();
    string imageName = meta.contains("image") && meta["image"].is_string() ? meta["image"].get<string>() : "";
    if (imageName.empty()) { printf("aseprite: JSON export has no meta.image sheet (export as a sprite sheet, not individual files)\n"); return 1; }
    fs::path sheetPath = fs::path(in).parent_path() / imageName;
    vector<uint8_t> sb; if (!readBytes(sheetPath.string(), sb)) { printf("aseprite: cannot read sheet image %s\n", sheetPath.string().c_str()); return 1; }
    Img sheet = decode(sb.data(), sb.size()); if (!sheet.w) { printf("aseprite: cannot decode sheet %s\n", sheetPath.string().c_str()); return 1; }
    struct RawF { string name; OJ f; };
    vector<RawF> raw;
    if (j.contains("frames") && j["frames"].is_object()) for (auto& [k, val] : j["frames"].items()) raw.push_back({k, val});
    else if (j.contains("frames") && j["frames"].is_array()) for (auto& val : j["frames"]) {
        string nm = val.contains("filename") && val["filename"].is_string() ? val["filename"].get<string>() : (val.contains("name") && val["name"].is_string() ? val["name"].get<string>() : "");
        raw.push_back({nm, val}); }
    if (raw.empty()) { printf("aseprite: JSON export has no frames\n"); return 1; }
    auto getI = [](const OJ& o, const char* k, int dflt) { return o.is_object() && o.contains(k) && o[k].is_number() ? o[k].get<int>() : dflt; };
    vector<AseFrame> frames; std::set<string> usedNames;
    for (size_t fi = 0; fi < raw.size(); fi++) {
        OJ f = raw[fi].f; OJ fr = f.contains("frame") && f["frame"].is_object() ? f["frame"] : OJ::object();
        int fx = getI(fr, "x", 0), fy = getI(fr, "y", 0), fw = std::max(1, getI(fr, "w", 1)), fh = std::max(1, getI(fr, "h", 1));
        Img sub; sub.w = fw; sub.h = fh; sub.px.assign((size_t)fw * fh * 4, 0);
        for (int y = 0; y < fh; y++) for (int x = 0; x < fw; x++) {
            int sx = fx + x, sy = fy + y; if (sx < 0 || sy < 0 || sx >= sheet.w || sy >= sheet.h) continue;
            memcpy(&sub.px[((size_t)y * fw + x) * 4], &sheet.px[((size_t)sy * sheet.w + sx) * 4], 4); }
        if (f.contains("rotated") && f["rotated"].is_boolean() && f["rotated"].get<bool>()) sub = rotate90ccw(sub);
        OJ ss = f.contains("sourceSize") && f["sourceSize"].is_object() ? f["sourceSize"] : OJ::object();
        OJ sss = f.contains("spriteSourceSize") && f["spriteSourceSize"].is_object() ? f["spriteSourceSize"] : OJ::object();
        int cw = std::max(sub.w, getI(ss, "w", sub.w)), ch = std::max(sub.h, getI(ss, "h", sub.h));
        Img canvas; canvas.w = cw; canvas.h = ch; canvas.px.assign((size_t)cw * ch * 4, 0);
        blitOver(canvas, sub, getI(sss, "x", 0), getI(sss, "y", 0), 1.f);
        string nm = raw[fi].name;
        { fs::path p(nm); nm = p.stem().string(); }
        nm = aseSanitize(nm);
        if (usedNames.count(nm)) nm = nm + "_" + std::to_string(fi);
        usedNames.insert(nm);
        frames.push_back({nm, canvas, getI(f, "duration", 0), 0, 0});
    }
    vector<AseClip> clips;
    if (meta.contains("frameTags") && meta["frameTags"].is_array()) for (auto& t : meta["frameTags"]) {
        string nm = t.contains("name") && t["name"].is_string() ? t["name"].get<string>() : "";
        string dir = t.contains("direction") && t["direction"].is_string() ? t["direction"].get<string>() : "forward";
        int d = dir == "reverse" ? 1 : dir == "pingpong" ? 2 : (dir == "pingpong_reverse" || dir == "pingpong reverse") ? 3 : 0;
        clips.push_back({nm.empty() ? string("clip") + std::to_string(clips.size()) : nm, getI(t, "from", 0), getI(t, "to", (int)frames.size() - 1), d, 0});
    }
    return writeSpriteAtlas(outp, in, frames, clips, pad, fixedSize, wantNormals, nrmStrength);
}
struct BR { const uint8_t* p = nullptr; const uint8_t* e = nullptr; bool ok = true;
    uint16_t u16() { if (p + 2 > e) { ok = false; return 0; } uint16_t v = (uint16_t)(p[0] | (p[1] << 8)); p += 2; return v; }
    int16_t i16() { return (int16_t)u16(); }
    uint32_t u32() { if (p + 4 > e) { ok = false; return 0; } uint32_t v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); p += 4; return v; }
    uint8_t u8() { if (p + 1 > e) { ok = false; return 0; } return *p++; }
    string str() { uint16_t n = u16(); if (p + n > e) { ok = false; p = e; return ""; } string s((const char*)p, n); p += n; return s; }
    void skip(size_t n) { if (p + n > e) { ok = false; p = e; } else p += n; }
};
static int cookAsepriteBinary(const string& in, const string& outp, int pad, int fixedSize, bool wantNormals, float nrmStrength) {
    vector<uint8_t> b; if (!readBytes(in, b) || b.size() < 128) { printf("aseprite: cannot read %s\n", in.c_str()); return 1; }
    BR r{b.data(), b.data() + b.size(), true};
    r.u32(); uint16_t magic = r.u16(), nframes = r.u16(), W = r.u16(), H = r.u16(), depth = r.u16();
    uint32_t hdrFlags = r.u32(); r.skip(2 + 4 + 4);
    uint8_t transparentIdx = r.u8(); r.skip(3); r.u16(); r.skip(1 + 1 + 2 + 2 + 2 + 2); r.skip(84);
    if (magic != 0xA5E0 || !W || !H || !nframes || !r.ok) { printf("aseprite: %s is not an .aseprite file\n", in.c_str()); return 1; }
    int bpp = depth == 32 ? 4 : depth == 16 ? 2 : depth == 8 ? 1 : 0;
    if (!bpp) { printf("aseprite: unsupported color depth %u\n", depth); return 1; }
    struct Layer { int flags = 0, type = 0, child = 0, blend = 0, opacity = 255; string name; bool visEff = true; };
    struct Cel { int layer = 0, x = 0, y = 0, opacity = 255, type = 0, z = 0, link = -1, seq = 0; Img im; };
    vector<Layer> layers; vector<vector<Cel>> frameCels; vector<int> durations;
    vector<AseClip> clips;
    vector<std::array<uint8_t, 4>> palette(256, {0, 0, 0, 0});
    auto palEnsure = [&](size_t idx) { if (palette.size() <= idx) palette.resize(idx + 1, {0, 0, 0, 0}); };
    auto pixelsToImg = [&](const uint8_t* px, int w, int h) -> Img {
        Img im; im.w = w; im.h = h; im.px.assign((size_t)w * h * 4, 0);
        for (size_t i = 0; i < (size_t)w * h; i++) {
            uint8_t* d = &im.px[i * 4];
            if (bpp == 4) memcpy(d, px + i * 4, 4);
            else if (bpp == 2) { uint8_t v = px[i * 2]; d[0] = d[1] = d[2] = v; d[3] = px[i * 2 + 1]; }
            else { uint8_t idx = px[i]; if (idx == transparentIdx) { d[3] = 0; } else if (idx < palette.size()) memcpy(d, palette[idx].data(), 4); }
        } return im; };
    bool tilemapWarned = false, blendWarned = false;
    for (int fi = 0; fi < nframes; fi++) {
        const uint8_t* frameStart = r.p;
        if (r.p + 16 > r.e) { printf("aseprite: truncated at frame %d\n", fi); return 1; }
        uint32_t fsize = r.u32(); uint16_t fmagic = r.u16(), oldChunks = r.u16(), fdur = r.u16(); r.skip(2);
        uint32_t newChunks = r.u32();
        if (fmagic != 0xF1FA || fsize < 16) { printf("aseprite: bad frame header at frame %d\n", fi); return 1; }
        int nchunks = newChunks ? (int)newChunks : (oldChunks == 0xFFFF ? 0 : oldChunks);
        durations.push_back(oldChunks == 0xFFFF || fdur ? (int)fdur : 0);
        const uint8_t* frameEnd = std::min(r.e, frameStart + fsize);
        vector<Cel> cels; int seq = 0;
        for (int ci = 0; ci < nchunks && r.p + 6 <= frameEnd; ci++) {
            const uint8_t* chunkStart = r.p;
            uint32_t csize = r.u32(); uint16_t ctype = r.u16();
            const uint8_t* chunkEnd = std::min(frameEnd, chunkStart + csize);
            if (csize < 6) break;
            BR cr{r.p, chunkEnd, true};
            if (ctype == 0x2004) { // layer
                Layer L; L.flags = cr.u16(); L.type = cr.u16(); L.child = cr.u16(); cr.u16(); cr.u16(); L.blend = cr.u16(); L.opacity = cr.u8(); cr.skip(3); L.name = cr.str();
                if (L.type == 2) cr.u32();
                if (hdrFlags & 4) cr.skip(16);
                layers.push_back(L);
            } else if (ctype == 0x2018) { // tags
                int nt = cr.u16(); cr.skip(8);
                for (int ti = 0; ti < nt; ti++) {
                    int from = cr.u16(), to = cr.u16(); uint8_t dir = cr.u8(); uint16_t rep = cr.u16(); cr.skip(6); cr.skip(3); cr.skip(1); string nm = cr.str();
                    clips.push_back({nm, from, to, (int)dir, (int)rep});
                }
            } else if (ctype == 0x2019) { // palette
                cr.u32(); uint32_t first = cr.u32(), last = cr.u32(); cr.skip(8);
                if (last >= first && last < 1u << 24) { palEnsure(last); for (uint32_t pi = first; pi <= last && cr.ok; pi++) {
                    uint16_t fl = cr.u16(); uint8_t R = cr.u8(), G = cr.u8(), Bl = cr.u8(), A = cr.u8();
                    palette[pi] = {R, G, Bl, A}; if (fl & 1) cr.str(); } }
            } else if (ctype == 0x0004 || ctype == 0x0011) { // old palettes
                int npk = cr.u16(); size_t idx = 0;
                for (int pk = 0; pk < npk && cr.ok; pk++) { idx += cr.u8(); int cnt = cr.u8(); if (!cnt) cnt = 256;
                    for (int k = 0; k < cnt && cr.ok; k++) { palEnsure(idx); uint32_t R = cr.u8(), G = cr.u8(), Bl = cr.u8();
                        if (ctype == 0x0011) { R = R * 255 / 63; G = G * 255 / 63; Bl = Bl * 255 / 63; }
                        palette[idx++] = {(uint8_t)R, (uint8_t)G, (uint8_t)Bl, 255}; } }
            } else if (ctype == 0x2005) { // cel
                Cel cel; cel.layer = cr.u16(); cel.x = cr.i16(); cel.y = cr.i16(); cel.opacity = cr.u8(); cel.type = cr.u16(); cel.z = cr.i16(); cr.skip(5); cel.seq = seq++;
                if (cel.type == 0) { int w = cr.u16(), h = cr.u16();
                    if (w > 0 && h > 0 && (size_t)w * h * bpp <= (size_t)(cr.e - cr.p)) cel.im = pixelsToImg(cr.p, w, h);
                } else if (cel.type == 1) { cel.link = cr.u16(); }
                else if (cel.type == 2) { int w = cr.u16(), h = cr.u16(); size_t expect = (size_t)w * h * bpp;
#ifdef BLACK_HAS_ZLIB
                    vector<uint8_t> raw(expect);
                    uLongf dlen = (uLongf)expect;
                    int zrc = (w > 0 && h > 0) ? uncompress(raw.data(), &dlen, cr.p, (uLong)(cr.e - cr.p)) : Z_DATA_ERROR;
                    if (zrc == Z_OK && dlen == expect) cel.im = pixelsToImg(raw.data(), w, h);
                    else printf("aseprite: ! cel decompress failed (frame %d layer %d)\n", fi, cel.layer);
#else
                    printf("aseprite: compressed cels need zlib - this build was compiled without it; export JSON instead\n");
                    return 1;
#endif
                } else if (cel.type == 3) { if (!tilemapWarned) { printf("aseprite: ! tilemap cels are skipped until the tilemap batch\n"); tilemapWarned = true; } }
                cels.push_back(std::move(cel));
            }
            r.p = chunkEnd;
        }
        (void)blendWarned;
        frameCels.push_back(std::move(cels));
        r.p = frameEnd;
    }
    if (!layers.empty()) { // effective visibility through group hierarchy
        vector<char> grp;
        for (auto& L : layers) {
            bool pv = true; for (int l = 0; l < L.child && l < (int)grp.size(); l++) pv = pv && grp[l];
            L.visEff = (L.flags & 1) && pv;
            if (L.type == 1) { grp.resize(L.child + 1); grp[L.child] = L.visEff ? 1 : 0; }
            else if (L.child < (int)grp.size()) grp.resize(L.child);
        }
    }
    // resolve linked cels (by layer, recursively with a depth guard)
    std::function<Img(int, int, int)> resolveImg = [&](int fi, int layer, int depth) -> Img {
        if (fi < 0 || fi >= (int)frameCels.size() || depth > 16) return Img{};
        for (auto& c : frameCels[fi]) if (c.layer == layer && c.type != 3) {
            if (c.type == 1) return resolveImg(c.link, layer, depth + 1);
            return c.im;
        }
        return Img{};
    };
    string stem = aseSanitize(fs::path(in).stem().string());
    vector<AseFrame> frames;
    for (int fi = 0; fi < (int)frameCels.size(); fi++) {
        Img canvas; canvas.w = W; canvas.h = H; canvas.px.assign((size_t)W * H * 4, 0);
        struct Pend { const Cel* cel; Img im; };
        vector<Pend> pend;
        for (auto& c : frameCels[fi]) {
            if (c.type == 3 || c.layer < 0 || c.layer >= (int)layers.size()) continue;
            const Layer& L = layers[c.layer];
            if (L.type == 1 || L.type == 2 || !L.visEff) continue;
            Img im = (c.type == 1) ? resolveImg(c.link, c.layer, 0) : c.im;
            if (!im.w) continue;
            pend.push_back({&c, im});
        }
        std::sort(pend.begin(), pend.end(), [](const Pend& A, const Pend& Bp) {
            int oa = A.cel->layer + A.cel->z, ob = Bp.cel->layer + Bp.cel->z;
            if (oa != ob) return oa < ob;
            if (A.cel->z != Bp.cel->z) return A.cel->z < Bp.cel->z;
            return A.cel->seq < Bp.cel->seq; });
        for (auto& pd : pend) {
            const Cel& c = *pd.cel; const Layer& L = layers[c.layer];
            float op = (c.opacity / 255.f) * ((hdrFlags & 1) ? L.opacity / 255.f : 1.f);
            const Img& src = pd.im;
            for (int sy = 0; sy < src.h; sy++) for (int sx = 0; sx < src.w; sx++) {
                int dx = c.x + sx, dy = c.y + sy; if (dx < 0 || dy < 0 || dx >= canvas.w || dy >= canvas.h) continue;
                const uint8_t* s = &src.px[((size_t)sy * src.w + sx) * 4]; uint8_t* d = &canvas.px[((size_t)dy * canvas.w + dx) * 4];
                float sa = (s[3] / 255.f) * op; if (sa <= 0) continue;
                float da = d[3] / 255.f;
                float sr = s[0] / 255.f, sg = s[1] / 255.f, sb = s[2] / 255.f;
                float dr = d[0] / 255.f, dg = d[1] / 255.f, db = d[2] / 255.f, br = sr, bg = sg, bb = sb;
                if (L.blend == 1) { br = sr * dr; bg = sg * dg; bb = sb * db; }
                else if (L.blend == 2) { br = 1 - (1 - sr) * (1 - dr); bg = 1 - (1 - sg) * (1 - dg); bb = 1 - (1 - sb) * (1 - db); }
                else if (L.blend == 16) { br = std::min(sr + dr, 1.f); bg = std::min(sg + dg, 1.f); bb = std::min(sb + db, 1.f); }
                else if (L.blend != 0) { br = sr; bg = sg; bb = sb; }
                float oa = sa + da * (1 - sa); if (oa <= 0) continue;
                float outc[3] = {(br * sa + dr * da * (1 - sa)) / oa, (bg * sa + dg * da * (1 - sa)) / oa, (bb * sa + db * da * (1 - sa)) / oa};
                for (int ch = 0; ch < 3; ch++) d[ch] = (uint8_t)std::clamp(outc[ch] * 255.f + .5f, 0.f, 255.f);
                d[3] = (uint8_t)std::clamp(oa * 255.f + .5f, 0.f, 255.f);
            }
        }
        frames.push_back({stem + "_" + std::to_string(fi), canvas, fi < (int)durations.size() ? durations[fi] : 0, 0, 0});
    }
    return writeSpriteAtlas(outp, in, frames, clips, pad, fixedSize, wantNormals, nrmStrength);
}
static int cookAseprite(int c, char** v) {
    if (c < 4) { printf("usage: blackcook aseprite in.json|in.aseprite out.btex [--pad N] [--size N] [--normals] [--nrm-strength F]\n"); return 1; }
    string in = v[2], outp = v[3]; int pad = 2, fixedSize = 0; bool wantNormals = false; float nrmStrength = 2.f;
    for (int i = 4; i < c; i++) { string a = v[i];
        if (a == "--pad" && i + 1 < c) pad = atoi(v[++i]);
        else if (a == "--size" && i + 1 < c) fixedSize = atoi(v[++i]);
        else if (a == "--normals") wantNormals = true;
        else if (a == "--nrm-strength" && i + 1 < c) nrmStrength = (float)atof(v[++i]);
        else if (a.rfind("--normals=", 0) == 0) { wantNormals = true; nrmStrength = (float)atof(a.c_str() + 10); }
        else { printf("aseprite: unknown option %s\n", a.c_str()); return 1; } }
    string low = in; for (char& ch : low) ch = (char)tolower((unsigned char)ch);
    auto endsSuf = [&](const char* suf) { size_t n = strlen(suf); return low.size() >= n && low.compare(low.size() - n, n, suf) == 0; };
    vector<uint8_t> head; bool isBinary = endsSuf(".aseprite") || endsSuf(".ase");
    if (!isBinary && readBytes(in, head) && head.size() >= 6) isBinary = (head[4] | (head[5] << 8)) == 0xA5E0;
    if (isBinary) return cookAsepriteBinary(in, outp, pad, fixedSize, wantNormals, nrmStrength);
    return cookAsepriteJson(in, outp, pad, fixedSize, wantNormals, nrmStrength);
}

static int cookAtlas(int c, char** v) {
    string outp = v[2]; int pad = 2, fixedSize = 0;
    struct Fr { string name; Img im; int x = 0, y = 0; };
    vector<Fr> fr;
    for (int i = 3; i < c; i++) { string a = v[i];
        if (a == "--pad" && i + 1 < c) { pad = atoi(v[++i]); continue; }
        if (a == "--size" && i + 1 < c) { fixedSize = atoi(v[++i]); continue; }
        FILE* f = fopen(a.c_str(), "rb"); if (!f) { printf("atlas: cannot open %s\n", a.c_str()); return 1; }
        vector<uint8_t> b(fs::file_size(a)); fread(b.data(), 1, b.size(), f); fclose(f);
        Img im = decode(b.data(), b.size()); if (!im.w) { printf("atlas: cannot decode %s\n", a.c_str()); return 1; }
        fr.push_back({fs::path(a).stem().string(), im, 0, 0}); }
    if (fr.empty()) { printf("atlas: no input images\n"); return 1; }
    vector<int> order(fr.size()); for (size_t i = 0; i < order.size(); i++) order[i] = (int)i;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return fr[a].im.h > fr[b].im.h; });
    auto pow2 = [](int n) { int p = 1; while (p < n) p <<= 1; return p; };
    long long area = 0; int maxW = 0;
    for (auto& f : fr) { area += (long long)(f.im.w + pad) * (f.im.h + pad); maxW = std::max(maxW, f.im.w + pad); }
    int W = fixedSize ? fixedSize : pow2(std::max((int)ceil(sqrt((double)area)), maxW));
    auto esc = [](const string& t) { string o; for (char ch : t) { if (ch == '"' || ch == '\\') o += '\\'; o += ch; } return o; };
    while (true) {
        int x = 0, y = 0, rowH = 0;
        for (int id : order) { auto& f = fr[id]; int fw = f.im.w + pad, fh = f.im.h + pad;
            if (x + fw > W) { x = 0; y += rowH; rowH = 0; }
            f.x = x; f.y = y; x += fw; rowH = std::max(rowH, fh); }
        int Hused = y + rowH;
        if (Hused > W && !fixedSize) { W <<= 1; if (W > 16384) { printf("atlas: too large\n"); return 1; } continue; }
        if (fixedSize && Hused > fixedSize) { printf("atlas: frames overflow fixed size %d\n", fixedSize); return 1; }
        int H = fixedSize ? fixedSize : pow2(std::max(Hused, 1));
        Img out; out.w = W; out.h = H; out.px.assign((size_t)W * H * 4, 0);
        for (auto& f : fr) for (int dy = -pad; dy < f.im.h + pad; dy++) for (int dx = -pad; dx < f.im.w + pad; dx++) {
            int sx = std::min(std::max(dx, 0), f.im.w - 1), sy = std::min(std::max(dy, 0), f.im.h - 1);
            int tx = f.x + dx, ty = f.y + dy;
            if (tx < 0 || ty < 0 || tx >= W || ty >= H) continue;
            const uint8_t* s = &f.im.px[((size_t)sy * f.im.w + sx) * 4]; uint8_t* d = &out.px[((size_t)ty * W + tx) * 4];
            memcpy(d, s, 4); }
        if (!fs::path(outp).parent_path().empty()) fs::create_directories(fs::path(outp).parent_path());
        writeTex(outp, out, true, false, 32768);
        string man = outp; if (man.size() > 5 && man.substr(man.size() - 5) == ".btex") man = man.substr(0, man.size() - 5) + ".bspr"; else man += ".bspr";
        std::map<string, std::vector<std::pair<int, string>>> groups;
        for (auto& f : fr) { string base = f.name; size_t u = base.find_last_of("_-");
            bool grouped = false;
            if (u != string::npos && u + 1 < base.size()) { bool digits = true; for (size_t k2 = u + 1; k2 < base.size(); k2++) digits = digits && isdigit((unsigned char)base[k2]);
                if (digits) { groups[base.substr(0, u)].push_back({atoi(base.substr(u + 1).c_str()), f.name}); grouped = true; } }
            if (!grouped) groups[base].push_back({0, f.name}); }
        int nclips = 0; for (auto& [gn, mem] : groups) { std::sort(mem.begin(), mem.end()); if (!mem.empty()) nclips++; }
        FILE* m = fopen(man.c_str(), "wb"); if (!m) { printf("atlas: cannot write %s\n", man.c_str()); return 1; }
        fprintf(m, "{\n  \"version\": 1,\n  \"texture\": \"%s\",\n  \"width\": %d,\n  \"height\": %d,\n  \"frames\": [", esc(outp).c_str(), W, H);
        for (size_t i = 0; i < fr.size(); i++) { auto& f = fr[i];
            fprintf(m, "%s\n    {\"name\": \"%s\", \"x\": %d, \"y\": %d, \"w\": %d, \"h\": %d}", i ? "," : "", esc(f.name).c_str(), f.x, f.y, f.im.w, f.im.h); }
        fprintf(m, "\n  ],\n  \"clips\": {");
        bool firstClip = true;
        for (auto& [gname, members] : groups) { if (members.empty()) continue;
            if (!firstClip) fprintf(m, ","); firstClip = false;
            fprintf(m, "\n    \"%s\": [", esc(gname).c_str());
            for (size_t k2 = 0; k2 < members.size(); k2++) fprintf(m, "%s\"%s\"", k2 ? ", " : "", esc(members[k2].second).c_str());
            fprintf(m, "]"); }
        fprintf(m, "\n  }\n}\n"); fclose(m);
        printf("atlas -> %s (%dx%d, %zu frames, %d clips) + %s\n", outp.c_str(), W, H, fr.size(), nclips, man.c_str());
        return 0;
    }
}

// ------------------------------------------------------------------ Batch V: tilesets + Tiled tilemap import
static bool cookWriteBtset(const string& btsetPath, const string& texField, int iw, int ih, int tw, int th, int margin, int spacing, int colsIn, int firstgid, const vector<int>& solid) {
    int cols = colsIn > 0 ? colsIn : (tw > 0 ? std::max(0, (iw - margin + spacing) / (tw + spacing)) : 0);
    int rows = th > 0 ? std::max(0, (ih - margin + spacing) / (th + spacing)) : 0;
    if (!fs::path(btsetPath).parent_path().empty()) fs::create_directories(fs::path(btsetPath).parent_path());
    FILE* m = fopen(btsetPath.c_str(), "wb"); if (!m) return false;
    fprintf(m, "{\n  \"version\": 1,\n  \"texture\": \"%s\",\n  \"w\": %d,\n  \"h\": %d,\n  \"imageW\": %d,\n  \"imageH\": %d,\n  \"tileW\": %d,\n  \"tileH\": %d,\n  \"margin\": %d,\n  \"spacing\": %d,\n  \"cols\": %d,\n  \"rows\": %d,\n  \"count\": %d,\n  \"firstgid\": %d,\n  \"solid\": [", jsonEsc(texField).c_str(), iw, ih, iw, ih, tw, th, margin, spacing, cols, rows, cols * rows, firstgid);
    for (size_t i = 0; i < solid.size(); i++) fprintf(m, "%s%d", i ? ", " : "", solid[i]);
    fprintf(m, "]\n}\n"); fclose(m);
    return true;
}
static int cookTileset(int c, char** v) {
    if (c < 4) { printf("usage: blackcook tileset in.png out.btex --tile WxH [--margin N] [--spacing N] [--solid a,b]  (solid = 0-based local tile indices)\n"); return 1; }
    string in = v[2], outp = v[3]; int tw = 16, th = 16, margin = 0, spacing = 0; vector<int> solid;
    for (int i = 4; i < c; i++) { string a = v[i];
        if (a == "--tile" && i + 1 < c) { if (sscanf(v[++i], "%dx%d", &tw, &th) < 2) th = tw; }
        else if (a == "--margin" && i + 1 < c) margin = atoi(v[++i]);
        else if (a == "--spacing" && i + 1 < c) spacing = atoi(v[++i]);
        else if (a == "--solid" && i + 1 < c) { const char* p = v[++i]; while (*p) { char* nx = nullptr; long val = strtol(p, &nx, 10); if (nx == p) break; solid.push_back((int)val); p = (*nx == ',') ? nx + 1 : nx; } }
        else { printf("tileset: unknown option %s\n", a.c_str()); return 1; } }
    vector<uint8_t> b; if (!readBytes(in, b)) { printf("tileset: cannot read %s\n", in.c_str()); return 1; }
    Img im = decode(b.data(), b.size()); if (!im.w) { printf("tileset: cannot decode %s\n", in.c_str()); return 1; }
    writeTex(outp, im, true, false, 32768);
    string man = outp; if (man.size() > 5 && man.substr(man.size() - 5) == ".btex") man = man.substr(0, man.size() - 5) + ".btset"; else man += ".btset";
    if (!cookWriteBtset(man, outp, im.w, im.h, tw, th, margin, spacing, 0, 1, solid)) { printf("tileset: cannot write %s\n", man.c_str()); return 1; }
    int cols = tw > 0 ? std::max(0, (im.w - margin + spacing) / (tw + spacing)) : 0;
    printf("tileset %s -> %s + %s (%dx%d tiles of %dx%d)\n", in.c_str(), outp.c_str(), man.c_str(), cols, th > 0 ? std::max(0, (im.h - margin + spacing) / (th + spacing)) : 0, tw, th);
    return 0;
}
static uint32_t tileCookMasked(int r) { return (uint32_t)r & 0x1FFFFFFFu; }
static bool tileCookFilled(const vector<int>& g, int W, int H, int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= W || cy >= H) return false;
    size_t i = (size_t)cy * (size_t)W + (size_t)cx;
    return i < g.size() && tileCookMasked(g[i]) != 0;
}
static int tileCookVariant(const vector<int>& g, int W, int H, int cx, int cy, int base, int mode) {
    static int blobRank[256]; static bool blobInit = false;
    if (!blobInit) { blobInit = true; int rank = 0;
        for (int m = 0; m < 256; m++) { bool N = m & 1, E = m & 2, S = m & 4, Wd = m & 8, NE = m & 16, NW = m & 32, SE = m & 64, SW = m & 128;
            bool valid = (!NE || (N && E)) && (!NW || (N && Wd)) && (!SE || (S && E)) && (!SW || (S && Wd));
            blobRank[m] = valid ? rank++ : -1; } }
    auto F = [&](int dx, int dy) { return tileCookFilled(g, W, H, cx + dx, cy + dy); };
    bool N = F(0, -1), E = F(1, 0), S = F(0, 1), Wd = F(-1, 0);
    if (mode == 1) {
        int m = (N ? 1 : 0) | (E ? 2 : 0) | (S ? 4 : 0) | (Wd ? 8 : 0);
        if (N && E && F(1, -1)) m |= 16;
        if (N && Wd && F(-1, -1)) m |= 32;
        if (S && E && F(1, 1)) m |= 64;
        if (S && Wd && F(-1, 1)) m |= 128;
        int r = blobRank[m];
        return r >= 0 ? base + r : base;
    }
    int m = (N ? 1 : 0) | (E ? 2 : 0) | (S ? 4 : 0) | (Wd ? 8 : 0);
    return base + m;
}
static int tileCookRules(vector<int>& g, int W, int H, const nlohmann::ordered_json& rules) {
    nlohmann::ordered_json arr = rules.is_array() ? rules : (rules.contains("rules") && rules["rules"].is_array() ? rules["rules"] : nlohmann::ordered_json::array());
    vector<int> solidSet;
    if (rules.is_object() && rules.contains("solid") && rules["solid"].is_array()) for (auto& e2 : rules["solid"]) if (e2.is_number()) solidSet.push_back(e2.get<int>());
    auto filled = [&](const std::vector<int>& gg, int cx, int cy) -> bool {
        if (cx < 0 || cy < 0 || cx >= W || cy >= H) return false;
        size_t i = (size_t)cy * (size_t)W + (size_t)cx; if (i >= gg.size()) return false;
        uint32_t m = tileCookMasked(gg[i]); if (!m) return false;
        if (!solidSet.empty()) return std::find(solidSet.begin(), solidSet.end(), (int)m) != solidSet.end();
        return true; };
    std::vector<int> src = g; int changed = 0;
    static const char* KEYS[8] = {"N", "E", "S", "W", "NE", "NW", "SE", "SW"};
    static const int DX[8] = {0, 1, 0, -1, 1, -1, 1, -1}, DY[8] = {-1, 0, 1, 0, -1, -1, 1, 1};
    for (int cy = 0; cy < H; cy++) for (int cx = 0; cx < W; cx++) {
        size_t idx = (size_t)cy * (size_t)W + (size_t)cx; if (idx >= src.size()) continue;
        uint32_t cur = tileCookMasked(src[idx]);
        for (auto& r : arr) {
            if (!r.is_object()) continue;
            if (r.contains("base") && r["base"].is_number() && cur != tileCookMasked(r["base"].get<int>())) continue;
            if (!(r.contains("tile") && r["tile"].is_number())) continue;
            const auto& when = r.contains("when") ? r["when"] : nlohmann::ordered_json::object();
            bool ok = true;
            if (when.is_object()) for (int k = 0; k < 8; k++) { auto it2 = when.find(KEYS[k]); if (it2 == when.end()) continue; bool want; if (it2->is_boolean()) want = it2->get<bool>(); else if (it2->is_number()) want = it2->get<int>() != 0; else continue; if (filled(src, cx + DX[k], cy + DY[k]) != want) { ok = false; break; } }
            if (ok) { int nv = r["tile"].get<int>(); if (g[idx] != nv) { g[idx] = nv; changed++; } break; }
        }
    }
    return changed;
}
static int cookTilemap(int c, char** v) {
    if (c < 4) { printf("usage: blackcook tilemap in.json out.btile [--layer N] [--autotile cardinal16|blob47] [--base GID] [--rules rules.json]\n"); return 1; }
    string in = v[2], outp = v[3]; int layerSel = 0, autotileMode = -1, baseGid = -1; string rulesPath;
    for (int i = 4; i < c; i++) { string a = v[i];
        if (a == "--layer" && i + 1 < c) layerSel = atoi(v[++i]);
        else if (a == "--autotile" && i + 1 < c) { string m = v[++i]; autotileMode = m == "blob47" ? 1 : 0; }
        else if (a == "--base" && i + 1 < c) baseGid = atoi(v[++i]);
        else if (a == "--rules" && i + 1 < c) rulesPath = v[++i];
        else { printf("tilemap: unknown option %s\n", a.c_str()); return 1; } }
    vector<uint8_t> b; if (!readBytes(in, b)) { printf("tilemap: cannot read %s\n", in.c_str()); return 1; }
    using OJ = nlohmann::ordered_json;
    OJ j = OJ::parse(b.begin(), b.end(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) { printf("tilemap: %s is not a Tiled JSON map\n", in.c_str()); return 1; }
    auto getI = [](const OJ& o, const char* k, int dflt) { return o.is_object() && o.contains(k) && o[k].is_number() ? o[k].get<int>() : dflt; };
    auto getS = [](const OJ& o, const char* k, const char* dflt) { return o.is_object() && o.contains(k) && o[k].is_string() ? o[k].get<string>() : string(dflt); };
    string orientTiled = getS(j, "orientation", "orthogonal");
    string staggerAxis = getS(j, "staggeraxis", "y");
    string orientOut = orientTiled == "isometric" ? "isometric" : orientTiled == "hexagonal" ? (staggerAxis == "x" ? "hexagonal-flat" : "hexagonal-pointy") : orientTiled == "staggered" ? "staggered" : "orthogonal";
    OJ tsj = OJ::object();
    if (j.contains("tilesets") && j["tilesets"].is_array() && !j["tilesets"].empty()) tsj = j["tilesets"][0];
    string tsImage = getS(tsj, "image", "");
    if (tsImage.empty()) { printf("tilemap: first tileset has no embedded image (external .tsx tilesets are not supported - embed the image in Tiled)\n"); return 1; }
    int firstgid = getI(tsj, "firstgid", 1);
    int ttw = getI(tsj, "tilewidth", getI(j, "tilewidth", 16)), tth = getI(tsj, "tileheight", getI(j, "tileheight", 16));
    int tmargin = getI(tsj, "margin", 0), tspacing = getI(tsj, "spacing", 0), tcols = getI(tsj, "columns", 0);
    OJ layer = OJ::object(); int tileLayerIdx = 0; bool foundLayer = false;
    if (j.contains("layers") && j["layers"].is_array()) for (auto& L : j["layers"]) {
        if (!L.is_object() || getS(L, "type", "") != "tilelayer") continue;
        if (tileLayerIdx == layerSel) { layer = L; foundLayer = true; break; }
        tileLayerIdx++; }
    if (!foundLayer) { printf("tilemap: no tile layer at index %d\n", layerSel); return 1; }
    int W = getI(layer, "width", getI(j, "width", 0)), H = getI(layer, "height", getI(j, "height", 0));
    if (W <= 0 || H <= 0) { printf("tilemap: bad map size %dx%d\n", W, H); return 1; }
    vector<int> data;
    if (layer.contains("data") && layer["data"].is_array()) for (auto& e2 : layer["data"]) {
        if (!e2.is_number()) { data.push_back(0); continue; }
        uint32_t uv = e2.is_number_unsigned() ? (uint32_t)e2.get<uint64_t>() : (uint32_t)e2.get<int64_t>();
        int32_t sv; memcpy(&sv, &uv, 4); data.push_back((int)sv); }
    else if (layer.contains("data") && layer["data"].is_string()) {
        string enc = getS(layer, "encoding", "");
        string ds = layer["data"].get<string>();
        if (enc == "base64") { printf("tilemap: base64 layer data is not supported - re-export from Tiled with CSV encoding\n"); return 1; }
        const char* p = ds.c_str();
        while (*p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ',') p++; if (!*p) break; char* nx = nullptr; long val = strtol(p, &nx, 10); if (nx == p) break; uint32_t uv = (uint32_t)val; int32_t sv; memcpy(&sv, &uv, 4); data.push_back((int)sv); p = nx; }
    } else { printf("tilemap: layer has no data array\n"); return 1; }
    data.resize((size_t)W * H, 0);
    float cellW = ttw / 100.f, cellH = tth / 100.f;
    int hexSide = getI(j, "hexsidelength", 0);
    fs::path outPath(outp);
    string tsStem = outPath.stem().string() + "_tileset";
    fs::path tsDir = outPath.parent_path();
    string btsetField = (tsDir / (tsStem + ".btset")).string();
    string btexField = (tsDir / (tsStem + ".btex")).string();
    {
        fs::path imgPath = fs::path(in).parent_path() / tsImage;
        vector<uint8_t> ib;
        if (readBytes(imgPath.string(), ib)) {
            Img im = decode(ib.data(), ib.size());
            if (im.w) {
                writeTex(btexField, im, true, false, 32768);
                cookWriteBtset(btsetField, btexField, im.w, im.h, ttw, tth, tmargin, tspacing, tcols, firstgid, {});
            } else printf("tilemap: ! cannot decode tileset image %s\n", imgPath.string().c_str());
        } else printf("tilemap: ! tileset image not found: %s (run blackcook tileset there or fix the path)\n", imgPath.string().c_str());
    }
    if (!rulesPath.empty()) {
        vector<uint8_t> rb; OJ rj = OJ::object(); bool okr = false;
        if (readBytes(rulesPath, rb)) { rj = OJ::parse(rb.begin(), rb.end(), nullptr, false); okr = !rj.is_discarded(); }
        if (!okr) { printf("tilemap: cannot parse rules %s\n", rulesPath.c_str()); return 1; }
        int changed = tileCookRules(data, W, H, rj);
        printf("tilemap: rules changed %d tiles\n", changed);
    }
    if (autotileMode >= 0) {
        int base = baseGid >= 0 ? baseGid : firstgid;
        vector<int> srcD = data; int nset = 0;
        for (int cy = 0; cy < H; cy++) for (int cx = 0; cx < W; cx++) { size_t i = (size_t)cy * W + cx; if (!tileCookFilled(srcD, W, H, cx, cy)) continue; data[i] = tileCookVariant(srcD, W, H, cx, cy, base, autotileMode); nset++; }
        printf("tilemap: autotiled %d tiles (%s, base gid %d)\n", nset, autotileMode == 1 ? "blob47" : "cardinal16", base);
    }
    if (!tsDir.empty()) fs::create_directories(tsDir);
    FILE* m = fopen(outp.c_str(), "wb"); if (!m) { printf("tilemap: cannot write %s\n", outp.c_str()); return 1; }
    fprintf(m, "{\n  \"version\": 1,\n  \"source\": \"tiled\",\n  \"tileset\": \"%s\",\n  \"orientation\": \"%s\",\n  \"gridW\": %d,\n  \"gridH\": %d,\n  \"tilePxW\": %d,\n  \"tilePxH\": %d,\n  \"cellW\": %.6g,\n  \"cellH\": %.6g,\n  \"hexSide\": %d,\n  \"firstgid\": %d,\n  \"data\": [", jsonEsc(btsetField).c_str(), orientOut.c_str(), W, H, ttw, tth, cellW, cellH, hexSide, firstgid);
    for (size_t i = 0; i < data.size(); i++) fprintf(m, "%s%d", i ? ", " : "", data[i]);
    fprintf(m, "]\n}\n"); fclose(m);
    printf("tilemap %s -> %s (%s, %dx%d, tileset %s)\n", in.c_str(), outp.c_str(), orientOut.c_str(), W, H, btsetField.c_str());
    return 0;
}

int main(int c, char** v) {
    if (c >= 4 && string(v[1]) == "model") { string low = v[2]; for (char& ch : low) ch = (char)tolower((unsigned char)ch); auto ends = [&](const string& suf) { return low.size() >= suf.size() && low.compare(low.size() - suf.size(), suf.size(), suf) == 0; }; if (ends(".fbx") || ends(".usda") || ends(".usd") || ends(".usdc")) { int rc = cookFbxUsd(c, v); if (!rc) writeMeta(v[2], v[3], "model"); return rc; } int rc = cookModel(c, v); if (!rc) writeMeta(v[2], v[3], "model"); return rc; }
    if (c >= 3 && string(v[1]) == "atlas") { int rc = cookAtlas(c, v); return rc; }
    if (c >= 4 && string(v[1]) == "tileset") { int rc = cookTileset(c, v); if (!rc) writeMeta(v[2], v[3], "tileset"); return rc; }
    if (c >= 4 && string(v[1]) == "tilemap") { int rc = cookTilemap(c, v); if (!rc) writeMeta(v[2], v[3], "tilemap"); return rc; }
    if (c >= 4 && string(v[1]) == "aseprite") { int rc = cookAseprite(c, v); return rc; }
    if (c >= 3 && string(v[1]) == "check") { return cookCheck(c, v); }
    if (c >= 4 && string(v[1]) == "video") { int rc = cookVideo(c, v); if (!rc) writeMeta(v[2], v[3], "video"); return rc; }
    if (c >= 5 && string(v[1]) == "texture") { FILE* f = fopen(v[2], "rb"); if (!f) return 1; vector<uint8_t> b(fs::file_size(v[2])); fread(b.data(), 1, b.size(), f); fclose(f); string k = v[4]; string outp = v[3]; Img im = decode(b.data(), b.size()); if (outp.size() > 5 && outp.substr(outp.size() - 5) == ".ktx2") writeKtx2(v[3], im, k == "col", k == "nrm", c > 5 ? atoi(v[5]) : 1024); else if (k == "sprnrm") { float st = c > 5 ? (float)atof(v[5]) : 2.f; writeTex(v[3], spriteNormals(im, st), false, true, c > 6 ? atoi(v[6]) : 4096); } else writeTex(v[3], im, k == "col", k == "nrm", c > 5 ? atoi(v[5]) : 1024); writeMeta(v[2], v[3], "texture"); printf("%s -> %s (%.0f KB)\n", v[2], v[3], fs::file_size(v[3]) / 1e3); return 0; }
    printf("blackcook model in.glb out.bmdl [--tris N] [--texmax N] [--anim clips.glb] [--skip Node] [--node Name] [--scale S]\nblackcook model in.fbx|in.usda out.bmdl [--tris N] [--scale S]  (ASCII FBX/USD geometry)\nblackcook texture in.png out.btex|out.ktx2 col|nrm|orm [max]\nblackcook video framesDir|in.gif|in.png|in.mp4|in.webm out.bvid [fps] [maxWidth]  (video files need ffmpeg on PATH; audio -> out.bvid.wav)\nblackcook atlas out.btex in.png... [--pad N] [--size N]  (packs a sprite atlas + .bspr manifest: frames + auto clips by name prefix)\nblackcook aseprite in.json|in.aseprite out.btex [--pad N] [--size N]  (Aseprite export -> atlas + tag clips; binary needs zlib)\nblackcook texture in.png out.btex sprnrm [strength] [maxDim]  (sprite normal map from luminance*alpha height)\nblackcook check [--normals] file.png|file.btex\nblackcook tileset in.png out.btex --tile WxH [--margin N] [--spacing N] [--solid a,b]  (tileset atlas + .btset manifest)\nblackcook tilemap in.json out.btile [--layer N] [--autotile cardinal16|blob47] [--base GID] [--rules rules.json]  (Tiled JSON -> .btile + tileset)\n"); return 1;
}
