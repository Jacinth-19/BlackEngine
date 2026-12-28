#include "core/core.h"
#include <cstring>
#include <cstdarg>
#include <cstdio>
#include <chrono>
#ifdef __ANDROID__
#include <android/log.h>
#include <android/asset_manager.h>
#endif
namespace blk {
std::deque<LogLine>& logLines() { static std::deque<LogLine> l; return l; }
std::mutex& logMutex() { static std::mutex m; return m; }
double now() { static auto t0 = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
void logf(int lv, const char* fmt, ...) {
    char b[2048]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
#ifdef __ANDROID__
    __android_log_write(lv == 2 ? ANDROID_LOG_ERROR : lv == 1 ? ANDROID_LOG_WARN : ANDROID_LOG_INFO, "BlackEngine", b);
#else
    fprintf(lv == 2 ? stderr : stdout, "%s%s\n", lv == 2 ? "[error] " : lv == 1 ? "[warn] " : "", b); fflush(stdout);
#endif
    std::lock_guard<std::mutex> g(logMutex()); auto& l = logLines(); l.push_back({lv, b, now()}); while (l.size() > 2000) l.pop_front();
}
Vfs& vfs() { static Vfs v; return v; }
std::string dataPath(const std::string& rel) { // Batch FI: data:// -> per-user dir (~/.local/share/blackengine/<project>/)
    if (rel.rfind("data://", 0) != 0) return "";
    std::string home; if (const char* h = getenv("HOME")) home = h;
    std::string proj; { std::string pd = vfs().projectDir; size_t b = pd.find_last_of("/"); proj = b == std::string::npos ? "game" : pd.substr(b + 1); if (proj == "content") { std::string p2 = pd.substr(0, b); size_t b2 = p2.find_last_of("/"); proj = b2 == std::string::npos ? p2 : p2.substr(b2 + 1); } }
    std::string sub = rel.substr(7);
    return home + "/.local/share/blackengine/" + proj + (sub.empty() || sub[0] == '/' ? sub : "/" + sub); }
static std::string resolve(const std::string& p) { std::string dp = dataPath(p); if (!dp.empty()) return dp; if (!p.empty() && p[0] == '/') return p; if (p.size() > 2 && p[1] == ':' && (p[2] == '/' || p[2] == '\\')) return p; return p.rfind("engine/", 0) == 0 ? vfs().engineDir + "/" + p.substr(7) : vfs().projectDir + "/" + p; } /* Batch FK: absolute paths pass through (level-stored abs model paths, editor absolute writes) */
// ---- Batch FI: .jbundle content bundles (signed CRC + optional XOR scramble) ----
struct BundleFile { std::string name; uint64_t off = 0, len = 0; uint32_t crc = 0; };
struct BundleMount { std::vector<uint8_t> bytes; std::vector<BundleFile> files; uint32_t keyHash = 0; };
static std::vector<BundleMount>& bundles() { static std::vector<BundleMount> b; return b; }
static uint32_t fnv1a(const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) { h ^= c; h *= 16777619u; } return h; }
static uint32_t crc32Of(const uint8_t* d, size_t n) { static uint32_t tab[256]; static bool init = false; if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; tab[i] = c; } init = true; } uint32_t c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = tab[(c ^ d[i]) & 0xFF] ^ (c >> 8); return c ^ 0xFFFFFFFFu; }
static uint8_t bundleXor(uint32_t kh, uint64_t i) { uint32_t x = kh ^ (uint32_t)(i * 2654435761ull); x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15; return (uint8_t)(x >> 24); }
bool bundleMount(const std::string& path, const std::string& key) {
    std::vector<uint8_t> b; { FILE* f = fopen(path.c_str(), "rb"); if (!f) return false; fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET); b.resize(std::max<long>(sz, 0)); if (sz > 0 && fread(b.data(), 1, sz, f) != (size_t)sz) { fclose(f); return false; } fclose(f); }
    if (b.size() < 12 || memcmp(b.data(), "JBND", 4)) return false;
    uint32_t ver, count; memcpy(&ver, b.data() + 4, 4); memcpy(&count, b.data() + 8, 4);
    if (ver != 1) return false;
    BundleMount m; m.bytes = std::move(b); m.keyHash = key.empty() ? 0 : fnv1a(key);
    size_t o = 12;
    auto rd32 = [&](size_t at) -> uint32_t { uint32_t v = 0; if (at + 4 <= m.bytes.size()) memcpy(&v, m.bytes.data() + at, 4); return v; };
    auto rd64 = [&](size_t at) -> uint64_t { uint64_t v = 0; if (at + 8 <= m.bytes.size()) memcpy(&v, m.bytes.data() + at, 8); return v; };
    for (uint32_t i = 0; i < count; i++) { if (o + 2 > m.bytes.size()) return false; uint16_t nl; memcpy(&nl, m.bytes.data() + o, 2); o += 2; if (o + nl + 20 > m.bytes.size()) return false; BundleFile bf; bf.name.assign((const char*)m.bytes.data() + o, nl); o += nl; bf.off = rd64(o); bf.len = rd64(o + 8); bf.crc = rd32(o + 16); o += 20; m.files.push_back(bf); }
    bundles().push_back(std::move(m)); return true; }
