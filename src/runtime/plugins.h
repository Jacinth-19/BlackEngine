#pragma once
// Black Engine plugin ABI v1.
//
// A plugin is a shared library (.so/.dll/.dylib) exporting one C++ entry point:
//     extern "C" void black_plugin_init(blk::BlackHost* host);
// It receives a table of function pointers (the host) and may register:
//   * components  - data-driven behaviours saved in .blevel files under "pluginComponents"
//   * Lua library functions (callable from game scripts)
//   * editor tools (Tools menu in the editor)
// The header is intentionally dependency-free so plugins compile without the engine.
// See docs/plugins.md for the full guide and plugins/template/ for a starting point.
#include <cstdint>
namespace blk {
struct BlackHost;
using BlackLuaFn = int (*)(void* L, void* ud);
using BlackCompCreate = void* (*)(void* ud);
using BlackCompUpdate = void (*)(void* inst, BlackHost* host, int ent, int pcomp, float dt, void* ud);
using BlackCompDestroy = void (*)(void* inst, void* ud);
using BlackToolFn = void (*)(BlackHost* host, void* ud);
constexpr uint32_t BLACK_PLUGIN_ABI = 1;
struct BlackHost {
    uint32_t abi = BLACK_PLUGIN_ABI;
    // logging (goes to the engine log/console)
    void (*log)(const char* msg) = nullptr;
    // Lua binding helpers. L is a lua_State*. Register fn as lib.name (table created if needed).
    void (*lua_reg)(void* L, const char* lib, const char* name, BlackLuaFn fn, void* ud) = nullptr;
    int (*lua_top)(void* L) = nullptr;
    double (*lua_num)(void* L, int idx, double def) = nullptr;
    const char* (*lua_str)(void* L, int idx, const char* def) = nullptr;
    void (*lua_push_num)(void* L, double v) = nullptr;
    void (*lua_push_str)(void* L, const char* s) = nullptr;
    void (*lua_push_bool)(void* L, int b) = nullptr;
    // world access (entity ids are the engine's stable ids)
    int (*ent_count)() = nullptr;
    int (*ent_find)(const char* name) = nullptr;                       // first match or -1
    int (*ent_spawn_box)(const char* name, double x, double y, double z, double sx, double sy, double sz, int bodyType) = nullptr; // bodyType: -1 none, 0 static, 1 dynamic
    void (*ent_get_pos)(int id, float* xyz) = nullptr;
    void (*ent_set_pos)(int id, float x, float y, float z) = nullptr;
    void (*ent_rotate_y)(int id, float radians) = nullptr;             // delta rotation about Y
    void (*burst)(float x, float y, float z, int n, float r, float g, float b, float speed, float life, float size) = nullptr;
    void (*play_sound)(const char* name, float vol, float pitch) = nullptr;
    // plugin components. schemaJson: [{"name":"speed","type":"float","default":0.5,"min":-8,"max":8,"step":0.05}, ...]
    // types: float, int, bool, string, color ([r,g,b] 0..1)
    int (*register_component)(const char* name, const char* schemaJson, BlackCompCreate create, BlackCompUpdate update, BlackCompDestroy destroy, void* ud) = nullptr;
    double (*field_num)(int ent, int pcomp, const char* name, double def) = nullptr;
    const char* (*field_str)(int ent, int pcomp, const char* name, const char* def) = nullptr;
    int (*field_bool)(int ent, int pcomp, const char* name, int def) = nullptr;
    void (*set_field_num)(int ent, int pcomp, const char* name, double v) = nullptr;
    void (*set_field_str)(int ent, int pcomp, const char* name, const char* v) = nullptr;
    // editor tools (Tools menu). No-op in the standalone player.
    void (*register_tool)(const char* name, BlackToolFn fn, void* ud) = nullptr;
};
// Engine side (implemented in plugins.cpp):
void pluginLoadAll();                                   // scan plugin folders, load every library once
BlackHost& pluginHost();
void pluginLuaBind(void* L);                            // apply registered Lua functions to a new lua_State
int pluginCompType(const char* name);                   // -1 if unknown (plugin missing)
const char* pluginCompName(int type);
const char* pluginCompSchema(int type);                 // schema JSON string or ""
int pluginCompTypeCount();
bool pluginCompAdd(struct Entity& e, int type);         // attach with schema defaults
void pluginCompUpdate(struct Entity& e, float dt);
void pluginCompDestroy(struct Entity& e);
void pluginCompRemove(struct Entity& e, int index); // destroy + detach one component
int pluginToolCount();
const char* pluginToolName(int i);
void pluginToolRun(int i);
} // namespace blk
