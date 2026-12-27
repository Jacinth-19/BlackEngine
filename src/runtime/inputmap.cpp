// Black Engine - named input actions over keyboard/gamepad/touch/mouse.
// Bindings live in content/inputmap.json (editable in Project Settings):
//   {"actions": {"jump": {"keys": ["Space"], "bit": 2}, ...}}
// "bit" is a legacy Btn bit (see world.h) so existing scripts keep working;
// actions also respond to input.down("jump") etc. through this map.
#include "runtime/inputmap.h"
#include "runtime/world.h"
#include <map>
#include <algorithm>
#include <set>
namespace blk {
namespace {
struct Act { std::string name; std::vector<int> keys; uint32_t bit = 0; bool down = false, pressed = false, released = false, prev = false; };
std::vector<Act> acts;
std::string mapFile;   // empty = inputmap.json
bool keyState[1024] = {};
static std::map<std::string, bool> gInject;   // synthetic action states from inputInject()
bool loaded = false;
const std::map<std::string, int>& keyNames() {
    static std::map<std::string, int> m;
    if (m.empty()) {
        m["Space"] = 32; m["Escape"] = 256; m["Enter"] = 257; m["Tab"] = 258; m["Backspace"] = 259;
        m["Right"] = 262; m["Left"] = 263; m["Down"] = 264; m["Up"] = 265;
        m["LeftShift"] = 340; m["LeftCtrl"] = 341; m["LeftAlt"] = 342;
        m["RightShift"] = 344; m["RightCtrl"] = 345; m["RightAlt"] = 346;
        m["F1"] = 290; m["F2"] = 291; m["F3"] = 292; m["F4"] = 293; m["F5"] = 294; m["F6"] = 295;
        m["F7"] = 296; m["F8"] = 297; m["F9"] = 298; m["F10"] = 299; m["F11"] = 300; m["F12"] = 301;
        for (int c = 'A'; c <= 'Z'; c++) m[std::string(1, (char)c)] = c;
        for (int c = '0'; c <= '9'; c++) m[std::string(1, (char)c)] = c;
        m["Minus"] = 45; m["Equal"] = 61; m["BracketL"] = 91; m["BracketR"] = 93;
        m["Semicolon"] = 59; m["Apostrophe"] = 39; m["Comma"] = 44; m["Period"] = 46; m["Slash"] = 47;
        m["Backslash"] = 92; m["Grave"] = 96;
    }
    return m;
}
Act* findAct(const std::string& n) { for (auto& a : acts) if (a.name == n) return &a; return nullptr; }
void defaults() {
    acts = {
        {"jump", {32}, B_JUMP}, {"fire", {}, B_FIRE}, {"aim", {}, B_AIM}, {"sprint", {340, 344}, B_SPRINT},
        {"restart", {82}, B_RESTART}, {"interact", {69}, B_INTERACT}, {"outfit", {258}, B_OUTFIT}, {"pause", {256}, B_PAUSE},
    };
}
}
void inputMapSetFile(const std::string& p) { std::string f = p.empty() ? std::string("inputmap.json") : p; if (f == mapFile) return; mapFile = f; loaded = false; acts.clear(); }
void inputMapLoad() {
    if (loaded) return; loaded = true; defaults();
    std::string mf = mapFile.empty() ? std::string("inputmap.json") : mapFile;
    json j = json::parse(readText(mf), nullptr, false);
    if (j.is_discarded() || !j.is_object() || !j.contains("actions") || !j["actions"].is_object()) return;
    acts.clear();
    for (auto& [name, v] : j["actions"].items()) { Act a; a.name = name;
        if (v.is_object()) {
            if (v.contains("bit") && v["bit"].is_number()) a.bit = (uint32_t)v["bit"].get<int>();
            if (v.contains("keys") && v["keys"].is_array()) for (auto& k : v["keys"]) if (k.is_string()) { int c = inputKeyCode(k.get<std::string>()); if (c >= 0) a.keys.push_back(c); }
        }
        acts.push_back(a);
    }
    LOGI("[input] %zu actions from %s", acts.size(), mf.c_str());
}
void inputMapUpdate(const Input& in) {
    inputMapLoad();
    for (auto& a : acts) {
        bool d = a.bit && (in.down & a.bit);
        for (int c : a.keys) if (c >= 0 && c < 1024 && keyState[c]) d = true;
        { auto gi = gInject.find(a.name); if (gi != gInject.end() && gi->second) d = true; }
        a.pressed = d && !a.prev; a.released = !d && a.prev; a.down = d; a.prev = d;
    }
}
bool inputActDown(const std::string& n) { auto a = findAct(n); return a && a->down; }
bool inputActPressed(const std::string& n) { auto a = findAct(n); return a && a->pressed; }
bool inputActReleased(const std::string& n) { auto a = findAct(n); return a && a->released; }
float inputAxis(const std::string& n) {
    const Input& in = world.input;
    if (n == "MoveX") return in.move.x; if (n == "MoveY") return in.move.y;
    if (n == "LookX") return in.look.x; if (n == "LookY") return in.look.y;
    return 0;
}
const std::vector<std::string>& inputActionNames() { static std::vector<std::string> names; inputMapLoad(); names.clear(); for (auto& a : acts) names.push_back(a.name); return names; }
std::vector<int> inputTrackedCodes() { inputMapLoad(); std::set<int> s; for (auto& a : acts) for (int c : a.keys) s.insert(c); return {s.begin(), s.end()}; }
void inputPollKey(int code, bool down) { if (code >= 0 && code < 1024) keyState[code] = down; }
void inputInject(const std::string& action, bool down) { if (down) gInject[action] = true; else gInject.erase(action); }
int inputKeyCode(const std::string& name) { auto& m = keyNames(); auto it = m.find(name); return it == m.end() ? -1 : it->second; }
std::string inputKeyName(int code) { for (auto& [n, c] : keyNames()) if (c == code) return n; return ""; }
bool inputBindKey(const std::string& action, const std::string& keyName) {
    int c = inputKeyCode(keyName); if (c < 0) return false;
    auto* a = findAct(action); if (!a) { acts.push_back({action, {c}, 0}); return true; }
    if (a->keys.empty()) a->keys.push_back(c); else a->keys[0] = c; return true;
}
std::vector<InputActionInfo> inputMapList() { inputMapLoad(); std::vector<InputActionInfo> out; for (auto& a : acts) out.push_back({a.name, a.keys, (int)a.bit}); return out; }
void inputMapSetKeys(const std::string& action, const std::vector<int>& keys) { auto* a = findAct(action); if (a) a->keys = keys; else acts.push_back({action, keys, 0}); }
void inputMapSave() {
    json j; j["actions"] = json::object();
    for (auto& a : acts) { json v; v["bit"] = (int)a.bit; v["keys"] = json::array(); for (int c : a.keys) { std::string n = inputKeyName(c); if (!n.empty()) v["keys"].push_back(n); } j["actions"][a.name] = v; }
    writeText(mapFile.empty() ? "inputmap.json" : mapFile, j.dump(2));
    LOGI("[input] saved %zu actions to %s", acts.size(), (mapFile.empty() ? std::string("inputmap.json") : mapFile).c_str());
}
// ---- Batch FF: input recording / replay -------------------------------------------------
namespace {
struct FFSample { float dt = 0; vec2 move, look; uint32_t down = 0; std::vector<Input::TPoint> touches; };
struct FFState {
    bool recording = false, replaying = false, loop = false;
    std::vector<FFSample> samples; std::vector<float> cum; /* cum[i] = start time of sample i */
    float playT = 0; uint32_t prevDown = 0; int curIdx = -1;
};
FFState ff;
void ffBuildCum() { ff.cum.assign(1, 0.f); for (auto& smp : ff.samples) ff.cum.push_back(ff.cum.back() + std::max(0.f, smp.dt)); }
}
void ffTick(Input& in, float dt) {
    if (ff.recording) { FFSample smp; smp.dt = dt; smp.move = in.move; smp.look = in.look; smp.down = in.down; smp.touches = in.touches; ff.samples.push_back(std::move(smp)); ff.cum.push_back(ff.cum.back() + std::max(0.f, dt)); return; }
    if (!ff.replaying || ff.samples.empty()) return;
    ff.playT += dt;
    float total = ff.cum.back();
    if (ff.playT >= total) { if (ff.loop && total > 0) ff.playT = std::fmod(ff.playT, total); else ff.playT = total; }
    int idx = (int)(std::upper_bound(ff.cum.begin(), ff.cum.end(), ff.playT) - ff.cum.begin()) - 1;
    idx = std::clamp(idx, 0, (int)ff.samples.size() - 1);
    ff.curIdx = idx;
    const FFSample& smp = ff.samples[idx];
    in.move = smp.move; in.look = smp.look; in.pressed = smp.down & ~ff.prevDown; ff.prevDown = smp.down; in.down = smp.down; in.touches = smp.touches; in.touch = !smp.touches.empty();
    if (!ff.loop && ff.playT >= total) ff.replaying = false;
}
bool ffStartRecord() { ff.samples.clear(); ff.cum.assign(1, 0.f); ff.recording = true; ff.replaying = false; ff.playT = 0; ff.prevDown = 0; ff.curIdx = -1; return true; }
int ffStopRecord() { ff.recording = false; ffBuildCum(); return (int)ff.samples.size(); }
bool ffIsRecording() { return ff.recording; }
bool ffSave(const std::string& path) {
    json j; j["v"] = 1; j["samples"] = json::array();
    for (auto& smp : ff.samples) {
        json o; o["dt"] = smp.dt; o["m"] = json::array({smp.move.x, smp.move.y}); o["l"] = json::array({smp.look.x, smp.look.y}); o["d"] = smp.down; o["t"] = json::array();
        for (auto& t : smp.touches) { json a = json::array(); a.push_back(t.id); a.push_back(t.phase); a.push_back(t.pos.x); a.push_back(t.pos.y); a.push_back(t.delta.x); a.push_back(t.delta.y); a.push_back(t.norm.x); a.push_back(t.norm.y); o["t"].push_back(a); }
        j["samples"].push_back(o);
    }
    return writeText(path, j.dump());
}
int ffLoad(const std::string& path) {
    std::string txt = readText(path); if (txt.empty()) return 0;
    try {
        json j = json::parse(txt); if (!j.contains("samples") || !j["samples"].is_array()) return 0;
        ff.samples.clear();
        auto pair2 = [](const json& a, float& x, float& y) { x = a.size() > 0 ? a[0].get<float>() : 0.f; y = a.size() > 1 ? a[1].get<float>() : 0.f; };
        for (auto& o : j["samples"]) {
            FFSample smp; smp.dt = o.value("dt", 0.f);
            if (o.contains("m")) pair2(o["m"], smp.move.x, smp.move.y);
            if (o.contains("l")) pair2(o["l"], smp.look.x, smp.look.y);
            smp.down = o.value("d", 0u);
            if (o.contains("t")) for (auto& ta : o["t"]) { Input::TPoint t; t.id = ta.size() > 0 ? ta[0].get<int>() : -1; t.phase = ta.size() > 1 ? ta[1].get<int>() : 3; t.pos = {ta.size() > 2 ? ta[2].get<float>() : 0.f, ta.size() > 3 ? ta[3].get<float>() : 0.f}; t.delta = {ta.size() > 4 ? ta[4].get<float>() : 0.f, ta.size() > 5 ? ta[5].get<float>() : 0.f}; t.norm = {ta.size() > 6 ? ta[6].get<float>() : 0.f, ta.size() > 7 ? ta[7].get<float>() : 0.f}; smp.touches.push_back(t); }
            ff.samples.push_back(std::move(smp));
        }
    } catch (...) { ff.samples.clear(); return 0; }
    ffBuildCum(); ff.recording = false; ff.replaying = false; ff.playT = 0; ff.prevDown = 0; ff.curIdx = -1;
    return (int)ff.samples.size();
}
bool ffStartReplay(bool loop) { if (ff.samples.empty()) return false; if (ff.cum.size() != ff.samples.size() + 1) ffBuildCum(); ff.loop = loop; ff.replaying = true; ff.recording = false; ff.playT = 0; ff.prevDown = 0; ff.curIdx = -1; return true; }
void ffStopReplay() { ff.replaying = false; }
bool ffIsReplaying() { return ff.replaying; }
int ffFrames() { return (int)ff.samples.size(); }
float ffSeconds() { return ff.cum.empty() ? 0.f : ff.cum.back(); }
float ffPlayhead() { return ff.playT; }
int ffPlayIndex() { return ff.curIdx; }

}