bool bundleRead(const std::string& relPath, std::vector<uint8_t>& out) {
    std::string rel = relPath; for (char& c : rel) if (c == '\\') c = '/';
    std::string pd = vfs().projectDir; if (rel.rfind(pd + "/", 0) == 0) rel = rel.substr(pd.size() + 1);
    for (auto& m : bundles()) for (auto& bf : m.files) {
        if (bf.name != rel && !(rel.size() > bf.name.size() && rel.compare(rel.size() - bf.name.size(), bf.name.size(), bf.name) == 0 && rel[rel.size() - bf.name.size() - 1] == '/')) continue;
        if (bf.off + bf.len > m.bytes.size()) return false;
        out.assign(m.bytes.begin() + (size_t)bf.off, m.bytes.begin() + (size_t)bf.off + (size_t)bf.len);
        if (m.keyHash) for (size_t i = 0; i < out.size(); i++) out[i] ^= bundleXor(m.keyHash, bf.off + i);
        if (crc32Of(out.data(), out.size()) != bf.crc) { out.clear(); return false; }
        return true; }
    return false; }
bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    if (bundleRead(path, out)) return true; // Batch FI: mounted .jbundle consulted first
#ifdef __ANDROID__
    std::string ap = path.rfind("engine/", 0) == 0 ? path : "content/" + path; if (path == "black.project.json") ap = path;
    AAsset* a = AAssetManager_open((AAssetManager*)vfs().assetManager, ap.c_str(), AASSET_MODE_BUFFER); if (!a) return false;
    out.resize(AAsset_getLength(a)); size_t n = 0; while (n < out.size()) { int r = AAsset_read(a, out.data() + n, out.size() - n); if (r <= 0) break; n += r; } AAsset_close(a); return n == out.size();
#else
    std::string rp = path == "black.project.json" ? vfs().projectDir + "/../black.project.json" : resolve(path); FILE* f = fopen(rp.c_str(), "rb"); if (!f) return false; fseek(f, 0, SEEK_END); out.resize(ftell(f)); fseek(f, 0, SEEK_SET); size_t n = fread(out.data(), 1, out.size(), f); fclose(f); return n == out.size();
#endif
}
std::string readText(const std::string& p) { std::vector<uint8_t> b; if (!readFile(p, b)) return ""; return std::string(b.begin(), b.end()); }
bool writeText(const std::string& p, const std::string& t) { FILE* f = fopen(resolve(p).c_str(), "wb"); if (!f) return false; fwrite(t.data(), 1, t.size(), f); fclose(f); return true; }
}
