// Black Engine - platform services layer (Steamworks/console-style surface).
//
// One API, three backends:
//  * "steam"  - compiled only when BLACK_STEAMWORKS_SDK points at a real
//               Steamworks SDK at build time (see docs/platform.md); activates
//               when Steam is running. App id from BLACK_STEAM_APPID (480 default).
//  * "local"  - always available: achievements/stats persisted to
//               <save dir>/platform.json, cloud saves as files. Works offline.
// Console SDKs (NDA'd) slot in as another backend implementing this same API.
#pragma once
#include <string>
#include <vector>
#include <cstdint>
namespace blk {
void platformInit(const std::string& appName);
void platformUpdate(float dt);
void platformFlush(); // persist now if dirty (editor actions)
bool platformAvailable();                 // a real store backend (Steam) is active
const char* platformBackendName();        // "steam" | "local"
void platformSetAchievement(int id, bool unlocked = true);
bool platformGetAchievement(int id);
void platformSetStat(const std::string& name, float v);
float platformGetStat(const std::string& name);
void platformRichPresence(const std::string& text);
const char* platformUserName();
bool platformOverlayEnabled();
void platformOpenOverlay();
bool platformCloudWrite(const std::string& name, const std::vector<uint8_t>& data);
bool platformCloudRead(const std::string& name, std::vector<uint8_t>& out);
bool platformCloudExists(const std::string& name);
// String achievements (Steam-style ids) with authoring definitions. The int
// API above remains: int ids are stored under their decimal string key.
void platformDefineAchievement(const std::string& id, const std::string& name, const std::string& desc);
void platformSetAchievementS(const std::string& id, bool unlocked = true);
bool platformGetAchievementS(const std::string& id);
void platformAchievementProgress(const std::string& id, float current, float max); // reaching max auto-unlocks
bool platformAchievementProgressGet(const std::string& id, float& current, float& max);
int platformAchievementCount();
bool platformAchievementInfo(int index, std::string& id, std::string& name, std::string& desc, bool& unlocked, float& cur, float& max);
void platformAddStat(const std::string& name, float delta);
std::vector<std::string> platformStatNames();
std::vector<std::string> platformCloudList();
bool platformCloudDelete(const std::string& name);
uint64_t platformCloudSize(const std::string& name);
void platformCloudQuota(uint64_t& usedBytes, uint64_t& totalBytes); // total 0 = no quota (local backend)
bool platformLeaderboardSet(const std::string& board, int score);    // keeps the best; true when a new best was stored
int platformLeaderboardGet(const std::string& board, int& scoreOut); // 1 = best (local single-user store), 0 = unset
std::vector<std::string> platformLeaderboardNames();
bool platformQuitRequested();
#ifdef BLACK_HAS_STEAMWORKS
// Implemented by platform_steam.cpp (only compiled against a real SDK).
bool steamBackendInit(const std::string& appName);
void steamBackendUpdate();
bool steamBackendActive();
void steamSetAchievement(int id, bool unlocked);
bool steamGetAchievement(int id);
void steamSetStat(const std::string& name, float v);
float steamGetStat(const std::string& name);
void steamRichPresence(const std::string& text);
const char* steamUserName();
bool steamOverlayEnabled();
void steamOpenOverlay();
bool steamCloudWrite(const std::string& name, const std::vector<uint8_t>& data);
bool steamCloudRead(const std::string& name, std::vector<uint8_t>& out);
bool steamCloudExists(const std::string& name);
void steamSetAchievementS(const std::string& id, bool unlocked);
bool steamGetAchievementS(const std::string& id);
void steamAddStat(const std::string& name, float delta);
bool steamCloudDelete(const std::string& name);
uint64_t steamCloudSize(const std::string& name);
bool steamCloudQuota(uint64_t& used, uint64_t& total);
bool steamQuitRequested();
#endif
}
