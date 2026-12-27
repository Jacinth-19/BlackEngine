// Black Engine - Lua 5.4 bindings
#include "runtime/world.h"
#include "runtime/cvar.h"
#include "imgui.h"
#include "runtime/physics2d.h"
#include "runtime/app.h"   // Project (build profile player settings)
#include "runtime/savegame.h"
#include "runtime/inputmap.h"
#include "runtime/net.h"
#include "runtime/loc.h"
#include "runtime/analytics.h"
#include "runtime/spline.h"
#include "runtime/vsdbg.h"
#include "runtime/terrain.h"
#include "runtime/voxel.h"
#include "core/phosphor.h"
#include "runtime/plugins.h"
#include "runtime/navmesh.h"
#include <DetourCrowd.h> // crowd agent state constants for nav.agentState
#include "runtime/video.h"
#include <cctype>
#include "runtime/rtrace.h"
extern "C" {
#include "lua.h"
#include "lualib.h"
#include "lauxlib.h"
}
#include <unordered_map>
#include <atomic>
#include <thread>
#include <mutex>
#include <queue>
#include <condition_variable>
#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace blk {
static float N(lua_State* L, int i, float d = 0) { return (float)luaL_optnumber(L, i, d); } static int I(lua_State* L, int i) { return (int)luaL_optinteger(L, i, 0); } static vec3 V(lua_State* L, int i) { return {N(L, i), N(L, i + 1), N(L, i + 2)}; } static Entity* E(lua_State* L, int i = 1) { return world.get((int)luaL_optinteger(L, i, 0)); } static int P3(lua_State* L, vec3 v) { lua_pushnumber(L, v.x); lua_pushnumber(L, v.y); lua_pushnumber(L, v.z); return 3; } static int B(lua_State* L, bool b) { lua_pushboolean(L, b); return 1; }
#define F(name) static int name(lua_State* L)
static int go_ofType(lua_State*), e_enabled(lua_State*);
static int pp_setInt(lua_State*), pp_getInt(lua_State*), pp_setFloat(lua_State*), pp_getFloat(lua_State*), pp_setString(lua_State*), pp_getString(lua_State*), pp_hasKey(lua_State*), pp_deleteKey(lua_State*), pp_deleteAll(lua_State*), pp_save(lua_State*);
static int tm_after(lua_State*), tm_every(lua_State*), tw_to(lua_State*), tw_number(lua_State*), h_stop(lua_State*), sc_startCo(lua_State*), sc_stopCo(lua_State*), sc_invoke(lua_State*), sc_invokeRep(lua_State*);
F(l_print) { std::string s; for (int i = 1; i <= lua_gettop(L); i++) { s += (i > 1 ? "  " : ""); s += luaL_tolstring(L, i, nullptr); lua_pop(L, 1); } logf(3, "%s", s.c_str()); return 0; }
F(e_find) { auto e = world.find(luaL_checkstring(L, 1)); if (!e) return 0; lua_pushinteger(L, e->id); return 1; }
F(e_all) { std::string p = luaL_checkstring(L, 1); lua_newtable(L); int n = 0; for (auto& e : world.ents) if (!e->dead && !e->isTemplate && e->name.rfind(p, 0) == 0) { bool t = false; for (auto q = world.get(e->parent); q; q = world.get(q->parent)) t |= q->isTemplate; if (t) continue; lua_pushinteger(L, e->id); lua_rawseti(L, -2, ++n); } return 1; }
F(e_child) { auto e = E(L); std::string n = luaL_checkstring(L, 2); if (e) for (int k : e->kids) if (auto c = world.get(k); c && c->name == n) { lua_pushinteger(L, k); return 1; } return 0; }
F(e_parent) { auto e = E(L); if (!e || !e->parent) return 0; lua_pushinteger(L, e->parent); return 1; }
F(e_alive) { auto e = E(L); return B(L, e && !e->dead); } F(e_name) { auto e = E(L); if (!e) return 0; lua_pushstring(L, e->name.c_str()); return 1; }
F(e_pos) { auto e = E(L); return e ? P3(L, e->world.pos()) : 0; } F(e_local) { auto e = E(L); return e ? P3(L, e->pos) : 0; } F(e_rot) { auto e = E(L); return e ? P3(L, e->rot) : 0; } F(e_scale) { auto e = E(L); return e ? P3(L, e->scale) : 0; }
F(e_setpos) { if (auto e = E(L)) e->pos = V(L, 2); return 0; } F(e_setrot) { if (auto e = E(L)) e->rot = V(L, 2); return 0; } F(e_setscale) { if (auto e = E(L)) e->scale = V(L, 2); return 0; } F(e_visible) { if (auto e = E(L)) e->visible = lua_toboolean(L, 2); return 0; } F(e_shown) { auto e = E(L); return B(L, e && e->visible); }
F(e_destroy) { world.destroy((int)luaL_checkinteger(L, 1)); return 0; } F(e_flash) { if (auto e = E(L)) { std::vector<Entity*> st{e}; while (!st.empty()) { auto x = st.back(); st.pop_back(); x->flash = N(L, 2, 1); for (int k : x->kids) if (auto c = world.get(k)) st.push_back(c); } } return 0; }
F(e_spawn) { auto s = world.find(luaL_checkstring(L, 1)); if (!s) return luaL_error(L, "no entity or template '%s'", lua_tostring(L, 1)); auto e = world.clone(s->id, 0); e->pos = V(L, 2); e->visible = true; e->isTemplate = false; world.updateTransforms(); lua_pushinteger(L, e->id); return 1; }
F(e_set) { auto e = E(L); if (!e) return 0; json v; int t = lua_type(L, 4); if (t == LUA_TBOOLEAN) v = (bool)lua_toboolean(L, 4); else if (t == LUA_TSTRING) v = lua_tostring(L, 4); else if (lua_gettop(L) >= 6) v = {lua_tonumber(L, 4), lua_tonumber(L, 5), lua_tonumber(L, 6)}; else v = lua_tonumber(L, 4); return B(L, setProperty(*e, luaL_checkstring(L, 2), luaL_checkstring(L, 3), v)); }
F(e_getp) { auto e = E(L); if (!e) return 0; json v = getProperty(*e, luaL_checkstring(L, 2), luaL_checkstring(L, 3)); if (v.is_boolean()) return B(L, v); if (v.is_number()) { lua_pushnumber(L, v); return 1; } if (v.is_string()) { lua_pushstring(L, v.get<std::string>().c_str()); return 1; } if (v.is_array()) return P3(L, {v[0], v[1], v[2]}); return 0; }
F(e_call) { auto e = E(L); if (!e) return 0; auto s = e->get<CScript>(); if (!s || s->ref < 0) return 0; int n = lua_gettop(L); lua_rawgeti(L, LUA_REGISTRYINDEX, s->ref); lua_getfield(L, -1, luaL_checkstring(L, 2)); if (!lua_isfunction(L, -1)) return 0; lua_insert(L, -2); for (int i = 3; i <= n; i++) lua_pushvalue(L, i); int top = lua_gettop(L) - (n - 2) - 2; lua_call(L, n - 2 + 1, LUA_MULTRET); return lua_gettop(L) - top; }
F(e_socket) { auto e = E(L); mat4 m; if (!e || !world.sockets(*e, luaL_checkstring(L, 2), m)) return 0; P3(L, m.pos()); P3(L, normalize(m.col(2))); return 6; }
F(e_morph) { Entity* e = E(L); if (!e) { lua_pushnil(L); return 1; } if (!e->get<CMorph>()) e->c[C_MORPH] = makeComponent(C_MORPH); auto* mo = e->get<CMorph>(); const char* nm = luaL_checkstring(L, 2); int idx = -1; for (int k = 0; k < 4; k++) if (mo->names[k] == nm) idx = k; if (idx < 0) { if (auto* cm = e->get<CModel>(); cm) if (auto* g = renderer.model(cm->path)) for (int k = 0; k < 4 && k < (int)g->morphNames.size(); k++) { mo->names[k] = g->morphNames[k]; if (mo->names[k] == nm) idx = k; } } if (idx < 0) { lua_pushnil(L); return 1; } if (lua_gettop(L) > 2) mo->w[idx] = (float)N(L, 3); lua_pushnumber(L, mo->w[idx]); return 1; }
F(e_jointbroken) { Entity* e = E(L); auto* j = e ? e->get<CJoint>() : nullptr; if (!j) { lua_pushnil(L); return 1; } lua_pushboolean(L, j->broken); return 1; }
F(e_jointreset) { Entity* e = E(L); if (e) if (auto* j = e->get<CJoint>()) j->broken = false; return 0; }
F(e_jointbreak) { Entity* e = E(L); if (e) if (auto* j = e->get<CJoint>()) j->broken = true; return 0; }
static CSprite* sprEnt(lua_State* L) { Entity* e = E(L); return e ? &e->add<CSprite>() : nullptr; }
static CSprite* sprFind(lua_State* L) { Entity* e = E(L); return e ? e->get<CSprite>() : nullptr; }
F(sp_get) { auto* s = sprFind(L); if (!s) { lua_pushnil(L); return 1; } lua_newtable(L);
    auto num = [&](const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); };
    auto str = [&](const char* k, const char* v) { lua_pushstring(L, v); lua_setfield(L, -2, k); };
    auto arr2 = [&](const char* k, double a, double b) { lua_newtable(L); lua_pushnumber(L, a); lua_rawseti(L, -2, 1); lua_pushnumber(L, b); lua_rawseti(L, -2, 2); lua_setfield(L, -2, k); };
    auto arr4 = [&](const char* k, double a, double b, double c, double d) { lua_newtable(L); lua_pushnumber(L, a); lua_rawseti(L, -2, 1); lua_pushnumber(L, b); lua_rawseti(L, -2, 2); lua_pushnumber(L, c); lua_rawseti(L, -2, 3); lua_pushnumber(L, d); lua_rawseti(L, -2, 4); lua_setfield(L, -2, k); };
    str("texture", s->path.c_str()); arr4("color", s->color.x, s->color.y, s->color.z, s->opacity);
    arr2("size", s->width, s->height); arr2("pivot", s->pivotX, s->pivotY);
    lua_pushboolean(L, s->flipX); lua_setfield(L, -2, "flipX"); lua_pushboolean(L, s->flipY); lua_setfield(L, -2, "flipY");
    num("layer", s->layer); num("order", s->order); str("filter", s->filter == 1 ? "nearest" : "linear");
    arr4("rect", s->rectX, s->rectY, s->rectW, s->rectH);
    return 1; }
F(sp_texture) { auto* s = sprEnt(L); if (s) s->path = luaL_optstring(L, 2, ""); return 0; }
F(sp_color) { auto* s = sprEnt(L); if (!s) return 0; s->color = {float(N(L, 2)), float(N(L, 3)), float(N(L, 4))}; if (lua_gettop(L) >= 5) s->opacity = float(N(L, 5)); return 0; }
F(sp_size) { auto* s = sprEnt(L); if (s) { s->width = float(N(L, 2)); s->height = float(N(L, 3)); } return 0; }
F(sp_pivot) { auto* s = sprEnt(L); if (s) { s->pivotX = float(N(L, 2)); s->pivotY = float(N(L, 3)); } return 0; }
F(sp_flip) { auto* s = sprEnt(L); if (s) { s->flipX = lua_toboolean(L, 2) != 0; if (lua_gettop(L) >= 3) s->flipY = lua_toboolean(L, 3) != 0; } return 0; }
F(sp_rect) { auto* s = sprEnt(L); if (s) { s->rectX = float(N(L, 2)); s->rectY = float(N(L, 3)); s->rectW = float(N(L, 4)); s->rectH = float(N(L, 5)); } return 0; }
F(sp_layer) { auto* s = sprEnt(L); if (s) { s->layer = (int)luaL_optinteger(L, 2, 0); s->order = (int)luaL_optinteger(L, 3, 0); } return 0; }
F(sp_filter) { auto* s = sprEnt(L); if (s) s->filter = !strcmp(luaL_optstring(L, 2, "linear"), "nearest") ? 1 : 0; return 0; }
static CSpriteAnimator* sanEnt(lua_State* L) { Entity* e = E(L); return e ? &e->add<CSpriteAnimator>() : nullptr; }
static CSpriteAnimator* sanFind(lua_State* L) { Entity* e = E(L); return e ? e->get<CSpriteAnimator>() : nullptr; }
F(san_play) { auto* a = sanEnt(L); if (!a) return 0; if (lua_isstring(L, 2)) { a->clip = lua_tostring(L, 2); a->loadedClip = "\x01"; a->frame = 0; a->time = 0; } a->playing = true; a->started = true; return 0; }
F(san_pause) { auto* a = sanFind(L); if (a) a->playing = false; return 0; }
F(san_resume) { auto* a = sanEnt(L); if (a) { a->playing = true; a->started = true; } return 0; }
F(san_frame) { auto* a = sanFind(L); if (!a) { lua_pushnil(L); return 1; } lua_pushinteger(L, a->frame); return 1; }
F(san_setframe) { auto* a = sanEnt(L); if (a) { a->frame = I(L, 2); a->time = 0; } return 0; }
F(san_speed) { auto* a = sanEnt(L); if (a) a->speed = N(L, 2); return 0; }
F(san_clip) { auto* a = sanEnt(L); if (a) { a->clip = luaL_optstring(L, 2, ""); a->loadedClip = "\x01"; a->frame = 0; a->time = 0; } return 0; }
F(san_loop) { auto* a = sanEnt(L); if (a) { const char* m = luaL_optstring(L, 2, "loop"); a->loop = !strcmp(m, "once") ? 1 : !strcmp(m, "pingpong") ? 2 : 0; } return 0; }
F(san_count) { auto* a = sanFind(L); if (!a || a->sheet.empty()) { lua_pushinteger(L, 0); return 1; } auto* sh = spriteSheet(a->sheet); lua_pushinteger(L, sh ? (lua_Integer)(a->frames.empty() ? sh->rects.size() : a->frames.size()) : 0); return 1; }
static CTilemap* tmEnt(lua_State* L) { Entity* e = E(L); return e ? &e->add<CTilemap>() : nullptr; }
static CTilemap* tmFind(lua_State* L) { Entity* e = E(L); if (!e) return nullptr; auto* t = e->get<CTilemap>(); if (t) tilemapEnsure(*t); return t; }
static bool tmIn(const CTilemap* t, int cx, int cy) { return t && cx >= 0 && cy >= 0 && cx < t->gridW && cy < t->gridH; }
static void tmResize(CTilemap* t) { if (t->gridW > 0 && t->gridH > 0 && (int)t->tiles.size() != t->gridW * t->gridH) t->tiles.resize((size_t)t->gridW * t->gridH, 0); }
static CVoxel* vxEnt(lua_State* L) { Entity* e = E(L); return e ? &e->add<CVoxel>() : nullptr; }
static CVoxel* vxFind(lua_State* L) { Entity* e = E(L); return e ? e->get<CVoxel>() : nullptr; }
static void vxRebuild(lua_State* L) { Entity* e = E(L); if (!e) return; voxelRebuild(*e); if (e->get<CBody>()) { world.removeBody(*e); world.addBody(*e); } }
F(vx_get) { auto* v = vxFind(L); if (!v || !voxelData(*v)) { lua_pushnil(L); return 1; } int m = voxelAt(*v, I(L, 2), I(L, 3), I(L, 4)); if (m < 0) lua_pushnil(L); else lua_pushinteger(L, m); return 1; }
F(vx_set) { auto* v = vxEnt(L); if (!v) return B(L, false); voxelData(*v); bool ok = voxelSet(*v, I(L, 2), I(L, 3), I(L, 4), I(L, 5)); if (ok) vxRebuild(L); return B(L, ok); }
F(vx_dig) { auto* v = vxEnt(L); if (!v) return B(L, false); voxelData(*v); bool ok = voxelSet(*v, I(L, 2), I(L, 3), I(L, 4), 0); if (ok) vxRebuild(L); return B(L, ok); }
F(vx_count) { auto* v = vxFind(L); if (!v || !voxelData(*v)) { lua_pushinteger(L, 0); return 1; } lua_pushinteger(L, voxelSolids(*v)); return 1; }
F(vx_size) { auto* v = vxFind(L); if (!v) { lua_pushinteger(L, 0); lua_pushinteger(L, 0); lua_pushinteger(L, 0); return 3; } lua_pushinteger(L, v->gx); lua_pushinteger(L, v->gy); lua_pushinteger(L, v->gz); return 3; }
F(vx_fill) { auto* v = vxEnt(L); if (!v) return B(L, false); voxelData(*v); int m = I(L, 2); for (auto& c : v->vox) c = (uint8_t)std::clamp(m, 0, 255); vxRebuild(L); return B(L, true); }
F(tm_get) { auto* t = tmFind(L); int cx = I(L, 2), cy = I(L, 3); if (!tmIn(t, cx, cy)) { lua_pushnil(L); return 1; } size_t i = (size_t)cy * t->gridW + cx; lua_pushinteger(L, (lua_Integer)(uint32_t)t->tiles[i]); return 1; }
F(tm_set) { auto* t = tmEnt(L); if (!t) return B(L, false); int cx = I(L, 2), cy = I(L, 3); if (t->gridW <= 0 || t->gridH <= 0) { t->gridW = std::max(cx + 1, 1); t->gridH = std::max(cy + 1, 1); } tmResize(t); if (!tmIn(t, cx, cy)) return B(L, false); t->tiles[(size_t)cy * t->gridW + cx] = (int)(int32_t)(uint32_t)luaL_optinteger(L, 4, 0); return B(L, true); }
F(tm_size) { auto* t = tmFind(L); if (!t) { lua_pushnil(L); return 1; } lua_pushinteger(L, t->gridW); lua_pushinteger(L, t->gridH); return 2; }
F(tm_orientation) { auto* t = tmFind(L); if (!t) { lua_pushnil(L); return 1; } lua_pushstring(L, TILEORIENT[std::clamp(t->orientation, 0, 4)]); return 1; }
F(tm_cell) { auto* t = tmFind(L); if (!t) { lua_pushnil(L); return 1; } lua_pushnumber(L, t->cellW); lua_pushnumber(L, t->cellH); return 2; }
F(tm_worldpos) { auto* t = tmFind(L); Entity* e = E(L); if (!t || !e) { lua_pushnil(L); return 1; } vec2 c = tileLocalCenter(*t, I(L, 2), I(L, 3)); return P3(L, xfPoint(e->world, {c.x, c.y, 0})); }
F(tm_tileat) { auto* t = tmFind(L); Entity* e = E(L); if (!t || !e) return 0; vec3 lp = xfPoint(inverse(e->world), V(L, 2)); int cx = 0, cy = 0; if (!tileFromLocal(*t, lp.x, lp.y, cx, cy)) return 0; lua_pushinteger(L, cx); lua_pushinteger(L, cy); size_t i = (size_t)cy * t->gridW + cx; lua_pushinteger(L, i < t->tiles.size() ? (lua_Integer)(uint32_t)t->tiles[i] : 0); return 3; }
F(tm_solid) { auto* t = tmFind(L); int cx = I(L, 2), cy = I(L, 3); if (!tmIn(t, cx, cy)) return B(L, false); return B(L, tileGidSolid(*t, t->tiles[(size_t)cy * t->gridW + cx])); }
F(tm_autotile) { auto* t = tmEnt(L); if (!t) { lua_pushnil(L); return 1; } int cx = I(L, 2), cy = I(L, 3); tmResize(t); if (!tmIn(t, cx, cy)) { lua_pushnil(L); return 1; } int mode = !strcmp(luaL_optstring(L, 5, "cardinal16"), "blob47") ? 1 : 0; int gid = tileAutotile(*t, cx, cy, I(L, 4), mode); t->tiles[(size_t)cy * t->gridW + cx] = gid; lua_pushinteger(L, (lua_Integer)(uint32_t)gid); return 1; }
F(tm_rules) { auto* t = tmEnt(L); if (!t) { lua_pushinteger(L, 0); return 1; } tmResize(t); json j = json::parse(readText(luaL_optstring(L, 2, "")), nullptr, false); lua_pushinteger(L, j.is_discarded() ? 0 : tileApplyRules(*t, j)); return 1; }
F(tm_fill) { auto* t = tmEnt(L); if (!t) return B(L, false); int gid = I(L, 2), x0 = I(L, 3), y0 = I(L, 4), x1 = I(L, 5), y1 = I(L, 6); if (x1 < x0) std::swap(x0, x1); if (y1 < y0) std::swap(y0, y1); tmResize(t); int n = 0; for (int cy = y0; cy <= y1; cy++) for (int cx = x0; cx <= x1; cx++) if (tmIn(t, cx, cy)) { t->tiles[(size_t)cy * t->gridW + cx] = gid; n++; } lua_pushinteger(L, n); return 1; }
static CVideo* vidEnt(lua_State* L) { Entity* e = E(L); auto* v = e ? e->get<CVideo>() : nullptr; if (v && !v->vp) videoEnsure(*v); return v; }
F(vd_play) { auto* v = vidEnt(L); if (v && v->vp) v->vp->play(); return 0; }
F(vd_pause) { auto* v = vidEnt(L); if (v && v->vp) v->vp->pause(); return 0; }
F(vd_stop) { auto* v = vidEnt(L); if (v && v->vp) v->vp->stop(); return 0; }
F(vd_seek) { auto* v = vidEnt(L); if (v && v->vp) v->vp->seek(N(L, 2)); return 0; }
F(vd_step) { auto* v = vidEnt(L); if (v && v->vp) v->vp->stepFrames((int)luaL_optinteger(L, 2, 1)); return 0; }
F(vd_time) { auto* v = vidEnt(L); if (!v || !v->vp || !v->vp->ready()) { lua_pushnil(L); return 1; } lua_pushnumber(L, v->vp->time()); return 1; }
F(vd_duration) { auto* v = vidEnt(L); if (!v || !v->vp || !v->vp->ready()) { lua_pushnil(L); return 1; } lua_pushnumber(L, v->vp->duration()); return 1; }
F(vd_frame) { auto* v = vidEnt(L); if (!v || !v->vp || !v->vp->ready()) { lua_pushnil(L); return 1; } lua_pushinteger(L, v->vp->frame()); return 1; }
F(vd_frames) { auto* v = vidEnt(L); if (!v || !v->vp || !v->vp->ready()) { lua_pushnil(L); return 1; } lua_pushinteger(L, v->vp->frames()); return 1; }
F(vd_playing) { auto* v = vidEnt(L); lua_pushboolean(L, v && v->vp && v->vp->playing()); return 1; }
F(vd_ready) { auto* v = vidEnt(L); lua_pushboolean(L, v && v->vp && v->vp->ready()); return 1; }
F(vd_speed) { auto* v = vidEnt(L); if (!v) { lua_pushnil(L); return 1; } if (lua_gettop(L) > 1) { v->speed = N(L, 2); if (v->vp) v->vp->setSpeed(v->speed); } lua_pushnumber(L, v->speed); return 1; }
F(vd_size) { auto* v = vidEnt(L); if (!v || !v->vp || !v->vp->ready()) return 0; lua_pushnumber(L, v->vp->width()); lua_pushnumber(L, v->vp->height()); return 2; }
F(e_point) { auto e = E(L); return e ? P3(L, xfPoint(e->world, V(L, 2))) : 0; }
F(p_ray) { auto h = world.ray(V(L, 1), V(L, 4), N(L, 7, 100), true, (int)luaL_optinteger(L, 8, 0)); if (!h.hit) return 0; lua_newtable(L); auto s = [&](const char* k, float v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }; s("x", h.p.x); s("y", h.p.y); s("z", h.p.z); s("nx", h.n.x); s("ny", h.n.y); s("nz", h.n.z); s("t", h.t); lua_pushinteger(L, h.ent); lua_setfield(L, -2, "ent"); return 1; }
F(p_impulse) { world.impulse((int)luaL_checkinteger(L, 1), V(L, 2), V(L, 5)); return 0; }
F(p_breakg) { auto e = E(L); if (!e || !e->get<CGlass>() || e->get<CGlass>()->broken) return B(L, false); world.breakGlass(*e, V(L, 2), V(L, 5), N(L, 8, 4)); return B(L, true); } F(p_isglass) { auto e = E(L); return B(L, e && e->get<CGlass>() && !e->get<CGlass>()->broken); }

