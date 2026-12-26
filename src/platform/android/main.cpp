// Black Engine - Android entry point. No Java: NativeActivity + the NDK's native_app_glue.
#include "volk.h"
#include "runtime/app.h"
#include "runtime/inputmap.h"
#include <android_native_app_glue.h>
#include <android/window.h>
#include <unistd.h>
#include <cmath>
using namespace blk;
namespace {
struct Host { android_app* app; bool window = false, focus = false, ready = false, failed = false; vec2 stick, look; uint32_t pad = 0, padPrev = 0; float lt = 0, rt = 0; } host;
void (*glueFocus)(ANativeActivity*, int);
VkSurfaceKHR makeSurface(VkInstance i) { VkAndroidSurfaceCreateInfoKHR s{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR}; s.window = host.app->window; VkSurfaceKHR r = 0; vkCreateAndroidSurfaceKHR(i, &s, nullptr, &r); return r; }

// Runs on the UI thread, the only place views may be touched: hide the navigation bar and keep it hidden.
void onFocus(ANativeActivity* a, int has) {
    if (glueFocus) glueFocus(a, has);
    if (!has) return;
    JNIEnv* e = a->env; auto cls = e->GetObjectClass(a->clazz); auto win = e->CallObjectMethod(a->clazz, e->GetMethodID(cls, "getWindow", "()Landroid/view/Window;"));
    auto view = win ? e->CallObjectMethod(win, e->GetMethodID(e->GetObjectClass(win), "getDecorView", "()Landroid/view/View;")) : nullptr;
    if (view) e->CallVoidMethod(view, e->GetMethodID(e->GetObjectClass(view), "setSystemUiVisibility", "(I)V"), 0x1000 | 0x400 | 0x200 | 0x100 | 0x4 | 0x2); // sticky immersive, laid out full screen
    if (e->ExceptionCheck()) e->ExceptionClear();
}
bool start() {
    if (!project.load() || volkInitialize() != VK_SUCCESS) return false; inputMapSetFile(project.inputmap);
    userSettings.load(); gpu.pref = userSettings.gpuPref;   /* before gpu.init enumeration */
    if (!gpu.init({VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME}, makeSurface, false)) return false;
    int w = ANativeWindow_getWidth(host.app->window), h = ANativeWindow_getHeight(host.app->window); gpu.createSwap(w, h);
    if (project.quality != "desktop") { auto& q = renderer.quality; q.mobile = true; q.shadowSize = 1024; q.pcf = 4; q.scale = std::min(1.f, 720.f / h); q.fsr = 2; q.fsrSharp = 0.25f; }   // build-profile quality preset (default: mobile)
    ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.DisplaySize = {(float)w, (float)h};
    ui.init(14); if (!renderer.init()) return false; crashInit(project.name); platformInit(project.name); audioInit(); audioSnapshotsLoadJSON(readText("audio/snapshots.json")); touchPad.enabled = true; touchPad.W = w; touchPad.H = h; if (!project.mainMenu) { world.load(project.startLevel); world.play(); }   // otherwise the main-menu shell loads a scene on Play
    return true;
}
void onCmd(android_app* app, int32_t cmd) {
    switch (cmd) {
    case APP_CMD_INIT_WINDOW: if (!app->window) break; host.window = true; if (host.ready) gpu.setSurface(makeSurface(gpu.inst)); else if (!host.failed) { host.ready = start(); if (!host.ready) { host.failed = true; LOGE("start-up failed: this device needs Vulkan 1.1 and ASTC"); ANativeActivity_finish(app->activity); } } break;
    case APP_CMD_TERM_WINDOW: host.window = false; if (host.ready) gpu.dropSurface(); break;
    case APP_CMD_WINDOW_RESIZED: case APP_CMD_CONFIG_CHANGED: gpu.swapDirty = true; break;
    case APP_CMD_GAINED_FOCUS: host.focus = true; if (host.ready) audioPause(false); break;
    case APP_CMD_LOST_FOCUS: host.focus = false; if (host.ready) { audioPause(true); for (auto& p : touchPad.pts) p = {}; } break;
    }
}
int32_t onInput(android_app*, AInputEvent* e) {
    int src = AInputEvent_getSource(e);
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_MOTION) {
        if ((src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
            auto A = [&](int a) { float v = AMotionEvent_getAxisValue(e, a, 0); return std::fabs(v) < .15f ? 0.f : v; };
            host.stick = {A(AMOTION_EVENT_AXIS_X), -A(AMOTION_EVENT_AXIS_Y)}; host.look = {A(AMOTION_EVENT_AXIS_Z), A(AMOTION_EVENT_AXIS_RZ)}; host.lt = std::max(A(AMOTION_EVENT_AXIS_LTRIGGER), A(AMOTION_EVENT_AXIS_BRAKE)); host.rt = std::max(A(AMOTION_EVENT_AXIS_RTRIGGER), A(AMOTION_EVENT_AXIS_GAS)); touchPad.enabled = false; return 1;
        }
        if (!(src & AINPUT_SOURCE_TOUCHSCREEN & ~AINPUT_SOURCE_CLASS_POINTER)) return 0;
        int act = AMotionEvent_getAction(e), k = act & AMOTION_EVENT_ACTION_MASK, i = (act & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
        auto send = [&](int i, int ph) { float x = AMotionEvent_getX(e, i), y = AMotionEvent_getY(e, i); touchPad.event(AMotionEvent_getPointerId(e, i), ph, x, y);
            auto& io = ImGui::GetIO(); io.AddMousePosEvent(x, y); if (ph == 0) io.AddMouseButtonEvent(0, true); else if (ph == 2) io.AddMouseButtonEvent(0, false); };   // mirror to ImGui so menu buttons work with touch
        if (k == AMOTION_EVENT_ACTION_DOWN || k == AMOTION_EVENT_ACTION_POINTER_DOWN) send(i, 0); else if (k == AMOTION_EVENT_ACTION_UP || k == AMOTION_EVENT_ACTION_POINTER_UP) send(i, 2);
        else if (k == AMOTION_EVENT_ACTION_MOVE) { for (size_t n = 0; n < AMotionEvent_getPointerCount(e); n++) send((int)n, 1); } else if (k == AMOTION_EVENT_ACTION_CANCEL) for (auto& p : touchPad.pts) p = {};
        return 1;
    }
    uint32_t b = 0; switch (AKeyEvent_getKeyCode(e)) { case AKEYCODE_BUTTON_A: b = B_JUMP; break; case AKEYCODE_BUTTON_R1: case AKEYCODE_BUTTON_R2: b = B_FIRE; break; case AKEYCODE_BUTTON_L1: case AKEYCODE_BUTTON_L2: b = B_AIM; break; case AKEYCODE_BUTTON_THUMBL: b = B_SPRINT; break; case AKEYCODE_BUTTON_Y: b = B_OUTFIT; break; case AKEYCODE_BUTTON_X: b = B_INTERACT; break; case AKEYCODE_BUTTON_START: b = B_RESTART; break; default: return 0; } // Back stays with the system
    if (AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_DOWN) host.pad |= b; else host.pad &= ~b; touchPad.enabled = false; return 1;
}
void gamepad() { if (touchPad.enabled) return; auto& in = world.input; uint32_t d = host.pad | (host.rt > .3f ? B_FIRE : 0) | (host.lt > .3f ? B_AIM : 0); in.touch = false; in.move = host.stick; in.look.x += host.look.x * .045f; in.look.y += host.look.y * .035f; in.down = d; in.pressed |= d & ~host.padPrev; host.padPrev = d; }
}
void android_main(android_app* app) {
    host.app = app; app->onAppCmd = onCmd; app->onInputEvent = onInput; vfs().assetManager = app->activity->assetManager; vfs().writeDir = app->activity->internalDataPath ? app->activity->internalDataPath : "";
    glueFocus = app->activity->callbacks->onWindowFocusChanged; app->activity->callbacks->onWindowFocusChanged = onFocus;
    ANativeActivity_setWindowFlags(app->activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    double last = now();
    while (!app->destroyRequested) {
        bool run = host.ready && host.window && host.focus; android_poll_source* s = nullptr;
        while (ALooper_pollOnce(run ? 0 : -1, nullptr, nullptr, (void**)&s) >= 0) { if (s) s->process(app, s); if (app->destroyRequested) break; run = host.ready && host.window && host.focus; s = nullptr; }
        if (app->destroyRequested) break; if (!run) { last = now(); continue; }
        double t = now(); float dt = float(t - last); last = t; int w = ANativeWindow_getWidth(app->window), h = ANativeWindow_getHeight(app->window); if (w <= 0 || h <= 0) continue;
        auto& io = ImGui::GetIO(); io.DisplaySize = {(float)w, (float)h}; io.DeltaTime = std::max(dt, 1e-4f); adaptResolution(dt, 12.f, std::min(1.f, 864.f / h)); /* 12 ms GPU leaves room for CPU submit + present inside the 16.7 ms frame */ gamepad(); playerFrame(w, h, dt); if (requestQuit) { requestQuit = false; app->destroyRequested = true; }
    }
    if (host.ready) { gpu.waitIdle(); audioStopAll(); }
    _exit(0); // globals would otherwise survive into the next launch of the same process
}
