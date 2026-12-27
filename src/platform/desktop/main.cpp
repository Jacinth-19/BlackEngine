// Black Engine - desktop entry point for the editor (BLACK_EDITOR) and the standalone player
#include "volk.h"
#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include "backends/imgui_impl_glfw.h"
#include "runtime/cloth.h"
#include "runtime/app.h"
#include "runtime/inputmap.h"
#include "runtime/plugins.h"
#include "runtime/aiassist.h"
#include "editor/editor.h"
#include "core/zones.h"
#include <filesystem>
#include <cstring>
using namespace blk;
namespace blk { bool uiInputCaptured = false; }
static void readInput(GLFWwindow* w, bool active, float dt) {
    static uint32_t prev = 0; static double px = 0, py = 0; static bool was = false; auto& in = world.input; double x, y; glfwGetCursorPos(w, &x, &y); in.move = {}; uint32_t d = 0; if (active) { auto K = [&](int k) { return glfwGetKey(w, k) == GLFW_PRESS; }; auto M = [&](int k) { return glfwGetMouseButton(w, k) == GLFW_PRESS; }; in.move.x = float(K(GLFW_KEY_D) || K(GLFW_KEY_RIGHT)) - float(K(GLFW_KEY_A) || K(GLFW_KEY_LEFT)); in.move.y = float(K(GLFW_KEY_W) || K(GLFW_KEY_UP)) - float(K(GLFW_KEY_S) || K(GLFW_KEY_DOWN)); if (was) { in.look.x += float(x - px) * .0024f; in.look.y += float(y - py) * .0024f; } if (M(0)) d |= B_FIRE; if (M(1)) d |= B_AIM; if (K(GLFW_KEY_SPACE)) d |= B_JUMP; if (K(GLFW_KEY_LEFT_SHIFT)) d |= B_SPRINT; if (K(GLFW_KEY_R)) d |= B_RESTART; if (K(GLFW_KEY_E)) d |= B_INTERACT; if (K(GLFW_KEY_C)) d |= B_OUTFIT; if (K(GLFW_KEY_P) || K(GLFW_KEY_ESCAPE)) d |= B_PAUSE; /* input.rumL/rumR hold the last rumble request from Lua; vendored GLFW 3.4 has no vibration call yet */
        GLFWgamepadstate g; if (glfwGetGamepadState(0, &g)) { auto dz = [](float v) { return std::fabs(v) < .15f ? 0.f : v; }; if (dz(g.axes[0]) || dz(g.axes[1])) in.move = {dz(g.axes[0]), -dz(g.axes[1])}; in.look.x += dz(g.axes[2]) * .045f; in.look.y += dz(g.axes[3]) * .035f; if (g.axes[5] > 0) d |= B_FIRE; if (g.axes[4] > 0) d |= B_AIM; if (g.buttons[0]) d |= B_JUMP; if (g.buttons[8]) d |= B_SPRINT; if (g.buttons[3]) d |= B_OUTFIT; if (g.buttons[7]) d |= B_RESTART; if (g.buttons[1]) d |= B_PAUSE; } }
    in.down = d; in.pressed |= d & ~prev; prev = d; px = x; py = y; was = active;
    for (int code : inputTrackedCodes()) inputPollKey(code, glfwGetKey(w, code) == GLFW_PRESS);
    ffTick(in, dt); /* Batch FF: record post-poll input, or overwrite it during replay */
}
#ifndef BLACK_EDITOR
// Self-test driver: --sim N plays N seconds at 60 Hz without drawing, chasing the nearest "Drone". Handy for CI and screenshots.
static void bot(float t) { auto& in = world.input; View v; if (!world.camera(v, 1.78f)) return; vec3 f = -inverse(v.view).col(2); float best = 1e9f; vec3 to = f; for (auto& e : world.ents) if (e->name == "Drone" && !e->isTemplate && !e->dead) { vec3 d = e->world.pos() - v.cam; if (length(d) < best) { best = length(d); to = normalize(d); } } float dy = wrapAngle(std::atan2(to.x, to.z) - std::atan2(f.x, f.z)), dp = std::asin(to.y) - std::asin(f.y); in.look = {-dy * .25f, -dp * .25f}; uint32_t d = 0; if (best < 1e8f && std::fabs(dy) + std::fabs(dp) < .06f) d |= B_FIRE; if (std::fmod(t, 7.f) < .1f) d |= B_JUMP; in.pressed = d & ~in.down; in.down = d; in.move = {std::sin(t * .7f), std::cos(t * .31f)}; }
#endif
int main(int argc, char** argv) {
    std::string proj, level; bool levelGiven = false, sizeGiven = false, fsFlag = false, aiPing = false; std::string aiPingMsg; bool validate = false, bench = false, play = false, touch = false, mobile = false, clothTest = false; float fixedStep = 0; int W = 1476, H = 826; float auto_ = 0, sim = 0; int frames = 0, frameCount = 0;   /* --frames N: exit after N frames (deterministic captures with --step) */ std::string select, shotPath, ffplayPath; namespace fs = std::filesystem; std::string bakeVatModel, bakeVatClip; int bakeVatFps = 30; bool bakeVat = false; std::string placePhysLevel; int placePhysType = 0; bool placePhys = false; float benchSecs = 0;
    for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto next = [&] { return i + 1 < argc ? argv[++i] : (char*)""; }; if (a == "--level") { level = next(); levelGiven = true; } else if (a == "--validate") validate = true; else if (a == "--play") play = true; else if (a == "--bench") bench = true; else if (a == "--touch") touch = true; else if (a == "--mobile") mobile = true; else if (a == "--eye") debugEyeOn = sscanf(argv[++i], "%f,%f,%f,%f,%f,%f", debugEye, debugEye + 1, debugEye + 2, debugEye + 3, debugEye + 4, debugEye + 5) == 6; else if (a == "--step") fixedStep = (float)atof(argv[++i]); else if (a == "--clothtest") clothTest = true; else if (a == "--select") select = next(); else if (a == "--size") { sizeGiven = true; sscanf(next(), "%dx%d", &W, &H); } else if (a == "--fullscreen") fsFlag = true; else if (a == "--aiping") { aiPing = true; aiPingMsg = next(); } else if (a == "--sim") sim = (float)atof(next()); else if (a == "--frames") frames = atoi(next()); else if (a == "--shot") { shotPath = next(); if (!frames) frames = 120; } else if (a == "--bake-vat") { bakeVat = true; bakeVatModel = next(); bakeVatClip = next(); bakeVatFps = std::max(1, atoi(next())); } else if (a == "--place-physics") { placePhys = true; const char* nx = i + 1 < argc ? argv[i + 1] : ""; if (nx[0] && nx[0] != '-') { placePhysLevel = next(); const char* nx2 = i + 1 < argc ? argv[i + 1] : ""; if (nx2[0] && nx2[0] != '-' && (std::string(nx2) == "static" || std::string(nx2) == "dynamic" || std::string(nx2) == "kinematic")) { std::string tp = next(); placePhysType = tp == "dynamic" ? 1 : tp == "kinematic" ? 2 : 0; } } } else if (a == "--benchmark") benchSecs = float(atof(next())); else if (a == "--ffplay") ffplayPath = next(); else if (a == "--exit") auto_ = (float)atof(next()); else proj = a; }
    fs::path exe = fs::absolute(argv[0]).parent_path(), root = exe; for (int i = 0; i < 4 && !fs::exists(root / "content/shaders"); i++) root = root.parent_path(); if (proj.empty()) proj = fs::exists("black.project.json") ? "." : (root / "projects/glasshouse").string(); vfs().engineDir = (root / "content").string(); vfs().projectDir = (fs::absolute(proj) / "content").lexically_normal().string(); if (!project.load()) return 1; inputMapSetFile(project.inputmap); if (!ffplayPath.empty()) { int n = ffLoad(ffplayPath); if (n > 0 && ffStartReplay(false)) LOGI("FF: replaying %d frames from %s", n, ffplayPath.c_str()); else LOGW("FF: could not load replay %s", ffplayPath.c_str()); }
    if (!sizeGiven && project.windowW >= 320 && project.windowH >= 240) { W = project.windowW; H = project.windowH; }   /* Project Settings default window */
    userSettings.load();   /* player settings; applied in playerFrame (and only the fullscreen wish is honoured here) */
    gpu.pref = userSettings.gpuPref;   /* must be set before device enumeration in gpu.init */
    if (const char* ge = getenv("BLACK_GLITCH")) glitchSet((float)atof(ge));   /* headless glitch captures */
    if (aiPing) { AiConfig cfg; const char* ty = getenv("BLACK_AI_TYPE"); cfg.type = ty && !strcmp(ty, "openai") ? 1 : 0;   /* --aiping "msg": provider round-trip test (CI uses tools/mock_ai.py) */
        if (const char* e = getenv("BLACK_AI_BASE_URL")) cfg.base = e;
        if (const char* e = getenv("BLACK_AI_MODEL")) cfg.model = e;
        if (const char* e = getenv("BLACK_AI_KEY")) cfg.key = e; else if (const char* e = getenv("BLACK_AI_API_KEY")) cfg.key = e;
        std::string out, err; bool ok = aiChat(cfg, "You are a connectivity test for the Black Engine AI assistant. Reply with exactly: MOCK_OK", aiPingMsg, out, err);
        printf("%s\n", ok ? out.c_str() : ("AI_ERROR: " + err).c_str()); return ok ? 0 : 3; }
    bool wantFs = fsFlag || userSettings.fullscreen || project.fullscreen; int fsWinX = 0, fsWinY = 0, fsWinW = W, fsWinH = H; bool fsNow = false;