static b2Body* p2Body(Entity* e) { if (!e || !world.phys2d) return nullptr; auto* c = e->get<CBody2D>(); return c ? Physics2D::bodyOf(*c) : nullptr; }
F(p2_vel) { auto* b = p2Body(E(L)); if (!b) { lua_pushnumber(L, 0); lua_pushnumber(L, 0); return 2; } auto v = b->GetLinearVelocity(); lua_pushnumber(L, v.x); lua_pushnumber(L, v.y); return 2; }
F(p2_setvel) { auto* b = p2Body(E(L)); if (b) { b->SetLinearVelocity(b2Vec2((float)N(L, 2, 0), (float)N(L, 3, 0))); b->SetAwake(true); } return 0; }
F(p2_angvel) { auto* b = p2Body(E(L)); lua_pushnumber(L, b ? b->GetAngularVelocity() : 0); return 1; }
F(p2_setangvel) { auto* b = p2Body(E(L)); if (b) { b->SetAngularVelocity((float)N(L, 2, 0)); b->SetAwake(true); } return 0; }
F(p2_impulse) { auto* b = p2Body(E(L)); if (b) b->ApplyLinearImpulseToCenter(b2Vec2((float)N(L, 2, 0), (float)N(L, 3, 0)), true); return 0; }
F(p2_force) { auto* b = p2Body(E(L)); if (b) b->ApplyForceToCenter(b2Vec2((float)N(L, 2, 0), (float)N(L, 3, 0)), true); return 0; }
F(p2_wake) { auto* b = p2Body(E(L)); if (b) b->SetAwake(true); return 0; }
F(p2_sleeping) { auto* b = p2Body(E(L)); return B(L, b && !b->IsAwake()); }
F(p2_mass) { auto* b = p2Body(E(L)); lua_pushnumber(L, b ? b->GetMass() : 0); return 1; }
F(p2_touching) { if (!world.phys2d) return B(L, false); return B(L, world.phys2d->touching((int)luaL_checkinteger(L, 1), (int)luaL_checkinteger(L, 2))); }
F(p2_ray) { if (!world.phys2d) return 0; float x1 = (float)N(L, 1, 0), y1 = (float)N(L, 2, 0), x2 = (float)N(L, 3, 0), y2 = (float)N(L, 4, 0); Entity* hit; float fr, nx, ny; if (!world.phys2d->raycast(x1, y1, x2, y2, hit, fr, nx, ny)) return 0; lua_newtable(L); auto s = [&](const char* k, float v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }; s("x", x1 + (x2 - x1) * fr); s("y", y1 + (y2 - y1) * fr); s("nx", nx); s("ny", ny); s("t", fr); lua_pushinteger(L, hit->id); lua_setfield(L, -2, "ent"); return 1; }
F(p2_overlap) { if (!world.phys2d) return 0; auto out = world.phys2d->overlapCircle(world, (float)N(L, 1, 0), (float)N(L, 2, 0), (float)N(L, 3, 1)); lua_newtable(L); int n = 0; for (auto* e : out) { lua_pushinteger(L, e->id); lua_rawseti(L, -2, ++n); } return 1; }
F(p2_setgrav) { if (world.phys2d) world.phys2d->setGravity((float)N(L, 1, 0), (float)N(L, 2, -9.8)); return 0; }
F(p2_grav) { float x = 0, y = -9.8f; if (world.phys2d) world.phys2d->gravity(x, y); lua_pushnumber(L, x); lua_pushnumber(L, y); return 2; }

F(gb_set) { vec4 v{(float)N(L, 2, 0), (float)N(L, 3, 0), (float)N(L, 4, 0), (float)N(L, 5, 1)}; renderer.setGlobal(luaL_checkstring(L, 1), v); return 0; }
F(gb_get) { vec4 v = renderer.getGlobal(luaL_checkstring(L, 1)); lua_pushnumber(L, v.x); lua_pushnumber(L, v.y); lua_pushnumber(L, v.z); lua_pushnumber(L, v.w); return 4; }
F(gb_list) { lua_newtable(L); int n = 0; for (auto& g : renderer.globalList) { lua_pushstring(L, g.name.c_str()); lua_rawseti(L, -2, ++n); } return 1; }
// --- Batch AD: HTTP client (hardened) ---
// libcurl is dlopen'd at runtime (libcurl.so.4 / curl.dll / libcurl.dylib) so
// no link-time dependency is needed; the client degrades to a clear error
// when the library is absent. Async requests run on a worker thread pool and
// deliver results through Script::httpPoll on the script thread; the
// synchronous form blocks but with timeouts and a size cap.
#ifndef CURL_GLOBAL_NOTHING
#define CURL_GLOBAL_NOTHING 0L
#define CURL_GLOBAL_ALL 3L
#define CURLE_OK 0
#define CURLE_COULDNT_CONNECT 7
#define CURLE_OPERATION_TIMEDOUT 28
#define CURLINFO_RESPONSE_CODE 0x200002
#define CURLINFO_TOTAL_TIME 0x30000A
#define CURLOPT_URL 10002
#define CURLOPT_POSTFIELDS 10015
#define CURLOPT_WRITEFUNCTION 20011
#define CURLOPT_WRITEDATA 10001
#define CURLOPT_FOLLOWLOCATION 52
#define CURLOPT_TIMEOUT 13
#define CURLOPT_CONNECTTIMEOUT 78
#define CURLOPT_NOSIGNAL 172
#define CURLOPT_HTTPHEADER 10023
#define CURLOPT_HTTPGET 80
#define CURLOPT_POST 47
#define CURLOPT_CUSTOMREQUEST 10036
#endif
typedef void blk_CURL;
struct blk_slist { char* data; blk_slist* next; };
typedef blk_CURL* (*blk_easy_init_t)();
typedef int (*blk_easy_setopt_t)(blk_CURL*, int, ...);
typedef int (*blk_easy_perform_t)(blk_CURL*);
typedef long (*blk_easy_getinfo_t)(blk_CURL*, int, ...);
typedef void (*blk_easy_cleanup_t)(blk_CURL*);
typedef blk_slist* (*blk_slist_append_t)(blk_slist*, const char*);
typedef void (*blk_slist_free_t)(blk_slist*);
typedef int (*blk_global_init_t)(long);
typedef const char* (*blk_easy_strerror_t)(int);
struct blk_curl_api {
    blk_easy_init_t easy_init = nullptr; blk_easy_setopt_t easy_setopt = nullptr;
    blk_easy_perform_t easy_perform = nullptr; blk_easy_cleanup_t easy_cleanup = nullptr;
    blk_easy_getinfo_t easy_getinfo = nullptr; blk_slist_append_t slist_append = nullptr;
    blk_slist_free_t slist_free_all = nullptr; blk_global_init_t global_init = nullptr;
    blk_easy_strerror_t easy_strerror = nullptr;
    bool ok() const { return easy_init && easy_setopt && easy_perform && easy_cleanup; }
};
static const blk_curl_api& blkCurlApi() {
    static blk_curl_api api;
    static std::once_flag once;
    std::call_once(once, [&]() {
#if defined(_WIN32)
        const char* names[] = {"libcurl.dll", "curllib.dll", nullptr};
        for (int i = 0; names[i]; i++) {
            HMODULE m = LoadLibraryA(names[i]);
            if (!m) continue;
            api.easy_init = (blk_easy_init_t)GetProcAddress(m, "curl_easy_init");
            api.easy_setopt = (blk_easy_setopt_t)GetProcAddress(m, "curl_easy_setopt");
            api.easy_perform = (blk_easy_perform_t)GetProcAddress(m, "curl_easy_perform");
            api.easy_cleanup = (blk_easy_cleanup_t)GetProcAddress(m, "curl_easy_cleanup");
            api.easy_getinfo = (blk_easy_getinfo_t)GetProcAddress(m, "curl_easy_getinfo");
            api.slist_append = (blk_slist_append_t)GetProcAddress(m, "curl_slist_append");
            api.slist_free_all = (blk_slist_free_t)GetProcAddress(m, "curl_slist_free_all");
            api.global_init = (blk_global_init_t)GetProcAddress(m, "curl_global_init");
            api.easy_strerror = (blk_easy_strerror_t)GetProcAddress(m, "curl_easy_strerror");
            if (api.ok()) break;
        }
#else
        const char* names[] = {"libcurl.so.4", "libcurl.so", "libcurl-gnutls.so.4", "/usr/lib/x86_64-linux-gnu/libcurl.so.4", nullptr};
        for (int i = 0; names[i]; i++) {
            void* m = dlopen(names[i], RTLD_LAZY);
            if (!m) continue;
            api.easy_init = (blk_easy_init_t)dlsym(m, "curl_easy_init");
            api.easy_setopt = (blk_easy_setopt_t)dlsym(m, "curl_easy_setopt");
            api.easy_perform = (blk_easy_perform_t)dlsym(m, "curl_easy_perform");
            api.easy_cleanup = (blk_easy_cleanup_t)dlsym(m, "curl_easy_cleanup");
            api.easy_getinfo = (blk_easy_getinfo_t)dlsym(m, "curl_easy_getinfo");
            api.slist_append = (blk_slist_append_t)dlsym(m, "curl_slist_append");
            api.slist_free_all = (blk_slist_free_t)dlsym(m, "curl_slist_free_all");
            api.global_init = (blk_global_init_t)dlsym(m, "curl_global_init");
            api.easy_strerror = (blk_easy_strerror_t)dlsym(m, "curl_easy_strerror");
            if (api.ok()) break;
        }
#endif
        if (api.global_init) api.global_init(CURL_GLOBAL_ALL);
    });
    return api;
}
struct blk_http_job {
    std::string method, url, body;
    std::vector<std::pair<std::string, std::string>> hdr;
    std::shared_ptr<std::string> sink; // body (shared with the request slot)
    std::shared_ptr<std::string> err;  // error text ("" on success)
    std::shared_ptr<std::atomic<long long>> code;
    std::shared_ptr<std::atomic<int>> done;
    int timeoutSec = 10;
};
static size_t blk_http_write(void* ptr, size_t sz, size_t nm, void* ud) {
    auto* s = (std::string*)ud;
    size_t n = sz * nm;
    if (s->size() + n > 16ull * 1024 * 1024) return 0; // hard cap: abort the transfer
    s->append((const char*)ptr, n);
    return n;
}
static void blk_http_run(const blk_http_job& j) {
    const blk_curl_api& api = blkCurlApi();
    if (!api.ok()) { *j.err = "libcurl not available on this system"; *j.done = 1; return; }
    blk_CURL* c = api.easy_init();
    if (!c) { *j.err = "curl_easy_init failed"; *j.done = 1; return; }
    api.easy_setopt(c, CURLOPT_URL, j.url.c_str());
    std::string m = j.method;
    for (auto& ch : m) ch = (char)toupper((unsigned char)ch);
    if (m == "GET" || m.empty()) api.easy_setopt(c, CURLOPT_HTTPGET, 1L);
    else if (m == "POST") { api.easy_setopt(c, CURLOPT_POST, 1L); api.easy_setopt(c, CURLOPT_POSTFIELDS, j.body.c_str()); }
    else { api.easy_setopt(c, CURLOPT_CUSTOMREQUEST, m.c_str()); if (!j.body.empty()) api.easy_setopt(c, CURLOPT_POSTFIELDS, j.body.c_str()); }
    api.easy_setopt(c, CURLOPT_WRITEFUNCTION, (void*)&blk_http_write);
    api.easy_setopt(c, CURLOPT_WRITEDATA, (void*)j.sink.get());
    api.easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    api.easy_setopt(c, CURLOPT_TIMEOUT, (long)std::max(1, j.timeoutSec));
    api.easy_setopt(c, CURLOPT_CONNECTTIMEOUT, (long)std::min(5, std::max(1, j.timeoutSec)));
    api.easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    blk_slist* hdrs = nullptr;
    if (api.slist_append) for (auto& [k, v] : j.hdr) { std::string line = k + ": " + v; hdrs = api.slist_append(hdrs, line.c_str()); }
    if (hdrs) api.easy_setopt(c, CURLOPT_HTTPHEADER, hdrs);
    int rc = api.easy_perform(c);
    long code = 0;
    if (api.easy_getinfo) api.easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    *j.code = code;
    if (rc != 0) {
        const char* e = api.easy_strerror ? api.easy_strerror(rc) : "?";
        *j.err = std::string("curl error ") + std::to_string(rc) + ": " + e;
    }
    if (hdrs && api.slist_free_all) api.slist_free_all(hdrs);
    api.easy_cleanup(c);
    *j.done = 1;
}
struct blk_http_pool {
    std::mutex m; std::condition_variable cv;
    std::queue<blk_http_job> q; bool stop = false;
    std::vector<std::thread> th;
    blk_http_pool() { for (int i = 0; i < 3; i++) th.emplace_back([this]() {
        for (;;) {
            blk_http_job j;
            { std::unique_lock<std::mutex> lk(m); cv.wait(lk, [&]() { return stop || !q.empty(); }); if (stop && q.empty()) return; if (q.empty()) continue; j = std::move(q.front()); q.pop(); }
            blk_http_run(j);
        }
    }); }
    ~blk_http_pool() { { std::lock_guard<std::mutex> lk(m); stop = true; } cv.notify_all(); for (auto& t : th) if (t.joinable()) t.join(); }
    void push(blk_http_job&& j) { { std::lock_guard<std::mutex> lk(m); q.push(std::move(j)); } cv.notify_one(); }
};
static blk_http_pool& blkHttpPool() { static blk_http_pool p; return p; }
// Script-side request slots: Lua `http` module.
int Script::httpStart(const std::string& method, const std::string& url, const std::string& body, const std::vector<std::pair<std::string, std::string>>& hdr, int owner, int fnRef, int timeoutSec) {
    blk_http_job j;
    j.method = method; j.url = url; j.body = body; j.hdr = hdr; j.timeoutSec = timeoutSec;
    j.sink = std::make_shared<std::string>(); j.err = std::make_shared<std::string>();
    j.code = std::make_shared<std::atomic<long long>>(0); j.done = std::make_shared<std::atomic<int>>(0);
    HttpReq r; r.id = httpNext++; r.owner = owner; r.fnRef = fnRef; r.sink = j.sink;
    // copy the shared handles into a hidden side table via lambda capture is
    // not possible; instead store them in the job and a lookup map below.
    httpReqs.push_back(r);
    // stash full job state in a registry keyed by id (file-static)
    extern std::unordered_map<int, blk_http_job> g_httpJobs;
    blk_http_job jj = j;
    g_httpJobs[r.id] = std::move(jj);
    blkHttpPool().push(std::move(j)); // NOTE: shares sink/err/code/done with the registry copy
    return r.id;
}
bool Script::httpTake(int id, std::string& out, long long& code, std::string& err) {
    extern std::unordered_map<int, blk_http_job> g_httpJobs;
    auto it = g_httpJobs.find(id);
    if (it == g_httpJobs.end() || !it->second.done || !(*it->second.done)) return false;
    out = *it->second.sink; code = *it->second.code; err = *it->second.err;
    g_httpJobs.erase(it);
    for (auto i = httpReqs.begin(); i != httpReqs.end(); ++i) if (i->id == id) { if (i->fnRef) luaL_unref(L, LUA_REGISTRYINDEX, i->fnRef); httpReqs.erase(i); break; }
    return true;
}
void Script::httpPoll() {
    if (httpReqs.empty()) return;
    extern std::unordered_map<int, blk_http_job> g_httpJobs;
    for (auto it = httpReqs.begin(); it != httpReqs.end();) {
        if (!it->fnRef) { ++it; continue; } // poll-style requests are consumed by httpTake, not here
        auto jit = g_httpJobs.find(it->id);
        if (jit == g_httpJobs.end() || !jit->second.done || !(*jit->second.done)) { ++it; continue; }
        std::string body = *jit->second.sink, err = *jit->second.err;
        long long code = *jit->second.code;
        int fn = it->fnRef; int id = it->id;
        g_httpJobs.erase(jit);
        it = httpReqs.erase(it);
        if (fn) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, fn);
            lua_pushstring(L, body.c_str());
            lua_pushinteger(L, (lua_Integer)code);
            lua_pushstring(L, err.c_str());
            lua_pushinteger(L, id);
            if (lua_pcall(L, 4, 0, 0)) lua_pop(L, 1);
            luaL_unref(L, LUA_REGISTRYINDEX, fn);
        }
    }
}
std::unordered_map<int, blk_http_job> g_httpJobs;



