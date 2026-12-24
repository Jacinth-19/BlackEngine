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
struct AchState { bool unlocked = false; float cur = 0, max = 0; };
static std::map<std::string, AchState> gAch;
static std::map<std::string, std::pair<std::string, std::string>> gAchDefs; // id -> {name, desc}
static std::map<std::string, int> gBoards; // board -> best score (local store; see leaderboard note below)
static std::map<std::string, float> gStats;
static bool gDirty = false;
static double gSaveAt = 0;
static std::string saveDir() { std::string d = vfs().writeDir; if (d.empty() && !vfs().projectDir.empty()) d = (fs::path(vfs().projectDir).parent_path() / "saved").string(); if (d.empty()) d = "."; return d; } // editor does not set writeDir; derive the same <project>/saved the player uses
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
    if (j.contains("achievements") && j["achievements"].is_object()) for (auto& [k, v] : j["achievements"].items()) { AchState s; if (v.is_object()) { s.unlocked = v.value("unlocked", false); s.cur = v.value("cur", 0.f); s.max = v.value("max", 0.f); } else if (v.is_boolean()) s.unlocked = v.get<bool>(); gAch[k] = s; }
    if (j.contains("achievementDefs") && j["achievementDefs"].is_object()) for (auto& [k, v] : j["achievementDefs"].items()) if (v.is_object()) gAchDefs[k] = {v.value("name", ""), v.value("desc", "")};
    if (j.contains("leaderboards") && j["leaderboards"].is_object()) for (auto& [k, v] : j["leaderboards"].items()) if (v.is_number()) gBoards[k] = v.get<int>();
    if (j.contains("stats") && j["stats"].is_object()) for (auto& [k, v] : j["stats"].items()) if (v.is_number()) gStats[k] = v.get<float>();
    if (j.contains("user") && j["user"].is_string()) gRichPresence = j["user"].get<std::string>();
}
static void localSave() {
    json j; j["app"] = gAppName; j["user"] = gRichPresence;
    json a = json::object(); for (auto& [id, s] : gAch) { json o = {{"unlocked", s.unlocked}}; if (s.max > 0) { o["cur"] = s.cur; o["max"] = s.max; } a[id] = o; }
    j["achievements"] = a;
    json df = json::object(); for (auto& [id, nd] : gAchDefs) df[id] = {{"name", nd.first}, {"desc", nd.second}};
    j["achievementDefs"] = df;
    json bd = json::object(); for (auto& [k, v] : gBoards) bd[k] = v;
    j["leaderboards"] = bd;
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
void platformFlush() { if (gDirty) localSave(); }
void platformUpdate(float dt) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamBackendUpdate();
#endif
    if (gDirty) { gSaveAt += dt; if (gSaveAt > 1.f) { gSaveAt = 0; localSave(); } }
}
bool platformAvailable() { return gSteam; }
const char* platformBackendName() { return gSteam ? "steam" : "local"; }
void platformSetAchievement(int id, bool unlocked) {
    gAch[std::to_string(id)].unlocked = unlocked; gDirty = true;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamSetAchievement(id, unlocked);
#endif
}
bool platformGetAchievement(int id) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamGetAchievement(id);
#endif
    auto it = gAch.find(std::to_string(id)); return it != gAch.end() && it->second.unlocked;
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
// -- string achievements / definitions / progress --------------------------
void platformDefineAchievement(const std::string& id, const std::string& name, const std::string& desc) {
    if (id.empty()) return;
    gAchDefs[id] = {name, desc}; gAch[id]; gDirty = true; // ensure a state row exists
}
void platformSetAchievementS(const std::string& id, bool unlocked) {
    if (id.empty()) return;
    gAch[id].unlocked = unlocked; gDirty = true;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamSetAchievementS(id, unlocked);
#endif
}
bool platformGetAchievementS(const std::string& id) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamGetAchievementS(id);
#endif
    auto it = gAch.find(id); return it != gAch.end() && it->second.unlocked;
}
void platformAchievementProgress(const std::string& id, float current, float max) {
    if (id.empty()) return;
    auto& s = gAch[id]; s.cur = current; s.max = max; gDirty = true;
    if (max > 0 && current >= max && !s.unlocked) platformSetAchievementS(id, true);
}
bool platformAchievementProgressGet(const std::string& id, float& current, float& max) {
    auto it = gAch.find(id); if (it == gAch.end()) return false;
    current = it->second.cur; max = it->second.max; return true;
}
static std::vector<std::string> achIds() {
    std::vector<std::string> ids;
    for (auto& kv : gAchDefs) ids.push_back(kv.first);
    for (auto& kv : gAch) if (!gAchDefs.count(kv.first)) ids.push_back(kv.first);
    return ids;
}
int platformAchievementCount() { return (int)achIds().size(); }
bool platformAchievementInfo(int index, std::string& id, std::string& name, std::string& desc, bool& unlocked, float& cur, float& max) {
    auto ids = achIds(); if (index < 0 || index >= (int)ids.size()) return false;
    id = ids[index];
    auto d = gAchDefs.find(id);
    name = d != gAchDefs.end() ? d->second.first : id;
    desc = d != gAchDefs.end() ? d->second.second : "";
    auto a = gAch.find(id);
    unlocked = a != gAch.end() && a->second.unlocked;
    cur = a != gAch.end() ? a->second.cur : 0;
    max = a != gAch.end() ? a->second.max : 0;
    return true;
}
void platformAddStat(const std::string& name, float delta) {
    gStats[name] += delta; gDirty = true;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) steamAddStat(name, delta);