#ifndef BLACK_EDITOR
    vfs().writeDir = (fs::path(vfs().projectDir).parent_path() / "saved").string(); { std::error_code ec; fs::create_directories(vfs().writeDir, ec); }
#endif
    glfwSetErrorCallback([](int c, const char* m) { LOGW("glfw %d: %s", c, m); }); if (!glfwInit()) return 1; glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
#if defined(BLACK_EDITOR) && !defined(__APPLE__)
    glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
#endif
    auto win = wantFs ? glfwCreateWindow(W, H, project.name.c_str(), glfwGetPrimaryMonitor(), nullptr) : glfwCreateWindow(W, H, project.name.c_str(), nullptr, nullptr); if (win && wantFs) fsNow = true; if (!win) { LOGE("could not open a window"); return 1; } uint32_t n; auto ex = glfwGetRequiredInstanceExtensions(&n); if (!ex) { LOGE("Vulkan is not available"); return 1; }
    if (!gpu.init({ex, ex + n}, [&](VkInstance i) { VkSurfaceKHR s = 0; glfwCreateWindowSurface(i, win, nullptr, &s); return s; }, validate)) { LOGE("no usable Vulkan 1.1 device"); return 1; }
    int fw, fh; glfwGetFramebufferSize(win, &fw, &fh); gpu.createSwap(fw, fh); ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr;