// --- http Lua API (Batch AD) ---
static int selfEnt(lua_State* L, int idx); // defined below (script self table -> entity id)
static blk_http_job blkHttpJob(const std::string& method, const std::string& url, const std::string& body, const std::vector<std::pair<std::string, std::string>>& hdr) {
    blk_http_job j; j.method = method; j.url = url; j.body = body; j.hdr = hdr; j.timeoutSec = 10;
    j.sink = std::make_shared<std::string>(); j.err = std::make_shared<std::string>();
    j.code = std::make_shared<std::atomic<long long>>(0); j.done = std::make_shared<std::atomic<int>>(0);
    return j;
}
static std::vector<std::pair<std::string, std::string>> ht_headers(lua_State* L, int idx) {
    std::vector<std::pair<std::string, std::string>> hdr;
    if (lua_istable(L, idx)) { lua_pushnil(L); while (lua_next(L, idx)) { const char* k = lua_tostring(L, -2); const char* v = lua_tostring(L, -1); if (k && v) hdr.push_back({k, v}); lua_pop(L, 1); } }
    return hdr;
}
static void ht_push3(lua_State* L, blk_http_job& j) { lua_pushstring(L, j.sink->c_str()); lua_pushinteger(L, (lua_Integer)*j.code); lua_pushstring(L, j.err->c_str()); }
F(ht_get) { blk_http_job j = blkHttpJob("GET", luaL_optstring(L, 1, ""), "", {}); blk_http_run(j); ht_push3(L, j); return 3; }
F(ht_request) { blk_http_job j = blkHttpJob(luaL_optstring(L, 1, "GET"), luaL_optstring(L, 2, ""), luaL_optstring(L, 3, ""), ht_headers(L, 4)); blk_http_run(j); ht_push3(L, j); return 3; }
F(ht_async) { int fnRef = 0; if (lua_isfunction(L, 5)) fnRef = luaL_ref(L, LUA_REGISTRYINDEX);
    int owner = lua_isnumber(L, 6) ? I(L, 6) : lua_istable(L, 6) ? selfEnt(L, 6) : 0;
    if (!world.script) { lua_pushinteger(L, 0); return 1; }
    int id = world.script->httpStart(luaL_optstring(L, 1, "GET"), luaL_optstring(L, 2, ""), luaL_optstring(L, 3, ""), ht_headers(L, 4), owner, fnRef, 10);
    lua_pushinteger(L, id); return 1; }
F(ht_poll) { std::string body, err; long long code = 0; int id = I(L, 1);
    if (!world.script || !world.script->httpTake(id, body, code, err)) { lua_pushnil(L); return 1; }
    lua_pushstring(L, body.c_str()); lua_pushinteger(L, (lua_Integer)code); lua_pushstring(L, err.c_str()); return 3; }
F(ht_texture) { std::string url = luaL_optstring(L, 1, ""); std::string key = luaL_optstring(L, 2, ""); bool force = lua_toboolean(L, 3);
    if (key.empty()) { size_t p = url.find_last_of('/'); key = p != std::string::npos ? url.substr(p + 1) : url; if (key.empty()) key = "http-tex"; }
    std::string full = "http:" + key;
    if (!force && renderer.texCached(full)) { lua_pushboolean(L, true); return 1; }
    blk_http_job j = blkHttpJob("GET", url, "", {}); blk_http_run(j);
    if (!j.err->empty() || *j.code < 200 || *j.code >= 400 || j.sink->empty()) { fprintf(stderr, "[http] texture %s failed code=%lld err=%s\n", url.c_str(), (long long)*j.code, j.err->c_str()); lua_pushboolean(L, false); return 1; }
    lua_pushboolean(L, renderer.registerTextureBytes(full, *j.sink)); return 1; }

F(ind_add) { auto* e = E(L); if (e) e->add<CIndicator>(); return 0; }
F(ind_set) { auto* e = E(L); if (!e) return B(L, false); json v; int t = lua_type(L, 3); if (t == LUA_TBOOLEAN) v = (bool)lua_toboolean(L, 3); else if (t == LUA_TSTRING) v = luaL_checkstring(L, 3); else if (lua_gettop(L) >= 6) v = {lua_tonumber(L, 3), lua_tonumber(L, 4), lua_tonumber(L, 5)}; else v = lua_tonumber(L, 3); return B(L, setProperty(*e, "Off-Screen Indicator", luaL_checkstring(L, 2), v)); }
F(ind_get) { auto* e = E(L); if (!e) return 0; json v = getProperty(*e, "Off-Screen Indicator", luaL_checkstring(L, 2)); if (v.is_boolean()) return B(L, v); if (v.is_number()) { lua_pushnumber(L, v); return 1; } if (v.is_string()) { lua_pushstring(L, v.get<std::string>().c_str()); return 1; } if (v.is_array()) return P3(L, {v[0], v[1], v[2]}); return 0; }



F(l_hit) { vec3 h; int id = 0; if (!clothRay(V(L, 1), V(L, 4), N(L, 7, 100), N(L, 8, 0), h, id)) return 0; P3(L, h); lua_pushinteger(L, id); return 4; } F(l_blast) { clothBlast(V(L, 1), N(L, 4, 2), N(L, 5, 6)); return 0; } F(l_cut) { clothCut(V(L, 1), N(L, 4, .1f)); return 0; } F(l_release) { if (auto e = E(L)) clothPin(*e, false); return 0; } F(l_repin) { if (auto e = E(L)) clothPin(*e, true); return 0; } F(l_reset) { if (auto e = E(L)) clothReset(*e); return 0; }
F(l_grab) { if (auto e = E(L)) clothGrab(*e, V(L, 2)); return 0; } F(l_drag) { if (auto e = E(L)) clothDrag(*e, V(L, 2)); return 0; } F(l_letgo) { if (auto e = E(L)) clothLetGo(*e); return 0; }
F(l_strain) { auto e = E(L); int t = 0; float s2 = e ? clothStrain(*e, t) : 0; lua_pushnumber(L, s2 * 100); lua_pushinteger(L, t); return 2; }
F(l_drop) { auto e = E(L); std::string ts = luaL_optstring(L, 2, "water"); int ty = ts == "blood" ? 1 : ts == "lotion" ? 2 : 0; if (e) clothDrop(*e, ty, (int)luaL_optinteger(L, 3, 6)); return 0; }
F(l_drops) { auto e = E(L); lua_pushinteger(L, e ? clothDrops(*e) : 0); return 1; }
F(l_falling) { auto e = E(L); lua_pushinteger(L, e ? clothFalling(*e) : 0); return 1; }
F(l_dropy) { auto e = E(L); lua_pushnumber(L, e ? clothDropY(*e) : -1); return 1; }
F(l_wipe) { auto e = E(L); if (e) clothWipe(*e); return 0; }
F(l_near) { auto e = E(L); lua_pushnumber(L, e ? clothNear(*e, V(L, 2)) : 1e9); return 1; }
F(l_bounds) { auto e = E(L); vec3 lo, hi; if (!e || !clothWorldBounds(*e, lo, hi)) return 0; P3(L, lo); P3(L, hi); return 6; }
F(l_wind) { if (lua_gettop(L) >= 3) world.windPush = V(L, 1); return P3(L, world.wind + world.windPush); }
F(c_move) { if (auto e = E(L)) if (auto c = e->get<CCharacter>()) { c->want = {N(L, 2), 0, N(L, 3)}; if (N(L, 4) > 0) c->jump = N(L, 4); } return 0; } F(c_ground) { auto e = E(L); return B(L, e && e->get<CCharacter>() && e->get<CCharacter>()->grounded); } F(c_vel) { auto e = E(L); return e && e->get<CCharacter>() ? P3(L, e->get<CCharacter>()->vel) : 0; } F(c_push) { if (auto e = E(L)) if (auto c = e->get<CCharacter>()) c->vel += V(L, 2); return 0; } F(c_warp) { if (auto e = E(L)) { e->pos = V(L, 2); world.updateTransforms(); if (auto c = e->get<CCharacter>()) { world.removeBody(*e); c->vel = {}; world.addBody(*e); } } return 0; }
static CAnimator* A(lua_State* L) { auto e = E(L); return e ? e->get<CAnimator>() : nullptr; }
F(a_move) { if (auto a = A(L)) { a->mvF = N(L, 2); a->mvR = N(L, 3); bool g = lua_toboolean(L, 4); if (g && !a->grounded && a->vy < -4) a->landK = clamp01(-a->vy / 12); a->grounded = g; a->vy = N(L, 5); } return 0; } F(a_aim) { if (auto a = A(L)) { a->aimT = N(L, 2); a->aimYaw = N(L, 3); a->aimPitch = N(L, 4); } return 0; } F(a_kick) { if (auto a = A(L)) a->kick = N(L, 2, 1); return 0; } F(a_hold) { if (auto a = A(L)) a->hold = N(L, 2, 1); return 0; } F(a_play) { if (auto a = A(L)) { a->action = luaL_checkstring(L, 2); a->actT = 0; } return 0; } F(a_retarget) { if (auto a = A(L)) { a->retargetFrom = lua_isstring(L, 2) ? lua_tostring(L, 2) : ""; a->retargetMap = ""; if (lua_istable(L, 3)) { json m = json::object(); lua_pushnil(L); while (lua_next(L, 3) != 0) { if (lua_isstring(L, -2) && lua_isstring(L, -1)) m[lua_tostring(L, -2)] = lua_tostring(L, -1); lua_pop(L, 1); } a->retargetMap = m.dump(); } } return 0; }
F(a_retargetFrom) { auto a = A(L); lua_pushstring(L, a ? a->retargetFrom.c_str() : ""); return 1; }
F(a_phase) { auto a = A(L); lua_pushnumber(L, a ? a->phase : 0); return 1; }
static json luaToJson(lua_State* L, int idx); static void jsonToLua(lua_State* L, const json& j);
F(a_face) { auto a = A(L); if (!a) return 0; if (lua_gettop(L) < 2) { lua_pushnumber(L, a->jawT); lua_pushnumber(L, a->lipT); lua_pushnumber(L, a->browT); return 3; } a->jawT = N(L, 2, a->jawT); if (lua_gettop(L) >= 3) a->lipT = N(L, 3, a->lipT); if (lua_gettop(L) >= 4) a->browT = N(L, 4, a->browT); return 0; }
F(a_faceGraph) { auto a = A(L); if (!a || lua_gettop(L) < 2) return 0; return B(L, faceLoadGraph(*a, luaL_checkstring(L, 2))); }
F(a_faceStream) { auto a = A(L); if (!a || lua_gettop(L) < 2) return 0; return B(L, faceLoadClip(*a, luaL_checkstring(L, 2))); }
F(a_param) { auto a = A(L); if (!a) return 0; const char* n = luaL_checkstring(L, 2); if (lua_gettop(L) >= 3) a->params[n] = N(L, 3); lua_pushnumber(L, a->params.count(n) ? a->params[n] : 0); return 1; }
F(a_state) { auto a = A(L); lua_pushstring(L, a ? a->state.c_str() : ""); return 1; }
F(a_graph) { auto a = A(L); if (!a) { lua_pushnil(L); return 1; } if (lua_gettop(L) >= 2 && lua_type(L, 2) == LUA_TSTRING) { a->graph = lua_tostring(L, 2); a->loaded = ""; a->ctrlCur = ""; a->ctrlFrom = ""; a->ctrlFade = 1; } lua_pushstring(L, a->graph.c_str()); return 1; }
F(a_faceAudio) { auto a = A(L); if (!a) return 0; a->faceLipEnv.clear(); a->faceClipOn = false; a->faceEnv = wavEnvelope(luaL_checkstring(L, 2), a->faceDur); a->faceT = 0; return B(L, !a->faceEnv.empty()); }
F(a_faceStop) { auto a = A(L); if (a) { a->faceEnv.clear(); a->faceLipEnv.clear(); a->faceClipOn = false; a->faceClipData.clear(); a->jawT = a->lipT = a->browT = 0; } return 0; }
F(a_match) { auto a = A(L); if (a) a->mmOn = lua_toboolean(L, 2); return 0; }
F(j_decode) { std::string txt = luaL_checkstring(L, 1); json j = json::parse(txt, nullptr, false); if (j.is_discarded()) { lua_pushnil(L); return 1; } jsonToLua(L, j); return 1; }
F(j_encode) { json j = luaToJson(L, 1); lua_pushstring(L, j.dump().c_str()); return 1; }
F(j_load) { std::string txt = readText(luaL_checkstring(L, 1)); if (txt.empty()) { lua_pushnil(L); return 1; } json j = json::parse(txt, nullptr, false); if (j.is_discarded()) { lua_pushnil(L); return 1; } jsonToLua(L, j); return 1; }
F(a_ikhand) { auto a = A(L); if (!a) return 0; const char* side = luaL_optstring(L, 2, "R"); float w = N(L, 6, 1.f); vec3 t{N(L, 3), N(L, 4), N(L, 5)}; if (side[0] == 'L' || side[0] == 'l') { a->handL = t; a->handWL = w; } else { a->handR = t; a->handWR = w; } return 0; }
F(a_ikfoot) { auto a = A(L); if (!a) return 0; const char* side = luaL_optstring(L, 2, "R"); float w = N(L, 6, 1.f); vec3 t{N(L, 3), N(L, 4), N(L, 5)}; if (side[0] == 'L' || side[0] == 'l') { a->footL = t; a->footWL = w; } else { a->footR = t; a->footWR = w; } return 0; }
F(a_springs) { auto e = E(L); if (!e) return 0; auto* sp = e->get<CSprings>(); if (!sp) { e->c[C_SPRINGS] = makeComponent(C_SPRINGS); sp = e->get<CSprings>(); }
    if (lua_type(L, 2) == LUA_TSTRING) { std::string b = luaL_checkstring(L, 2); if (b != sp->bones) { sp->bones = b; sp->sig.clear(); sp->rt.clear(); } }
    if (lua_gettop(L) >= 3) sp->stiffness = N(L, 3, sp->stiffness); if (lua_gettop(L) >= 4) sp->damping = N(L, 4, sp->damping); if (lua_gettop(L) >= 5) sp->gravity = N(L, 5, sp->gravity); if (lua_gettop(L) >= 6) sp->sway = N(L, 6, sp->sway); return 0; }
F(a_hair) { auto e = E(L); if (!e) return 0; auto* h = e->get<CHair>(); if (!h) { e->c[C_HAIR] = makeComponent(C_HAIR); h = e->get<CHair>(); }
    if (lua_gettop(L) >= 2) h->strands = I(L, 2); if (lua_gettop(L) >= 3) h->len = N(L, 3, h->len);
    if (lua_gettop(L) >= 6) h->color = {N(L, 4), N(L, 5), N(L, 6)};
    if (lua_gettop(L) >= 3) { h->rt.clear(); h->init = false; } return 0; } F(a_weight) { auto a = A(L); lua_pushnumber(L, a ? a->aimW : 0); return 1; }
