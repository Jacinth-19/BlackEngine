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
bool steamQuitRequested();
#endif
}
