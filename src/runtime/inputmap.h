#pragma once
#include "core/core.h"
namespace blk {
struct Input;
void inputMapSetFile(const std::string& p);   // choose the content-relative map file (default inputmap.json); resets loaded state
void inputMapLoad();                    // lazy: first update loads inputmap.json (defaults if absent)
void inputMapUpdate(const Input& in);   // per-frame action state from keys + legacy buttons + touch
bool inputActDown(const std::string& name);
bool inputActPressed(const std::string& name);
bool inputActReleased(const std::string& name);
float inputAxis(const std::string& name);   // MoveX/MoveY/LookX/LookY built-ins, else 0
const std::vector<std::string>& inputActionNames();
std::vector<int> inputTrackedCodes();   // glfw key codes the platform should poll
void inputPollKey(int glfwCode, bool down);
void inputInject(const std::string& action, bool down);   // synthetic action state (tests, bots, AI demos); merged by inputMapUpdate, survives platform key polling
int inputKeyCode(const std::string& name);        // "Space" -> 32, -1 if unknown
std::string inputKeyName(int code);               // 32 -> "Space", "" if unknown
bool inputBindKey(const std::string& action, const std::string& keyName);  // replace first key binding
struct InputActionInfo { std::string name; std::vector<int> keys; int legacy = 0; };
std::vector<InputActionInfo> inputMapList();
void inputMapSetKeys(const std::string& action, const std::vector<int>& keys);
void inputMapSave();                    // persist to inputmap.json (content root)
// Batch FF: input recording / replay. ffTick runs once per frame after the platform
// poll: it records the post-poll Input while recording, or overwrites Input from the
// recording while replaying (pressed edges recomputed, touches restored). Samples are
// per-frame {dt, move, look, down, touches}; save/load is JSON (content-relative path).
void ffTick(Input& in, float dt);
bool ffStartRecord(); int ffStopRecord(); bool ffIsRecording();
bool ffSave(const std::string& path); int ffLoad(const std::string& path);
bool ffStartReplay(bool loop); void ffStopReplay(); bool ffIsReplaying();
int ffFrames(); float ffSeconds(); float ffPlayhead(); int ffPlayIndex();
}