static int btn(const char* s) { static const std::unordered_map<std::string, int> m{{"fire", B_FIRE}, {"jump", B_JUMP}, {"aim", B_AIM}, {"sprint", B_SPRINT}, {"restart", B_RESTART}, {"interact", B_INTERACT}, {"outfit", B_OUTFIT}, {"pause", B_PAUSE}}; auto i = m.find(s); return i == m.end() ? 0 : i->second; }
F(i_move) { lua_pushnumber(L, world.input.move.x); lua_pushnumber(L, world.input.move.y); return 2; } F(i_look) { lua_pushnumber(L, world.input.look.x); lua_pushnumber(L, world.input.look.y); return 2; } F(i_down) { const char* n = luaL_checkstring(L, 1); return B(L, inputActDown(n) || (world.input.down & btn(n))); } F(i_released) { return B(L, inputActReleased(luaL_checkstring(L, 1))); } F(i_axis) { lua_pushnumber(L, inputAxis(luaL_checkstring(L, 1))); return 1; }
F(i_actions) { lua_newtable(L); int i = 1; for (auto& n : inputActionNames()) { lua_pushstring(L, n.c_str()); lua_seti(L, -2, i++); } return 1; }
F(i_press) { inputInject(luaL_checkstring(L, 1), true); return 0; }
F(i_release) { inputInject(luaL_checkstring(L, 1), false); return 0; }
F(i_bind) { return B(L, inputBindKey(luaL_checkstring(L, 1), luaL_checkstring(L, 2))); } F(i_pressed) { const char* n = luaL_checkstring(L, 1); return B(L, inputActPressed(n) || (world.input.pressed & btn(n))); } F(i_touch) { return B(L, world.input.touch); }
F(i_touches) { lua_newtable(L); int i = 1; static const char* PHN[4] = {"began", "moved", "ended", "stationary"}; for (auto& t : world.input.touches) { lua_newtable(L); lua_pushinteger(L, t.id); lua_setfield(L, -2, "id"); lua_pushnumber(L, t.pos.x); lua_setfield(L, -2, "x"); lua_pushnumber(L, t.pos.y); lua_setfield(L, -2, "y"); lua_pushnumber(L, t.norm.x); lua_setfield(L, -2, "nx"); lua_pushnumber(L, t.norm.y); lua_setfield(L, -2, "ny"); lua_pushnumber(L, t.delta.x); lua_setfield(L, -2, "dx"); lua_pushnumber(L, t.delta.y); lua_setfield(L, -2, "dy"); lua_pushinteger(L, t.phase); lua_setfield(L, -2, "phase"); lua_pushstring(L, PHN[std::clamp(t.phase, 0, 3)]); lua_setfield(L, -2, "state"); lua_rawseti(L, -2, i++); } return 1; }
F(i_touchcount) { lua_pushinteger(L, (lua_Integer)world.input.touches.size()); return 1; } F(i_rumble) { world.input.rumL = std::min(1.f, std::max(0.f, N(L, 1))); world.input.rumR = std::min(1.f, std::max(0.f, N(L, 2, N(L, 1)))); return 0; }
static View lastV; F(cam_set) { for (auto& e : world.ents) if (auto c = e->get<CCamera>(); c && e->visible) { vec3 p = V(L, 1), t = V(L, 4), f = normalize(t - p); e->pos = p; e->rot = {std::asin(-f.y) / DEG, std::atan2(f.x, f.z) / DEG, 0}; if (lua_gettop(L) > 6) c->fov = N(L, 7, 60); break; } return 0; }
F(cam_project) { View v; float asp = renderer.outH ? renderer.outW / float(renderer.outH) : 1.78f; if (!world.camera(v, asp)) return 0; vec4 c = v.proj * v.view * vec4(V(L, 1), 1); lua_pushnumber(L, c.w > .01f ? c.x / c.w * .5f + .5f : -1); lua_pushnumber(L, c.w > .01f ? .5f - c.y / c.w * .5f : -1); B(L, c.w > .01f); return 3; }
F(fx_burst) { world.burst(V(L, 1), V(L, 4), (int)N(L, 7, 10), V(L, 8), N(L, 11, 3), N(L, 12, .5f), N(L, 13, .03f), N(L, 14, 1), N(L, 15, 6)); return 0; } F(fx_tracer) { world.tracer(V(L, 1), V(L, 4), V(L, 7), N(L, 10, .08f), N(L, 11, .015f)); return 0; } F(fx_light) { world.flashLight(V(L, 1), V(L, 4), N(L, 7, 5), N(L, 8, .1f)); return 0; }
F(s_play) { audioPlay(luaL_checkstring(L, 1), N(L, 2, 1), N(L, 3, 1), lua_toboolean(L, 4)); return 0; }
F(s_playAt) { lua_pushinteger(L, audioPlayAt(luaL_checkstring(L, 1), N(L, 2, .7f), N(L, 3, 1), lua_toboolean(L, 4), vec3(N(L, 5), N(L, 6), N(L, 7)), N(L, 8, 30))); return 1; }
F(s_handle) { lua_pushinteger(L, audioHandle(luaL_checkstring(L, 1), N(L, 2, .7f), N(L, 3, 1), lua_toboolean(L, 4), I(L, 5))); return 1; }
F(s_setPos) { audioSetPos(I(L, 1), vec3(N(L, 2), N(L, 3), N(L, 4))); return 0; }
F(s_vol) { audioBusVol(I(L, 1), N(L, 2, 1)); return 0; }
F(s_setVolume) { audioSetVolume(I(L, 1), N(L, 2, 1)); return 0; }
F(s_stop) { audioStop(I(L, 1)); return 0; }
F(p_available) { return B(L, platformAvailable()); } F(p_backend) { lua_pushstring(L, platformBackendName()); return 1; } F(p_user) { lua_pushstring(L, platformUserName()); return 1; }
F(p_achSet) { bool on = lua_gettop(L) > 1 ? (bool)lua_toboolean(L, 2) : true; if (lua_type(L, 1) == LUA_TSTRING) platformSetAchievementS(luaL_checkstring(L, 1), on); else platformSetAchievement(I(L, 1), on); return 0; } F(p_achGet) { if (lua_type(L, 1) == LUA_TSTRING) return B(L, platformGetAchievementS(luaL_checkstring(L, 1))); return B(L, platformGetAchievement(I(L, 1))); }
F(p_statSet) { platformSetStat(luaL_checkstring(L, 1), N(L, 2)); return 0; } F(p_statGet) { lua_pushnumber(L, platformGetStat(luaL_checkstring(L, 1))); return 1; }
F(p_rich) { platformRichPresence(luaL_checkstring(L, 1)); return 0; } F(p_overlayOn) { return B(L, platformOverlayEnabled()); } F(p_overlay) { platformOpenOverlay(); return 0; }
F(p_cloudWrite) { const char* n = luaL_checkstring(L, 1); size_t len = 0; const char* d = luaL_checklstring(L, 2, &len); lua_pushboolean(L, platformCloudWrite(n, std::vector<uint8_t>((const uint8_t*)d, (const uint8_t*)d + len))); return 1; }
F(p_cloudRead) { std::vector<uint8_t> data; if (!platformCloudRead(luaL_checkstring(L, 1), data)) { lua_pushnil(L); return 1; } lua_pushlstring(L, (const char*)data.data(), data.size()); return 1; }
F(p_cloudExists) { return B(L, platformCloudExists(luaL_checkstring(L, 1))); } F(p_quit) { return B(L, platformQuitRequested()); }
F(p_achDef) { platformDefineAchievement(luaL_checkstring(L, 1), luaL_optstring(L, 2, ""), luaL_optstring(L, 3, "")); return 0; }
F(p_achProg) { platformAchievementProgress(luaL_checkstring(L, 1), N(L, 2), N(L, 3)); return 0; }
F(p_achProgGet) { float c = 0, m = 0; if (!platformAchievementProgressGet(luaL_checkstring(L, 1), c, m)) { lua_pushnil(L); return 1; } lua_pushnumber(L, c); lua_pushnumber(L, m); return 2; }
F(p_addStat) { platformAddStat(luaL_checkstring(L, 1), N(L, 2)); return 0; }
F(p_cloudList) { auto v = platformCloudList(); lua_newtable(L); for (size_t i = 0; i < v.size(); i++) { lua_pushlstring(L, v[i].data(), v[i].size()); lua_rawseti(L, -2, (int)i + 1); } return 1; }
F(p_cloudDelete) { return B(L, platformCloudDelete(luaL_checkstring(L, 1))); }
F(p_cloudQuota) { uint64_t u = 0, t = 0; platformCloudQuota(u, t); lua_pushinteger(L, (lua_Integer)u); lua_pushinteger(L, (lua_Integer)t); return 2; }
F(p_boardSet) { return B(L, platformLeaderboardSet(luaL_checkstring(L, 1), I(L, 2))); }
F(p_boardGet) { int s = 0; int r = platformLeaderboardGet(luaL_checkstring(L, 1), s); if (!r) { lua_pushnil(L); return 1; } lua_pushinteger(L, r); lua_pushinteger(L, s); return 2; }
F(s_pitch) { audioSetPitch(I(L, 1), N(L, 2, 1)); return 0; } F(s_pan) { audioSetPan(I(L, 1), N(L, 2)); return 0; }
F(s_fade) { int id = I(L, 1); if (lua_gettop(L) > 1) audioFadeIn(id, N(L, 2)); if (lua_gettop(L) > 2) audioFadeOut(id, N(L, 3), lua_toboolean(L, 4)); return 0; }
F(s_busVol) { if (lua_gettop(L) > 1) audioBusVol(I(L, 1), N(L, 2)); lua_pushnumber(L, audioBusVolGet(I(L, 1))); return 1; } F(s_master) { if (lua_gettop(L) > 0) audioMasterSet(std::clamp(N(L, 1, .8f), 0.f, 1.f)); lua_pushnumber(L, audioMaster); return 1; } F(s_verb) { if (lua_gettop(L) > 1) audioBusVerb(I(L, 1), N(L, 2)); lua_pushnumber(L, audioBusVerbGet(I(L, 1))); return 1; }
F(s_eq) { if (lua_gettop(L) > 1) audioBusEq(I(L, 1), N(L, 2), N(L, 3, 1000)); lua_pushnumber(L, audioBusEqGet(I(L, 1))); return 1; }
F(s_param) { const char* n = luaL_checkstring(L, 1); if (lua_gettop(L) > 1) audioParamSet(n, N(L, 2)); lua_pushnumber(L, audioParamGet(n)); return 1; }
F(s_bindParam) { audioParamBind(luaL_checkstring(L, 1), luaL_checkstring(L, 2), I(L, 3), N(L, 4, 0), N(L, 5, 1), N(L, 6, 0), N(L, 7, 1)); return 0; }
F(s_duck) { audioDuck(I(L, 1), I(L, 2), N(L, 3, -6), N(L, 4, .05f), N(L, 5, .4f)); return 0; }
F(s_snapshot) { audioSnapshot(luaL_checkstring(L, 1)); return 0; } F(s_applySnap) { audioApplySnapshot(luaL_checkstring(L, 1), N(L, 2, .5f)); return 0; } F(s_snapshots) { auto n = audioSnapshotNames(); lua_newtable(L); for (size_t i = 0; i < n.size(); i++) { lua_pushstring(L, n[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
F(s_music) { audioMusic(luaL_checkstring(L, 1), N(L, 2, 1), N(L, 3, .8f)); return 0; } F(s_musicStop) { audioMusicStop(N(L, 1, 1)); return 0; } F(s_musicPlaying) { return B(L, audioMusicPlaying()); }
F(s_define) { std::vector<std::string> snd; luaL_checktype(L, 2, LUA_TTABLE); int n = (int)lua_rawlen(L, 2); for (int i = 1; i <= n; i++) { lua_rawgeti(L, 2, i); if (lua_isstring(L, -1)) snd.push_back(lua_tostring(L, -1)); lua_pop(L, 1); } audioDefineEvent(luaL_checkstring(L, 1), snd, I(L, 3), N(L, 4, .15f), N(L, 5, .1f)); return 0; }
F(s_post) { lua_pushinteger(L, audioPostEvent(luaL_checkstring(L, 1), false, {}, 0)); return 1; }
F(s_postAt) { lua_pushinteger(L, audioPostEvent(luaL_checkstring(L, 1), true, vec3(N(L, 2), N(L, 3), N(L, 4)), N(L, 5, 30))); return 1; }
F(s_listener) { audioSetListener(vec3(N(L, 1), N(L, 2), N(L, 3)), vec3(N(L, 4, 0), N(L, 5, 0), N(L, 6, -1)), vec3(N(L, 7, 0), N(L, 8, 1), N(L, 9, 0))); return 0; }
static uint32_t col(lua_State* L, int i) { return rgba(N(L, i, 1), N(L, i + 1, 1), N(L, i + 2, 1), N(L, i + 3, 1)); }
static void anchor(lua_State* L, HudCmd& c) { const char* a = luaL_checkstring(L, 1); c.kind = 0; c.align = a[1] == 'l' ? 0.f : a[1] == 'c' ? .5f : 1.f; c.frac = a[0] == 't' ? 0.f : a[0] == 'c' ? .5f : 1.f; c.x = N(L, 2); c.y = N(L, 3); }
F(h_text) { HudCmd c{}; anchor(L, c); c.text = luaL_checkstring(L, 4); c.size = N(L, 5, 16); c.col = col(L, 6); c.w = N(L, 10, 0); world.hud.push_back(c); return 0; } F(h_rect) { HudCmd c{}; anchor(L, c); c.kind = 1; c.w = N(L, 4); c.h = N(L, 5); c.col = col(L, 6); c.size = N(L, 10, 0); world.hud.push_back(c); return 0; } F(h_ring) { HudCmd c{}; anchor(L, c); c.kind = 2; c.w = N(L, 4); c.h = N(L, 5, 2); c.col = col(L, 6); c.size = N(L, 10, 1); world.hud.push_back(c); return 0; }
F(g_glitch) { if (lua_gettop(L) >= 1 && lua_type(L, 1) == LUA_TNUMBER) glitchSet((float)lua_tonumber(L, 1)); lua_pushnumber(L, glitchAmount()); return 1; }
F(g_fsr) { if (lua_type(L, 1) == LUA_TSTRING) { const char* s = lua_tostring(L, 1); int m = 0; if (!strcmp(s, "ultraquality")) m = 1; else if (!strcmp(s, "quality")) m = 2; else if (!strcmp(s, "balanced")) m = 3; else if (!strcmp(s, "performance")) m = 4; else if (!strcmp(s, "ultra") || !strcmp(s, "ultraperformance")) m = 5; fsrSetMode(m); } else fsrSetMode((int)luaL_optnumber(L, 1, fsrMode())); return 0; }
F(g_fsrMode) { lua_pushinteger(L, fsrMode()); lua_pushstring(L, fsrModeName(fsrMode())); return 2; }
F(g_fsrSharp) { if (lua_gettop(L) >= 1) fsrSetSharpness((float)luaL_checknumber(L, 1)); lua_pushnumber(L, fsrSharpness()); return 1; }
F(h_size) { lua_pushnumber(L, renderer.outH ? 720.f * renderer.outW / renderer.outH : 1280); lua_pushnumber(L, 720); return 2; }
F(h_icon) { static const std::unordered_map<std::string, const char*> m{{"heart", PH_HEART}, {"lightning", PH_LIGHTNING}, {"clock", PH_CLOCK}, {"crosshair", PH_CROSSHAIR}, {"diamond", PH_DIAMOND}, {"trophy", PH_TROPHY}, {"skull", PH_SKULL}, {"target", PH_TARGET}, {"arrow", PH_CARET_DOWN}, {"star", PH_STAR}, {"coat", PH_COAT_HANGER}, {"restart", PH_ARROW_CLOCKWISE}, {"window", PH_APP_WINDOW}, {"warning", PH_WARNING}, {"check", PH_CHECK_CIRCLE}, {"moon", PH_MOON_STARS}, {"sun", PH_SUN}}; auto i = m.find(luaL_checkstring(L, 1)); lua_pushstring(L, i == m.end() ? "" : i->second); return 1; }
static json luaToJson(lua_State* L, int idx) {
    idx = lua_absindex(L, idx);
    int t = lua_type(L, idx);
    if (t == LUA_TNUMBER) return json(lua_tonumber(L, idx));
    if (t == LUA_TSTRING) return json(lua_tostring(L, idx));
    if (t == LUA_TBOOLEAN) return json((bool)lua_toboolean(L, idx));
    if (t != LUA_TTABLE) return nullptr;
    int len = (int)lua_rawlen(L, idx);
    if (len > 0) {
        json arr = json::array(); bool okArr = true;
        for (int i = 1; i <= len && okArr; i++) { lua_geti(L, idx, i); if (lua_isnil(L, -1)) okArr = false; else arr.push_back(luaToJson(L, -1)); lua_pop(L, 1); }
        if (okArr) return arr;
    }
    json obj = json::object();
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) { int kt = lua_type(L, -2); if (kt == LUA_TSTRING || kt == LUA_TNUMBER) obj[lua_tostring(L, -2)] = luaToJson(L, -1); lua_pop(L, 1); }
    return obj;
}
static void jsonToLua(lua_State* L, const json& j) {
    if (j.is_null()) lua_pushnil(L);
    else if (j.is_boolean()) lua_pushboolean(L, j.get<bool>());
    else if (j.is_number_integer() || j.is_number_unsigned()) lua_pushinteger(L, (lua_Integer)j.get<long long>());
    else if (j.is_number()) lua_pushnumber(L, j.get<double>());
    else if (j.is_string()) lua_pushstring(L, j.get<std::string>().c_str());
    else if (j.is_array()) { lua_newtable(L); for (size_t i = 0; i < j.size(); i++) { jsonToLua(L, j[i]); lua_seti(L, -2, (int)i + 1); } }
    else if (j.is_object()) { lua_newtable(L); for (auto& [k, v] : j.items()) { jsonToLua(L, v); lua_setfield(L, -2, k.c_str()); } }
    else lua_pushnil(L);
}
static void pushSaveMeta(lua_State* L, const SaveMeta& m) {
    lua_newtable(L);
    lua_pushinteger(L, m.slot); lua_setfield(L, -2, "slot");
    lua_pushstring(L, m.name.c_str()); lua_setfield(L, -2, "name");
    lua_pushstring(L, m.level.c_str()); lua_setfield(L, -2, "level");
    lua_pushinteger(L, (lua_Integer)m.time); lua_setfield(L, -2, "time");
    lua_pushnumber(L, m.playtime); lua_setfield(L, -2, "playtime");
}
F(sv_write) { int slot = (int)luaL_checkinteger(L, 1); const char* n = lua_isstring(L, 2) ? lua_tostring(L, 2) : ""; lua_pushboolean(L, saveWriteSlot(slot, n ? n : "")); return 1; }
F(sv_read) { int slot = (int)luaL_checkinteger(L, 1); bool ok = saveSlotExists(slot); if (ok) saveRequestLoad(slot); lua_pushboolean(L, ok); return 1; }
F(sv_exists) { lua_pushboolean(L, saveSlotExists((int)luaL_checkinteger(L, 1))); return 1; }
F(sv_delete) { lua_pushboolean(L, saveDeleteSlot((int)luaL_checkinteger(L, 1))); return 1; }
F(sv_slots) { lua_newtable(L); int i = 1; for (auto& m : saveListSlots()) { pushSaveMeta(L, m); lua_seti(L, -2, i++); } return 1; }
F(sv_meta) { SaveMeta m; if (!saveReadMeta((int)luaL_checkinteger(L, 1), m)) { lua_pushnil(L); return 1; } pushSaveMeta(L, m); return 1; }
static int gSaveMigratedFor = -1;
// Applies a pending slot-format migration on first save-state access after a
// load. A game may define a global function onSaveMigrate(stateTable, fromVersion)
// returning the migrated table; engine envelope fields are handled in C++.
static void saveApplyMigration(lua_State* L) {
    int lv = saveLoadedVersion();
    if (lv < 0 || lv >= saveFormatVersion() || gSaveMigratedFor == lv) return;
    gSaveMigratedFor = lv;
    lua_getglobal(L, "onSaveMigrate");
    if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; }
    jsonToLua(L, saveSessionState());
    lua_pushinteger(L, lv);
    if (lua_pcall(L, 2, 1, 0) == 0) { json ns = luaToJson(L, -1); if (ns.is_object()) saveSetSessionState(ns); }
    else LOGE("[save] onSaveMigrate failed: %s", lua_tostring(L, -1));
    lua_pop(L, 1);
}
F(sv_set) { saveApplyMigration(L); json st = saveSessionState(); st[luaL_checkstring(L, 1)] = luaToJson(L, 2); saveSetSessionState(st); return 0; }
F(sv_get) { saveApplyMigration(L); json st = saveSessionState(); const char* k = luaL_checkstring(L, 1); if (st.contains(k)) jsonToLua(L, st[k]); else if (lua_gettop(L) >= 2) lua_pushvalue(L, 2); else lua_pushnil(L); return 1; }
F(sv_clear) { saveSetSessionState(json::object()); return 0; }
F(sv_playtime) { lua_pushnumber(L, savePlaytime()); return 1; }
F(sv_version) { lua_pushinteger(L, saveFormatVersion()); return 1; }
F(sv_loadedversion) { lua_pushinteger(L, saveLoadedVersion()); return 1; }
static Entity* terrEnt(lua_State* L, CTerrain*& tc) { auto e = E(L, 1); tc = e ? e->get<CTerrain>() : nullptr; return tc ? e : nullptr; }
F(t_height) { CTerrain* tc; auto e = terrEnt(L, tc); if (!e) { lua_pushnil(L); return 1; } terrainEnsure(*e); vec3 lp = xfPoint(inverse(e->world), {N(L, 2), 0, N(L, 3)}); float y = terrainHeightAt(*tc, lp.x, lp.z); lua_pushnumber(L, xfPoint(e->world, {lp.x, y, lp.z}).y); return 1; }
F(t_raise) { CTerrain* tc; auto e = terrEnt(L, tc); if (!e) { lua_pushboolean(L, false); return 1; } vec3 lp = xfPoint(inverse(e->world), {N(L, 2), 0, N(L, 3)}); terrainBrush(*tc, lp.x, lp.z, N(L, 4, 5), 0, N(L, 5), false, 0); terrainEncode(*tc); terrainEnsure(*e, true); lua_pushboolean(L, true); return 1; }
F(g_time) { lua_pushnumber(L, world.time); return 1; }
F(g_safearea) { std::string sa = cvarGetString("dev.safeArea", "0,0,1,1"); float x = 0, y = 0, w = 1, h = 1; sscanf(sa.c_str(), "%f,%f,%f,%f", &x, &y, &w, &h); lua_newtable(L); lua_pushnumber(L, x); lua_setfield(L, -2, "x"); lua_pushnumber(L, y); lua_setfield(L, -2, "y"); lua_pushnumber(L, w); lua_setfield(L, -2, "w"); lua_pushnumber(L, h); lua_setfield(L, -2, "h"); return 1; }
F(g_events) { int n = (int)luaL_optinteger(L, 1, 8); std::string out; auto& ev = world.events; for (size_t i = ev.size() > (size_t)std::max(0, n) ? ev.size() - n : 0; i < ev.size(); i++) { if (!out.empty()) out += "\n"; out += ev[i]; } lua_pushstring(L, out.c_str()); return 1; }
F(g_scale) { world.simScale = N(L, 1, 1); return 0; } F(g_restart) { world.pendingLevel = lua_isstring(L, 1) ? lua_tostring(L, 1) : world.levelPath; return 0; } F(g_day) { lua_pushnumber(L, world.day); return 1; }

F(g_dontdestroy) { auto* e = E(L); if (e) e->persist = true; return 0; }
F(g_setpersist) { auto* e = E(L); if (e) e->persist = lua_toboolean(L, 2); return 0; }
F(g_ispersist) { auto* e = E(L); return B(L, e && e->persist); }
F(g_singleton) { int id = world.singletonOf(luaL_checkstring(L, 1)); if (!id) return 0; lua_pushinteger(L, id); return 1; }
F(g_regsingleton) { Entity* e = world.get((int)luaL_checkinteger(L, 2)); return B(L, e && world.registerSingleton(luaL_checkstring(L, 1), e->id)); }

F(g_quit) { requestQuit = true; return 0; }
F(g_preset) { lua_pushstring(L, project.quality.c_str()); return 1; }
F(g_define) { lua_pushboolean(L, lua_isstring(L, 1) && project.hasDefine(lua_tostring(L, 1))); return 1; }
F(g_defines) { lua_newtable(L); int i = 1; for (auto& d : project.defines) { lua_pushstring(L, d.c_str()); lua_rawseti(L, -2, i++); } return 1; }
F(g_outfit) { if (lua_isstring(L, 1)) world.outfit = lua_tostring(L, 1); lua_pushstring(L, world.outfit.c_str()); return 1; }
static json& saved() { static json j; if (j.is_null()) { j = json::object(); if (!vfs().writeDir.empty()) if (FILE* f = fopen((vfs().writeDir + "/save.json").c_str(), "rb")) { char b[4096]; size_t n = fread(b, 1, sizeof b, f); fclose(f); auto k = json::parse(b, b + n, nullptr, false); if (k.is_object()) { j = k; j.erase("__v"); } } } return j; }
F(rt_build) { lua_pushboolean(L, rtBuild(world, rtScene())); return 1; }
F(rt_count) { rtBuild(world, rtScene()); lua_pushinteger(L, rtScene().triCount()); return 1; }
F(rt_ray) { vec3 o{N(L, 1), N(L, 2), N(L, 3)}, d{N(L, 4), N(L, 5), N(L, 6)}; float len = length(d); if (len < 1e-6f) { lua_pushnil(L); return 1; } RtHit h; int eid = -1; float maxT = N(L, 7, 500); if (!rtRaycast(world, o, d / len, maxT, h, eid)) { lua_pushnil(L); return 1; } lua_newtable(L); lua_pushnumber(L, h.point.x); lua_setfield(L, -2, "x"); lua_pushnumber(L, h.point.y); lua_setfield(L, -2, "y"); lua_pushnumber(L, h.point.z); lua_setfield(L, -2, "z"); lua_pushnumber(L, h.t); lua_setfield(L, -2, "dist"); lua_pushnumber(L, h.normal.x); lua_setfield(L, -2, "nx"); lua_pushnumber(L, h.normal.y); lua_setfield(L, -2, "ny"); lua_pushnumber(L, h.normal.z); lua_setfield(L, -2, "nz"); lua_pushinteger(L, eid); lua_setfield(L, -2, "entity"); return 1; }
F(rt_shadow) { vec3 o{N(L, 1), N(L, 2), N(L, 3)}, d{N(L, 4), N(L, 5), N(L, 6)}; float len = length(d); lua_pushboolean(L, len > 1e-6f && rtShadow(world, o, d / len, N(L, 7, 500))); return 1; }
F(rt_ao) { lua_pushnumber(L, rtAO(world, vec3(N(L, 1), N(L, 2), N(L, 3)), normalize(vec3(N(L, 4, 0), N(L, 5, 1), N(L, 6, 0))), N(L, 7, 2))); return 1; }
F(rt_hw) { lua_pushboolean(L, rtHardwareAvailable()); return 1; }
F(n_bake) { lua_pushboolean(L, navBake()); return 1; }
F(n_ready) { lua_pushboolean(L, navReady()); return 1; }
F(n_clear) { navClear(); return 0; }
F(n_nearest) { vec3 p{N(L, 1), N(L, 2), N(L, 3)}; if (!navNearest(p)) return 0; return P3(L, p); }
F(n_path) { vec3 a{N(L, 1), N(L, 2), N(L, 3)}, b{N(L, 4), N(L, 5), N(L, 6)}; auto pts = navPath(a, b); if (pts.empty()) { lua_pushnil(L); return 1; } lua_newtable(L); int ti = 1; for (auto& q : pts) { lua_newtable(L); lua_pushnumber(L, q.x); lua_setfield(L, -2, "x"); lua_pushnumber(L, q.y); lua_setfield(L, -2, "y"); lua_pushnumber(L, q.z); lua_setfield(L, -2, "z"); lua_rawseti(L, -2, ti++); } return 1; }
F(n_agent_add) { int id = navAgentAdd({N(L, 1), N(L, 2), N(L, 3)}, N(L, 4, .38f), N(L, 5, 1.7f), N(L, 6, 2.5f)); lua_pushinteger(L, id); return 1; }
F(n_agent_target) { navAgentTarget(I(L, 1), {N(L, 2), N(L, 3), N(L, 4)}); return 0; }
F(n_agent_pos) { return P3(L, navAgentPos(I(L, 1))); }
F(n_agent_remove) { navAgentRemove(I(L, 1)); return 0; }
F(n_agent_state) { NavAgentState st{}; int id = I(L, 1); if (!navAgentState(id, st)) return 0; const char* nm = st.state == DT_CROWDAGENT_STATE_WALKING ? "walking" : st.state == DT_CROWDAGENT_STATE_OFFMESH ? "offmesh" : "invalid";
    lua_newtable(L); auto S = [&](const char* k, lua_Number v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }; auto B = [&](const char* k, bool v) { lua_pushboolean(L, v); lua_setfield(L, -2, k); };
    lua_pushstring(L, nm); lua_setfield(L, -2, "state"); B("partial", st.partial); lua_pushnumber(L, st.speed); lua_setfield(L, -2, "speed"); lua_pushnumber(L, st.desiredSpeed); lua_setfield(L, -2, "desiredSpeed");
    lua_pushnumber(L, st.nneis); lua_setfield(L, -2, "neighbours"); B("hasTarget", st.hasTarget); lua_pushnumber(L, st.tx); lua_setfield(L, -2, "tx"); lua_pushnumber(L, st.ty); lua_setfield(L, -2, "ty"); lua_pushnumber(L, st.tz); lua_setfield(L, -2, "tz"); lua_pushnumber(L, st.vx); lua_setfield(L, -2, "vx"); lua_pushnumber(L, st.vy); lua_setfield(L, -2, "vy"); lua_pushnumber(L, st.vz); lua_setfield(L, -2, "vz"); return 1; }
F(n_agent_params) { navAgentParams(I(L, 1), (float)N(L, 2), (float)N(L, 3), (float)N(L, 4), (float)N(L, 5), (float)N(L, 6)); return 0; }
F(n_debug) { navSetDebug(lua_toboolean(L, 1) != 0); return 0; }
F(g_store) { std::string k = luaL_checkstring(L, 1); if (lua_gettop(L) > 1) { saved()[k] = N(L, 2); if (!vfs().writeDir.empty()) { json out = saved(); out["__v"] = 2; saveWriteFileAtomic(vfs().writeDir + "/save.json", out.dump()); } } lua_pushnumber(L, saved().value(k, 0.0)); return 1; }
// ---- systems pack bindings: net / loc / analytics / spline / vsdbg / streaming / emotion / textures
F(n_host) { return B(L, netHost((int)luaL_checkinteger(L, 1))); }
F(n_join) { return B(L, netJoin(luaL_checkstring(L, 1), (int)luaL_checkinteger(L, 2))); }
F(n_leave) { netLeave(); return B(L, true); }
F(n_role) { lua_pushstring(L, netRole().c_str()); return 1; }
F(n_peers) { lua_pushinteger(L, netPeerCount()); return 1; }
F(n_ping) { lua_pushnumber(L, netPingMs()); return 1; }
F(n_track) { netTrack(luaL_checkstring(L, 1)); return 0; }
F(n_me) { netMe(luaL_checkstring(L, 1)); return 0; }
F(n_send) { return B(L, netSendEvent(luaL_checkstring(L, 1), (float)N(L, 2), (float)N(L, 3), (float)N(L, 4))); }
F(n_poll) { NetEvent ev; if (!netPollEvent(ev)) { lua_pushnil(L); return 1; } lua_pushstring(L, ev.ev.c_str()); lua_pushnumber(L, ev.a); lua_pushnumber(L, ev.b); lua_pushnumber(L, ev.c); lua_pushstring(L, ev.from.c_str()); return 5; }
F(n_input) { float mx = 0, my = 0, lx = 0, ly = 0; uint32_t btn = 0; if (!netLastInput(luaL_checkstring(L, 1), mx, my, lx, ly, btn)) { lua_pushnil(L); return 1; } lua_pushnumber(L, mx); lua_pushnumber(L, my); lua_pushnumber(L, lx); lua_pushnumber(L, ly); lua_pushinteger(L, (lua_Integer)btn); return 5; }
F(l_t) { lua_pushstring(L, locGet(luaL_checkstring(L, 1)).c_str()); return 1; }
F(l_set) { locSet(luaL_checkstring(L, 1)); return 0; }
F(l_lang) { lua_pushstring(L, locLang().c_str()); return 1; }
F(l_keys) { lua_pushinteger(L, locKeyCount()); return 1; }
F(an_track) { analyticsTrack(luaL_checkstring(L, 1), lua_gettop(L) >= 2 ? luaToJson(L, 2) : json::object()); return 0; }
F(an_flush) { lua_pushinteger(L, analyticsFlush()); return 1; }
F(an_pending) { lua_pushinteger(L, analyticsPending()); return 1; }
F(an_enabled) { if (lua_gettop(L) >= 1 && lua_type(L, 1) == LUA_TBOOLEAN) analyticsSetEnabled(lua_toboolean(L, 1)); return B(L, analyticsEnabled()); }
F(sp_length) { auto e = E(L); if (!e) return 0; lua_pushnumber(L, splineOf(*e).totalLen); return 1; }
F(sp_point) { auto e = E(L); if (!e) return 0; return P3(L, splineOf(*e).pointAt((float)N(L, 2))); }
F(sp_tangent) { auto e = E(L); if (!e) return 0; return P3(L, splineOf(*e).tangentAt((float)N(L, 2))); }
F(sp_at) { auto e = E(L); if (!e) return 0; return P3(L, splineOf(*e).pointAtDist((float)N(L, 2))); }
F(sp_tangentat) { auto e = E(L); if (!e) return 0; return P3(L, splineOf(*e).tangentAtDist((float)N(L, 2))); }
F(vs_decide) { lua_pushinteger(L, vsdbgDecide(luaL_checkstring(L, 1))); return 1; }
F(vs_log) { vsdbgLog(luaL_checkstring(L, 1)); return 0; }
F(vs_setbreak) { vsdbgSetBreak(luaL_checkstring(L, 1), lua_toboolean(L, 2)); return 0; }
F(vs_isbreak) { return B(L, vsdbgIsBreak(luaL_checkstring(L, 1))); }
F(vs_breakmode) { if (lua_gettop(L) >= 1 && lua_type(L, 1) == LUA_TBOOLEAN) vsdbgSetBreakMode(lua_toboolean(L, 1)); return B(L, vsdbgBreakMode()); }
F(vs_step) { vsdbgStep(); return 0; }
F(vs_trace) { lua_newtable(L); int i = 1; for (auto& m : vsdbgTrace()) { lua_pushstring(L, m.c_str()); lua_seti(L, -2, i++); } return 1; }
F(vs_clear) { vsdbgClear(); return 0; }
F(vs_reset) { vsdbgReset(); return 0; }
F(w_set) { const char* n = lua_tostring(L, 1); world.weather = !n ? 0 : !strcmp(n, "cloud") ? 1 : !strcmp(n, "rain") ? 2 : !strcmp(n, "storm") ? 3 : !strcmp(n, "snow") ? 4 : 0; return 0; }
F(w_get) { static const char* WN[] = {"clear", "cloud", "rain", "storm", "snow"}; lua_pushstring(L, WN[std::clamp(world.weather, 0, 4)]); return 1; }
F(w_wet) { lua_pushnumber(L, world.wet); return 1; }
F(w_cloud) { lua_pushnumber(L, world.cloudNow); return 1; }
F(w_hour) { float prev = -1; for (auto& e : world.ents) if (auto s2 = e->get<CSky>()) { prev = s2->time; if (lua_gettop(L) >= 1 && lua_isnumber(L, 1)) s2->time = fmodf(fabsf((float)lua_tonumber(L, 1)), 24.f); break; } lua_pushnumber(L, prev); return 1; }
F(w_time) { return w_hour(L); }
F(g_stream) { return B(L, world.loadAdd(luaL_checkstring(L, 1), luaL_checkstring(L, 2))); }
F(g_unstream) { lua_pushinteger(L, world.unloadTag(luaL_checkstring(L, 1))); return 1; }
F(a_emotion) { auto a = A(L); if (!a || lua_gettop(L) < 2) return 0; std::string n2 = luaL_checkstring(L, 2); float j = 0, l = 0, b = 0; bool known = true;
    if (n2 == "neutral") { j = 0; l = 0; b = 0; }
    else if (n2 == "warm") { j = .05f; l = .05f; b = .25f; }
    else if (n2 == "joy" || n2 == "happy") { j = .18f; l = .12f; b = .45f; }
    else if (n2 == "sad") { j = .02f; l = .08f; b = .7f; }
    else if (n2 == "angry") { j = .04f; l = .25f; b = 1.f; }
    else if (n2 == "fearful") { j = .38f; l = .3f; b = .85f; }
    else if (n2 == "surprised") { j = .5f; l = .15f; b = .15f; }
    else if (n2 == "disgust") { j = .12f; l = .5f; b = .55f; }
    else if (n2 == "tired") { j = .3f; l = .05f; b = .5f; }
    else known = false;
    if (!known) return 0;
    float amt = (float)N(L, 3, 1.); a->jawT = clamp01(j * amt); a->lipT = clamp01(l * amt); a->browT = clamp01(b * amt); return 0; }
F(g_texbudget) { if (lua_gettop(L) >= 1) renderer.setTexBudget((float)N(L, 1)); lua_pushnumber(L, renderer.texBudget()); return 1; }
F(g_texstats) { lua_pushnumber(L, (double)renderer.texBytesUsed() / 1048576.0); lua_pushnumber(L, renderer.texBudget()); lua_pushinteger(L, renderer.texCachedCount()); lua_pushinteger(L, renderer.texPoolCount()); lua_pushinteger(L, renderer.texEvictedCount()); return 5; }
F(g_gi_save) { lua_pushboolean(L, giSave(lua_gettop(L) > 0 ? luaL_checkstring(L, 1) : world.levelPath + ".gi")); return 1; }
F(g_gi_load) { lua_pushboolean(L, giLoad(lua_gettop(L) > 0 ? luaL_checkstring(L, 1) : world.levelPath + ".gi")); return 1; }
F(g_gi_stats) { lua_newtable(L); auto S = [&](const char* k, lua_Number v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }; S("probes", giStats.probes); S("tris", giStats.tris); S("lights", giStats.lights); S("bakeMs", giStats.bakeMs); lua_pushboolean(L, giStats.ready); lua_setfield(L, -2, "ready"); lua_pushboolean(L, giStats.busy); lua_setfield(L, -2, "busy"); return 1; }
F(g_texprefetch) { renderer.prefetchTexture(luaL_checkstring(L, 1)); return B(L, true); }

// ---- Batch FH: native bridge, UI toolkit, debug draw, cvars, Lua breakpoints -------------
std::function<void(const std::string&, int, int)> gLuaBreakCb;
namespace {
std::map<std::string, std::function<std::string(const std::vector<std::string>&)>>& nativeCpp() { static std::map<std::string, std::function<std::string(const std::vector<std::string>&)>> m; return m; }
std::map<std::string, int>& nativeLua() { static std::map<std::string, int> m; return m; }
bool nativeInitDone = false;
void nativeInit() {
    if (nativeInitDone) return; nativeInitDone = true;
    nativeRegister("log", [](const std::vector<std::string>& a) { std::string m2; for (size_t i = 0; i < a.size(); i++) { if (i) m2 += " "; m2 += a[i]; } LOGI("[native] %s", m2.c_str()); return std::string("ok"); });
    nativeRegister("toast", [](const std::vector<std::string>& a) { std::string m2 = a.empty() ? "" : a[0]; LOGI("[toast] %s", m2.c_str()); return m2; });
    nativeRegister("version", [](const std::vector<std::string>&) { return std::string("BlackEngine FH (batch FH)"); });
    nativeRegister("vibrate", [](const std::vector<std::string>&) { LOGI("[native] vibrate"); return std::string("ok"); });
    nativeRegister("openUrl", [](const std::vector<std::string>& a) { LOGI("[native] openUrl %s", a.empty() ? "" : a[0].c_str()); return std::string("ok"); });
}
struct UiEl { int kind = 0; std::string id, text; float x = 0, y = 0, w = 120, h = 24, v = 0, v0 = 0, v1 = 1; int cbRef = 0; bool clicked = false; }; /* 0 label 1 button 2 slider 3 box */
std::map<std::string, UiEl>& uiEls() { static std::map<std::string, UiEl> m; return m; }
vec3 dbgColor(lua_State* L, int idx, vec3 def) { if (idx <= lua_gettop(L) && lua_istable(L, idx)) { lua_rawgeti(L, idx, 1); float r = (float)lua_tonumber(L, -1); lua_pop(L, 1); lua_rawgeti(L, idx, 2); float g = (float)lua_tonumber(L, -1); lua_pop(L, 1); lua_rawgeti(L, idx, 3); float b = (float)lua_tonumber(L, -1); lua_pop(L, 1); return {r, g, b}; } return def; }
std::map<std::pair<std::string, int>, int>& breakReg() { static std::map<std::pair<std::string, int>, int> m; return m; }
bool endsWithStr(const std::string& s, const std::string& suf) { return s.size() >= suf.size() && s.compare(s.size() - suf.size(), suf.size(), suf) == 0; }
void fhLineHook(lua_State* L, lua_Debug* ar) {
    auto& reg = breakReg(); if (reg.empty()) return;
    const char* src = ar->short_src; int line = ar->currentline; if (!src || line < 0) return;
    for (auto& [key, kind] : reg) {
        if (key.second != line) continue;
        if (!endsWithStr(src, key.first)) continue;
        static std::string lastHit; static int lastLine = -1;
        std::string hit = std::string(src) + ":" + std::to_string(line);
        if (hit == lastHit && line == lastLine) return; /* suppress repeats on the same line */
        lastHit = hit; lastLine = line;
        if (kind == 2) LOGI("[logpoint] %s:%d", src, line);
        else LOGI("[breakpoint] %s:%d", src, line);
        if (gLuaBreakCb) gLuaBreakCb(src, line, kind);
        return;
    }
}
void breakRefreshHook() { if (auto* S = world.script.get(); S && S->L) { if (breakReg().empty()) lua_sethook(S->L, nullptr, 0, 0); else lua_sethook(S->L, fhLineHook, LUA_MASKLINE, 0); } }
} // namespace
void nativeRegister(const std::string& name, std::function<std::string(const std::vector<std::string>&)> fn) { nativeInitDone = true; nativeCpp()[name] = std::move(fn); }
void luaBreakSet(const std::string& file, int line, int kind) {
    if (kind <= 0) breakReg().erase({file, line});
    else breakReg()[{file, line}] = kind;
    breakRefreshHook();
}
bool fhLuaEval(const std::string& code, std::string& out) {
    Script* S = world.script.get();
    if (!S || !S->L) { out = "no script vm"; return false; }
    lua_State* L = S->L;
    int top = lua_gettop(L);
    auto run = [&](const std::string& c) { return luaL_loadstring(L, c.c_str()) == 0 && lua_pcall(L, 0, LUA_MULTRET, 0) == 0; };
    bool ok = run(code);
    if (!ok) { lua_settop(L, top); ok = run("return " + code); }
    if (ok) {
        int n = lua_gettop(L) - top; out.clear();
        for (int i = 1; i <= n; i++) { const char* s2 = lua_tostring(L, top + i); out += s2 ? s2 : lua_typename(L, lua_type(L, top + i)); if (i < n) out += " "; }
    } else { const char* s2 = lua_tostring(L, -1); out = s2 ? s2 : "error"; }
    lua_settop(L, top);
    return ok;
}
F(nt_has) { nativeInit(); const char* n = luaL_checkstring(L, 1); lua_pushboolean(L, nativeCpp().count(n) || nativeLua().count(n)); return 1; }
F(nt_register) { const char* n = luaL_checkstring(L, 1); if (!lua_isfunction(L, 2)) return 0; auto& m2 = nativeLua(); auto it = m2.find(n); if (it != m2.end()) luaL_unref(L, LUA_REGISTRYINDEX, it->second); lua_pushvalue(L, 2); m2[n] = luaL_ref(L, LUA_REGISTRYINDEX); return 0; }
F(nt_call) {
    nativeInit(); const char* n = luaL_checkstring(L, 1);
    std::vector<std::string> args;
    for (int i = 2; i <= lua_gettop(L); i++) { if (lua_type(L, i) == LUA_TNUMBER) { char b[64]; snprintf(b, 64, "%g", lua_tonumber(L, i)); args.push_back(b); } else if (lua_type(L, i) == LUA_TSTRING) args.push_back(lua_tostring(L, i)); else args.push_back(""); }
    auto itl = nativeLua().find(n);
    if (itl != nativeLua().end()) { lua_rawgeti(L, LUA_REGISTRYINDEX, itl->second); int base = lua_gettop(L); for (auto& a2 : args) lua_pushstring(L, a2.c_str()); if (lua_pcall(L, (int)args.size(), 1, 0)) { LOGE("[native] %s: %s", n, lua_tostring(L, -1)); lua_pop(L, 1); lua_pushnil(L); return 1; } (void)base; return 1; }
    auto itc = nativeCpp().find(n);
    if (itc != nativeCpp().end()) { lua_pushstring(L, itc->second(args).c_str()); return 1; }
    lua_pushnil(L); return 1;
}
F(ui_clear) { Script* S = world.script.get(); if (S && S->L) for (auto& [k, e2] : uiEls()) if (e2.cbRef) luaL_unref(S->L, LUA_REGISTRYINDEX, e2.cbRef); uiEls().clear(); return 0; }
F(ui_count) { lua_pushinteger(L, (lua_Integer)uiEls().size()); return 1; }
static UiEl& uiGet(lua_State* L, const char* id, int kind) { auto& m2 = uiEls(); auto it = m2.find(id); if (it == m2.end()) { UiEl e; e.kind = kind; e.id = id; m2[id] = e; return m2[id]; } it->second.kind = kind; return it->second; }
static void uiCb(lua_State* L, UiEl& e2, int fnIdx) { if (fnIdx >= 1 && fnIdx <= lua_gettop(L) && lua_isfunction(L, fnIdx)) { if (e2.cbRef) luaL_unref(L, LUA_REGISTRYINDEX, e2.cbRef); lua_pushvalue(L, fnIdx); e2.cbRef = luaL_ref(L, LUA_REGISTRYINDEX); } }
F(ui_label) { const char* id = luaL_checkstring(L, 1); UiEl& e2 = uiGet(L, id, 0); e2.text = luaL_optstring(L, 2, ""); e2.x = N(L, 3); e2.y = N(L, 4); return 0; }
F(ui_box) { const char* id = luaL_checkstring(L, 1); UiEl& e2 = uiGet(L, id, 3); e2.x = N(L, 2); e2.y = N(L, 3); e2.w = N(L, 4, 120); e2.h = N(L, 5, 24); return 0; }
F(ui_button) { const char* id = luaL_checkstring(L, 1); UiEl& e2 = uiGet(L, id, 1); e2.text = luaL_optstring(L, 2, id); e2.x = N(L, 3); e2.y = N(L, 4); e2.w = N(L, 5, 120); e2.h = N(L, 6, 24); uiCb(L, e2, 7); bool was = e2.clicked; e2.clicked = false; lua_pushboolean(L, was); return 1; }
F(ui_slider) { const char* id = luaL_checkstring(L, 1); UiEl& e2 = uiGet(L, id, 2); e2.text = luaL_optstring(L, 2, ""); e2.x = N(L, 3); e2.y = N(L, 4); e2.w = N(L, 5, 160); e2.v0 = N(L, 6); e2.v1 = N(L, 7, 1); if (lua_gettop(L) >= 8 && lua_type(L, 8) == LUA_TNUMBER && !e2.cbRef && e2.v == 0) e2.v = N(L, 8); uiCb(L, e2, 9); lua_pushnumber(L, e2.v); return 1; }
F(db_line) { if (!cvarGetBool("dev.debugDraw", true)) return 0; vec3 a = V(L, 1), b = V(L, 4); vec3 c = dbgColor(L, 7, {1, 1, 0}); float life = lua_type(L, 8) == LUA_TNUMBER ? N(L, 8) : (lua_type(L, 7) == LUA_TNUMBER ? N(L, 7) : 0); dbgLine(a, b, c, life); return 0; }
F(db_box) { if (!cvarGetBool("dev.debugDraw", true)) return 0; vec3 cen = V(L, 1), sz = V(L, 4); vec3 c = dbgColor(L, 7, {0, 1, 1}); float life = lua_type(L, 8) == LUA_TNUMBER ? N(L, 8) : 0; dbgBox(cen, sz, c, life); return 0; }
F(db_sphere) { if (!cvarGetBool("dev.debugDraw", true)) return 0; vec3 cen = V(L, 1); float r = N(L, 4, .3f); vec3 c = dbgColor(L, 5, {1, .5f, 0}); float life = lua_type(L, 6) == LUA_TNUMBER ? N(L, 6) : 0; dbgSphere(cen, r, c, life); return 0; }
F(db_ray) { if (!cvarGetBool("dev.debugDraw", true)) return 0; vec3 o = V(L, 1), d = V(L, 4); float len = N(L, 7, 2); vec3 c = dbgColor(L, 8, {1, 0, 1}); float life = lua_type(L, 9) == LUA_TNUMBER ? N(L, 9) : 0; dbgRay(o, d, len, c, life); return 0; }
F(db_text) { if (!cvarGetBool("dev.debugDraw", true)) return 0; vec3 p = V(L, 1); const char* s2 = luaL_optstring(L, 4, ""); vec3 c = dbgColor(L, 5, {1, 1, 1}); float life = lua_type(L, 6) == LUA_TNUMBER ? N(L, 6) : 0; dbgText(p, s2, c, life); return 0; }
F(db_clear) { world.dbgPrims.clear(); world.dbgTexts.clear(); return 0; }
F(cv_get) { const char* n = luaL_checkstring(L, 1); auto lst = cvarList(); for (auto& ci : lst) if (ci.name == n) { if (ci.type == 0) lua_pushinteger(L, strtoll(ci.value.c_str(), nullptr, 10)); else if (ci.type == 1) lua_pushnumber(L, strtod(ci.value.c_str(), nullptr)); else if (ci.type == 2) lua_pushboolean(L, ci.value == "1"); else lua_pushstring(L, ci.value.c_str()); return 1; } lua_pushnil(L); return 1; }
F(cv_set) { const char* n = luaL_checkstring(L, 1); std::string v = lua_gettop(L) >= 2 ? (lua_type(L, 2) == LUA_TBOOLEAN ? (lua_toboolean(L, 2) ? "1" : "0") : lua_tostring(L, 2) ? lua_tostring(L, 2) : "") : ""; lua_pushboolean(L, cvarSet(n, v)); return 1; }
F(cv_list) { lua_newtable(L); int i = 1; for (auto& ci : cvarList()) { lua_newtable(L); lua_pushstring(L, ci.name.c_str()); lua_setfield(L, -2, "name"); lua_pushstring(L, ci.value.c_str()); lua_setfield(L, -2, "value"); lua_pushstring(L, ci.desc.c_str()); lua_setfield(L, -2, "desc"); lua_pushinteger(L, ci.type); lua_setfield(L, -2, "type"); lua_seti(L, -2, i++); } return 1; }
F(cv_remote) { lua_pushboolean(L, cvarRemoteActive()); return 1; }
F(bp_set) { const char* f = luaL_checkstring(L, 1); int line = I(L, 2); int kind = I(L, 3); luaBreakSet(f, line, kind); return 0; }
F(bp_clear) { breakReg().clear(); breakRefreshHook(); return 0; }
F(bp_list) { lua_newtable(L); int i = 1; for (auto& [k, kind] : breakReg()) { lua_newtable(L); lua_pushstring(L, k.first.c_str()); lua_setfield(L, -2, "file"); lua_pushinteger(L, k.second); lua_setfield(L, -2, "line"); lua_pushinteger(L, kind); lua_setfield(L, -2, "kind"); lua_seti(L, -2, i++); } return 1; }
void uiToolkitDraw() {
    Script* S = world.script.get(); lua_State* L = S ? S->L : nullptr;
    if (cvarGetBool("dev.overlay", false)) {
        static float fpsEma = 60;
        float dt = world.frameDt; if (dt > 1e-5f) fpsEma += (1.f / dt - fpsEma) * .06f;
        ImGui::SetNextWindowPos({8, 8}, ImGuiCond_Always);
        if (ImGui::Begin("##devoverlay", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground)) {
            if (cvarGetBool("perf.showFps", false) || true) ImGui::Text("%.0f fps", fpsEma);
            ImGui::Text("%zu ents · %d bodies · %d draws", world.ents.size(), world.stats.bodies, (int)renderer.stats.draws);
            if (cvarRemoteActive()) ImGui::Text("remote console :7777");
        }
        ImGui::End();
    }
    if (uiEls().empty()) return;
    ImGui::SetNextWindowPos({0, 0}, ImGuiCond_Always); ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize, ImGuiCond_Always);
    if (ImGui::Begin("##uitoolkit", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        for (auto& [id, e2] : uiEls()) {
            ImGui::SetCursorScreenPos({e2.x, e2.y});
            if (e2.kind == 0) ImGui::TextUnformatted(e2.text.c_str());
            else if (e2.kind == 3) { ImGui::Dummy({std::max(1.f, e2.w), std::max(1.f, e2.h)}); }
            else if (e2.kind == 1) { ImGui::SetNextItemWidth(e2.w); if (ImGui::Button((e2.text + "##" + id).c_str(), {e2.w, e2.h})) { e2.clicked = true; if (L && e2.cbRef) { lua_rawgeti(L, LUA_REGISTRYINDEX, e2.cbRef); if (lua_pcall(L, 0, 0, 0)) { LOGE("[ui] %s", lua_tostring(L, -1)); lua_pop(L, 1); } } } }
            else if (e2.kind == 2) { ImGui::SetNextItemWidth(e2.w); char lb[160]; snprintf(lb, 160, "%s", e2.text.c_str()); if (ImGui::SliderFloat((std::string(lb) + "##" + id).c_str(), &e2.v, e2.v0, e2.v1) && L && e2.cbRef) { lua_rawgeti(L, LUA_REGISTRYINDEX, e2.cbRef); lua_pushnumber(L, e2.v); if (lua_pcall(L, 1, 0, 0)) { LOGE("[ui] %s", lua_tostring(L, -1)); lua_pop(L, 1); } } }
        }
    }
    ImGui::End();
}

Script::Script() { L = luaL_newstate(); luaL_openlibs(L); lua_register(L, "print", l_print); lua_register(L, "loadscript", [](lua_State* L) { std::string str = readText(luaL_checkstring(L, 1)); if (str.empty()) { lua_pushnil(L); return 1; } if (luaL_loadbuffer(L, str.data(), str.size(), luaL_checkstring(L, 1))) { lua_pop(L, 1); lua_pushnil(L); return 1; } return 1; }); auto lib = [&](const char* n, std::initializer_list<luaL_Reg> r) { lua_newtable(L); for (auto& x : r) { lua_pushcfunction(L, x.func); lua_setfield(L, -2, x.name); } lua_setglobal(L, n); };
lib("cloth", {{"hit", l_hit}, {"blast", l_blast}, {"cut", l_cut}, {"release", l_release}, {"pin", l_repin}, {"reset", l_reset}, {"wind", l_wind}, {"grab", l_grab}, {"drag", l_drag}, {"letgo", l_letgo}, {"strain", l_strain}, {"drop", l_drop}, {"drops", l_drops}, {"falling", l_falling}, {"dropY", l_dropy}, {"wipe", l_wipe}, {"near", l_near}, {"bounds", l_bounds}});
    lib("weather", {{"set", w_set}, {"get", w_get}, {"wet", w_wet}, {"cloud", w_cloud}, {"hour", w_hour}, {"time", w_time}});
    lib("nav", {{"bake", n_bake}, {"ready", n_ready}, {"clear", n_clear}, {"nearest", n_nearest}, {"path", n_path}, {"agentAdd", n_agent_add}, {"agentTarget", n_agent_target}, {"agentPos", n_agent_pos}, {"agentRemove", n_agent_remove}, {"agentState", n_agent_state}, {"agentParams", n_agent_params}, {"debug", n_debug}}); lib("rt", {{"build", rt_build}, {"triCount", rt_count}, {"raycast", rt_ray}, {"shadow", rt_shadow}, {"ao", rt_ao}, {"hardware", rt_hw}}); lib("plat", {{"available", p_available}, {"backend", p_backend}, {"userName", p_user}, {"setAchievement", p_achSet}, {"achievement", p_achGet}, {"setStat", p_statSet}, {"stat", p_statGet}, {"richPresence", p_rich}, {"overlayEnabled", p_overlayOn}, {"overlay", p_overlay}, {"cloudWrite", p_cloudWrite}, {"cloudRead", p_cloudRead}, {"cloudExists", p_cloudExists}, {"quitRequested", p_quit}, {"defineAchievement", p_achDef}, {"achievementProgress", p_achProg}, {"achievementProgressGet", p_achProgGet}, {"addStat", p_addStat}, {"cloudList", p_cloudList}, {"cloudDelete", p_cloudDelete}, {"cloudQuota", p_cloudQuota}, {"leaderboardSet", p_boardSet}, {"leaderboardGet", p_boardGet}});
    lib("json", {{"decode", j_decode}, {"encode", j_encode}, {"load", j_load}});
lib("ent", {{"find", e_find}, {"all", e_all}, {"child", e_child}, {"parent", e_parent}, {"alive", e_alive}, {"name", e_name}, {"pos", e_pos}, {"local_pos", e_local}, {"rot", e_rot}, {"scale", e_scale}, {"set_pos", e_setpos}, {"set_rot", e_setrot}, {"set_scale", e_setscale}, {"show", e_visible}, {"shown", e_shown}, {"destroy", e_destroy}, {"flash", e_flash}, {"spawn", e_spawn}, {"set", e_set}, {"get", e_getp}, {"call", e_call}, {"ofType", go_ofType}, {"enabled", e_enabled}, {"socket", e_socket}, {"point", e_point}, {"morph", e_morph}, {"jointBroken", e_jointbroken}, {"jointReset", e_jointreset}, {"jointBreak", e_jointbreak}}); lib("phys", {{"ray", p_ray}, {"impulse", p_impulse}, {"shatter", p_breakg}, {"is_glass", p_isglass}}); lib("phys2d", {{"velocity", p2_vel}, {"setVelocity", p2_setvel}, {"angVel", p2_angvel}, {"setAngVel", p2_setangvel}, {"impulse", p2_impulse}, {"force", p2_force}, {"wake", p2_wake}, {"sleeping", p2_sleeping}, {"mass", p2_mass}, {"touching", p2_touching}, {"ray", p2_ray}, {"overlap", p2_overlap}, {"setGravity", p2_setgrav}, {"gravity", p2_grav}}); lib("globals", {{"set", gb_set}, {"get", gb_get}, {"list", gb_list}}); lib("shader", {{"setGlobal", gb_set}, {"getGlobal", gb_get}}); lib("indicator", {{"add", ind_add}, {"set", ind_set}, {"get", ind_get}}); lib("http", {{"get", ht_get}, {"request", ht_request}, {"async", ht_async}, {"poll", ht_poll}, {"texture", ht_texture}});
lib("video", {{"play", vd_play}, {"pause", vd_pause}, {"stop", vd_stop}, {"seek", vd_seek}, {"step", vd_step}, {"time", vd_time}, {"duration", vd_duration}, {"frame", vd_frame}, {"frames", vd_frames}, {"playing", vd_playing}, {"ready", vd_ready}, {"speed", vd_speed}, {"size", vd_size}}); lib("sprite", {{"get", sp_get}, {"texture", sp_texture}, {"color", sp_color}, {"size", sp_size}, {"pivot", sp_pivot}, {"flip", sp_flip}, {"rect", sp_rect}, {"layer", sp_layer}, {"filter", sp_filter}}); lib("spriteanim", {{"play", san_play}, {"pause", san_pause}, {"resume", san_resume}, {"frame", san_frame}, {"setFrame", san_setframe}, {"speed", san_speed}, {"clip", san_clip}, {"loop", san_loop}, {"count", san_count}}); lib("tilemap", {{"get", tm_get}, {"set", tm_set}, {"size", tm_size}, {"orientation", tm_orientation}, {"cell", tm_cell}, {"worldPos", tm_worldpos}, {"tileAtWorld", tm_tileat}, {"solid", tm_solid}, {"autotile", tm_autotile}, {"applyRules", tm_rules}, {"fill", tm_fill}}); lib("char", {{"move", c_move}, {"grounded", c_ground}, {"velocity", c_vel}, {"push", c_push}, {"warp", c_warp}}); lib("anim", {{"move", a_move}, {"aim", a_aim}, {"kick", a_kick}, {"hold", a_hold}, {"play", a_play}, {"phase", a_phase}, {"aim_weight", a_weight}, {"retarget", a_retarget}, {"retargetFrom", a_retargetFrom}, {"ikHand", a_ikhand}, {"ikFoot", a_ikfoot}, {"springs", a_springs}, {"hair", a_hair}, {"face", a_face}, {"faceState", a_face}, {"faceAudio", a_faceAudio}, {"faceStop", a_faceStop}, {"faceGraph", a_faceGraph}, {"faceStream", a_faceStream}, {"match", a_match}, {"emotion", a_emotion}, {"param", a_param}, {"state", a_state}, {"graph", a_graph}}); lib("input", {{"move", i_move}, {"look", i_look}, {"down", i_down}, {"pressed", i_pressed}, {"touch", i_touch}, {"touches", i_touches}, {"touchCount", i_touchcount}, {"rumble", i_rumble}, {"released", i_released}, {"axis", i_axis}, {"actions", i_actions}, {"bind", i_bind}, {"press", i_press}, {"release", i_release}});
    lib("cam", {{"set", cam_set}, {"project", cam_project}}); lib("fx", {{"burst", fx_burst}, {"tracer", fx_tracer}, {"light", fx_light}}); lib("sound", {{"play", s_play}, {"playAt", s_playAt}, {"handle", s_handle}, {"set", s_setPos}, {"vol", s_vol}, {"busVol", s_busVol}, {"master", s_master}, {"verb", s_verb}, {"eq", s_eq}, {"setVolume", s_setVolume}, {"pitch", s_pitch}, {"pan", s_pan}, {"fade", s_fade}, {"stop", s_stop}, {"param", s_param}, {"bindParam", s_bindParam}, {"duck", s_duck}, {"snapshot", s_snapshot}, {"applySnapshot", s_applySnap}, {"snapshots", s_snapshots}, {"music", s_music}, {"musicStop", s_musicStop}, {"musicPlaying", s_musicPlaying}, {"define", s_define}, {"post", s_post}, {"postAt", s_postAt}, {"listener", s_listener}}); lib("gfx", {{"fsr", g_fsr}, {"fsrMode", g_fsrMode}, {"fsrSharpness", g_fsrSharp}, {"texBudget", g_texbudget}, {"texStats", g_texstats}, {"giSave", g_gi_save}, {"giLoad", g_gi_load}, {"giStats", g_gi_stats}, {"texPrefetch", g_texprefetch}, {"glitch", g_glitch}}); lib("hud", {{"text", h_text}, {"rect", h_rect}, {"ring", h_ring}, {"icon", h_icon}, {"size", h_size}}); lib("terrain", {{"height", t_height}, {"raise", t_raise}}); lib("save", {{"write", sv_write}, {"read", sv_read}, {"exists", sv_exists}, {"delete", sv_delete}, {"slots", sv_slots}, {"meta", sv_meta}, {"set", sv_set}, {"get", sv_get}, {"clear", sv_clear}, {"playtime", sv_playtime}, {"version", sv_version}, {"loadedVersion", sv_loadedversion}}); lib("game", {{"time", g_time}, {"safeArea", g_safearea}, {"events", g_events}, {"time_scale", g_scale}, {"restart", g_restart}, {"loadLevel", g_restart}, {"dontDestroyOnLoad", g_dontdestroy}, {"dontDestroy", g_dontdestroy}, {"persist", g_setpersist}, {"isPersistent", g_ispersist}, {"singleton", g_singleton}, {"registerSingleton", g_regsingleton}, {"daylight", g_day}, {"outfit", g_outfit}, {"store", g_store}, {"stream", g_stream}, {"unstream", g_unstream}, {"preset", g_preset}, {"define", g_define}, {"defines", g_defines}, {"quit", g_quit}}); lib("net", {{"host", n_host}, {"join", n_join}, {"leave", n_leave}, {"role", n_role}, {"peers", n_peers}, {"ping", n_ping}, {"track", n_track}, {"me", n_me}, {"send", n_send}, {"poll", n_poll}, {"input", n_input}});
    lib("loc", {{"t", l_t}, {"set", l_set}, {"lang", l_lang}, {"keys", l_keys}});
    lib("analytics", {{"track", an_track}, {"flush", an_flush}, {"pending", an_pending}, {"enabled", an_enabled}});
    lib("spline", {{"length", sp_length}, {"point", sp_point}, {"tangent", sp_tangent}, {"at", sp_at}, {"tangentAt", sp_tangentat}});
    lib("vsdbg", {{"decide", vs_decide}, {"log", vs_log}, {"setBreak", vs_setbreak}, {"isBreak", vs_isbreak}, {"breakMode", vs_breakmode}, {"step", vs_step}, {"trace", vs_trace}, {"clear", vs_clear}, {"reset", vs_reset}});
    lib("voxel", {{"get", vx_get}, {"set", vx_set}, {"dig", vx_dig}, {"count", vx_count}, {"size", vx_size}, {"fill", vx_fill}});
    lua_newtable(L); lua_setglobal(L, "Time");
    luaL_dostring(L, "Time.deltaTime=0; Time.unscaledDeltaTime=0; Time.fixedDeltaTime=1/60; Time.time=0; Time.unscaledTime=0; Time.timeSinceLevelLoad=0; Time.frameCount=0; Time.timeScale=1");
    { lua_newtable(L); lua_pushcfunction(L, h_stop); lua_setfield(L, -2, "stop"); int meth = luaL_ref(L, LUA_REGISTRYINDEX);
      lua_newtable(L); lua_rawgeti(L, LUA_REGISTRYINDEX, meth); lua_setfield(L, -2, "__index"); handleMt = luaL_ref(L, LUA_REGISTRYINDEX); luaL_unref(L, LUA_REGISTRYINDEX, meth); }
    luaL_dostring(L, "Coroutine = { wait = function(s) return coroutine.yield({kind='wait', t=s or 0}) end, waitRealtime = function(s) return coroutine.yield({kind='waitrt', t=s or 0}) end, waitUntil = function(fn) return coroutine.yield({kind='until', fn=fn}) end, waitFor = function(h) return coroutine.yield({kind='for', h=h}) end, waitForFixedUpdate = function() return coroutine.yield({kind='fixed'}) end, waitForEndOfFrame = function() return coroutine.yield({kind='eof'}) end }");
    lib("PlayerPrefs", {{"setInt", pp_setInt}, {"getInt", pp_getInt}, {"setFloat", pp_setFloat}, {"getFloat", pp_getFloat}, {"setString", pp_setString}, {"getString", pp_getString}, {"hasKey", pp_hasKey}, {"deleteKey", pp_deleteKey}, {"deleteAll", pp_deleteAll}, {"save", pp_save}});
    lib("Timer", {{"after", tm_after}, {"every", tm_every}});
    lib("Tween", {{"to", tw_to}, {"number", tw_number}});
    lib("native", {{"call", nt_call}, {"register", nt_register}, {"has", nt_has}});
    lib("ui", {{"label", ui_label}, {"button", ui_button}, {"slider", ui_slider}, {"box", ui_box}, {"clear", ui_clear}, {"count", ui_count}});
    lib("debug", {{"line", db_line}, {"box", db_box}, {"sphere", db_sphere}, {"ray", db_ray}, {"text", db_text}, {"clear", db_clear}});
    lib("cvar", {{"get", cv_get}, {"set", cv_set}, {"list", cv_list}, {"remote", cv_remote}});
    lib("breakpoint", {{"set", bp_set}, {"clear", bp_clear}, {"list", bp_list}});
    lib("GameObject", {{"find", e_find}, {"findAll", e_all}, {"ofType", go_ofType}, {"destroy", e_destroy}, {"spawn", e_spawn}});
    pluginLuaBind(L); }
Script::~Script() { if (L) lua_close(L); } void Script::reset() { if (L) { for (auto& t : timers) if (t.ref) luaL_unref(L, LUA_REGISTRYINDEX, t.ref); for (auto& t : tweens) { if (t.fnRef) luaL_unref(L, LUA_REGISTRYINDEX, t.fnRef); if (t.doneRef) luaL_unref(L, LUA_REGISTRYINDEX, t.doneRef); if (t.handleRef) luaL_unref(L, LUA_REGISTRYINDEX, t.handleRef); } for (auto& c : cos) { if (c.ref) luaL_unref(L, LUA_REGISTRYINDEX, c.ref); if (c.auxRef) luaL_unref(L, LUA_REGISTRYINDEX, c.auxRef); } } timers.clear(); tweens.clear(); { extern std::unordered_map<int, blk_http_job> g_httpJobs; for (auto& r : httpReqs) { if (r.fnRef) luaL_unref(L, LUA_REGISTRYINDEX, r.fnRef); g_httpJobs.erase(r.id); } httpReqs.clear(); } cos.clear(); unscaledTime = 0; frameCount = 0; }
static int tb(lua_State* L) { luaL_traceback(L, L, lua_tostring(L, 1), 1); return 1; }
static bool invoke(lua_State* L, CScript& s, const char* fn, const std::vector<float>& args); // fwd (defined below with loadClass)
static int selfEnt(lua_State* L, int idx) { lua_getfield(L, idx, "entity"); int id = (int)lua_tointeger(L, -1); lua_pop(L, 1); return id; }
static bool syncEnabled(lua_State* L, CScript& s) { if (s.ref < 0) return false; lua_rawgeti(L, LUA_REGISTRYINDEX, s.ref); lua_getfield(L, -1, "enabled"); bool want = lua_isboolean(L, -1) ? lua_toboolean(L, -1) : s.enabled; lua_pop(L, 1); lua_pushboolean(L, want); lua_setfield(L, -2, "enabled"); lua_pop(L, 1); s.enabled = want;
    if (s.enabled && !s.wasOn) { s.wasOn = true; invoke(L, s, "onEnable", {}); } else if (!s.enabled && s.wasOn) { s.wasOn = false; invoke(L, s, "onDisable", {}); } return s.enabled; }
static int easeIdx(const char* n) { std::string s = n ? n : ""; for (auto& c : s) c = (char)tolower((unsigned char)c);
    static const char* names[] = {"linear", "inquad", "outquad", "inoutquad", "incubic", "outcubic", "inoutcubic", "insine", "outsine", "inoutsine", "outback", "outbounce", "inoutexpo", "inexpo", "outexpo"};
    for (int i = 0; i < 15; i++) if (s == names[i]) return i; return 0; }
static float easeApply(int i, float k) { const float PI = 3.14159265f; switch (i) {
    case 1: return k * k; case 2: return 1 - (1 - k) * (1 - k); case 3: return k < .5f ? 2 * k * k : 1 - powf(-2 * k + 2, 2) / 2;
    case 4: return k * k * k; case 5: return 1 - powf(1 - k, 3); case 6: return k < .5f ? 4 * k * k * k : 1 - powf(-2 * k + 2, 3) / 2;
    case 7: return 1 - cosf(k * PI / 2); case 8: return sinf(k * PI / 2); case 9: return -(cosf(PI * k) - 1) / 2;
    case 10: { float c1 = 1.70158f, c3 = c1 + 1; return 1 + c3 * powf(k - 1, 3) + c1 * powf(k - 1, 2); }
    case 11: { float n1 = 7.5625f, d1 = 2.75f; if (k < 1 / d1) return n1 * k * k; if (k < 2 / d1) return n1 * (k -= 1.5f / d1) * k + .75f; if (k < 2.5f / d1) return n1 * (k -= 2.25f / d1) * k + .9375f; return n1 * (k -= 2.625f / d1) * k + .984375f; }
    case 12: return k < .5f ? powf(2, 10 * 2 * k - 10) / 2 : (2 - powf(2, -10 * (2 * k - 10))) / 2; case 13: return k == 0 ? 0 : powf(2, 10 * k - 10); case 14: return k == 1 ? 1 : 1 - powf(2, -10 * k);
    default: return k; } }
static int newHandleRef(Script& S, const char* kind, int id) { lua_State* L = S.L; lua_newtable(L); lua_pushstring(L, kind); lua_setfield(L, -2, "kind"); lua_pushinteger(L, id); lua_setfield(L, -2, "id"); lua_pushboolean(L, false); lua_setfield(L, -2, "done"); lua_rawgeti(L, LUA_REGISTRYINDEX, S.handleMt); lua_setmetatable(L, -2); return luaL_ref(L, LUA_REGISTRYINDEX); }
F(h_stop) { Script* S = world.script.get(); if (!S || !lua_istable(L, 1)) return 0; lua_getfield(L, 1, "id"); int id = (int)lua_tointeger(L, -1); lua_pop(L, 1); lua_getfield(L, 1, "kind"); const char* k = lua_tostring(L, -1); std::string kind = k ? k : ""; lua_pop(L, 1);
    if (kind == "timer") for (auto& t : S->timers) if (t.id == id) t.dead = true; else for (auto& t : S->tweens) if (t.id == id) { t.dead = true; t.finished = true; }
    lua_pushboolean(L, true); lua_setfield(L, 1, "done"); return 0; }
F(tm_after) { Script* S = world.script.get(); if (!S || !lua_isfunction(L, 2)) return 0; Script::STimer t; t.first = t.period = N(L, 1); lua_pushvalue(L, 2); t.ref = luaL_ref(L, LUA_REGISTRYINDEX); t.scaled = lua_gettop(L) < 3 || lua_toboolean(L, 3); t.id = S->nextHandle++; S->timers.push_back(t); int hr = newHandleRef(*S, "timer", t.id); lua_rawgeti(L, LUA_REGISTRYINDEX, hr); return 1; }
F(tm_every) { Script* S = world.script.get(); if (!S || !lua_isfunction(L, 2)) return 0; Script::STimer t; t.first = N(L, 1); t.period = lua_gettop(L) >= 4 ? N(L, 4) : t.first; if (t.period <= 0) t.period = t.first > 0 ? t.first : 1e-9; lua_pushvalue(L, 2); t.ref = luaL_ref(L, LUA_REGISTRYINDEX); t.scaled = lua_gettop(L) < 3 || lua_toboolean(L, 3); t.repeating = true; t.id = S->nextHandle++; S->timers.push_back(t); int hr = newHandleRef(*S, "timer", t.id); lua_rawgeti(L, LUA_REGISTRYINDEX, hr); return 1; }
static int mkTween(lua_State* L, bool numMode) { Script* S = world.script.get(); if (!S) return 0; Script::STween tw; tw.numMode = numMode; int fnIdx;
    if (numMode) { tw.from = N(L, 1); tw.to = N(L, 2); tw.dur = N(L, 3); fnIdx = 4; } else { tw.dur = N(L, 1); fnIdx = 2; }
    if (!lua_isfunction(L, fnIdx)) return 0; lua_pushvalue(L, fnIdx); tw.fnRef = luaL_ref(L, LUA_REGISTRYINDEX);
    int oi = fnIdx + 1; if (lua_gettop(L) >= oi && lua_istable(L, oi)) { lua_getfield(L, oi, "ease"); if (lua_isstring(L, -1)) tw.ease = easeIdx(lua_tostring(L, -1)); lua_pop(L, 1);
        lua_getfield(L, oi, "delay"); tw.delay = lua_tonumber(L, -1); lua_pop(L, 1); lua_getfield(L, oi, "unscaled"); tw.scaled = !lua_toboolean(L, -1); lua_pop(L, 1);
        lua_getfield(L, oi, "onComplete"); if (lua_isfunction(L, -1)) tw.doneRef = luaL_ref(L, LUA_REGISTRYINDEX); else lua_pop(L, 1); }
    tw.id = S->nextHandle++; S->tweens.push_back(tw); int hr = newHandleRef(*S, "tween", tw.id); S->tweens.back().handleRef = hr; lua_rawgeti(L, LUA_REGISTRYINDEX, hr); return 1; }
F(tw_to) { return mkTween(L, false); } F(tw_number) { return mkTween(L, true); }
static int mkInvoke(lua_State* L, bool rep) { Script* S = world.script.get(); if (!S) return 0; if (!lua_isstring(L, 2) && !lua_isfunction(L, 2)) return 0; Script::STimer t; t.owner = selfEnt(L, 1); t.scaled = true; t.repeating = rep; t.invokeFn = lua_isfunction(L, 2); double delay = N(L, 3); t.first = delay; t.period = rep ? (lua_gettop(L) >= 4 ? N(L, 4) : delay) : delay; if (t.period <= 0) t.period = delay > 0 ? delay : 1e-9;
    if (lua_isstring(L, 2)) t.invokeName = lua_tostring(L, 2); else { lua_pushvalue(L, 2); t.ref = luaL_ref(L, LUA_REGISTRYINDEX); }
    t.id = S->nextHandle++; S->timers.push_back(t); int hr = newHandleRef(*S, "timer", t.id); lua_rawgeti(L, LUA_REGISTRYINDEX, hr); return 1; }
F(sc_invoke) { return mkInvoke(L, false); } F(sc_invokeRep) { return mkInvoke(L, true); }
static void coReadYield(Script& S, Script::SCo& c, lua_State* co, int r) { lua_State* L = S.L;
    if (r == LUA_OK) { c.dead = true; return; }
    if (r != LUA_YIELD) { LOGE("coroutine error: %s", lua_tostring(co, -1)); c.dead = true; return; }
    if (c.auxRef) { luaL_unref(L, LUA_REGISTRYINDEX, c.auxRef); c.auxRef = 0; }
    c.mode = Script::CO_EOF; c.t = 0; c.auxId = 0;
    if (lua_gettop(co) <= 0) return;
    int tp = lua_type(co, -1);
    if (tp == LUA_TNUMBER) { c.mode = Script::CO_WAIT; c.t = lua_tonumber(co, -1); lua_pop(co, 1); return; }
    if (tp != LUA_TTABLE) { lua_pop(co, 1); return; }
    lua_getfield(co, -1, "kind"); const char* kp = lua_tostring(co, -1); std::string kind = kp ? kp : ""; lua_pop(co, 1);
    auto getNum = [&](const char* f) { lua_getfield(co, -1, f); double v = lua_tonumber(co, -1); lua_pop(co, 1); return v; };
    if (kind == "wait") { c.mode = Script::CO_WAIT; c.t = getNum("t"); }
    else if (kind == "waitrt") { c.mode = Script::CO_WAITRT; c.t = getNum("t"); }
    else if (kind == "until") { c.mode = Script::CO_UNTIL; lua_getfield(co, -1, "fn"); lua_xmove(co, L, 1); c.auxRef = luaL_ref(L, LUA_REGISTRYINDEX); }
    else if (kind == "fixed") c.mode = Script::CO_FIXED;
    else if (kind == "eof") c.mode = Script::CO_EOF;
    else if (kind == "for") { lua_getfield(co, -1, "h"); if (lua_isthread(co, -1)) { c.mode = Script::CO_FORTHREAD; lua_xmove(co, L, 1); c.auxRef = luaL_ref(L, LUA_REGISTRYINDEX); }
        else if (lua_istable(co, -1)) { c.mode = Script::CO_FORHANDLE; lua_getfield(co, -1, "id"); c.auxId = (int)lua_tointeger(co, -1); lua_pop(co, 1); lua_xmove(co, L, 1); c.auxRef = luaL_ref(L, LUA_REGISTRYINDEX); } else lua_pop(co, 1); }
    lua_pop(co, 1); }
static void coResume(Script& S, size_t idx) { lua_State* L = S.L; lua_rawgeti(L, LUA_REGISTRYINDEX, S.cos[idx].ref); lua_State* co = lua_tothread(L, -1); if (!co) { lua_pop(L, 1); S.cos[idx].dead = true; return; } int nr2 = 0; int r = lua_resume(co, L, 0, &nr2); lua_pop(L, 1); coReadYield(S, S.cos[idx], co, r); }
static void reapCos(Script& S) { lua_State* L = S.L; for (auto& c : S.cos) if (c.dead) { if (c.ref) luaL_unref(L, LUA_REGISTRYINDEX, c.ref); if (c.auxRef) luaL_unref(L, LUA_REGISTRYINDEX, c.auxRef); } S.cos.erase(std::remove_if(S.cos.begin(), S.cos.end(), [](const Script::SCo& c) { return c.dead; }), S.cos.end()); }
F(sc_startCo) { Script* S = world.script.get(); if (!S || !lua_isfunction(L, 2)) return 0; int owner = selfEnt(L, 1); lua_State* co = lua_newthread(L); Script::SCo c; c.ref = luaL_ref(L, LUA_REGISTRYINDEX); c.owner = owner; S->cos.push_back(c); size_t idx = S->cos.size() - 1;
    lua_pushvalue(L, 2); lua_xmove(L, co, 1); lua_pushvalue(L, 1); lua_xmove(L, co, 1); int nr2 = 0; int r = lua_resume(co, L, 1, &nr2); coReadYield(*S, S->cos[idx], co, r);
    lua_rawgeti(L, LUA_REGISTRYINDEX, S->cos[idx].ref); return 1; }
F(sc_stopCo) { Script* S = world.script.get(); if (!S || !lua_isthread(L, 2)) return 0; lua_State* th = lua_tothread(L, 2); for (auto& c : S->cos) { if (c.dead || !c.ref) continue; lua_rawgeti(L, LUA_REGISTRYINDEX, c.ref); bool same = lua_tothread(L, -1) == th; lua_pop(L, 1); if (same) c.dead = true; } return 0; }
static void fireTimer(Script& S, Script::STimer& t) { lua_State* L = S.L;
    if (!t.invokeName.empty()) { if (auto e = world.get(t.owner); e && !e->dead) if (auto cs = e->get<CScript>(); cs && cs->ref >= 0) invoke(L, *cs, t.invokeName.c_str(), {}); return; }
    if (!t.ref) return; lua_pushcfunction(L, tb); int h = lua_gettop(L); lua_rawgeti(L, LUA_REGISTRYINDEX, t.ref);
    if (t.invokeFn) { bool pushed = false; if (auto e = world.get(t.owner); e && !e->dead) if (auto cs = e->get<CScript>(); cs && cs->ref >= 0) { lua_rawgeti(L, LUA_REGISTRYINDEX, cs->ref); pushed = true; } if (!pushed) lua_pushnil(L); }
    if (lua_pcall(L, t.invokeFn ? 1 : 0, 0, h)) LOGE("%s", lua_tostring(L, -1)); lua_settop(L, h - 1); }
static void tickTimers(Script& S, float dt, float rawDt) { lua_State* L = S.L;
    for (size_t i = 0; i < S.timers.size(); i++) { if (S.timers[i].dead) continue; S.timers[i].t += S.timers[i].scaled ? dt : rawDt;
        if (!S.timers[i].fired && S.timers[i].t >= S.timers[i].first) { S.timers[i].fired = true; if (S.timers[i].repeating) S.timers[i].t = 0; fireTimer(S, S.timers[i]); if (!S.timers[i].repeating) { S.timers[i].dead = true; if (S.timers[i].ref) { luaL_unref(L, LUA_REGISTRYINDEX, S.timers[i].ref); S.timers[i].ref = 0; } continue; } }
        else if (S.timers[i].fired && S.timers[i].repeating && S.timers[i].t >= S.timers[i].period) { S.timers[i].t -= S.timers[i].period; fireTimer(S, S.timers[i]); } }
    for (auto& t : S.timers) if (t.dead && t.ref) { luaL_unref(L, LUA_REGISTRYINDEX, t.ref); t.ref = 0; }
    S.timers.erase(std::remove_if(S.timers.begin(), S.timers.end(), [](const Script::STimer& t) { return t.dead; }), S.timers.end()); }
static void tickTweens(Script& S, float dt, float rawDt) { lua_State* L = S.L;
    for (size_t i = 0; i < S.tweens.size(); i++) { if (S.tweens[i].dead || S.tweens[i].finished) continue; S.tweens[i].t += S.tweens[i].scaled ? dt : rawDt; if (S.tweens[i].t < S.tweens[i].delay) continue;
        float k = S.tweens[i].dur > 0 ? clamp01(float((S.tweens[i].t - S.tweens[i].delay) / S.tweens[i].dur)) : 1.f; float e = easeApply(S.tweens[i].ease, k); float v = S.tweens[i].numMode ? S.tweens[i].from + (S.tweens[i].to - S.tweens[i].from) * e : e;
        int fnr = S.tweens[i].fnRef, doner = S.tweens[i].doneRef, hr = S.tweens[i].handleRef;
        lua_pushcfunction(L, tb); int h = lua_gettop(L); lua_rawgeti(L, LUA_REGISTRYINDEX, fnr); lua_pushnumber(L, v); if (lua_pcall(L, 1, 0, h)) LOGE("%s", lua_tostring(L, -1)); lua_settop(L, h - 1);
        if (k >= 1.f) { S.tweens[i].finished = true; S.tweens[i].dead = true;
            if (hr) { lua_rawgeti(L, LUA_REGISTRYINDEX, hr); lua_pushboolean(L, true); lua_setfield(L, -2, "done"); lua_pop(L, 1); }
            if (doner) { lua_pushcfunction(L, tb); int h2 = lua_gettop(L); lua_rawgeti(L, LUA_REGISTRYINDEX, doner); if (lua_pcall(L, 0, 0, h2)) LOGE("%s", lua_tostring(L, -1)); lua_settop(L, h2 - 1); } } }
    for (auto& t : S.tweens) if (t.dead) { if (t.fnRef) luaL_unref(L, LUA_REGISTRYINDEX, t.fnRef); if (t.doneRef) luaL_unref(L, LUA_REGISTRYINDEX, t.doneRef); if (t.handleRef) luaL_unref(L, LUA_REGISTRYINDEX, t.handleRef); t.fnRef = t.doneRef = t.handleRef = 0; }
    S.tweens.erase(std::remove_if(S.tweens.begin(), S.tweens.end(), [](const Script::STween& t) { return t.dead; }), S.tweens.end()); }
static void tickCos(Script& S, int phase, float dt, float rawDt) { lua_State* L = S.L;
    for (size_t i = 0; i < S.cos.size(); i++) { if (S.cos[i].dead) continue; bool go = false;
        if (phase == 0) { switch (S.cos[i].mode) {
            case Script::CO_WAIT: S.cos[i].t -= dt; go = S.cos[i].t <= 0; break;
            case Script::CO_WAITRT: S.cos[i].t -= rawDt; go = S.cos[i].t <= 0; break;
            case Script::CO_UNTIL: { lua_pushcfunction(L, tb); int h = lua_gettop(L); lua_rawgeti(L, LUA_REGISTRYINDEX, S.cos[i].auxRef); int ok = lua_pcall(L, 0, 1, h); go = ok == 0 && lua_toboolean(L, -1); lua_settop(L, h - 1); break; }
            case Script::CO_FORTHREAD: { lua_rawgeti(L, LUA_REGISTRYINDEX, S.cos[i].auxRef); lua_State* th = lua_tothread(L, -1); int st = th ? lua_status(th) : LUA_OK; lua_pop(L, 1); go = st != LUA_YIELD; break; }
            case Script::CO_FORHANDLE: { go = true; for (auto& t : S.timers) if (t.id == S.cos[i].auxId && !t.dead) { go = false; break; } if (go) for (auto& tw : S.tweens) if (tw.id == S.cos[i].auxId && !tw.finished) { go = false; break; } break; }
            default: break; } }
        else if (phase == 3) go = S.cos[i].mode == Script::CO_FIXED;
        else if (phase == 4) go = S.cos[i].mode == Script::CO_EOF;
        if (go) coResume(S, i); }
    reapCos(S); }
static void updateTime(Script& S, float dt, float rawDt) { S.frameCount++; S.unscaledTime += rawDt; lua_State* L = S.L; lua_getglobal(L, "Time"); if (!lua_istable(L, -1)) { lua_pop(L, 1); return; }
    auto set = [&](const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); };
    set("deltaTime", dt); set("unscaledDeltaTime", rawDt); set("fixedDeltaTime", 1.0 / 60); set("time", world.time); set("unscaledTime", S.unscaledTime); set("timeSinceLevelLoad", world.time); set("frameCount", S.frameCount); set("timeScale", world.simScale); lua_pop(L, 1); }
F(go_ofType) { std::string n = luaL_checkstring(L, 1); lua_newtable(L); int idx = 1; for (auto& e : world.ents) if (!e->dead) for (int i = 0; i < C_COUNT; i++) if (e->c[i] && n == componentName(i)) { lua_pushinteger(L, e->id); lua_rawseti(L, -2, idx++); break; } return 1; }
F(e_enabled) { auto e = E(L); if (!e) return B(L, false); auto* s = e->get<CScript>(); if (!s) return B(L, false); if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) s->enabled = lua_toboolean(L, 2); return B(L, s->enabled); }
static std::string ppKey(lua_State* L, int i) { return "prefs." + std::string(luaL_checkstring(L, i)); }
F(pp_setInt) { json st = saveSessionState(); st[ppKey(L, 1)] = (long long)luaL_checkinteger(L, 2); saveSetSessionState(st); return 0; }
F(pp_getInt) { json st = saveSessionState(); auto k = ppKey(L, 1); long long d = lua_gettop(L) >= 2 ? (long long)luaL_optinteger(L, 2, 0) : 0; lua_pushinteger(L, st.contains(k) && st[k].is_number() ? st[k].get<long long>() : d); return 1; }
F(pp_setFloat) { json st = saveSessionState(); st[ppKey(L, 1)] = (double)luaL_checknumber(L, 2); saveSetSessionState(st); return 0; }
F(pp_getFloat) { json st = saveSessionState(); auto k = ppKey(L, 1); double d = lua_gettop(L) >= 2 ? luaL_optnumber(L, 2, 0) : 0; lua_pushnumber(L, st.contains(k) && st[k].is_number() ? st[k].get<double>() : d); return 1; }
F(pp_setString) { json st = saveSessionState(); st[ppKey(L, 1)] = luaL_checkstring(L, 2); saveSetSessionState(st); return 0; }
F(pp_getString) { json st = saveSessionState(); auto k = ppKey(L, 1); const char* d = lua_gettop(L) >= 2 ? luaL_optstring(L, 2, "") : ""; lua_pushstring(L, st.contains(k) && st[k].is_string() ? st[k].get<std::string>().c_str() : d); return 1; }
F(pp_hasKey) { json st = saveSessionState(); return B(L, st.contains(ppKey(L, 1))); }
F(pp_deleteKey) { json st = saveSessionState(); st.erase(ppKey(L, 1)); saveSetSessionState(st); return 0; }
F(pp_deleteAll) { json st = saveSessionState(); std::vector<std::string> del; for (auto& [k, v] : st.items()) if (k.rfind("prefs.", 0) == 0) del.push_back(k); for (auto& k : del) st.erase(k); saveSetSessionState(st); return 0; }
F(pp_save) { saveSetSessionState(saveSessionState()); return 0; }

