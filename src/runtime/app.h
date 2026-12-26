// Black Engine - pieces shared by the editor, the desktop player and the Android player
#pragma once
#include "runtime/world.h"
#include "imgui.h"
namespace blk {
struct Project {
    std::string name = "Untitled", startLevel;
    // Player settings (black.project.json; edited via Editor > Tools > Build profiles):
    std::vector<std::string> scenes;                 // scene list; scenes[0] is the boot scene
    std::vector<std::string> defines;                // scripting defines, queryable from Lua (game.define)
    std::string quality = "auto";                    // "auto" | "desktop" | "mobile"
    std::string inputmap = "inputmap.json";          // content-relative input action map for this build
    bool mainMenu = false;                           // boot into the menu shell instead of the boot scene
    std::string company, version = "1.0", bundleId;  // identity fields (Project Settings; version feeds installer/APK)
    int windowW = 0, windowH = 0; bool fullscreen = false;  // default window for the desktop player (0 = engine default)
    json raw; bool load();
    bool hasDefine(const std::string& n) const { for (auto& d : defines) if (d == n) return true; return false; }
};
struct Ui { ImFont *regular = nullptr, *semi = nullptr, *mono = nullptr, *fill = nullptr; void init(float px); void shutdown(); void begin(); void render(VkCommandBuffer c); };
struct TouchPad { struct P { int id = -1; vec2 at, start, last; int role = 0, phase = 3; bool moved = false; }; P pts[8]; vec2 stick; uint32_t bits = 0, prev = 0; bool enabled = false; void event(int id, int phase, float x, float y); void apply(Input& in, float w, float h); void draw(ImDrawList* d, float w, float h); vec2 look; float W = 1, H = 1; };  // phase 0 down, 1 move, 2 up
// On-screen performance readout, and a test that finds how many cloth points this device can move.
struct Perf { bool open = false, icon = false; void frame(float dt); void draw(ImDrawList* d, float w, float h); bool tap(float x, float y); void startTest(); bool testing() const { return stage >= 0; }
    float fps = 0, worst = 0; private: int stage = -1; float t = 0, sum = 0, cloth = 0, acc = 0, peak = 0; int n = 0, cn = 0; struct Row { int points; float ms, cloth; }; std::vector<Row> rows; std::string verdict; void build(); void finish(); };
extern Perf perf;
extern Project project; extern Ui ui; extern TouchPad touchPad;
// Player-facing user settings (main-menu Settings page): persisted to
// <project>/saved/settings.json, applied live to renderer/audio, read at boot.
struct UserSettings {
    float scale = 1, fsrSharp = .2f; int fsr = 0; bool fsrSet = false, sharpSet = false; /* true once the user picks these in Settings (or a profile): explicit choices beat mobile auto-defaults */
    int shadowSize = 2048; bool shadows = true, taa = true; int qualityPreset = 0; /*0 auto, 1 desktop, 2 mobile*/
    float master = .8f, sfx = 1, ui = 1, ambience = 1, music = 1; int gpuPref = 0; /*0 auto(best) 1 integrated 2 discrete; applies on restart*/
    bool effectiveMobile() const;
    bool fullscreen = false; bool loaded = false;
    std::map<std::string, std::string> keys; /* Batch EO: editor shortcut chords by action id ("Ctrl+Shift+S;Alt+F4"; empty = unbound) */
    void load(); void save() const; void apply() const; void reset();
};
extern UserSettings userSettings;
extern bool requestQuit;   // set by the main menu; platform loops break and exit
extern bool menuActive;    // main-menu shell is up (no level loaded yet)
void drawHud(ImDrawList* d, ImVec2 pos, ImVec2 size);
extern float debugEye[6]; extern bool debugEyeOn;   // fixed camera, for tests
void playerFrame(uint32_t w, uint32_t h, float dt);           // simulate, render, present. Call after the platform backend's NewFrame.
void adaptResolution(float dt, float targetMs, float maxScale);
}
