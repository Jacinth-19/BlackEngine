#pragma once
#include <string>
#include <vector>
struct GLFWwindow;
namespace blk { extern bool uiInputCaptured; void editorStyle(); void editorInit(GLFWwindow* w, const std::string& level, const std::string& select, bool play);
// Batch EP: Project Hub API (implemented in hub.cpp)
struct HubEntry { std::string path, name, startLevel; long long last = 0; };
struct HubFound { std::string path, name, startLevel; };
std::vector<HubEntry> hubRecents();
void hubSaveRecents(const std::vector<HubEntry>& v);
void hubRememberProject(const std::string& projPath);
std::vector<HubFound> hubDiscover(const std::string& root);
bool hubScaffold(const std::string& root, const std::string& name, int kind, std::string& err);
void hubSpawnEditor(const std::string& projPath, const std::string& level);
std::string hubFmtTime(long long t);
std::string hubBaseNameOf(const std::string& p); bool editorFrame(int w, int h, float dt); void editorShutdown(); }