static bool loadClass(lua_State* L, const std::string& p) { std::string s = readText(p); if (s.empty()) { LOGE("script not found: %s", p.c_str()); return false; } if (luaL_loadbuffer(L, s.data(), s.size(), ("@" + p).c_str()) || lua_pcall(L, 0, 1, 0)) { LOGE("%s", lua_tostring(L, -1)); lua_pop(L, 1); return false; } if (!lua_istable(L, -1)) { LOGE("%s must return a table", p.c_str()); lua_pop(L, 1); return false; } return true; }
static bool invoke(lua_State* L, CScript& s, const char* fn, const std::vector<float>& args) { lua_pushcfunction(L, tb); int h = lua_gettop(L); lua_rawgeti(L, LUA_REGISTRYINDEX, s.ref); lua_getfield(L, -1, fn); if (!lua_isfunction(L, -1)) { lua_settop(L, h - 1); return true; } lua_insert(L, -2); for (float a : args) lua_pushnumber(L, a); bool ok = !lua_pcall(L, 1 + (int)args.size(), 0, h); if (!ok) { LOGE("%s", lua_tostring(L, -1)); } lua_settop(L, h - 1); return ok; }
void Script::start(Entity& e) { auto s = e.get<CScript>(); if (!s || s->path.empty() || s->ref >= 0) return; if (!loadClass(L, s->path)) { s->ref = -1; return; } lua_newtable(L); lua_pushinteger(L, e.id); lua_setfield(L, -2, "entity"); lua_newtable(L); lua_pushvalue(L, -3); lua_setfield(L, -2, "__index"); lua_setmetatable(L, -2); s->ref = luaL_ref(L, LUA_REGISTRYINDEX); lua_pop(L, 1);
    { lua_rawgeti(L, LUA_REGISTRYINDEX, s->ref); lua_pushboolean(L, s->enabled); lua_setfield(L, -2, "enabled");
      lua_pushcfunction(L, sc_startCo); lua_setfield(L, -2, "startCoroutine");
      lua_pushcfunction(L, sc_stopCo); lua_setfield(L, -2, "stopCoroutine");
      lua_pushcfunction(L, sc_invoke); lua_setfield(L, -2, "invoke");
      lua_pushcfunction(L, sc_invokeRep); lua_setfield(L, -2, "invokeRepeating");
      lua_pop(L, 1); }
    if (!invoke(L, *s, "init", {})) { s->ref = -1; return; }
    if (!invoke(L, *s, "start", {})) { s->ref = -1; return; }
    if (s->enabled) { invoke(L, *s, "onEnable", {}); s->wasOn = true; } }
