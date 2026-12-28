// Black Engine example plugin: "Hello" — registers a Lua library, a bouncing
// component, and an editor tool, using only runtime/plugins.h.
// Build: part of the engine's CMake build (target plugin_hello) or by hand:
//   g++ -O2 -fPIC -shared -I src plugins/src/hello.cpp -o bin/plugins/black_hello.so
#define BLACK_PLUGIN_ONLY 1
#include "runtime/plugins.h"
#include <cstdio>
#include <cmath>
using namespace blk;
static BlackHost* H = nullptr; // set in black_plugin_init

static int lua_greet(void* Lv, void* ud) {
    (void)ud;
    void* L = Lv;
    auto* h = H;
    const char* who = h->lua_str(L, 1, "world");
    char buf[128]; snprintf(buf, sizeof buf, "Hello from a plugin, %s!", who);
    h->log(buf);
    h->lua_push_str(L, buf);
    return 1;
}
static int lua_count(void* L, void* ud) { (void)ud; H->lua_push_num(L, (double)H->ent_count()); return 1; }

// "Bouncer" component: makes its entity hop with a sine bounce.
struct Bouncer {
    float t = 0;
    float baseY = 0;
    bool init = false;
};
static void* bouncerCreate(void* ud) { (void)ud; return new Bouncer(); }
static void bouncerDestroy(void* inst, void* ud) { (void)ud; delete (Bouncer*)inst; }
static const char* kBouncerSchema = R"JSON([
  {"name":"height","type":"float","default":0.5,"min":0,"max":5},
  {"name":"speed","type":"float","default":2.0,"min":0,"max":20},
  {"name":"enabled","type":"bool","default":true},
  {"name":"wave","type":"string","default":"sine"}
])JSON";
static void bouncerUpdate(void* inst, BlackHost* h, int ent, int pc, float dt, void* ud) {
    (void)ud; auto* b = (Bouncer*)inst; if (!b) return;
    if (!h->field_bool(ent, pc, "enabled", 1)) { return; }
    float pos[3]; h->ent_get_pos(ent, pos);
    if (!b->init) { b->baseY = pos[1]; b->init = true; }
    b->t += dt * (float)h->field_num(ent, pc, "speed", 2.0);
    float hgt = (float)h->field_num(ent, pc, "height", 0.5);
    float y = b->baseY + fabsf(sinf(b->t)) * hgt;
    h->ent_set_pos(ent, pos[0], y, pos[2]);
}

static void toolMakeBouncer(BlackHost* h, void* ud) {
    (void)ud;
    int n = h->ent_count();
    int id = h->ent_spawn_box("Bouncer", 0, 1.5, 0, 1, 1, 1, -1);
    if (id >= 0) h->burst(0, 2, 6, 24, 1, 1, 0.3f, 3, 1.2f, 0.12f);
    char buf[128]; snprintf(buf, sizeof buf, "Created a box (entity %d, %d entities before) — add the 'Bouncer' plugin component in the inspector.", id, n);
    h->log(buf);
}

#if defined(_WIN32)
#define BLACK_PLUGIN_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#define BLACK_PLUGIN_EXPORT __attribute__((visibility("default")))
#else
#define BLACK_PLUGIN_EXPORT
#endif
extern "C" BLACK_PLUGIN_EXPORT void black_plugin_init(BlackHost* h) {
    H = h;
    h->lua_reg(nullptr, "hello", "greet", lua_greet, nullptr);
    h->lua_reg(nullptr, "hello", "count", lua_count, nullptr);
    h->register_component("Bouncer", kBouncerSchema, bouncerCreate, bouncerUpdate, bouncerDestroy, nullptr);
    h->register_tool("Make Bouncer Box", toolMakeBouncer, nullptr);
    h->log("Hello plugin loaded: lua hello.greet(), component Bouncer, tool 'Make Bouncer Box'");
}
