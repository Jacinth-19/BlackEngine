// Black Engine - Steamworks backend for the platform layer.
//
// Compiled ONLY when the build defines BLACK_HAS_STEAMWORKS (CMake option
// BLACK_STEAMWORKS_SDK pointing at an official Steamworks SDK checkout).
// Without the proprietary SDK this file compiles to nothing; see
// docs/platform.md for activation steps. API use is deliberately limited to
// the long-stable core surface: init, callbacks, user stats (achievements +
// stats), rich presence, persona name, overlay activation, remote storage.
#ifdef BLACK_HAS_STEAMWORKS
#include "runtime/platform.h"
#include "core/core.h"
#include <steam_api.h>
#include <cstdio>
#include <cstdlib>
namespace blk {
static bool gActive = false;
static char gPersona[64] = "Player";
static void achName(int id, char* buf, size_t n) { snprintf(buf, n, "ACH_%d", id); }
bool steamBackendInit(const std::string& appName) {
    (void)appName;
    const char* env = getenv("BLACK_STEAM_APPID");
    uint32_t appId = env ? (uint32_t)strtoul(env, nullptr, 10) : 480; // 480 = Spacewar, Valve's public dev app
    SteamErrMsg err{};
    if (SteamAPI_InitEx(&err, &appId) != k_ESteamAPIInitResult_OK) {
        LOGW("[platform] SteamAPI init failed (%s); falling back to local backend", err ? err : "?");
        return false;
    }
    gActive = true;
    if (SteamUser()) { const char* n = SteamUser()->GetPersonaName(); if (n) snprintf(gPersona, sizeof gPersona, "%s", n); }
    LOGI("[platform] Steamworks initialised (app id %u) as %s", appId, gPersona);
    return true;
}
bool steamBackendActive() { return gActive; }
void steamBackendUpdate() { if (gActive) SteamAPI_RunCallbacks(); }
void steamSetAchievement(int id, bool unlocked) {
    if (!gActive || !SteamUserStats()) return;
    char buf[32]; achName(id, buf, sizeof buf);
    if (unlocked) SteamUserStats()->SetAchievement(buf);
    else SteamUserStats()->ClearAchievement(buf);
    SteamUserStats()->StoreStats();
}
bool steamGetAchievement(int id) {
    if (!gActive || !SteamUserStats()) return false;
    char buf[32]; achName(id, buf, sizeof buf);
    bool on = false;
    return SteamUserStats()->GetAchievement(buf, &on) && on;
}
void steamSetStat(const std::string& name, float v) {
    if (!gActive || !SteamUserStats()) return;
    SteamUserStats()->SetStat(name.c_str(), v);
    SteamUserStats()->StoreStats();
}
float steamGetStat(const std::string& name) {
    if (!gActive || !SteamUserStats()) return 0;
    float v = 0;
    return SteamUserStats()->GetStat(name.c_str(), &v) ? v : 0;
}
void steamRichPresence(const std::string& text) {
    if (gActive && SteamFriends()) SteamFriends()->SetRichPresence("status", text.c_str());
}
const char* steamUserName() { return gPersona; }
bool steamOverlayEnabled() { return gActive && SteamUtils() && SteamUtils()->IsOverlayEnabled(); }
void steamOpenOverlay() { if (gActive && SteamFriends()) SteamFriends()->ActivateGameOverlay("friends"); }
bool steamCloudWrite(const std::string& name, const std::vector<uint8_t>& data) {
    return gActive && SteamRemoteStorage() && SteamRemoteStorage()->FileWrite(name.c_str(), data.data(), (int32_t)data.size());
}
bool steamCloudRead(const std::string& name, std::vector<uint8_t>& out) {
    if (!gActive || !SteamRemoteStorage()) return false;
    int32_t size = SteamRemoteStorage()->GetFileSize(name.c_str());
    if (size <= 0) return false;
    out.resize(size);
    return SteamRemoteStorage()->FileRead(name.c_str(), out.data(), size) == size;
}
bool steamCloudExists(const std::string& name) { return gActive && SteamRemoteStorage() && SteamRemoteStorage()->FileExists(name.c_str()); }
bool steamQuitRequested() { return gActive && !SteamAPI_IsSteamRunning(); }
void steamSetAchievementS(const std::string& id, bool unlocked) {
    if (!gActive || !SteamUserStats()) return;
    if (unlocked) SteamUserStats()->SetAchievement(id.c_str());
    else SteamUserStats()->ClearAchievement(id.c_str());
    SteamUserStats()->StoreStats();
}
bool steamGetAchievementS(const std::string& id) {
    if (!gActive || !SteamUserStats()) return false;
    bool on = false;
    return SteamUserStats()->GetAchievement(id.c_str(), &on) && on;
}
void steamAddStat(const std::string& name, float delta) {
    if (!gActive || !SteamUserStats()) return;
    SteamUserStats()->SetStat(name.c_str(), steamGetStat(name) + delta);
    SteamUserStats()->StoreStats();
}
bool steamCloudDelete(const std::string& name) { return gActive && SteamRemoteStorage() && SteamRemoteStorage()->FileDelete(name.c_str()); }
uint64_t steamCloudSize(const std::string& name) {
    if (!gActive || !SteamRemoteStorage()) return 0;
    int32_t s = SteamRemoteStorage()->GetFileSize(name.c_str());
    return s > 0 ? (uint64_t)s : 0;
}
bool steamCloudQuota(uint64_t& used, uint64_t& total) {
    if (!gActive || !SteamRemoteStorage()) return false;
    int64_t t = 0, a = 0;
    if (!SteamRemoteStorage()->GetQuota(&t, &a)) return false;
    total = (uint64_t)t; used = t >= a ? (uint64_t)(t - a) : 0; return true;
}
// Leaderboards deliberately stay on the local store in platform.cpp: the
// Steamworks leaderboard calls are asynchronous (FindLeaderboard callback ->
// UploadLeaderboardScore) and belong to the live-backend pass.
}
#endif
