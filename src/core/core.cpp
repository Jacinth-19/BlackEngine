#include "core/core.h"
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
static std::string resolve(const std::string& p) { return p.rfind("engine/", 0) == 0 ? vfs().engineDir + "/" + p.substr(7) : vfs().projectDir + "/" + p; }
bool readFile(const std::string& path, std::vector<uint8_t>& out) {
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
