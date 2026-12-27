// Black Engine - logging, virtual file system, timing
#pragma once
#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <cstdint>
#include <functional>
namespace blk {
struct LogLine { int level; std::string text; double time; };         // 0 info, 1 warn, 2 error, 3 script
void logf(int level, const char* fmt, ...);
#define LOGI(...) ::blk::logf(0, __VA_ARGS__)
#define LOGW(...) ::blk::logf(1, __VA_ARGS__)
#define LOGE(...) ::blk::logf(2, __VA_ARGS__)
std::deque<LogLine>& logLines(); std::mutex& logMutex();
double now();
// "engine/..." resolves to the engine content dir, everything else to the project's content dir (APK assets on Android).
struct Vfs { std::string engineDir, projectDir; void* assetManager = nullptr; std::string writeDir; };
Vfs& vfs();
bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool bundleMount(const std::string& path, const std::string& key = ""); // Batch FI: mount a .jbundle (content/<rel> lookups consult it first)
bool bundleRead(const std::string& relPath, std::vector<uint8_t>& out);  // try mounted bundles by project-relative path
std::string dataPath(const std::string& rel);                            // Batch FI: per-user data:// location resolved ("" if not data://)
std::string readText(const std::string& path);
bool writeText(const std::string& path, const std::string& text);     // project content (desktop)
}