void Script::stop(Entity& e) { if (auto s = e.get<CScript>()) { if (s->ref >= 0 && L) { if (s->wasOn) { invoke(L, *s, "onDisable", {}); s->wasOn = false; } invoke(L, *s, "onDestroy", {}); for (auto& t : timers) if (t.owner == e.id) { if (t.ref) luaL_unref(L, LUA_REGISTRYINDEX, t.ref); t.ref = 0; t.dead = true; } for (auto& t : tweens) if (t.owner == e.id) { if (t.fnRef) luaL_unref(L, LUA_REGISTRYINDEX, t.fnRef); if (t.doneRef) luaL_unref(L, LUA_REGISTRYINDEX, t.doneRef); if (t.handleRef) luaL_unref(L, LUA_REGISTRYINDEX, t.handleRef); t.fnRef = t.doneRef = t.handleRef = 0; t.dead = true; } for (auto& c : cos) if (c.owner == e.id) { if (c.ref) luaL_unref(L, LUA_REGISTRYINDEX, c.ref); if (c.auxRef) luaL_unref(L, LUA_REGISTRYINDEX, c.auxRef); c.ref = c.auxRef = 0; c.dead = true; } { extern std::unordered_map<int, blk_http_job> g_httpJobs; for (auto i = httpReqs.begin(); i != httpReqs.end();) { if (i->owner == e.id) { if (i->fnRef) luaL_unref(L, LUA_REGISTRYINDEX, i->fnRef); g_httpJobs.erase(i->id); i = httpReqs.erase(i); } else ++i; } } luaL_unref(L, LUA_REGISTRYINDEX, s->ref); } s->wasOn = false; s->ref = -2; } }
bool Script::call(Entity& e, const char* fn, const std::vector<float>& a) { auto s = e.get<CScript>(); return s && s->ref >= 0 && invoke(L, *s, fn, a); }
std::map<std::string, std::pair<double, int>>& luaGcStatsMap() { static std::map<std::string, std::pair<double, int>> m; return m; }
void luaGcReset() { luaGcStatsMap().clear(); }
static void all(Script& S, const char* fn, float dt) { std::vector<int> ids; for (auto& e : world.ents) if (auto s = e->get<CScript>(); s && s->ref >= 0 && !e->dead) ids.push_back(e->id); for (int i : ids) if (auto e = world.get(i); e && !e->dead) if (auto s = e->get<CScript>(); s->ref >= 0) { if (!syncEnabled(S.L, *s)) continue; int gc0 = lua_gc(S.L, LUA_GCCOUNT, 0); bool okk = invoke(S.L, *s, fn, {dt}); { auto& ge = luaGcStatsMap()[s->path]; ge.first += double(lua_gc(S.L, LUA_GCCOUNT, 0) - gc0); ge.second++; } if (!okk) { LOGE("script disabled on '%s'", e->name.c_str()); s->ref = -1; } } }
void Script::update(float dt, float rawDt) { httpPoll(); updateTime(*this, dt, rawDt); all(*this, "update", dt); tickTimers(*this, dt, rawDt); tickTweens(*this, dt, rawDt); tickCos(*this, 0, dt, rawDt); }
void Script::late(float dt) { all(*this, "late_update", dt); tickCos(*this, 4, dt, dt); }
void Script::fixedTick() { tickCos(*this, 3, 0, 0); }
void Script::broadcast(const char* fn) { std::vector<int> ids; for (auto& e : world.ents) if (auto s = e->get<CScript>(); s && s->ref >= 0 && !e->dead) ids.push_back(e->id); for (int i : ids) if (auto e = world.get(i); e && !e->dead) if (auto s = e->get<CScript>(); s->ref >= 0) invoke(L, *s, fn, {}); }
std::vector<std::string> Script::inspect(const std::string& p) { std::vector<std::string> r; if (!loadClass(L, p)) return r; lua_pushnil(L); while (lua_next(L, -2)) { if (lua_isfunction(L, -1) && lua_type(L, -2) == LUA_TSTRING) r.push_back(lua_tostring(L, -2)); lua_pop(L, 1); } lua_pop(L, 1); std::sort(r.begin(), r.end()); return r; }
}
