// Black Engine - plugin loader and host API implementation (see runtime/plugins.h, docs/plugins.md)
#include "runtime/plugins.h"
#include "runtime/world.h"
#include <algorithm>
#include <filesystem>
extern "C" {
#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"
}
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace fs = std::filesystem;
namespace blk {
namespace {
struct LuaReg { std::string lib, name; BlackLuaFn fn; void* ud; };
struct ToolReg { std::string name; BlackToolFn fn; void* ud; };
struct CompType { std::string name, schema; BlackCompCreate create; BlackCompUpdate update; BlackCompDestroy destroy; void* ud; };
std::vector<LuaReg> luaRegs;
std::vector<ToolReg> toolRegs;
std::vector<CompType> compTypes;
BlackHost H;
bool hostReady = false, loadDone = false;
void hLog(const char* m) { LOGI("[plugin] %s", m ? m : ""); }
Entity* entById(int id) { return world.get(id); }
int hEntCount() { int n = 0; for (auto& e : world.ents) if (!e->dead) n++; return n; }
int hEntFind(const char* name) { auto* e = world.find(name); return e ? e->id : -1; }
int hSpawnBox(const char* name, double x, double y, double z, double sx, double sy, double sz, int bodyType) {
    auto* e = world.create(name && *name ? name : "Box");
    e->pos = {(float)x, (float)y, (float)z}; e->scale = {(float)sx, (float)sy, (float)sz};
    e->c[C_MESH] = makeComponent(C_MESH);
    if (bodyType >= 0) { e->c[C_BODY] = makeComponent(C_BODY); e->get<CBody>()->type = bodyType; }
    world.updateTransforms();
    return e->id;
}
void hGetPos(int id, float* xyz) { auto* e = entById(id); vec3 p = e ? e->pos : vec3(); xyz[0] = p.x; xyz[1] = p.y; xyz[2] = p.z; }
void hSetPos(int id, float x, float y, float z) { if (auto* e = entById(id)) { e->pos = {x, y, z}; world.updateTransforms(); } }
void hRotY(int id, float rad) { if (auto* e = entById(id)) { e->rot.y += rad * 57.2957795f; world.updateTransforms(); } }
void hBurst(float x, float y, float z, int n, float r, float g, float b, float speed, float life, float size) { world.burst({x, y, z}, {0, 1, 0}, std::max(1, n), {r, g, b}, speed, life, size, 1, 3); }
void hSound(const char* name, float vol, float pitch) { if (name && *name) audioPlay(name, vol, pitch); }
json& fieldsOf(int ent, int pc) { static json empty = json::object(); auto* e = entById(ent); if (e && pc >= 0 && pc < (int)e->pcomps.size()) return e->pcomps[pc].fields; return empty; }
double hFieldNum(int ent, int pc, const char* name, double def) { auto& f = fieldsOf(ent, pc); return f.is_object() && f.contains(name) && f[name].is_number() ? f[name].get<double>() : def; }
const char* hFieldStr(int ent, int pc, const char* name, const char* def) { static thread_local std::string buf; auto& f = fieldsOf(ent, pc); buf = f.is_object() && f.contains(name) && f[name].is_string() ? f[name].get<std::string>() : (def ? def : ""); return buf.c_str(); }
int hFieldBool(int ent, int pc, const char* name, int def) { auto& f = fieldsOf(ent, pc); return f.is_object() && f.contains(name) && f[name].is_boolean() ? (f[name].get<bool>() ? 1 : 0) : def; }
void hSetFieldNum(int ent, int pc, const char* name, double v) { auto& f = fieldsOf(ent, pc); if (f.is_object()) f[name] = v; }
void hSetFieldStr(int ent, int pc, const char* name, const char* v) { auto& f = fieldsOf(ent, pc); if (f.is_object()) f[name] = v ? v : ""; }
int hRegComp(const char* name, const char* schema, BlackCompCreate create, BlackCompUpdate update, BlackCompDestroy destroy, void* ud) {
    if (!name || !*name) return -1;
    for (int i = 0; i < (int)compTypes.size(); i++) if (compTypes[i].name == name) return i;
    compTypes.push_back({name, schema ? schema : "[]", create, update, destroy, ud});
    LOGI("[plugin] component '%s' registered", name);
    return (int)compTypes.size() - 1;
}
void hRegTool(const char* name, BlackToolFn fn, void* ud) { if (name && *name && fn) toolRegs.push_back({name, fn, ud}); }
void hLuaReg(void* L, const char* lib, const char* name, BlackLuaFn fn, void* ud) { (void)L; if (lib && name && fn) luaRegs.push_back({lib, name, fn, ud}); }
int hLuaTop(void* L) { return lua_gettop((lua_State*)L); }
double hLuaNum(void* L, int idx, double def) { return (double)luaL_optnumber((lua_State*)L, idx, def); }
const char* hLuaStr(void* L, int idx, const char* def) { const char* s = lua_tostring((lua_State*)L, idx); return s ? s : (def ? def : ""); }
void hLuaPushNum(void* L, double v) { lua_pushnumber((lua_State*)L, v); }
void hLuaPushStr(void* L, const char* s) { lua_pushstring((lua_State*)L, s ? s : ""); }
void hLuaPushBool(void* L, int b) { lua_pushboolean((lua_State*)L, b != 0); }
void ensureHost() {
    if (hostReady) return; hostReady = true;
    H.log = hLog; H.lua_reg = hLuaReg; H.lua_top = hLuaTop; H.lua_num = hLuaNum; H.lua_str = hLuaStr;
    H.lua_push_num = hLuaPushNum; H.lua_push_str = hLuaPushStr; H.lua_push_bool = hLuaPushBool;
    H.ent_count = hEntCount; H.ent_find = hEntFind; H.ent_spawn_box = hSpawnBox; H.ent_get_pos = hGetPos;
    H.ent_set_pos = hSetPos; H.ent_rotate_y = hRotY; H.burst = hBurst; H.play_sound = hSound;
    H.register_component = hRegComp; H.register_tool = hRegTool;
    H.field_num = hFieldNum; H.field_str = hFieldStr; H.field_bool = hFieldBool; H.set_field_num = hSetFieldNum; H.set_field_str = hSetFieldStr;
}
int luaThunk(lua_State* L) { auto* r = (LuaReg*)lua_touserdata(L, lua_upvalueindex(1)); return r && r->fn ? r->fn(L, r->ud) : 0; }
bool hasExt(const std::string& p) {
#if defined(_WIN32)
    std::string e = fs::path(p).extension().string(); return e == ".dll";
#elif defined(__APPLE__)
    std::string e = fs::path(p).extension().string(); return e == ".dylib" || e == ".so";
#else
    std::string e = fs::path(p).extension().string(); return e == ".so";
#endif
}
} // namespace
BlackHost& pluginHost() { ensureHost(); return H; }
void pluginLoadAll() {
#ifdef __ANDROID__
    return; // Android loads no arbitrary code; plugins are a desktop editor/player feature
#else
    if (loadDone) return; loadDone = true; ensureHost();
    std::vector<fs::path> dirs;
    auto add = [&](fs::path p) { if (!p.empty() && fs::is_directory(p) && std::find(dirs.begin(), dirs.end(), p) == dirs.end()) dirs.push_back(p); };
    add(fs::path(vfs().projectDir) / ".." / "plugins");
    add(fs::path("plugins"));
    add(fs::path(vfs().engineDir) / ".." / "bin" / "plugins");
    int loaded = 0;
    for (auto& d : dirs) {
        std::error_code ec; std::vector<fs::path> files;
        for (auto& e : fs::directory_iterator(d, ec)) if (e.is_regular_file() && hasExt(e.path().string())) files.push_back(e.path());
        std::sort(files.begin(), files.end());
        for (auto& f : files) {
            using InitFn = void (*)(BlackHost*);
            InitFn init = nullptr;
#if defined(_WIN32)
            HMODULE h = LoadLibraryA(f.string().c_str());
            if (h) init = (InitFn)(void*)GetProcAddress(h, "black_plugin_init");
#else
            void* h = dlopen(f.string().c_str(), RTLD_NOW | RTLD_LOCAL);
            if (h) init = (InitFn)dlsym(h, "black_plugin_init");
#endif
            if (!init) { LOGW("[plugin] %s has no black_plugin_init, skipped", f.filename().string().c_str()); continue; }
            init(&H); loaded++;
            LOGI("[plugin] loaded %s", f.filename().string().c_str());
        }
    }
    if (loaded) LOGI("[plugin] %d plugin(s) active, %zu components, %zu Lua functions, %zu tools", loaded, compTypes.size(), luaRegs.size(), toolRegs.size());
#endif
}
void pluginLuaBind(void* L_) {
    auto* L = (lua_State*)L_;
    for (auto& r : luaRegs) {
        lua_getglobal(L, r.lib.c_str());
        if (!lua_istable(L, -1)) { lua_pop(L, 1); lua_newtable(L); lua_pushvalue(L, -1); lua_setglobal(L, r.lib.c_str()); }
        lua_pushlightuserdata(L, (void*)&r);
        lua_pushcclosure(L, luaThunk, 1);
        lua_setfield(L, -2, r.name.c_str());
        lua_pop(L, 1);
    }
}
int pluginCompType(const char* name) { for (int i = 0; i < (int)compTypes.size(); i++) if (compTypes[i].name == name) return i; return -1; }
const char* pluginCompName(int type) { return type >= 0 && type < (int)compTypes.size() ? compTypes[type].name.c_str() : "Unknown plugin"; }
const char* pluginCompSchema(int type) { return type >= 0 && type < (int)compTypes.size() ? compTypes[type].schema.c_str() : ""; }
int pluginCompTypeCount() { return (int)compTypes.size(); }
bool pluginCompAdd(Entity& e, int type) {
    if (type < 0 || type >= (int)compTypes.size()) return false;
    json fields = json::object();
    json schema = json::parse(compTypes[type].schema, nullptr, false);
    if (schema.is_array()) for (auto& f : schema) {
        if (!f.is_object() || !f.contains("name")) continue;
        std::string n = f.value("name", std::string()), t = f.value("type", std::string("float"));
        if (f.contains("default")) fields[n] = f["default"];
        else if (t == "int") fields[n] = 0; else if (t == "bool") fields[n] = false; else if (t == "string") fields[n] = ""; else if (t == "color") fields[n] = {1, 1, 1}; else fields[n] = 0.0;
    }
    e.pcomps.push_back({type, nullptr, fields});
    return true;
}
void pluginCompUpdate(Entity& e, float dt) {
    for (int i = 0; i < (int)e.pcomps.size(); i++) {
        auto& pc = e.pcomps[i];
        if (pc.type < 0 || pc.type >= (int)compTypes.size()) continue;
        auto& ct = compTypes[pc.type];
        if (!pc.inst && ct.create) pc.inst = ct.create(ct.ud);
        if (ct.update) ct.update(pc.inst, &H, e.id, i, dt, ct.ud);
    }
}
void pluginCompDestroy(Entity& e) {
    for (auto& pc : e.pcomps) if (pc.inst && pc.type >= 0 && pc.type < (int)compTypes.size() && compTypes[pc.type].destroy) compTypes[pc.type].destroy(pc.inst, compTypes[pc.type].ud);
    e.pcomps.clear();
}
void pluginCompRemove(Entity& e, int index) {
    if (index < 0 || index >= (int)e.pcomps.size()) return;
    auto& pc = e.pcomps[index];
    if (pc.inst && pc.type >= 0 && pc.type < (int)compTypes.size() && compTypes[pc.type].destroy) compTypes[pc.type].destroy(pc.inst, compTypes[pc.type].ud);
    e.pcomps.erase(e.pcomps.begin() + index);
}
int pluginToolCount() { return (int)toolRegs.size(); }
const char* pluginToolName(int i) { return i >= 0 && i < (int)toolRegs.size() ? toolRegs[i].name.c_str() : ""; }
void pluginToolRun(int i) { if (i >= 0 && i < (int)toolRegs.size()) toolRegs[i].fn(&H, toolRegs[i].ud); }
} // namespace blk