#endif
}
std::vector<std::string> platformStatNames() { std::vector<std::string> v; for (auto& kv : gStats) v.push_back(kv.first); return v; }
// -- cloud listing / deletion / quota --------------------------------------
// SteamRemoteStorage has no index->name enumeration in this layer, so under
// Steam the list is empty (files written/read by name still work) and the
// quota comes from GetQuota. The local backend lists the cloud/ directory.
std::vector<std::string> platformCloudList() {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return {};
#endif
    std::vector<std::string> v; std::error_code ec;
    if (fs::is_directory(cloudDir(), ec)) for (auto& e : fs::directory_iterator(cloudDir(), ec)) if (e.is_regular_file(ec)) v.push_back(e.path().filename().string());
    std::sort(v.begin(), v.end()); return v;
}
bool platformCloudDelete(const std::string& name) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamCloudDelete(name);
#endif
    std::error_code ec; return fs::remove(cloudDir() + "/" + name, ec);
}
uint64_t platformCloudSize(const std::string& name) {
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) return steamCloudSize(name);
#endif
    std::error_code ec; auto n = fs::file_size(cloudDir() + "/" + name, ec); return ec ? 0 : (uint64_t)n;
}
void platformCloudQuota(uint64_t& usedBytes, uint64_t& totalBytes) {
    usedBytes = 0; totalBytes = 0;
#ifdef BLACK_HAS_STEAMWORKS
    if (gSteam) { steamCloudQuota(usedBytes, totalBytes); return; }
#endif
    for (auto& n : platformCloudList()) usedBytes += platformCloudSize(n);
}
// -- leaderboards (local single-user store; Steam boards are async and are
//    handled by the live-backend pass -- see platform_steam.cpp) ------------
bool platformLeaderboardSet(const std::string& board, int score) {
    if (board.empty()) return false;
    auto it = gBoards.find(board);
    if (it != gBoards.end() && score <= it->second) return false;
    gBoards[board] = score; gDirty = true; return true;
}
int platformLeaderboardGet(const std::string& board, int& scoreOut) {
    auto it = gBoards.find(board); if (it == gBoards.end()) return 0;
    scoreOut = it->second; return 1;
}
std::vector<std::string> platformLeaderboardNames() { std::vector<std::string> v; for (auto& kv : gBoards) v.push_back(kv.first); return v; }

}