#ifdef BLACK_EDITOR
    editorStyle();
#endif
    ImGui_ImplGlfw_InitForVulkan(win, true); ui.init(14); if (bakeVat) { if (!renderer.init()) return 1; std::string out; bool ok = vatBakeFile(bakeVatModel, bakeVatClip, bakeVatFps, out); printf("[bake-vat] %s clip=%s fps=%d -> %s (%s)\n", bakeVatModel.c_str(), bakeVatClip.c_str(), bakeVatFps, out.c_str(), ok ? "OK" : "FAILED"); return ok ? 0 : 2; }
    if (placePhys) { std::string lv = placePhysLevel.empty() ? level : placePhysLevel; if (lv.empty()) lv = project.startLevel; if (!world.load(lv)) { printf("[place-physics] cannot load %s\n", lv.c_str()); return 2; } int n = world.placePhysics(placePhysType); bool ok2 = world.save(lv); printf("[place-physics] %s: added %d Rigid Body components, saved=%d\n", lv.c_str(), n, ok2 ? 1 : 0); return ok2 ? 0 : 2; }
    if (benchSecs > 0) { if (!renderer.init()) return 1; std::string lv = level.empty() ? project.startLevel : level; if (!world.load(lv)) { printf("[benchmark] cannot load %s\n", lv.c_str()); return 2; } world.play(); int steps = int(benchSecs * 60); double t0 = now(); for (int i2 = 0; i2 < steps; i2++) world.update(1 / 60.f); double wall = now() - t0; printf("[benchmark] level=%s sim=%.1fs steps=%d wall=%.2fs (%.2f ms/step) entities=%zu\n", lv.c_str(), benchSecs, steps, wall, wall * 1000 / std::max(1, steps), world.ents.size()); return 0; }
    if (mobile || project.quality == "mobile") { auto& q = renderer.quality; q.mobile = true; q.shadowSize = 1024; q.pcf = 4; q.fsr = 2; q.fsrSharp = 0.25f; if (mobile) userSettings.qualityPreset = 2; }   /* --mobile or the build profile quality preset; same settings as the Android player */ if (!renderer.init()) return 1;  if (clothTest) return clothSelfTest((root / "tools/cloth_reference.json").string()) ? 0 : 2; crashInit(project.name); platformInit(project.name); audioInit(); audioSnapshotsLoadJSON(readText("audio/snapshots.json")); if (level.empty()) level = project.startLevel;
