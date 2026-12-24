// Black Engine - platform services: local backend + Steam routing (see platform.h).
#include "runtime/platform.h"
#include "runtime/world.h"
#include "core/core.h"
#include <map>
#include <filesystem>
#include <cstdio>
namespace fs = std::filesystem;
namespace blk {
static bool gSteam = false;
static std::string gAppName, gRichPresence;
static std::map<int, bool> gAch;
static std::map<std::string, float> gStats;
static bool gDirty = false;
static double gSaveAt = 0;
static std::string saveDir() { std::string d = vfs().writeDir; if (d.empty()) d = "."; return d; }
static std::string platPath() { return saveDir() + "/platform.json"; }
static std::string cloudDir() { return saveDir() + "/cloud"; }
static void localLoad() {
    FILE* f = fopen(platPath().c_str(), "rb");
    if (!f) return;
    std::string s; char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    fclose(f);
    auto j = json::parse(s, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return;
    if (j.contains("achievements") && j["achievements"].is_object()) for (auto& [k, v] : j["achievements"].items()) gAch[atoi(k.c_str())] = v.value("unlocked", false);
    if (j.contains("stats") && j["stats"].is_object()) for (auto& [k, v] : j["stats"].items()) if (v.is_number()) gStats[k] = v.get<float>();
    if (j.contains("user") && j["user"].is_string()) gRichPresence = j["user"].get<std::string>();
}
static void localSave() {
    json j; j["app"] = gAppName; j["user"] = gRichPresence;
    json a = json::object(); for (auto& [id, on] : gAch) a[std::to_string(id)] = {{"unlocked", on}};
    j["achievements"] = a;
    json st = json::object(); for (auto& [k, v] : gStats) st[k] = v;
    j["stats"] = st;
    FILE* f = fopen(platPath().c_str(), "wb");
    if (f) { std::string s = j.dump(2); fwrite(s.data(), 1, s.size(), f); fclose(f); }
    gDirty = false;
}
void platformInit(const std::string& appName) {
    gAppName = appName;
#ifdef BLACK_HAS_STEAMWORKS
    gSteam = steamBackendInit(appName);
    if (gSteam) LOGI("[platform] Steamworks backend active (app %s)", appName.c_str());
#else
    gSteam = false;
#endif
    localLoad();
    if (!gSteam) LOGI("[platform] local backend (app %s); achievements/stats in %s", appName.c_str(), platPath().c_str());
}
void platformUpdate(float dt) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamBackendUpdate();
#endif
    if (gDirty) { gSaveAt += dt; if (gSaveAt > 1.f) { gSaveAt = 0; localSave(); } }
}
bool platformAvailable() { return gSteam; }
const char* platformBackendName() { return gSteam ? "steam" : "local"; }
void platformSetAchievement(int id, bool unlocked) {
    gAch[id] = unlocked; gDirty = true;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamSetAchievement(id, unlocked);
#endif
}
bool platformGetAchievement(int id) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamGetAchievement(id);
#endif
    auto it = gAch.find(id); return it != gAch.end() && it->second;
}
void platformSetStat(const std::string& name, float v) {
    gStats[name] = v; gDirty = true;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamSetStat(name, v);
#endif
}
float platformGetStat(const std::string& name) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamGetStat(name);
#endif
    auto it = gStats.find(name); return it == gStats.end() ? 0 : it->second;
}
void platformRichPresence(const std::string& text) {
    gRichPresence = text; gDirty = true;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamRichPresence(text);
#endif
}
const char* platformUserName() {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamUserName();
#endif
    static const char* localName = "LocalPlayer";
    return localName;
}
bool platformOverlayEnabled() {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamOverlayEnabled();
#endif
    return false;
}
void platformOpenOverlay() {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamOpenOverlay();
#endif
}
bool platformCloudWrite(const std::string& name, const std::vector<uint8_t>& data) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamCloudWrite(name, data);
#endif
    std::error_code ec;
    fs::create_directories(cloudDir(), ec);
    FILE* f = fopen((cloudDir() + "/" + name).c_str(), "wb");
    if (!f) return false;
    fwrite(data.data(), 1, data.size(), f); fclose(f);
    return true;
}
bool platformCloudRead(const std::string& name, std::vector<uint8_t>& out) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamCloudRead(name, out);
#endif
    FILE* f = fopen((cloudDir() + "/" + name).c_str(), "rb");
    if (!f) return false;
    out.clear(); uint8_t buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.insert(out.end(), buf, buf + n);
    fclose(f);
    return true;
}
bool platformCloudExists(const std::string& name) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamCloudExists(name);
#endif
    return fs::exists(cloudDir() + "/" + name);
}
bool platformQuitRequested() {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamQuitRequested();
#endif
    return false;
}
}