#ifdef BLACK_EDITOR
    editorInit(win, level, select, play);
#else
    pluginLoadAll();
    bool menuBoot = project.mainMenu && !levelGiven && sim <= 0 && !bench && !validate;
    if (!menuBoot) { world.load(level);  world.play();  }   /* otherwise the main-menu shell loads a scene on Play */ if (bench) perf.startTest(); if (sim > 0) { requestQuit = false; double a = now(); int n = int(sim * 60); for (int i = 0; i < n; i++) { if (requestQuit) break; bot(i / 60.f); world.update(1 / 60.f); if (i % 600 == 599) { auto p = world.find("Player"); vec3 q = p ? p->world.pos() : vec3(); std::string h; for (auto& c : world.hud) if (!c.text.empty() && (uint8_t)c.text[0] < 0x80) h += c.text + " | "; LOGI("sim %ds  at %.1f %.1f %.1f  shards %d  parts %d  ents %zu  hud: %s", (i + 1) / 60, q.x, q.y, q.z, world.stats.shards, world.stats.particles, world.ents.size(), h.c_str()); } } LOGI("simulated %.0f s in %.2f s", sim, now() - a); world.input = {}; } if (!touch) glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED); touchPad.enabled = touch;
#endif
    double last = now(), t0 = last; while (!glfwWindowShouldClose(win)) {
        glfwPollEvents(); double t = now(); float dt = float(t - last); last = t; if (fixedStep > 0) dt = fixedStep; if (auto_ > 0 && t - t0 > auto_) break; glfwGetFramebufferSize(win, &fw, &fh); if (!fw || !fh) { glfwWaitEventsTimeout(.1); continue; } ImGui_ImplGlfw_NewFrame();
#ifdef BLACK_EDITOR
        readInput(win, uiInputCaptured, dt); if (!editorFrame(fw, fh, dt)) break;
#else
        if (!project.mainMenu && glfwGetKey(win, GLFW_KEY_ESCAPE) == GLFW_PRESS) break;   /* with a menu, Esc returns to it (playerFrame) */ if (touch) { static bool d = false; double x, y; glfwGetCursorPos(win, &x, &y); bool m = glfwGetMouseButton(win, 0); if (m != d || m) touchPad.event(1, m && !d ? 0 : !m ? 2 : 1, (float)x, (float)y); d = m; } else readInput(win, true, dt); { bool want = userSettings.fullscreen; if (want != fsNow && shotPath.empty()) { if (want) { glfwGetWindowPos(win, &fsWinX, &fsWinY); glfwGetWindowSize(win, &fsWinW, &fsWinH); const GLFWvidmode* vm = glfwGetVideoMode(glfwGetPrimaryMonitor()); glfwSetWindowMonitor(win, glfwGetPrimaryMonitor(), 0, 0, vm ? vm->width : W, vm ? vm->height : H, vm ? vm->refreshRate : 0); } else glfwSetWindowMonitor(win, nullptr, fsWinX, fsWinY, fsWinW, fsWinH, 0); fsNow = want; } }   /* live fullscreen from the Settings page; never during deterministic captures */
        glfwSetInputMode(win, GLFW_CURSOR, (menuActive || touch) ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_DISABLED); if (userSettings.effectiveMobile()) adaptResolution(dt, 12.f, std::min(1.f, 864.f / std::max(1, fh))); playerFrame(fw, fh, dt); if (requestQuit) break;
#endif
        BK_FRAME(); frameCount++; if (frames > 0 && frameCount >= frames) { if (!shotPath.empty()) { printf("[shot] %s\n", shotPath.c_str()); bool ok = renderer.screenshot(shotPath.c_str()); fprintf(stderr, ok ? "[shot] saved %s\n" : "[shot] FAILED to write %s\n", shotPath.c_str()); } break; }
    }
#ifdef BLACK_EDITOR
    editorShutdown();
#endif
    world.clear(); audioStopAll(); ui.shutdown(); ImGui_ImplGlfw_Shutdown(); LOGI("bye"); fflush(stdout); std::_Exit(0);
}
