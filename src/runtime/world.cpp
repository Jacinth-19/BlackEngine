#include "runtime/world.h"
#include "runtime/cvar.h"
#include "imgui.h"
#include "core/zones.h"
#include "runtime/savegame.h"
#include "runtime/terrain.h"
#include "runtime/voxel.h"
#include "runtime/plugins.h"
#include "runtime/navmesh.h"
#include "runtime/inputmap.h"
#include "runtime/net.h"
#include "runtime/analytics.h"
#include <filesystem>
#include <map>
#include "runtime/video.h"
#include "runtime/physics.h"
#include "runtime/physics2d.h"
#include "core/phosphor.h"
#include <cstdlib>
#include <functional>
namespace blk {
World world; const char* SHAPES[7] = {"Box", "Sphere", "Cylinder", "Torus", "Plane", "Shard", "Cone"}; const char* SHADINGS[8] = {"Standard", "Skin", "Hair", "Eye", "Glass", "Unlit", "Fabric", "Mirror"}; const char* BODYTYPES[3] = {"Static", "Dynamic", "Kinematic"}; const char* LIGHTTYPES[3] = {"Point", "Spot", "Area"}; const char* LFXTYPES[6] = {"None", "Candle", "Fire", "Strobe", "Pulse", "Lightning"}; const char* SPRFILTERS[2] = {"Linear", "Nearest"}; const char* SPRLOOP[3] = {"Loop", "Once", "Ping Pong"}; const char* TILEORIENT[5] = {"Orthogonal", "Isometric", "Hex Pointy", "Hex Flat", "Staggered"}; const char* BODY2DTYPES[3] = {"Static", "Dynamic", "Kinematic"}; const char* BODY2DSHAPES[2] = {"Box", "Circle"}; const char* JOINTTYPES[6] = {"Fixed", "Hinge", "Slider", "Spring", "Ball Socket", "Configurable"}; const char* JOINTAXES[3] = {"Free", "Limited", "Locked"};
void CMesh::visit(Visitor& v) { v.f("Shape", shape, SHAPES, 7); v.f("Shading", shading, SHADINGS, 8); v.f("Texture", texture, "tex"); v.f("Shader graph", graph, "graph"); v.f("Graph fresnel", graphFresnel, 0, 1, .01f); v.f("Color", color, true); v.f("Roughness", roughness, 0, 1); v.f("Metallic", metallic, 0, 1); v.f("Tiling (m)", tiling, 0, 20); v.f("Stochastic tiling", stochastic); v.f("Hex stochastic", stochasticHex); v.f("Normal strength", normalStrength, 0, 3); v.f("Emissive", emissive, true); v.f("Glow", glow, 0, 40, .05f); v.f("Opacity", opacity, 0, 1); v.f("Dissolve", dissolve, 0, 1, .01f); v.f("Global slot", globalSlot); v.f("Global amount", globalAmt, 0, 4, .05f); v.f("Cast shadows", shadows); }
std::unique_ptr<Component> makeComponent(int id) { switch (id) { case C_MESH: return std::make_unique<CMesh>(); case C_MODEL: return std::make_unique<CModel>(); case C_ANIMATOR: return std::make_unique<CAnimator>(); case C_FOOTIK: return std::make_unique<CFootIK>(); case C_ATTACH: return std::make_unique<CAttach>(); case C_LIGHT: return std::make_unique<CLight>(); case C_SKY: return std::make_unique<CSky>(); case C_CAMERA: return std::make_unique<CCamera>(); case C_BODY: return std::make_unique<CBody>(); case C_CHARACTER: return std::make_unique<CCharacter>(); case C_GLASS: return std::make_unique<CGlass>(); case C_SCRIPT: return std::make_unique<CScript>(); case C_CLOTH: return std::make_unique<CCloth>(); case C_PCG: return std::make_unique<CPCG>(); case C_VFX: return std::make_unique<CVfx>(); case C_VIDEO: return std::make_unique<CVideo>(); case C_TERRAIN: return std::make_unique<CTerrain>(); case C_DECAL: return std::make_unique<CDecal>(); case C_SPRINGS: return std::make_unique<CSprings>(); case C_HAIR: return std::make_unique<CHair>(); case C_NPC: return std::make_unique<CNpc>(); case C_PATH: return std::make_unique<CPath>(); case C_VOLUME: return std::make_unique<CVolume>(); case C_OCEAN: return std::make_unique<COcean>(); case C_POSTVOL: return std::make_unique<CPostVol>(); case C_NAVAGENT: return std::make_unique<CNavAgent>(); case C_RAGDOLL: return std::make_unique<CRagdoll>(); case C_MORPH: return std::make_unique<CMorph>(); case C_TIMELINE: return std::make_unique<CTimeline>(); case C_JOINT: return std::make_unique<CJoint>(); case C_SPRITE: return std::make_unique<CSprite>(); case C_SPRANIM: return std::make_unique<CSpriteAnimator>(); case C_TILEMAP: return std::make_unique<CTilemap>(); case C_BODY2D: return std::make_unique<CBody2D>(); case C_INDICATOR: return std::make_unique<CIndicator>(); case C_VATCROWD: return std::make_unique<CVatCrowd>(); case C_VOXEL: return std::make_unique<CVoxel>(); case C_PREFAB: return std::make_unique<CPrefab>(); case C_FABRIC: return std::make_unique<CFabric>(); case C_AMBIENCE: return std::make_unique<CAmbience>(); case C_LATTICE: return std::make_unique<CLattice>(); case C_CROWD: return std::make_unique<CCrowd>(); case C_TRAIL: return std::make_unique<CTrail>(); case C_LIGHT2D: return std::make_unique<CLight2D>(); } return nullptr; }
const char* componentName(int i) { static const char* n[] = {"Mesh", "Model Instance", "Animator", "Foot IK", "Attach to bone", "Light", "Sky and sun", "Camera", "Rigid Body", "Character", "Breakable Glass", "Script", "Cloth", "PCG Building", "VFX Emitter", "Video Screen", "Terrain", "Decal", "Spring Bones", "Hair Strands", "NPC Brain", "Spline Path", "Fog Volume", "Ocean", "Post Volume", "Nav Agent", "Ragdoll", "Morph Targets", "Timeline", "Joint", "Sprite", "Sprite Animator", "Tilemap", "Rigid Body 2D", "Off-Screen Indicator", "VAT Crowd", "Voxel Volume", "Prefab Link", "Fabric", "Ambience", "Lattice Deformer", "Crowd Agent", "Trail", "2D Light"}; return n[i]; }
const char* componentIcon(int i) { static const char* n[] = {PH_SHAPES, PH_CUBE, PH_FILM_STRIP, PH_FOOTPRINTS, PH_LINK, PH_LIGHTBULB, PH_SUN, PH_VIDEO_CAMERA, PH_BOWLING_BALL, PH_PERSON, PH_APP_WINDOW, PH_CODE, PH_T_SHIRT, PH_BUILDINGS, PH_SPARKLE, PH_FILM_STRIP, PH_MOUNTAINS, PH_IMAGE, PH_CIRCLE_DASHED, PH_CIRCLE_NOTCH, PH_PERSON, PH_BEZIER_CURVE, PH_CLOUD_FOG, PH_WAVES, PH_CUBE, PH_PERSON, PH_PERSON, PH_PERSON, PH_FILM_STRIP, PH_LINK_SIMPLE_HORIZONTAL, PH_IMAGE_SQUARE, PH_FILM_SLATE, PH_GRID_FOUR, PH_BOWLING_BALL, PH_CROSSHAIR, PH_GRID_FOUR, PH_PACKAGE, PH_T_SHIRT, PH_SPEAKER_HIGH, PH_GRID_FOUR, PH_PERSON, PH_WIND, PH_LIGHTBULB}; return n[i]; }
struct SaveV : Visitor { json j = json::object(); void f(const char* k, bool& v) override { j[k] = v; } void f(const char* k, float& v, float, float, float) override { j[k] = std::round(v * 10000.) / 10000.; } void f(const char* k, int& v, const char* const* n, int c) override { j[k] = n[std::clamp(v, 0, c - 1)]; } void f(const char* k, int& v) override { j[k] = v; } void f(const char* k, vec3& v, bool) override { auto r = [](float x) { return std::round(x * 10000.) / 10000.; }; j[k] = {r(v.x), r(v.y), r(v.z)}; } void f(const char* k, std::string& v, const char*) override { j[k] = v; } void f(const char* k, std::vector<int>& v, const char*) override { j[k] = v; } };
struct LoadV : Visitor { const json& j; explicit LoadV(const json& x) : j(x) {} const json* g(const char* k) { auto i = j.find(k); return i == j.end() ? nullptr : &*i; } void f(const char* k, bool& v) override { if (auto x = g(k); x && x->is_boolean()) v = *x; } void f(const char* k, float& v, float, float, float) override { if (auto x = g(k); x && x->is_number()) v = *x; } void f(const char* k, int& v, const char* const* n, int c) override { if (auto x = g(k); x && x->is_string()) for (int i = 0; i < c; i++) if (*x == n[i]) v = i; } void f(const char* k, int& v) override { if (auto x = g(k); x && x->is_number()) v = (int)*x; } void f(const char* k, vec3& v, bool) override { if (auto x = g(k); x && x->is_array() && x->size() == 3) v = {(*x)[0], (*x)[1], (*x)[2]}; } void f(const char* k, std::string& v, const char*) override { if (auto x = g(k); x && x->is_string()) v = *x; } void f(const char* k, std::vector<int>& v, const char*) override { if (auto x = g(k); x && x->is_array()) { v.clear(); for (auto& e2 : *x) if (e2.is_number()) v.push_back((int)(int32_t)e2.get<int64_t>()); } } };
static Component* compByName(Entity& e, const std::string& n) { for (int i = 0; i < C_COUNT; i++) if (e.c[i] && n == componentName(i)) return e.c[i].get(); return nullptr; }
bool setProperty(Entity& e, const std::string& c, const std::string& k, const json& v) { auto p = compByName(e, c); if (!p) return false; LoadV l(json{{k, v}}); json keep{{k, v}}; LoadV l2(keep); p->visit(l2); return true; }
json getProperty(Entity& e, const std::string& c, const std::string& k) { auto p = compByName(e, c); if (!p) return nullptr; SaveV s; p->visit(s); return s.j.value(k, json()); }

World::World() {} World::~World() {}
void World::clear() { stashPersistent(); if (playing) stop(); for (auto& e : ents) pluginCompDestroy(*e); ents.clear(); byId.clear(); nextId = 1; }
Entity* World::find(const std::string& n) const { for (auto& e : ents) if (e->name == n && !e->dead) return e.get(); return nullptr; }
Entity* World::create(const std::string& n, int parent) { auto e = std::make_unique<Entity>(); e->id = nextId++; e->name = n; e->parent = parent; auto* p = e.get(); byId[p->id] = p; logEvent("spawn " + n); if (auto q = get(parent)) q->kids.push_back(p->id); ents.push_back(std::move(e)); return p; }
json World::entJson(const Entity& e) const { json j; j["id"] = e.id; j["name"] = e.name; if (!e.notes.empty()) j["notes"] = e.notes; if (e.parent) j["parent"] = e.parent; if (!e.visible) j["visible"] = false; if (e.isTemplate) j["template"] = true; if (e.open) j["open"] = true; auto v = [](vec3 a) { auto r = [](float x) { return std::round(x * 10000.) / 10000.; }; return json{r(a.x), r(a.y), r(a.z)}; }; j["pos"] = v(e.pos); if (e.rot.x || e.rot.y || e.rot.z) j["rot"] = v(e.rot); if (e.scale.x != 1 || e.scale.y != 1 || e.scale.z != 1) j["scale"] = v(e.scale); json c = json::object(); for (auto& p : e.c) if (p) { SaveV s; p->visit(s); c[p->name()] = s.j; } j["components"] = c; if (!e.pcomps.empty()) { json pc = json::object(); for (auto& q : e.pcomps) pc[pluginCompName(q.type)] = q.fields; j["pluginComponents"] = pc; } return j; }
Entity* World::entFrom(const json& j, int over) { auto e = std::make_unique<Entity>(); e->id = over ? over : j.value("id", nextId); nextId = std::max(nextId, e->id + 1); e->name = j.value("name", "Entity"); e->notes = j.value("notes", std::string("")); e->parent = j.value("parent", 0); e->visible = j.value("visible", true); e->isTemplate = j.value("template", false); e->open = j.value("open", false); auto v = [&](const char* k, vec3 d) { auto i = j.find(k); return i == j.end() ? d : vec3((*i)[0], (*i)[1], (*i)[2]); }; e->pos = v("pos", {}); e->rot = v("rot", {}); e->scale = v("scale", vec3(1)); if (j.contains("components")) for (auto& [k, c] : j["components"].items()) for (int i = 0; i < C_COUNT; i++) if (k == componentName(i)) { e->c[i] = makeComponent(i); LoadV l(c); e->c[i]->visit(l); } if (j.contains("pluginComponents") && j["pluginComponents"].is_object()) for (auto& [k, c] : j["pluginComponents"].items()) { int t = pluginCompType(k.c_str()); if (t >= 0) e->pcomps.push_back({t, nullptr, c.is_object() ? c : json::object()}); else LOGW("[plugin] component '%s' is not loaded; its data is kept in the level file only while the plugin is missing", k.c_str()); } auto* p = e.get(); byId[p->id] = p; ents.push_back(std::move(e)); return p; }
void World::fromJson(const json& j) { clear(); for (auto& e : j.at("entities")) entFrom(e); for (auto& e : ents) if (auto p = get(e->parent)) p->kids.push_back(e->id); else e->parent = 0; updateTransforms(); applySky(0); for (auto& e : ents) if (e->get<CFabric>()) fabricEnsure(*e); }
json World::toJson() const { json j; j["version"] = 1; j["entities"] = json::array(); for (auto& e : ents) if (!e->dead) j["entities"].push_back(entJson(*e)); return j; }
bool World::load(const std::string& p) { std::string t = readText(p); if (t.empty()) { LOGE("level not found: %s", p.c_str()); return false; } json j = json::parse(t, nullptr, false); if (j.is_discarded()) { LOGE("%s is not valid JSON", p.c_str()); return false; } fromJson(j); restorePersistent(); levelPath = p; logEvent("load " + p); crashSetContext("level", p); LOGI("level %s: %zu entities", p.c_str(), ents.size()); analyticsTrack("level_load", json{{"level", p}, {"entities", (int)ents.size()}}); return true; }
void World::stashPersistent() {
    persistStash.clear();
    std::function<void(Entity&)> rec = [&](Entity& e) { if (e.dead) return; persistStash.push_back(entJson(e)); for (int k : e.kids) if (auto* c = get(k)) rec(*c); };
    for (auto& e : ents) if (e->persist && !e->parent && !e->isTemplate) rec(*e);
}
void World::restorePersistent() {
    if (persistStash.empty()) return;
    std::unordered_map<int, int> remap; std::vector<Entity*> fresh;
    for (auto& pj : persistStash) { auto* ne = entFrom(pj, 0); ne->persist = true; remap[pj.value("id", 0)] = ne->id; fresh.push_back(ne); }
    for (size_t i = 0; i < fresh.size(); i++) { int op = persistStash[i].value("parent", 0); Entity* ne = fresh[i]; auto it = op ? remap.find(op) : remap.end(); if (it != remap.end()) { ne->parent = it->second; if (auto* par = get(ne->parent)) par->kids.push_back(ne->id); } else ne->parent = 0; }
    persistStash.clear();
    updateTransforms();
    for (auto it = singletons.begin(); it != singletons.end();) { Entity* cur = get(it->second.first); if (!cur || cur->name != it->second.second) { Entity* f = find(it->second.second); if (f) it->second.first = f->id; else { it = singletons.erase(it); continue; } } ++it; }
}
bool World::registerSingleton(const std::string& name, int entId) {
    Entity* e = get(entId); if (!e) return false;
    auto it = singletons.find(name);
    if (it != singletons.end()) { Entity* cur = get(it->second.first); if (cur && cur->name == it->second.second && cur->id != entId) return false; if (cur && cur->id == entId) return true; }
    singletons[name] = {entId, e->name}; return true;
}
int World::singletonOf(const std::string& name) {
    auto it = singletons.find(name); if (it == singletons.end()) return 0;
    Entity* cur = get(it->second.first); if (cur && cur->name == it->second.second) return cur->id;
    Entity* f = find(it->second.second); if (f) { it->second.first = f->id; return f->id; }
    singletons.erase(it); return 0;
}
bool World::loadAdd(const std::string& p, const std::string& tag) {
    std::string t = readText(p); if (t.empty()) { LOGE("[stream] level not found: %s", p.c_str()); return false; }
    json j = json::parse(t, nullptr, false); if (j.is_discarded() || !j.contains("entities")) { LOGE("[stream] %s is not a level", p.c_str()); return false; }
    std::unordered_map<int, int> remap; std::vector<Entity*> fresh;
    for (auto& e : j.at("entities")) { int old = e.value("id", 0); remap[old] = nextId++; }
    for (auto& e : j.at("entities")) {
        int old = e.value("id", 0), parent = e.value("parent", 0);
        auto* ne = entFrom(e, remap[old]);
        ne->streamTag = tag;
        ne->parent = remap.count(parent) ? remap[parent] : 0;
        fresh.push_back(ne);
    }
    for (auto* ne : fresh) if (auto par = get(ne->parent)) par->kids.push_back(ne->id);
    updateTransforms();
    LOGI("[stream] added %s as '%s' (%zu entities)", p.c_str(), tag.c_str(), fresh.size());
    return true;
}
int World::placePhysics(int type) { // Batch FJ: --place-physics core (CLI + editor)
    updateTransforms();
    int added = 0;
    for (auto& ep : ents) { Entity& e = *ep;
        if (e.dead || e.isTemplate) continue;
        if (!e.get<CMesh>() && !e.get<CModel>()) continue;
        if (e.get<CBody>()) continue;
        auto& b = e.add<CBody>();
        b.type = std::clamp(type, 0, 2); b.box = true;
        if (playing) addBody(e);
        added++;
    }
    if (added) LOGI("[physics] placed Rigid Body on %d entities", added);
    return added;
}
int World::unloadTag(const std::string& tag) {
    std::vector<int> ids;
    for (auto& e : ents) if (e->streamTag == tag && !e->dead) ids.push_back(e->id);
    for (int id : ids) destroy(id);
    if (!playing) purge();
    LOGI("[stream] unloaded '%s' (%zu entities)", tag.c_str(), ids.size());
    return (int)ids.size();
}
bool World::save(const std::string& p) { levelPath = p; crashSetContext("level", p); std::string s = "{\"version\":1,\"entities\":[\n"; bool first = true; for (auto& e : ents) { if (!first) s += ",\n"; first = false; s += entJson(*e).dump(); } s += "\n]}\n"; return writeText(p, s); }
Entity* World::clone(int id, int parent, bool keep) { auto s = get(id); if (!s) return nullptr; auto kids = s->kids; json j = entJson(*s); auto* n = entFrom(j, nextId); n->parent = parent; if (!keep) n->isTemplate = false; if (auto p = get(parent)) p->kids.push_back(n->id); int nid = n->id; for (int k : kids) clone(k, nid, keep); return get(nid); }
void World::destroy(int id) { auto e = get(id); if (!e || e->dead) return; logEvent("destroy " + e->name); auto k = e->kids; for (int i : k) destroy(i); e->dead = true; if (!playing) purge(); }
void World::purge() { bool any = false; for (auto& e : ents) if (e->dead) { any = true; pluginCompDestroy(*e); if (playing) { if (script) script->stop(*e); removeBody(*e); if (phys2d) phys2d->removeEntity(*e); } if (auto p = get(e->parent)) p->kids.erase(std::remove(p->kids.begin(), p->kids.end(), e->id), p->kids.end()); byId.erase(e->id); } if (any) ents.erase(std::remove_if(ents.begin(), ents.end(), [](auto& e) { return e->dead; }), ents.end()); }
void World::reparent(int id, int p) { auto e = get(id); if (!e || id == p) return; for (auto q = get(p); q; q = get(q->parent)) if (q->id == id) return; updateTransforms(); if (auto o = get(e->parent)) o->kids.erase(std::remove(o->kids.begin(), o->kids.end(), id), o->kids.end()); mat4 l = e->world; if (auto n = get(p)) { l = inverse(n->world) * e->world; n->kids.push_back(id); } e->parent = p; e->pos = l.pos(); e->rot = matEuler(l); e->scale = {length(l.col(0)), length(l.col(1)), length(l.col(2))}; updateTransforms(); }
void World::updateTransforms() { std::function<void(Entity&, const mat4&)> rec = [&](Entity& e, const mat4& p) { e.world = p * local(e); if (auto a = e.get<CAttach>()) if (auto b = get(e.parent)) { mat4 f; if (a->upright ? boneAxes(*b, a->bone, f) : sockets(*b, a->bone, f)) { e.world = f * trs(a->offset, fromEuler(a->rotation), vec3(1)) * local(e); } } for (int k : e.kids) if (auto c = get(k)) rec(*c, e.world); }; for (auto& e : ents) if (!get(e->parent)) rec(*e, mat4()); }
void World::bounds(const Entity& e, vec3& lo, vec3& hi) const { if (auto pc = e.get<CPCG>()) { pcgBounds(*pc, lo, hi); return; } if (e.get<CCloth>() && clothBounds(e, lo, hi)) return; if (auto m = e.get<CModel>()) if (auto g = renderer.model(m->path)) { lo = g->mesh.bmin; hi = g->mesh.bmax; return; } if (auto m = e.get<CMesh>()) { auto s = m->gen ? &m->gen->mesh : renderer.shape(m->shape); lo = s->bmin; hi = s->bmax; return; } lo = vec3(-.25f); hi = vec3(.25f); }

void World::play() {  if (playing) return; logEvent("play"); playing = true; time = 0; windPush = {}; acc = 0; phys = std::make_unique<Physics>(); phys2d = std::make_unique<Physics2D>();  script = std::make_unique<Script>();   if (!navReady() && !navLoadSaved()) navBake();  parts.clear(); tracers.clear(); flashes.clear(); shards.clear(); hud.clear(); for (auto& e : ents) if (e->get<CFabric>()) fabricEnsure(*e); updateTransforms(); std::vector<int> ids; for (auto& e : ents) if (!e->isTemplate) ids.push_back(e->id); auto live = [&](Entity* e) { for (; e; e = get(e->parent)) if (e->isTemplate) return false; return true; }; for (int i : ids) if (auto e = get(i); e && live(e)) addBody(*e);  phys->sys.OptimizeBroadPhase(); for (int i : ids) if (auto e = get(i); e && live(e)) { e->started = true; script->start(*e); } }
void World::stop() { if (!playing) return; audioStopAll(); for (auto& e : ents) { script->stop(*e); if (auto c = e->get<CCharacter>()) { delete (JPH::Ref<JPH::CharacterVirtual>*)c->ctl; c->ctl = nullptr; } if (auto b = e->get<CBody>()) b->body = 0xffffffff; if (auto b2 = e->get<CBody2D>()) b2->body = 0; } script.reset(); shards.clear(); phys.reset(); phys2d.reset(); playing = false; hud.clear(); parts.clear(); tracers.clear(); flashes.clear(); }
const SpriteSheet* spriteSheet(const std::string& path) {
    static std::map<std::string, SpriteSheet> cache;
    auto it = cache.find(path); if (it != cache.end()) return &it->second;
    SpriteSheet sh;
    json j = json::parse(readText(path), nullptr, false);
    if (j.is_object()) {
        sh.tex = j.value("texture", "");
        sh.w = j.value("width", 0); sh.h = j.value("height", 0);
        if (j.contains("frames") && j["frames"].is_array()) for (auto& f : j["frames"]) {
            std::string nm = f.value("name", "");
            float x = f.value("x", 0.f), y = f.value("y", 0.f), fw = f.value("w", 0.f), fh = f.value("h", 0.f);
            vec4 r{sh.w ? x / sh.w : 0, sh.h ? y / sh.h : 0, sh.w ? fw / sh.w : 0, sh.h ? fh / sh.h : 0};
            sh.byName[nm] = (int)sh.rects.size(); sh.rects.push_back(r); }
        if (j.contains("clips") && j["clips"].is_object()) for (auto& [cname, carr] : j["clips"].items()) {
            if (!carr.is_array()) continue;
            for (auto& cn : carr) { if (!cn.is_string()) continue; std::string nm = cn.get<std::string>(); auto fi = sh.byName.find(nm); if (fi != sh.byName.end()) sh.clips[cname].push_back(fi->second); } }
    }
    return &cache.emplace(path, std::move(sh)).first->second;
}

// ------------------------------------------------------------------ Batch V: tilemaps
const TileSet* tileSet(const std::string& path) {
    static std::map<std::string, TileSet> cache;
    auto it = cache.find(path); if (it != cache.end()) return &it->second;
    TileSet ts;
    json j = json::parse(readText(path), nullptr, false);
    if (j.is_object()) {
        ts.tex = j.value("texture", "");
        ts.w = j.value("w", 0); ts.h = j.value("h", 0);
        ts.tileW = j.value("tileW", 16); ts.tileH = j.value("tileH", 16);
        ts.margin = j.value("margin", 0); ts.spacing = j.value("spacing", 0);
        ts.cols = j.value("cols", 0); ts.rows = j.value("rows", 0); ts.count = j.value("count", 0);
        ts.firstgid = j.value("firstgid", 1);
        if (j.contains("solid") && j["solid"].is_array()) for (auto& e2 : j["solid"]) if (e2.is_number()) ts.solid.insert((int)(int32_t)e2.get<int64_t>());
        if (!ts.cols && ts.tileW > 0 && ts.w) ts.cols = std::max(0, (ts.w - ts.margin + ts.spacing) / (ts.tileW + ts.spacing));
        if (!ts.count) ts.count = ts.cols * ts.rows;
    }
    return &cache.emplace(path, std::move(ts)).first->second;
}
const TileMapFile* tileMapFile(const std::string& path) {
    static std::map<std::string, TileMapFile> cache;
    auto it = cache.find(path); if (it != cache.end()) return &it->second;
    TileMapFile f;
    json j = json::parse(readText(path), nullptr, false);
    if (j.is_object()) {
        f.tileset = j.value("tileset", "");
        std::string o = j.value("orientation", "orthogonal");
        f.orientation = o == "isometric" ? 1 : (o == "hexagonal-flat" || o == "hex_flat") ? 3 : (o == "hexagonal" || o == "hexagonal-pointy" || o == "hex_pointy") ? 2 : o == "staggered" ? 4 : 0;
        f.gridW = j.value("gridW", 0); f.gridH = j.value("gridH", 0);
        f.cellW = j.value("cellW", .25f); f.cellH = j.value("cellH", .25f);
        if (j.contains("data") && j["data"].is_array()) for (auto& e2 : j["data"]) {
            if (!e2.is_number()) { f.data.push_back(0); continue; }
            uint32_t uv = e2.is_number_unsigned() ? (uint32_t)e2.get<uint64_t>() : (uint32_t)(int32_t)e2.get<int64_t>();
            int32_t sv; memcpy(&sv, &uv, 4); f.data.push_back((int)sv); }
        if (!f.tileset.empty() && f.tileset.find('/') == std::string::npos) { auto slash = path.rfind('/'); if (slash != std::string::npos) f.tileset = path.substr(0, slash + 1) + f.tileset; }
    }
    return &cache.emplace(path, std::move(f)).first->second;
}
void tilemapEnsure(CTilemap& t) {
    if (t.mapFile.empty() || t.loadedMap == t.mapFile) return;
    const TileMapFile* f = tileMapFile(t.mapFile);
    t.loadedMap = t.mapFile;
    if (!f || (!f->gridW && f->data.empty())) return;
    t.orientation = f->orientation; t.gridW = f->gridW; t.gridH = f->gridH; t.cellW = f->cellW; t.cellH = f->cellH;
    t.tiles = f->data;
    if (!f->tileset.empty()) t.tileset = f->tileset;
    if (t.gridW > 0 && t.gridH > 0 && (int)t.tiles.size() != t.gridW * t.gridH) t.tiles.resize((size_t)t.gridW * t.gridH, 0);
}
static uint32_t tileMaskedGid(int raw) { return (uint32_t)raw & 0x1FFFFFFFu; }
static bool tileFilledAt(const std::vector<int>& tiles, int W, int H, int cx, int cy) {
    if (cx < 0 || cy < 0 || cx >= W || cy >= H) return false;
    size_t i = (size_t)cy * (size_t)W + (size_t)cx;
    return i < tiles.size() && tileMaskedGid(tiles[i]) != 0;
}
vec2 tileLocalCenter(const CTilemap& t, int cx, int cy) {
    float cw = t.cellW, ch = t.cellH;
    switch (t.orientation) {
        case 1: return {(cx - cy) * cw * .5f, -(cx + cy) * ch * .5f};
        case 2: return {cx * cw + (cy & 1) * cw * .5f, -cy * ch * .75f};
        case 3: return {cx * cw * .75f, -cy * ch + (cx & 1) * ch * .5f};
        case 4: return {cx * cw + (cy & 1) * cw * .5f, -cy * ch};
        default: return {cx * cw, -cy * ch};
    }
}
bool tileFromLocal(const CTilemap& t, float x, float y, int& cx, int& cy) {
    float cw = std::max(t.cellW, 1e-4f), ch = std::max(t.cellH, 1e-4f);
    if (t.orientation == 2 || t.orientation == 3) {
        float best = 1e30f; int bx = -1, by = -1;
        for (int yy = 0; yy < t.gridH; yy++) for (int xx = 0; xx < t.gridW; xx++) { vec2 c = tileLocalCenter(t, xx, yy); float d = (c.x - x) * (c.x - x) + (c.y - y) * (c.y - y); if (d < best) { best = d; bx = xx; by = yy; } }
        if (bx < 0) return false; cx = bx; cy = by; return true;
    }
    float fx = 0, fy = 0;
    switch (t.orientation) {
        case 1: { float a = 2 * x / cw, b = -2 * y / ch; fx = (a + b) * .5f; fy = (b - a) * .5f; break; }
        case 4: fy = -y / ch; fx = (x - ((int)std::lround(fy) & 1) * cw * .5f) / cw; break;
        default: fx = x / cw; fy = -y / ch; break;
    }
    cx = (int)std::lround(fx); cy = (int)std::lround(fy);
    return cx >= 0 && cy >= 0 && cx < t.gridW && cy < t.gridH;
}
bool tileGidSolid(const CTilemap& t, int raw) {
    uint32_t m = tileMaskedGid(raw); if (!m) return false;
    if (!t.tileset.empty()) if (auto* ts = tileSet(t.tileset)) { int local = (int)m - ts->firstgid; if (local >= 0) return ts->solid.count(local) != 0; }
    return t.collide;
}
int tileAutotile(const CTilemap& t, int cx, int cy, int baseGid, int mode) {
    static int blobRank[256]; static bool blobInit = false;
    if (!blobInit) { blobInit = true; int rank = 0;
        for (int m = 0; m < 256; m++) { bool N = m & 1, E = m & 2, S = m & 4, W = m & 8, NE = m & 16, NW = m & 32, SE = m & 64, SW = m & 128;
            bool valid = (!NE || (N && E)) && (!NW || (N && W)) && (!SE || (S && E)) && (!SW || (S && W));
            blobRank[m] = valid ? rank++ : -1; } }
    auto F = [&](int dx, int dy) { return tileFilledAt(t.tiles, t.gridW, t.gridH, cx + dx, cy + dy); };
    bool N = F(0, -1), E = F(1, 0), S = F(0, 1), W = F(-1, 0);
    if (mode == 1) {
        int m = (N ? 1 : 0) | (E ? 2 : 0) | (S ? 4 : 0) | (W ? 8 : 0);
        if (N && E && F(1, -1)) m |= 16;
        if (N && W && F(-1, -1)) m |= 32;
        if (S && E && F(1, 1)) m |= 64;
        if (S && W && F(-1, 1)) m |= 128;
        int r = blobRank[m];
        return r >= 0 ? baseGid + r : baseGid;
    }
    int m = (N ? 1 : 0) | (E ? 2 : 0) | (S ? 4 : 0) | (W ? 8 : 0);
    return baseGid + m;
}
int tileApplyRules(CTilemap& t, const json& rules) {
    json arr = rules.is_array() ? rules : (rules.contains("rules") && rules["rules"].is_array() ? rules["rules"] : json::array());
    std::vector<int> solidSet;
    if (rules.is_object() && rules.contains("solid") && rules["solid"].is_array()) for (auto& e2 : rules["solid"]) if (e2.is_number()) solidSet.push_back((int)(int32_t)e2.get<int64_t>());
    auto filled = [&](const std::vector<int>& g, int cx, int cy) -> bool {
        if (cx < 0 || cy < 0 || cx >= t.gridW || cy >= t.gridH) return false;
        size_t i = (size_t)cy * (size_t)t.gridW + (size_t)cx; if (i >= g.size()) return false;
        uint32_t m = tileMaskedGid(g[i]); if (!m) return false;
        if (!solidSet.empty()) return std::find(solidSet.begin(), solidSet.end(), (int)m) != solidSet.end();
        return true; };
    std::vector<int> src = t.tiles; int changed = 0;
    static const char* KEYS[8] = {"N", "E", "S", "W", "NE", "NW", "SE", "SW"};
    static const int DX[8] = {0, 1, 0, -1, 1, -1, 1, -1}, DY[8] = {-1, 0, 1, 0, -1, -1, 1, 1};
    for (int cy = 0; cy < t.gridH; cy++) for (int cx = 0; cx < t.gridW; cx++) {
        size_t idx = (size_t)cy * (size_t)t.gridW + (size_t)cx; if (idx >= src.size()) continue;
        uint32_t cur = tileMaskedGid(src[idx]);
        for (auto& r : arr) {
            if (!r.is_object()) continue;
            if (r.contains("base") && r["base"].is_number() && cur != (uint32_t)(int32_t)r["base"].get<int64_t>()) continue;
            if (!(r.contains("tile") && r["tile"].is_number())) continue;
            const json& when = r.contains("when") ? r["when"] : json::object();
            bool ok = true;
            if (when.is_object()) for (int k = 0; k < 8; k++) { auto it2 = when.find(KEYS[k]); if (it2 == when.end()) continue; bool want; if (it2->is_boolean()) want = *it2; else if (it2->is_number()) want = it2->get<int64_t>() != 0; else continue; if (filled(src, cx + DX[k], cy + DY[k]) != want) { ok = false; break; } }
            if (ok) { int nv = (int)(int32_t)r["tile"].get<int64_t>(); if (t.tiles[idx] != nv) { t.tiles[idx] = nv; changed++; } break; }
        }
    }
    return changed;
}
static void spriteAnimUpdate(World& w, float dt) {
    for (auto& e : w.ents) { auto* a = e->get<CSpriteAnimator>(); if (!a || e->dead || !e->visible) continue;
        const SpriteSheet* sh = a->sheet.empty() ? nullptr : spriteSheet(a->sheet);
        if (!sh || sh->rects.empty()) continue;
        if (!a->started) { a->started = true; a->playing = a->playOnStart; }
        if (a->loadedSheet != a->sheet || a->loadedClip != a->clip) {
            a->loadedSheet = a->sheet; a->loadedClip = a->clip; a->frames.clear(); a->frame = 0; a->time = 0; a->dir = 1;
            auto ci = a->clip.empty() ? sh->clips.end() : sh->clips.find(a->clip);
            if (ci != sh->clips.end()) a->frames = ci->second;
            else for (size_t i = 0; i < sh->rects.size(); i++) a->frames.push_back((int)i); }
        if (a->frames.empty()) continue;
        int n = (int)a->frames.size();
        if (a->playing) { a->time += dt * a->speed; float step = 1.f / std::max(a->fps, .01f);
            while (a->time >= step) { a->time -= step;
                if (a->loop == 2) { a->frame += a->dir; if (a->frame >= n - 1) { a->frame = std::max(n - 1, 0); a->dir = -1; } if (a->frame <= 0) { a->frame = 0; a->dir = 1; } }
                else if (a->loop == 1) { if (a->frame < n - 1) a->frame++; else { a->playing = false; break; } }
                else a->frame = (a->frame + 1) % n; } }
        a->frame = std::clamp(a->frame, 0, n - 1);
        auto& s = e->add<CSprite>();
        s.path = sh->tex;
        vec4 r = sh->rects[a->frames[a->frame]];
        s.rectX = r.x; s.rectY = r.y; s.rectW = r.z; s.rectH = r.w; }
}
static uint32_t floatBits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
void World::update(float dt) { BK_ZONE("World update"); frameDt = dt; dt *= cvarGetFloat("game.timeScale", 1.f); if (dt <= 0) { cvarTick(0); return; }
    float rawDt = std::min(dt, .05f); dt = rawDt * simScale; clothTick(dt); if (!playing) { updateTransforms(); for (auto& e : ents) if (e->get<CAnimator>()) animate(*e, dt); updateTransforms(); for (auto& e : ents) if (!e->dead && e->visible && !e->pcomps.empty()) pluginCompUpdate(*e, dt); updateTransforms(); applySky(0); return; }
    time += dt; hud.clear(); cvarTick(dt);
    { /* Batch FH: debug draw lifetimes, ambience loops, crowd steering, lattice rebuilds */
        for (size_t i = 0; i < dbgPrims.size();) { dbgPrims[i].life -= dt; if (dbgPrims[i].ttl > 0 && dbgPrims[i].life <= 0) { dbgPrims[i] = dbgPrims.back(); dbgPrims.pop_back(); } else i++; }
        for (size_t i = 0; i < dbgTexts.size();) { dbgTexts[i].life -= dt; if (dbgTexts[i].life <= 0) { dbgTexts[i] = dbgTexts.back(); dbgTexts.pop_back(); } else i++; }
        static std::map<int, int> ambHandles;
        for (auto& e : ents) { auto* am = e->get<CAmbience>(); if (!am) continue;
            if (am->playOnAwake && !am->sound.empty()) {
                auto it = ambHandles.find(e->id);
                if (it == ambHandles.end()) { int h = audioPlayAt(am->sound, am->volume, am->pitch, true, e->world.pos(), am->range); if (h >= 0) { ambHandles[e->id] = h; am->handle = h; } }
                else { audioSetPos(it->second, e->world.pos()); am->handle = it->second; }
            } else if (am->handle >= 0) { audioStop(am->handle); am->handle = -1; ambHandles.erase(e->id); }
        }
        for (auto it = ambHandles.begin(); it != ambHandles.end();) { if (!get(it->first)) { audioStop(it->second); it = ambHandles.erase(it); } else it++; }
        for (auto& e : ents) { auto* cr = e->get<CCrowd>(); if (!cr || e->dead || !e->visible) continue;
            vec3 tgt = cr->usePoint ? cr->point : vec3(0, 0, 0); if (!cr->usePoint && !cr->target.empty()) { if (auto* te = find(cr->target)) tgt = te->world.pos(); }
            vec3 to = tgt - e->pos; to.y = 0; float dist = length(to); vec3 want = dist > 1e-4f ? to * (1.f / dist) : vec3(0, 0, 0);
            float sp = cr->speed; if (dist < cr->arrive) sp *= std::clamp(dist / std::max(.05f, cr->arrive), 0.f, 1.f);
            vec3 sep(0, 0, 0);
            for (auto& o : ents) { if (o.get() == e.get()) continue; auto* oc = o->get<CCrowd>(); if (!oc) continue; vec3 d = e->pos - o->pos; d.y = 0; float L = length(d); float rr = cr->sepRadius + oc->sepRadius; if (L > 1e-4f && L < rr) sep += d * ((rr - L) / L); }
            vec3 des = want * sp + sep * 2.2f;
            cr->vel += (des - cr->vel) * std::clamp(dt * 3.f, 0.f, 1.f);
            e->pos += cr->vel * dt; e->pos.y = e->world.pos().y;
        }
        for (auto& e : ents) { auto* lt = e->get<CLattice>(); auto* cm = e->get<CMesh>(); if (!lt || !cm) continue;
            uint64_t sg = std::hash<std::string>{}(lt->src) ^ (uint64_t)lt->divX * 3ull ^ (uint64_t)lt->divY * 131ull ^ (uint64_t)lt->divZ * 8191ull ^ (uint64_t)(floatBits(lt->bend) ^ floatBits(lt->twist) * 2654435761u ^ floatBits(lt->squash) * 40503u ^ floatBits(lt->pinch) * 97u);
            if (lt->built && sg == lt->sig) continue;
            auto* mdl = lt->src.empty() ? nullptr : renderer.model(lt->src);
            if (!mdl || mdl->mesh.cpuV.empty()) continue;
            auto& V0 = mdl->mesh.cpuV; std::vector<Vertex> V = V0; auto& I = mdl->mesh.cpuI;
            vec3 mn = mdl->mesh.bmin, mx = mdl->mesh.bmax, sz = mx - mn; sz.x = std::max(sz.x, 1e-4f); sz.y = std::max(sz.y, 1e-4f); sz.z = std::max(sz.z, 1e-4f);
            int nx = lt->divX + 1, ny = lt->divY + 1, nz = lt->divZ + 1;
            auto cpRest = [&](int i, int j, int k) { return vec3(mn.x + sz.x * (nx > 1 ? i / float(nx - 1) : .5f), mn.y + sz.y * (ny > 1 ? j / float(ny - 1) : .5f), mn.z + sz.z * (nz > 1 ? k / float(nz - 1) : .5f)); };
            std::vector<vec3> CP((size_t)nx * ny * nz);
            for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) for (int k = 0; k < nz; k++) {
                vec3 p = cpRest(i, j, k); float v = ny > 1 ? j / float(ny - 1) : .5f;
                vec3 rel = p - vec3((mn.x + mx.x) * .5f, mn.y, (mn.z + mx.z) * .5f);
                auto rotY = [&](vec3 q, float a) { float c = std::cos(a), s2 = std::sin(a); return vec3(q.x * c + q.z * s2, q.y, -q.x * s2 + q.z * c); };
                rel = rotY(rel, lt->twist * v + lt->bend * v * v);
                float pinchK = std::max(0.f, 1.f - std::abs(2.f * v - 1.f)); rel.x *= 1.f - lt->pinch * pinchK; rel.z *= 1.f - lt->pinch * pinchK;
                vec3 np = vec3((mn.x + mx.x) * .5f, mn.y, (mn.z + mx.z) * .5f) + rel;
                np.y = mn.y + (np.y - mn.y) * (1.f - lt->squash * .9f); np.y = (mn.y + mx.y) * .5f + (np.y - (mn.y + mx.y) * .5f);
                float bulge = 1.f + lt->squash * .35f * std::max(0.f, 1.f - std::abs(2.f * v - 1.f));
                np.x = (mn.x + mx.x) * .5f + (np.x - (mn.x + mx.x) * .5f) * bulge; np.z = (mn.z + mx.z) * .5f + (np.z - (mn.z + mx.z) * .5f) * bulge;
                CP[((size_t)j * nx + i) * nz + k] = np;
            }
            for (auto& vtx : V) {
                vec3 p(vtx.p[0], vtx.p[1], vtx.p[2]);
                float u = std::clamp((p.x - mn.x) / sz.x, 0.f, 1.f), vv = std::clamp((p.y - mn.y) / sz.y, 0.f, 1.f), w = std::clamp((p.z - mn.z) / sz.z, 0.f, 1.f);
                float fu = u * (nx - 1), fv = vv * (ny - 1), fw = w * (nz - 1);
                int iu = std::min(nx - 2, (int)fu), iv = std::min(ny - 2, (int)fv), iw = std::min(nz - 2, (int)fw);
                if (iu < 0) iu = 0; if (iv < 0) iv = 0; if (iw < 0) iw = 0;
                float tu = std::clamp(fu - iu, 0.f, 1.f), tv = std::clamp(fv - iv, 0.f, 1.f), tw2 = std::clamp(fw - iw, 0.f, 1.f);
                vec3 acc2(0, 0, 0);
                for (int dj = 0; dj <= 1; dj++) for (int di = 0; di <= 1; di++) for (int dk = 0; dk <= 1; dk++) {
                    float wgt = (di ? tu : 1 - tu) * (dj ? tv : 1 - tv) * (dk ? tw2 : 1 - tw2);
                    acc2 += CP[((size_t)(iv + dj) * nx + (iu + di)) * nz + (iw + dk)] * wgt;
                }
                vtx.p[0] = acc2.x; vtx.p[1] = acc2.y; vtx.p[2] = acc2.z;
            }
            cm->gen = renderer.generated(V, I, GiMesh{});
            lt->sig = sg; lt->built = true;
        }
    } double t0 = now(); std::vector<int> ids; for (auto& e : ents) if (!e->started && !e->dead) ids.push_back(e->id); for (int i : ids) if (auto e = get(i)) { bool t = false; for (auto p = e; p; p = get(p->parent)) t |= p->isTemplate; e->started = true; if (!t) { updateTransforms(); addBody(*e); script->start(*e); } }
    inputMapUpdate(input);
    { static double lastPoll = 0; static std::map<int, std::pair<std::string, int64_t>> seen; double tnow = now();
      if (tnow - lastPoll > .4) { lastPoll = tnow; if (script) for (auto& e : ents) { auto cs = e->get<CScript>(); if (!cs || cs->path.empty() || cs->ref < 0) continue;
        std::string full = cs->path.rfind("engine/", 0) == 0 ? vfs().engineDir + "/" + cs->path.substr(7) : vfs().projectDir + "/" + cs->path;
        std::error_code ec; auto ft = std::filesystem::last_write_time(full, ec); if (ec) continue;
        int64_t t = (int64_t)ft.time_since_epoch().count();
        auto it = seen.find(e->id); if (it == seen.end()) { seen[e->id] = {cs->path, t}; continue; }
        if (it->second.first != cs->path || it->second.second != t) { it->second = {cs->path, t}; script->call(*e, "stop", {}); script->stop(*e); script->start(*e); LOGI("[script] reloaded %s on '%s' (realtime)", cs->path.c_str(), e->name.c_str()); } } } }
    for (auto& e : ents) { auto* na = e->get<CNavAgent>(); if (!na || e->dead || !e->visible) continue; if (na->agentId < 0) { na->agentId = navAgentAdd(e->world.col(3), na->radius, na->height, na->maxSpeed); if (na->agentId >= 0) { navAgentParams(na->agentId, na->radius, na->height, na->maxSpeed, na->maxAccel, na->separation); vec3 tp = na->useTargetEntity ? (find(na->targetName) ? find(na->targetName)->world.col(3) : na->tgt) : na->tgt; navAgentTarget(na->agentId, tp); } }
            else { vec3 tp = na->useTargetEntity ? (find(na->targetName) ? find(na->targetName)->world.col(3) : na->tgt) : na->tgt; navAgentTarget(na->agentId, tp); vec3 ap = navAgentPos(na->agentId); e->pos = {ap.x, ap.y, ap.z}; } }
        script->update(dt, rawDt); navUpdate(dt); audioUpdate(dt); platformUpdate(dt); saveUpdate(dt); analyticsUpdate(dt); for (auto& e : ents) if (auto v = e->get<CVideo>(); v && e->visible && !e->dead) { videoEnsure(*v); if (v->vp) { v->vp->setLoop(v->loop); v->vp->update(dt); } } spriteAnimUpdate(*this, dt); { View cv; if (camera(cv, 1.6f)) { vec3 cf{-cv.view.col(2).x, -cv.view.col(2).y, -cv.view.col(2).z}; audioSetListener(cv.cam, cf, vec3(0, 1, 0)); } } double t1 = now(); jointUpdate(*this); ragdollUpdate(*this, dt); phys->step(*this, dt); if (phys2d) phys2d->step(*this, dt); ragdollSync(*this); jointSync(*this); if (script) script->fixedTick(); updateTransforms(); double t2 = now(); for (auto& e : ents) if (e->get<CAnimator>() && !e->dead && e->visible) animate(*e, dt); updateTransforms(); double t3 = now(); for (auto& e : ents) if (!e->dead && e->visible && !e->pcomps.empty()) pluginCompUpdate(*e, dt); script->late(dt); purge(); netUpdate(dt); applyTimelines(dt); updateTransforms(); indicatorUpdate(); double t4 = now(); applySky(dt); stats.script = float((t1 - t0 + t4 - t3) * 1000); stats.phys = float((t2 - t1) * 1000); stats.anim = float((t3 - t2) * 1000);
    for (auto& e : ents) e->flash = std::max(0.f, e->flash - dt * 6);
    fxUpdate(dt);
    for (size_t i = 0; i < shards.size();) { shards[i].life -= dt; if (shards[i].life <= 0) { phys->remove(shards[i].body); shards[i] = shards.back(); shards.pop_back(); } else i++; } stats.shards = (int)shards.size(); stats.particles = (int)parts.size(); if (!pendingLevel.empty()) { std::string l = pendingLevel; pendingLevel.clear(); stop(); if (load(l)) play(); } int pls = saveTakePendingLoad(); if (pls >= 0) { stop(); if (saveLoadSlotNow(pls)) play(); }
}
void World::indicatorUpdate() {
    bool any = false; for (auto& e : ents) if (!e->dead && e->get<CIndicator>()) { any = true; break; }
    if (!any || !renderer.outW || !renderer.outH) return;
    View v; float W = float(renderer.outW), H = float(renderer.outH);
    if (!camera(v, W / H)) return;
    float k720 = 720.f / H;
    for (auto& ep : ents) { Entity& e = *ep; auto* ind = e.get<CIndicator>(); if (!ind || !ind->enabled || e.dead) continue;
        Entity* te = ind->target.empty() ? &e : find(ind->target); if (!te || te->dead) continue;
        vec3 P = te->world.pos() + vec3(0, ind->heightOff, 0);
        vec4 c = v.proj * v.view * vec4(P, 1);
        vec3 vv = (v.view * vec4(P, 1)).xyz();
        bool behind = vv.z > -0.05f;
        float nx, ny;
        if (behind) { nx = vv.x; ny = -vv.y; float l = std::sqrt(nx * nx + ny * ny); if (l < 1e-4f) { nx = 0; ny = -4; } else { nx = nx / l * 4; ny = ny / l * 4; } }
        else { if (std::fabs(c.w) < 1e-4f) continue; nx = c.x / c.w; ny = c.y / c.w; }
        float sx = (nx * .5f + .5f) * W, sy = (.5f - ny * .5f) * H;
        float m = ind->margin / k720;
        float cx = std::clamp(sx, m, W - m), cy = std::clamp(sy, m, H - m);
        bool onScreen = !behind && sx >= m && sx <= W - m && sy >= m && sy <= H - m;
        if (onScreen && !ind->showOnScreen) continue;
        float dx = cx - W * .5f, dy = cy - H * .5f, dl = std::sqrt(dx * dx + dy * dy);
        if (dl < 1e-3f) { dx = 0; dy = -1; } else { dx /= dl; dy /= dl; }
        float sz = ind->size / k720;
        float bx = cx - dx * sz * 1.5f, by = cy - dy * sz * 1.5f;
        uint32_t colr = rgba(ind->color.x, ind->color.y, ind->color.z, ind->alpha);
        HudCmd t{}; t.kind = 3; t.col = colr;
        t.x = cx * k720; t.y = cy * k720;
        t.x2 = (bx - dy * sz * .75f) * k720; t.y2 = (by + dx * sz * .75f) * k720;
        t.x3 = (bx + dy * sz * .75f) * k720; t.y3 = (by - dx * sz * .75f) * k720;
        hud.push_back(t);
        std::string lab = ind->label.empty() ? te->name : ind->label;
        if (ind->showDist) { char db[32]; snprintf(db, sizeof db, " %.0fm", length(P - v.cam)); lab += db; }
        if (!lab.empty()) { HudCmd tc{}; tc.kind = 0; tc.align = .5f; tc.frac = .5f; tc.size = ind->textSize; tc.col = colr; tc.text = lab; float off = sz * 1.5f + 14.f / k720; tc.x = (cx - dx * off) * k720 - (W / H) * 360.f; tc.y = (cy - dy * off) * k720 - 360.f; hud.push_back(tc); }
    }
}
void World::applySky(float dt) { for (auto& e : ents) if (auto s = e->get<CSky>()) { if (playing && s->dayLength > 0) { s->time += dt * 24 / s->dayLength; if (s->time >= 24) s->time -= 24; } auto& v = renderer.env; float el = (s->time - 6) / 12 * PI, y = s->yaw * DEG; vec3 d{std::cos(el) * std::cos(y), std::sin(el), std::cos(el) * std::sin(y)}; d = normalize(d + vec3(-std::sin(y), 0, std::cos(y)) * .45f); v.sunDir = d; day = clamp01((d.y + .15f) / .4f); float low = clamp01(1 - d.y * 2.2f); vec3 warm{1, .56f, .28f}, white{1, .95f, .87f}; float vis = clamp01((d.y + .04f) / .12f); if (d.y > -.04f) { v.sunColor = lerp(white, warm, low); v.sunIntensity = s->sun * vis * lerp(1.f, .8f, low); } else { v.sunColor = {.45f, .62f, 1}; v.sunIntensity = .22f * s->sun * clamp01((-d.y - .04f) / .1f); } v.ambient = s->ambient; v.fog = s->fog; v.cloud = s->cloud; v.ao = s->ao; v.ssr = renderer.quality.mobile ? s->reflections * .5f : s->reflections; v.outline = s->outline; v.outlineColor = s->outlineColor; v.bloom = s->bloom; v.saturation = s->saturation; v.contrast = s->contrast; v.exposure = s->exposure; v.autoExposure = s->autoExposure; v.grain = s->grain; v.ca = s->ca; v.time = playing ? time : 0;
        { static const float WT[5][4] = {{0, 1, 1, 1}, {.85f, .55f, 1.7f, 1.35f}, {1, .3f, 2.8f, 1.9f}, {1, .16f, 4.2f, 3.2f}, {.7f, .5f, 2.3f, 1.2f}}; const float* w = WT[std::clamp(weather, 0, 4)]; float kk = 1.f - float(std::exp(-dt * 1.2)); cloudNow += (w[0] - cloudNow) * kk; float wetT = weather == 2 || weather == 3 ? 1.f : weather == 4 ? .45f : weather == 1 ? .25f : 0.f; wet += (wetT - wet) * (1.f - float(std::exp(-dt * (wetT > wet ? .5f : .08f)))); windFactor += (w[3] - windFactor) * kk; float cov = std::clamp(s->cloud + cloudNow, 0.f, 1.f); v.cloud = cov; v.wet = wet; v.rain = weather == 3 ? 1.f : weather == 2 ? .6f : weather == 4 ? .45f : 0.f; v.sunIntensity *= lerp(1.f, w[1], cov); v.fog = s->fog * lerp(1.f, w[2], cov); v.ambient *= lerp(1.f, .72f, cov); } /* weather states: clear/cloud/rain/storm/snow drive cloud cover, sun dimming, fog, wind, wetness */
        { View cv; if (camera(cv, 1.6f)) { for (auto& fe : ents) if (auto vol = fe->get<CVolume>()) { vec3 lp = xfPoint(inverse(fe->world), cv.cam); if (std::fabs(lp.x) < .5f && std::fabs(lp.y) < .5f && std::fabs(lp.z) < .5f) v.fog = std::max(v.fog, vol->density); }
        std::vector<std::pair<Entity*, CPostVol*>> vols; for (auto& fe : ents) if (auto pv = fe->get<CPostVol>(); pv && fe->visible && !fe->dead) vols.push_back({fe.get(), pv});
        std::sort(vols.begin(), vols.end(), [](const auto& a, const auto& b) { return a.second->priority < b.second->priority; });
        for (auto& [fe, pv] : vols) { vec3 lp = xfPoint(inverse(fe->world), cv.cam); float d; if (pv->sphere) { float l = length(lp); if (l >= .5f) continue; d = .5f - l; } else { if (std::fabs(lp.x) >= .5f || std::fabs(lp.y) >= .5f || std::fabs(lp.z) >= .5f) continue; d = std::min({.5f - std::fabs(lp.x), .5f - std::fabs(lp.y), .5f - std::fabs(lp.z)}); }
            float f = clamp01(d / .18f); f = f * f * (3 - 2 * f); float wgt = pv->weight * f; if (wgt <= 0) continue;
            v.bloom = lerp(v.bloom, pv->bloom, wgt); v.saturation = lerp(v.saturation, pv->saturation, wgt); v.contrast = lerp(v.contrast, pv->contrast, wgt); v.exposure = lerp(v.exposure, pv->exposure, wgt); v.grain = lerp(v.grain, pv->grain, wgt); v.ca = lerp(v.ca, pv->ca, wgt); v.fog = lerp(v.fog, pv->fog, wgt); } } } float wy = s->windYaw * DEG; wind = vec3(std::sin(wy), 0, std::cos(wy)) * s->wind * windFactor; gusts = s->gusts * windFactor; return; } }
bool World::camera(View& v, float aspect) { for (auto& e : ents) if (auto c = e->get<CCamera>(); c && e->visible) { vec3 p = e->world.pos(), f = normalize(e->world.col(2)); if (c->pixelPerfect) { float g = 1.f / std::max(1.f, c->pixelsPerUnit); p = {std::round(p.x / g) * g, std::round(p.y / g) * g, p.z}; } /* Batch FI pixel-perfect snap */ v.cam = p; v.view = lookAt(p, p + f, normalize(e->world.col(1))); v.proj = perspective(c->fov * DEG, aspect, c->nearZ, c->farZ); return true; } return false; }
static float rnd(); /* defined below (particle burst helper) */

// ---------------------------------------------------------------- Batch AJ: VAT crowds
void CVatCrowd::visit(Visitor& v) { v.f("Model", model, "bmdl"); v.f("Clip", clip); v.f("Count", count); v.f("Radius", radius, 0, 200); v.f("Speed", speed, 0, 4); v.f("Scale jitter", scaleJitter, 0, .5f); v.f("Bake FPS", fps); v.f("Seed", seed); v.f("Tint", tint); v.f("Cast shadows", shadows); }
struct VatData { Image pos, nt; Buffer info; VkDescriptorSet set = 0; int frames = 0, verts = 0; bool ok = false; };
static std::map<std::string, VatData> vatCache;   /* process-lifetime, shared by identical crowds */
static void vatOctEnc(vec3 n, uint8_t& u, uint8_t& v) {
    float s = fabs(n.x) + fabs(n.y) + fabs(n.z); if (s < 1e-9f) { u = v = 128; return; } n = n / s;
    if (n.z < 0) { float x = n.x, y = n.y; n.x = (1 - fabs(y)) * (x >= 0 ? 1.f : -1.f); n.y = (1 - fabs(x)) * (y >= 0 ? 1.f : -1.f); }
    u = (uint8_t)std::lround(clamp01(n.x * .5f + .5f) * 255); v = (uint8_t)std::lround(clamp01(n.y * .5f + .5f) * 255); }
static VatData* vatEnsure(CVatCrowd& c) {
    std::string key = c.model + "|" + c.clip + "|" + std::to_string(c.fps);
    auto itc = vatCache.find(key); if (itc != vatCache.end()) return itc->second.ok ? &itc->second : nullptr;
    VatData& D = vatCache[key];
    Model* md = renderer.model(c.model); if (!md) { LOGW("vat: model not found %s", c.model.c_str()); return nullptr; }
    int ci = c.clip.empty() ? 0 : md->clip(c.clip); if (ci < 0 || md->clips.empty()) { LOGW("vat: clip '%s' not found in %s", c.clip.c_str(), c.model.c_str()); return nullptr; }
    auto& cl = md->clips[ci]; int nj = (int)md->joints.size();
    int frames = std::clamp((int)std::lround(cl.duration * std::max(c.fps, 1)) + 1, 2, 480);
    std::vector<uint8_t> f; if (!readFile(c.model, f) || f.size() < sizeof(BmdlHeader)) { LOGW("vat: cannot read %s", c.model.c_str()); return nullptr; }
    BmdlHeader h; memcpy(&h, f.data(), sizeof h);
    const Vertex* vv = (const Vertex*)(f.data() + sizeof h); int verts = (int)h.nVerts;
    if (verts <= 0 || (size_t)verts * sizeof(Vertex) > f.size() - sizeof h) { LOGW("vat: truncated model %s", c.model.c_str()); return nullptr; }
    const int TW = 4096; int texH = (int)(((size_t)verts * frames + TW - 1) / TW);
    std::string base = c.model.size() > 5 && c.model.substr(c.model.size() - 5) == ".bmdl" ? c.model.substr(0, c.model.size() - 5) : c.model;
    std::string cacheRel = base + ".vat" + std::to_string(ci) + "_" + std::to_string(c.fps) + ".bin";
    std::string absPath = vfs().projectDir + "/" + cacheRel;
    std::vector<float> posD; std::vector<uint8_t> ntD; bool loaded = false;
    { FILE* cf = fopen(absPath.c_str(), "rb"); if (cf) { uint32_t hdr[6]; if (fread(hdr, 4, 6, cf) == 6 && hdr[0] == 0x54415642u && (int)hdr[2] == verts && (int)hdr[3] == frames && (int)hdr[4] == TW) { posD.resize((size_t)verts * frames * 4); ntD.resize((size_t)verts * frames * 4); loaded = fread(posD.data(), 4, posD.size(), cf) == posD.size() && fread(ntD.data(), 1, ntD.size(), cf) == ntD.size(); if (!loaded) { posD.clear(); ntD.clear(); } } fclose(cf); } }
    if (!loaded) {
        posD.assign((size_t)verts * frames * 4, 0); ntD.assign((size_t)verts * frames * 4, 0);
        int hips = md->joint("Hips"); if (hips < 0) for (int j = 0; j < nj; j++) if (md->joints[j].parent < 0) { hips = j; break; }
        std::vector<quat> G(nj), LQ(nj); std::vector<vec3> P(nj), LT(nj); std::vector<mat4> pal(nj);
        for (int fr = 0; fr < frames; fr++) {
            float fp = cl.frames > 1 && cl.duration > 0 ? (float)fr / (frames - 1) * (cl.frames - 1) : 0;
            uint32_t f0 = std::min<uint32_t>((uint32_t)fp, cl.frames - 1), f1 = std::min(f0 + 1, cl.frames - 1); float u = fp - (float)f0;
            vec3 root = cl.root.empty() ? vec3{} : lerp(cl.root[f0], cl.root[f1], u);
            for (int j = 0; j < nj; j++) { LQ[j] = nlerp(cl.q[(size_t)f0 * nj + j], cl.q[(size_t)f1 * nj + j], u); LT[j] = {md->joints[j].t[0], md->joints[j].t[1], md->joints[j].t[2]}; }
            if (hips >= 0) LT[hips] += root;
            for (int j = 0; j < nj; j++) { int p = md->joints[j].parent; if (p < 0) { G[j] = LQ[j]; P[j] = LT[j]; } else { G[j] = normalize(G[p] * LQ[j]); P[j] = P[p] + rotate(G[p], LT[j]); } }
            for (int j = 0; j < nj; j++) { mat4 ib; memcpy(ib.m, md->joints[j].ibm, 64); pal[j] = trs(P[j], G[j], vec3(1)) * ib; }
            for (int vi = 0; vi < verts; vi++) {
                const Vertex& v = vv[vi];
                vec3 p{v.p[0], v.p[1], v.p[2]}, n{v.n[0] / 127.f, v.n[1] / 127.f, v.n[2] / 127.f}, t{v.t[0] / 127.f, v.t[1] / 127.f, v.t[2] / 127.f};
                vec3 sp{}, sn{}, st{};
                for (int k = 0; k < 4; k++) { float w = v.w[k] / 255.f; if (w <= 0) continue; int j = v.j[k]; if (j < 0 || j >= nj) continue; sp += xfPoint(pal[j], p) * w; sn += xfDir(pal[j], n) * w; st += xfDir(pal[j], t) * w; }
                size_t o = ((size_t)fr * verts + vi) * 4;
                posD[o] = sp.x; posD[o + 1] = sp.y; posD[o + 2] = sp.z; posD[o + 3] = 1;
                vatOctEnc(sn, ntD[o], ntD[o + 1]); vatOctEnc(st, ntD[o + 2], ntD[o + 3]);
            }
        }
        FILE* cf = fopen(absPath.c_str(), "wb"); if (cf) { uint32_t hdr[6] = {0x54415642u, 1u, (uint32_t)verts, (uint32_t)frames, (uint32_t)TW, (uint32_t)texH}; fwrite(hdr, 4, 6, cf); fwrite(posD.data(), 4, posD.size(), cf); fwrite(ntD.data(), 1, ntD.size(), cf); fclose(cf); }
    }
    auto U = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    D.pos = gpu.image(TW, texH, VK_FORMAT_R32G32B32A32_SFLOAT, U, 1); gpu.uploadImage(D.pos, posD.data(), posD.size() * 4, {0});
    D.nt = gpu.image(TW, texH, VK_FORMAT_R8G8B8A8_UNORM, U, 1); gpu.uploadImage(D.nt, ntD.data(), ntD.size(), {0});
    float info[8] = {(float)TW, (float)texH, (float)verts, (float)frames, (float)c.fps, 0, 0, 0};
    D.info = gpu.buffer(32, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true); if (D.info.map) memcpy(D.info.map, info, 32);
    D.set = renderer.vatSetNew(D.pos.view, D.nt.view, D.info);
    D.frames = frames; D.verts = verts; D.ok = true;
    LOGI("vat: %s clip %s baked %d frames x %d verts (%.1f MB)%s", c.model.c_str(), cl.name.c_str(), frames, verts, (posD.size() * 4 + ntD.size()) / 1e6, loaded ? " [disk cache]" : "");
    return &D;
}
bool vatBakeFile(const std::string& model, const std::string& clip, int fps, std::string& outPath) { // Batch FI
    CVatCrowd c; c.model = model; c.clip = clip; c.fps = std::max(1, fps);
    auto* md = renderer.model(model); if (!md) return false;
    int ci = clip.empty() ? 0 : md->clip(clip); if (ci < 0 || md->clips.empty()) return false;
    std::string base = model.size() > 5 && model.compare(model.size() - 5, 5, ".bmdl") == 0 ? model.substr(0, model.size() - 5) : model;
    outPath = base + ".vat" + std::to_string(ci) + "_" + std::to_string(c.fps) + ".bin";
    if (!vatEnsure(c)) return false;
    std::vector<uint8_t> probe; return readFile(outPath, probe) && probe.size() > 24;
}
void World::submit(bool editor) {
    struct L2 { vec3 p, c; float r, i; }; std::vector<L2> l2s; for (auto& e2 : ents) if (auto l = e2->get<CLight2D>(); l && e2->visible && !e2->dead) l2s.push_back({e2->world.pos(), l->color, l->radius, l->intensity}); // Batch FI 2D lights
    auto light2At = [&](vec3 p) { vec3 f{1, 1, 1}; for (auto& l : l2s) { float dist = std::sqrt((p.x - l.p.x) * (p.x - l.p.x) + (p.y - l.p.y) * (p.y - l.p.y)); if (dist < l.r) { float a = 1.f - dist / l.r; a *= a; f += l.c * (a * l.i); } } return f; };
        { View tv2; bool haveCam2 = camera(tv2, 1.78f); vec3 camP2 = haveCam2 ? tv2.cam : vec3(0, 0, 0); // Batch FI: trails
          for (auto& e : ents) { auto* tr = e->get<CTrail>(); if (!tr || e->dead) continue;
            vec3 P = e->world.pos();
            if (auto* an = e->get<CAnimator>(); tr->emit && !tr->socket.empty() && an && e->get<CModel>()) { if (auto* mm2 = renderer.model(e->get<CModel>()->path); mm2) { int j = mm2->joint(tr->socket); if (j >= 0 && j < (int)an->global.size()) P = xfPoint(e->world, an->global[j].pos()); } }
            if (tr->emit) { tr->accum += frameDt; float iv = 1.f / std::max(1.f, tr->rate); if (tr->accum >= iv || tr->pts.empty()) { tr->accum = 0; if (tr->pts.empty()) tr->pts.push_back({time, P}); else { float seg = length(P - tr->pts.back().second); if (seg > 1e-4f) { int steps = std::clamp(int(seg / std::max(.02f, tr->width * 1.5f)), 1, 16); vec3 from = tr->pts.back().second; float t0 = tr->pts.back().first; for (int si = 1; si <= steps; si++) tr->pts.push_back({t0 + (time - t0) * si / steps, lerp(from, P, float(si) / steps)}); } } } }
            while (!tr->pts.empty() && (time - tr->pts.front().first > tr->life || tr->pts.size() > 4096)) tr->pts.pop_front();
            for (size_t pi = 1; pi < tr->pts.size(); pi++) { auto [ta, pa] = tr->pts[pi - 1]; auto [tb, pb] = tr->pts[pi]; float fa = std::clamp(1.f - (time - ta) / std::max(.01f, tr->life), 0.f, 1.f), fb = std::clamp(1.f - (time - tb) / std::max(.01f, tr->life), 0.f, 1.f); vec3 dir = pb - pa; vec3 sd = cross(dir, camP2 - pa); sd = length(sd) > 1e-9f ? normalize(sd) : vec3(1, 0, 0); float wa = tr->width * fa, wb = tr->width * fb; renderer.quad(pa - sd * wa, pa + sd * wa, pb + sd * wb, pb - sd * wb, rgba(tr->color.x, tr->color.y, tr->color.z, tr->opacity * fa)); } } }
    std::function<void(Entity&)> rec = [&](Entity& e) { if (!e.visible || e.dead || e.isTemplate) return; renderer.curEntId = e.id; float ms = std::max({length(e.world.col(0)), length(e.world.col(1)), length(e.world.col(2))});
        bool cl = e.get<CCloth>() != nullptr; if (cl) clothSubmit(e, true); if (auto pc = e.get<CPCG>(); pc && pc->enabled && !cl) { pcgEnsure(e); InstanceData i; i.model = e.world; i.tint = {1, 1, 1, 1}; i.misc = {-1, 0, e.flash, 0}; for (int b = 0; b < PCG_BUCKETS; b++) if (pc->gen[b]) { auto* g = &pc->gen[b]->mesh; renderer.draw(g, 0, &pc->mat[b], i, b != PCG_GLASS, xfPoint(e.world, g->center), g->radius * ms); } } if (auto m = e.get<CMesh>(); m && !cl && !e.get<CPCG>()) { terrainEnsure(e); voxelEnsure(e); std::string sig = m->texture + "|" + std::to_string(m->shading) + "|" + std::to_string(int(m->roughness * 200)) + "|" + std::to_string(int(m->metallic * 200)) + "|" + std::to_string(int(m->tiling * 100)) + "|" + std::to_string(int(m->normalStrength * 50)) + "|" + std::to_string(int(m->opacity * 200)) + "|" + std::to_string(int(m->emissive.x * m->glow * 100)) + "|" + std::to_string(int(m->emissive.y * m->glow * 100)) + "|" + std::to_string(int(m->emissive.z * m->glow * 100)) + "|" + m->graph + "|" + std::to_string(m->globalSlot) + "|" + std::to_string(int(m->globalAmt * 100)) + "|" + std::to_string(int(m->dissolve * 200)) + "|" + (m->stochastic ? (m->stochasticHex ? "hx" : "1") : "0"); static std::unordered_map<std::string, MaterialGpu> shared;
            if (sig != m->sig) { m->sig = sig; auto it = shared.find(sig); if (it == shared.end()) { if (shared.size() > 600) shared.clear(); MaterialPush p; bool tx = !m->texture.empty(); p.mr = {m->roughness, m->metallic, m->shape == 1 || m->shape == 3 || m->shape == 2 || m->shape == 6 ? 0 : tx ? m->tiling : 0, 0}; p.emissive = vec4(m->emissive * m->glow, m->normalStrength); p.base = {1, 1, 1, m->opacity}; p.fx = {m->dissolve, m->dissolve > .001f ? 1.f : 0, m->globalSlot >= 0 ? float(m->globalSlot + 1) : 0.f, m->globalAmt}; p.shading = m->shading; if (!m->graph.empty()) { p.flags |= MF_GRAPH | MF_BLEND; p.base.w = 1.0f; p.mr.w = m->graphFresnel; } if (m->shading == SH_GLASS || m->opacity < .999f) p.flags |= MF_BLEND; if (m->shape == 4 || m->shape == 5) p.flags |= MF_DOUBLE; if (m->stochastic) p.flags |= m->stochasticHex ? MF_HEXSTOCH : MF_STOCHASTIC; it = shared.emplace(sig, renderer.material(tx ? "tex/" + m->texture + "_col.btex" : "", tx ? "tex/" + m->texture + "_nrm.btex" : "", tx ? "tex/" + m->texture + "_orm.btex" : "", p)).first; if (!m->graph.empty()) gpu.bindImage(it->second.set, 5, renderer.textureView("tex/" + m->graph + ".btex"), gpu.sampRepeat); } m->gpu = it->second; }
            auto* g = m->gen ? &m->gen->mesh : renderer.shape(m->shape); InstanceData i; i.model = e.world; i.tint = vec4(m->color * m->color, 1); i.misc = {-1, 0, e.flash, 0}; renderer.draw(g, 0, &m->gpu, i, m->shadows, xfPoint(e.world, g->center), g->radius * ms); if (m->shading == SH_MIRROR) renderer.mirror(e.world); }
        if (auto oc = e.get<COcean>()) { Renderer::OceanParams op2; op2.model = e.world; op2.deep = oc->deepColor; op2.shallow = oc->shallowColor; op2.amp = oc->amplitude; op2.len = oc->wavelength; op2.speed = oc->speed; op2.steep = oc->steepness; op2.fresnel = oc->fresnel; op2.foam = oc->foam; op2.opacity = oc->opacity; op2.reflect = oc->reflectivity; renderer.ocean(op2); }
        if (auto d = e.get<CDecal>(); d && !cl) { std::string sig = d->texture + "|" + std::to_string(int(d->opacity * 200)) + "|" + std::to_string(int(d->color.x * 255)) + "," + std::to_string(int(d->color.y * 255)) + "," + std::to_string(int(d->color.z * 255));
            if (sig != d->sig) { d->sig = sig; MaterialPush p; bool tx = !d->texture.empty(); p.base = {1, 1, 1, d->opacity}; p.mr = {1, 0, 0, 0}; p.flags = MF_BLEND | MF_DOUBLE; d->gpu = renderer.material(tx ? "tex/" + d->texture + "_col.btex" : "", "", "", p); }
            InstanceData i; vec3 off = e.world.col(1) * d->offset; i.model = e.world; i.model.m[12] += off.x; i.model.m[13] += off.y; i.model.m[14] += off.z; i.tint = vec4(d->color * d->color, 1); i.misc = {-1, 0, e.flash, 0}; auto* g = renderer.shape(4); renderer.draw(g, 0, &d->gpu, i, d->shadows, xfPoint(e.world, g->center), g->radius * ms); }
        if (auto v = e.get<CVideo>(); v && !cl) { videoEnsure(*v); if (v->vp && v->vp->view()) { if (!v->gpu.set) { MaterialPush p; p.base = {1, 1, 1, 1}; p.mr = {1, 0, 0, 0}; p.shading = SH_UNLIT; v->gpu = renderer.material("video:" + std::to_string(e.id), "", "", p); } if (v->boundView != (uint64_t)v->vp->view()) { gpu.bindImage(v->gpu.set, 0, v->vp->view(), gpu.sampLinear); v->boundView = (uint64_t)v->vp->view(); } InstanceData i; i.model = e.world; i.tint = {1, 1, 1, 1}; i.misc = {-1, 0, e.flash, 0}; auto* g = renderer.shape(0); renderer.draw(g, 0, &v->gpu, i, false, xfPoint(e.world, g->center), g->radius * ms); } }
        if (auto s = e.get<CSprite>(); s && !cl && !s->path.empty()) { SpriteQuad q; q.model = e.world; q.size = {s->width, s->height}; q.pivot = {s->pivotX, s->pivotY}; q.rect = {s->rectX + (s->flipX ? s->rectW : 0.f), s->rectY + (s->flipY ? s->rectH : 0.f), s->flipX ? -s->rectW : s->rectW, s->flipY ? -s->rectH : s->rectH}; q.color = {s->color.x, s->color.y, s->color.z, s->opacity}; { vec3 lf = light2At(e.world.pos()); q.color.x *= lf.x; q.color.y *= lf.y; q.color.z *= lf.z; } q.tex = s->path; q.normalTex = s->normal; q.nearest = s->filter == 1; q.layer = s->layer; q.order = s->order; renderer.pushSprite(q); }
        if (auto t = e.get<CTilemap>(); t && !cl && (!t->tileset.empty() || !t->mapFile.empty())) { tilemapEnsure(*t); if (auto* ts = tileSet(t->tileset); ts && !ts->tex.empty() && ts->w && ts->h && ts->cols > 0 && ts->count > 0) for (int cy = 0; cy < t->gridH; cy++) for (int cx = 0; cx < t->gridW; cx++) { size_t ti = (size_t)cy * (size_t)t->gridW + (size_t)cx; if (ti >= t->tiles.size()) continue; uint32_t u = (uint32_t)t->tiles[ti]; uint32_t gid = u & 0x1FFFFFFFu; if (!gid) continue; int local = (int)gid - ts->firstgid; if (local < 0 || local >= ts->count) continue; vec2 ctr = tileLocalCenter(*t, cx, cy); vec3 wp = xfPoint(e.world, {ctr.x, ctr.y, 0}); SpriteQuad q; q.model = e.world; q.model.m[12] = wp.x; q.model.m[13] = wp.y; q.model.m[14] = wp.z; int tcol = local % ts->cols, trow = local / ts->cols; float px = ts->margin + tcol * (ts->tileW + ts->spacing), py = ts->margin + trow * (ts->tileH + ts->spacing); float rw = ts->tileW / (float)ts->w, rh = ts->tileH / (float)ts->h; bool fhT = (u >> 31) != 0, fvT = ((u >> 30) & 1u) != 0; q.rect = {px / ts->w + (fhT ? rw : 0.f), py / ts->h + (fvT ? rh : 0.f), fhT ? -rw : rw, fvT ? -rh : rh}; q.transpose = ((u >> 29) & 1u) != 0; q.size = {t->cellW, t->cellH}; q.pivot = {.5f, .5f}; q.color = {t->tint.x, t->tint.y, t->tint.z, t->opacity}; { vec3 lf = light2At(wp); q.color.x *= lf.x; q.color.y *= lf.y; q.color.z *= lf.z; } q.tex = ts->tex; q.nearest = t->filter == 1; q.layer = t->layer; q.order = t->order; renderer.pushSprite(q); } }
        if (auto m = e.get<CModel>(); m && !cl) if (auto g = renderer.model(m->path)) { InstanceData i; i.model = e.world; i.tint = vec4(m->tint, 1); i.misc = {-1, 0, e.flash, 0}; if (auto a = e.get<CAnimator>(); a && a->palette.size() == g->joints.size() && !a->palette.empty()) { i.misc.x = (float)renderer.joints(a->palette); i.misc.y = a->blink; } if (auto* mo = e.get<CMorph>(); mo) { for (int k = 0; k < 4 && k < (int)g->morphNames.size(); k++) mo->names[k] = g->morphNames[k]; bool any = false; for (int k = 0; k < 4; k++) any = any || mo->w[k] != 0.f; if (any) { int moff = renderer.morphs(*g); if (moff >= 0) { i.morph = {mo->w[0], mo->w[1], mo->w[2], mo->w[3]}; i.moff = {(float)moff, (float)g->mesh.cpuP.size(), 0, 0}; } } } vec3 c = xfPoint(e.world, g->mesh.center); for (size_t s = 0; s < g->mesh.subs.size(); s++) renderer.draw(&g->mesh, (int)s, &g->mats[g->mesh.subs[s].mat], i, m->shadows, c, g->mesh.radius * ms); }
        if (auto vc = e.get<CVatCrowd>(); vc && !cl) { if (auto* vd = vatEnsure(*vc)) if (auto g = renderer.model(vc->model)) {
            auto hsh = [](uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; };
            auto hh = [&](int i, uint32_t s) { return hsh((uint32_t)i * 2654435761u ^ (uint32_t)vc->seed * 40503u ^ s * 974634u) * (1.f / 4294967296.f); };
            vec3 c = xfPoint(e.world, g->mesh.center); int cnt = std::clamp(vc->count, 0, 8192);
            for (int i = 0; i < cnt; i++) {
                float r = vc->radius * sqrtf(hh(i, 1)), a = hh(i, 2) * 6.2831853f, yaw = hh(i, 3) * 6.2831853f;
                float sc = ms * (1.f - vc->scaleJitter + 2 * vc->scaleJitter * hh(i, 4));
                InstanceData id; id.model = e.world * trs({cosf(a) * r, 0, sinf(a) * r}, axisAngle({0, 1, 0}, yaw), {sc, sc, sc});
                float tj = .88f + .24f * hh(i, 5);
                id.tint = {vc->tint.x * tj, vc->tint.y * tj, vc->tint.z * tj, 1};
                id.misc = {hh(i, 6), vc->speed * (.85f + .3f * hh(i, 7)), 0, 0};
                for (size_t s = 0; s < g->mesh.subs.size(); s++) renderer.drawVat(&g->mesh, (int)s, &g->mats[g->mesh.subs[s].mat], vd->set, id, vc->shadows, c, g->mesh.radius * ms + vc->radius + 1);
            }
        } }
        if (auto h = e.get<CHair>(); h && !h->rt.empty()) { int SG = std::clamp(h->segments, 2, 8); for (auto& st : h->rt) for (int k = 0; k < SG - 1; k++) renderer.streak(st.p[k], st.p[k + 1], .013f, h->color, 1); }
        if (auto l = e.get<CLight>()) { float k = l->nightOnly ? 1 - clamp01(day * 1.6f - .3f) : 1;
        if (l->fxType) { float t = time * std::max(.05f, l->fxRate); float f = 1.f; switch (l->fxType) {
            case 1: f = .82f + .18f * (std::sin(t * 12.3f) * .5f + std::sin(t * 27.7f + 1.7f) * .35f + std::sin(t * 41.3f + .6f) * .15f); break; /* candle */
            case 2: f = .78f + .3f * (std::sin(t * 9.1f + std::sin(t * 23.7f) * 1.3f) * .5f + .5f); break; /* fire */
            case 3: f = std::fmod(t, 1.f) < .12f ? 1.6f : .08f; break; /* strobe */
            case 4: f = .55f + .45f * std::sin(t * 6.28318f); break; /* pulse */
            case 5: { static std::unordered_map<int, float> lk; float lv = lk[e.id]; if (std::fmod(t * 7.13f + e.id * 3.7f, 1.f) < .02f) lv = 1.4f + std::fmod(t * 13.7f, 1.f); else lv = std::max(.06f, lv - frameDt * 9.f); lk[e.id] = lv; f = lv; } break; /* lightning */
            default: break; }
        k *= std::clamp(1.f + (f - 1.f) * l->fxAmp, 0.f, 3.f); } if (k > .01f && !(l->baked && giStats.ready)) { vec3 lc = l->color * l->color * (l->intensity * k); if (l->type == 1) { float co = std::cos(l->angle * .5f * DEG), ci = std::cos(l->angle * .5f * (1.f - l->penumbra) * DEG); renderer.lightSpot(e.world.pos(), normalize(e.world.col(2)), l->radius, lc, co, ci); } else if (l->type == 2) { float co = std::cos(l->angle * .85f * DEG), ci = std::cos(l->angle * .25f * DEG); renderer.lightSpot(e.world.pos(), normalize(e.world.col(2)), l->radius, lc / std::max(.05f, l->width * l->height), co, ci); /* area: soft oriented cone, intensity spread over the panel */ } else renderer.light(e.world.pos(), l->radius, lc); } }
        for (int k : e.kids) if (auto c = get(k)) rec(*c); };
    for (auto& e : ents) if (!get(e->parent)) rec(*e);
    if (!shards.empty()) { if (!shardMatOk) { MaterialPush p; p.mr = {.06f, 0, 0, 0}; p.base = {1, 1, 1, .22f}; p.emissive.w = 1; p.shading = SH_GLASS; p.flags = MF_BLEND | MF_DOUBLE; shardMat = renderer.material("", "", "", p); shardMatOk = true; } for (auto& s : shards) { InstanceData i; i.model = phys->xf(s.body) * s.local; if (s.life < 1) for (int k = 0; k < 12; k++) i.model.m[k] *= s.life; i.tint = s.tint; renderer.draw(renderer.shape(5), 0, &shardMat, i, false, i.model.pos(), 1); } }
    { float inten = weather == 3 ? 1.f : weather == 2 ? .55f : weather == 4 ? .4f : 0.f;
          if (inten > 0 && frameDt > 0) { View rv; vec3 anchor = camera(rv, 1.6f) ? rv.cam : vec3(0, 1.6f, 0); float dt = frameDt; bool snow = weather == 4; float fall = snow ? 1.6f : 11.f; int want = int((snow ? 650 : 1500) * inten); while ((int)rain.size() > want) rain.pop_back();
              auto spawnDrop = [&](RainDrop& d, float y0) { float a = rnd() * 6.28318f, rr = 16.f * std::sqrt(rnd()); d.p = {anchor.x + std::cos(a) * rr, y0, anchor.z + std::sin(a) * rr}; d.sp = fall * (.8f + .4f * rnd()); d.len = snow ? .07f : .3f + .3f * inten; d.sway = rnd() * 6.28f; };
              while ((int)rain.size() < want) { RainDrop d; spawnDrop(d, anchor.y + 2.f + rnd() * 10.f); rain.push_back(d); }
              vec3 wv = wind * .55f; for (auto& d : rain) { d.p.y -= d.sp * dt; d.p.x += wv.x * dt; d.p.z += wv.z * dt; if (snow) d.p.x += std::sin(time * 1.7f + d.sway) * dt * .6f; if (d.p.y < .03f || length(d.p - anchor) > 27.f) spawnDrop(d, anchor.y + 11.f); vec3 tail = snow ? d.p + vec3(0, d.len, 0) : d.p + vec3(-wv.x, d.sp, -wv.z) * (d.len / std::max(d.sp, .1f)); renderer.streak(d.p, tail, snow ? .02f : .006f, snow ? vec3(1.25f) : vec3(.62f, .72f, .9f), snow ? .8f : .34f * inten); }
          } else if (!rain.empty() && inten == 0) rain.clear(); } /* rain/snow streaks around the camera, wind-slanted */
        for (auto& p : parts) { float k = p.life / p.max; renderer.sprite(p.p, p.size * (.4f + .6f * k), p.c, k); } for (auto& t : tracers) { float k = t.life / t.max; renderer.streak(t.a, t.b, t.w * k, t.c, k); } for (auto& f : flashes) renderer.light(f.p, f.r, f.c * (f.life / f.max)); (void)editor; giScene(*this); if (navDebugOn()) navDrawDebug(); dbgFlush();
}
static float rnd() { return rand() / float(RAND_MAX); }
FxParams fxResolve(const CVfx& fx, const json& fj) {
    FxParams P{fx.rate, fx.speed, fx.life, fx.size, fx.spread, fx.gravity, fx.burstEvery, fx.color, 40};
    if (!fj.is_object()) return P;
    P.rate = fj.value("rate", P.rate); P.speed = fj.value("speed", P.speed); P.life = fj.value("life", P.life);
    P.size = fj.value("size", P.size); P.spread = fj.value("spread", P.spread); P.gravity = fj.value("gravity", P.gravity);
    if (fj.contains("color") && fj["color"].is_array() && fj["color"].size() == 3) P.color = vec3(fj["color"][0].get<float>(), fj["color"][1].get<float>(), fj["color"][2].get<float>());
    if (fj.contains("modules") && fj["modules"].is_array()) for (auto& m : fj["modules"]) {
        if (!m.is_object() || !m.value("enabled", true)) continue;
        std::string t = m.value("type", "");
        if (t == "emitter") P.rate = m.value("rate", P.rate);
        else if (t == "velocity") { P.speed = m.value("speed", P.speed); P.spread = m.value("spread", P.spread); }
        else if (t == "lifetime") P.life = m.value("life", P.life);
        else if (t == "size") P.size = m.value("size", P.size);
        else if (t == "gravity") P.gravity = m.value("gravity", P.gravity);
        else if (t == "color" && m.contains("color") && m["color"].is_array() && m["color"].size() == 3) P.color = vec3(m["color"][0].get<float>(), m["color"][1].get<float>(), m["color"][2].get<float>());
        else if (t == "burst") { P.burstEvery = m.value("every", P.burstEvery); P.burstCount = m.value("count", P.burstCount); }
    }
    return P;
}
void World::fxUpdate(float dt) {
    for (auto& p : parts) { p.life -= dt; p.v.y -= p.g * dt; p.v = p.v * std::exp(-1.6f * dt); p.p += p.v * dt; if (p.p.y < .02f && p.g > 0) { p.p.y = .02f; p.v.y *= -.35f; } }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](auto& p) { return p.life <= 0; }), parts.end());
    for (auto& t : tracers) t.life -= dt; tracers.erase(std::remove_if(tracers.begin(), tracers.end(), [](auto& t) { return t.life <= 0; }), tracers.end());
    for (auto& t : flashes) t.life -= dt; flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](auto& t) { return t.life <= 0; }), flashes.end());
    for (auto& e : ents) if (auto fx = e->get<CVfx>(); fx && e->visible && !e->dead) {
        json fj = json::object();
        if (!fx->graph.empty()) {
            std::error_code ec; auto ft = std::filesystem::last_write_time(vfs().projectDir + "/" + fx->graph, ec);
            int64_t mt = ec ? 0 : (int64_t)ft.time_since_epoch().count();
            auto ci = fxCache.find(fx->graph);
            if (ci == fxCache.end() || ci->second.second != mt) { json pj = json::parse(readText(fx->graph), nullptr, false); fj = pj.is_object() ? pj : json::object(); fxCache[fx->graph] = {fj, mt}; }
            else fj = ci->second.first;
        }
        FxParams P = fxResolve(*fx, fj); 
        fx->acc += P.rate * dt; int n = int(fx->acc); fx->acc -= n;
        if (n > 0) burst(e->world.pos(), vec3(0, 1, 0), n, P.color, P.speed, P.life, P.size, P.spread, P.gravity);
        if (P.burstEvery > 0) { fx->burstT += dt; if (fx->burstT >= P.burstEvery) { fx->burstT = 0; burst(e->world.pos(), vec3(0, 1, 0), P.burstCount, P.color, P.speed * 2.2f, P.life * 1.4f, P.size * 1.6f, P.spread, P.gravity); } }
    }
    stats.particles = (int)parts.size();
}
void World::burst(vec3 p, vec3 d, int n, vec3 c, float sp, float life, float size, float spread, float g) { for (int i = 0; i < n && parts.size() < 1500; i++) { vec3 r = normalize(vec3(rnd() - .5f, rnd() - .5f, rnd() - .5f)); vec3 v = length(d) > .01f ? normalize(normalize(d) + r * spread) : r; float l = life * (.5f + rnd() * .5f); parts.push_back({p, v * (sp * (.3f + .7f * rnd())), c, l, l, size * (.5f + rnd() * .5f), g}); } }
void World::tracer(vec3 a, vec3 b, vec3 c, float l, float w) { tracers.push_back({a, b, c, l, l, w}); } void World::flashLight(vec3 p, vec3 c, float r, float l) { flashes.push_back({p, c, r, l, l}); }
RayHit World::pick(vec3 o, vec3 d) { RayHit best; best.t = 1e9f; std::function<void(Entity&)> rec = [&](Entity& e) { if (!e.visible || e.isTemplate) return; if (e.get<CMesh>() || e.get<CModel>() || e.get<CCloth>() || e.get<CLight>() || e.get<CCamera>()) { vec3 lo, hi; bounds(e, lo, hi); mat4 inv = inverse(e.world); vec3 a = xfPoint(inv, o), b = xfDir(inv, d); float t0 = 0, t1 = 1e9f; bool ok = true; for (int i = 0; i < 3 && ok; i++) { if (hi[i] - lo[i] < .01f) { lo[i] -= .01f; hi[i] += .01f; } if (std::fabs(b[i]) < 1e-8f) ok = a[i] >= lo[i] && a[i] <= hi[i]; else { float x = (lo[i] - a[i]) / b[i], y = (hi[i] - a[i]) / b[i]; if (x > y) std::swap(x, y); t0 = std::max(t0, x); t1 = std::min(t1, y); ok = t0 <= t1; } } if (ok && t0 > 0 && t0 < best.t) { best.hit = true; best.t = t0; best.ent = e.id; best.p = o + d * t0; } } for (int k : e.kids) if (auto c = get(k)) rec(*c); }; for (auto& e : ents) if (!get(e->parent)) rec(*e); return best; }
// ---------------------------------------------------------------- timelines (tween/track authoring playback)
float timelineEase(const std::string& n, float t) { t = std::clamp(t, 0.f, 1.f);
    if (n == "Step") return t < 1.f ? 0.f : 1.f;
    if (n == "Smooth") return t * t * (3 - 2 * t);
    if (n == "InQuad") return t * t; if (n == "OutQuad") return 1 - (1 - t) * (1 - t);
    if (n == "InOutQuad") return t < .5f ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) / 2;
    if (n == "OutCubic") return 1 - std::pow(1 - t, 3);
    if (n == "InOutCubic") return t < .5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2;
    if (n == "InOutSine") return -(std::cos(PI * t) - 1) / 2;
    if (n == "OutSine") return std::sin(t * PI / 2);
    if (n == "OutBack") { float c = 1.70158f; return 1 + 2.70158f * std::pow(t - 1, 3) + c * std::pow(t - 1, 2); }
    return t; }
static uint64_t tlHash(const std::string& s) { uint64_t h = 1469598103934665603ull; for (unsigned char c : s) h = (h ^ c) * 1099511628211ull; return h; }
void World::applyTimelines(float dt) {
    for (auto& ep : ents) { Entity& e = *ep; auto* tl = e.get<CTimeline>(); if (!tl || e.dead) continue;
        uint64_t h = tlHash(tl->tracksJson);
        if (h != tl->jhash) { tl->jhash = h; tl->tracks.clear(); json d = json::parse(tl->tracksJson, nullptr, false);
            if (d.is_array()) for (auto& tr : d) { if (!tr.is_object()) continue; CTimeline::Track rt; rt.target = tr.value("target", ""); rt.comp = tr.value("component", ""); rt.prop = tr.value("property", ""); rt.ease = tr.value("ease", "Linear");
                if (tr.contains("keys") && tr["keys"].is_array()) for (auto& k : tr["keys"]) if (k.is_array() && k.size() >= 2 && k[0].is_number()) { rt.keys.push_back({k[0].get<float>(), k[1]}); rt.keyEase.push_back(k.size() >= 3 && k[2].is_string() ? k[2].get<std::string>() : ""); rt.keyTan.push_back({k.size() >= 4 && k[3].is_number() ? k[3].get<float>() : 0.f, k.size() >= 5 && k[4].is_number() ? k[4].get<float>() : 0.f}); }
                { std::vector<int> o2; for (int i2 = 0; i2 < (int)rt.keys.size(); i2++) o2.push_back(i2); std::sort(o2.begin(), o2.end(), [&](int a2, int b2) { return rt.keys[a2].first < rt.keys[b2].first; }); decltype(rt.keys) sk; std::vector<std::string> se; std::vector<std::pair<float, float>> st; for (int i2 : o2) { sk.push_back(rt.keys[i2]); se.push_back(i2 < (int)rt.keyEase.size() ? rt.keyEase[i2] : ""); st.push_back(i2 < (int)rt.keyTan.size() ? rt.keyTan[i2] : std::pair<float, float>{0, 0}); } rt.keys = sk; rt.keyEase = se; rt.keyTan = st; }
                if (!rt.target.empty() && !rt.prop.empty() && !rt.keys.empty()) tl->tracks.push_back(std::move(rt)); } }
        float tt;
        if (tl->scrub >= 0) tt = tl->scrub;
        else { if (tl->autoplay && dt > 0) tl->t += dt; tt = tl->t; if (tl->loop && tl->duration > 0) tt = std::fmod(tt, tl->duration); else tt = std::min(tt, tl->duration); }
        tt = std::clamp(tt, 0.f, std::max(tl->duration, 0.f));
        for (auto& tr : tl->tracks) { Entity* te = find(tr.target); if (!te || te->dead) continue;
            const auto& ks = tr.keys; json val = ks.back().second;
            if (tt <= ks.front().first) val = ks.front().second;
            else if (tt < ks.back().first) { for (size_t i = 1; i < ks.size(); i++) if (tt <= ks[i].first) { float span = ks[i].first - ks[i - 1].first; std::string en = (i < tr.keyEase.size() && !tr.keyEase[i].empty()) ? tr.keyEase[i] : tr.ease; float ur = span > 1e-6f ? (tt - ks[i - 1].first) / span : 0; float u = timelineEase(en, ur); const json& a = ks[i - 1].second; const json& b = ks[i].second;
                float tanO = (i - 1) < tr.keyTan.size() ? tr.keyTan[i - 1].second : 0.f, tanI = i < tr.keyTan.size() ? tr.keyTan[i].first : 0.f; /* Batch FJ Custom tangents */
                auto interp = [&](float av, float bv) { if (en != "Custom") return av + (bv - av) * u; float u2 = ur * ur, u3 = u2 * ur, d = bv - av; return (2 * u3 - 3 * u2 + 1) * av + (u3 - 2 * u2 + ur) * (tanO * d) + (-2 * u3 + 3 * u2) * bv + (u3 - u2) * (tanI * d); };
                if (a.is_number() && b.is_number()) val = interp(a.get<float>(), b.get<float>());
                else if (a.is_array() && b.is_array() && a.size() >= 3 && b.size() >= 3) val = {interp(a[0].get<float>(), b[0].get<float>()), interp(a[1].get<float>(), b[1].get<float>()), interp(a[2].get<float>(), b[2].get<float>())};
                else val = u < 1 ? a : b; break; } }
            if (tr.comp.empty()) { if (!val.is_array() || val.size() < 3) continue; vec3 v{val[0].get<float>(), val[1].get<float>(), val[2].get<float>()};
                if (tr.prop == "Position") te->pos = v; else if (tr.prop == "Rotation") te->rot = v; else if (tr.prop == "Scale") te->scale = v; }
            else setProperty(*te, tr.comp, tr.prop, val);
        }
    }
}

// ---- Batch FG: SpringFX group data (fxGroups JSON <-> caches) ----------------------------
void springsParse(CSprings& sp) {
    sp.groups.clear(); sp.colliders.clear();
    if (sp.fxGroups.empty()) {
        CSprings::Group g; g.name = "Legacy"; g.roots = sp.bones; g.stiffness = sp.stiffness; g.damping = sp.damping; g.gravity = sp.gravity; g.radius = .02f; g.blend = 1; g.limit = 180;
        sp.groups.push_back(g);
        for (int i = 0; i < 4; i++) if (sp.colRad[i] > 0) { CSprings::Collider c; c.type = 0; c.bone = sp.colBone[i]; c.off = sp.colOff[i]; c.rad = sp.colRad[i]; sp.colliders.push_back(c); }
        return;
    }
    try {
        json j = json::parse(sp.fxGroups);
        auto arr3 = [](const json& a, vec3& v) { if (a.is_array()) { if (a.size() > 0) v.x = a[0].get<float>(); if (a.size() > 1) v.y = a[1].get<float>(); if (a.size() > 2) v.z = a[2].get<float>(); } };
        if (j.contains("groups")) for (auto& o : j["groups"]) {
            CSprings::Group g;
            g.name = o.value("name", std::string("Group")); g.enabled = o.value("enabled", true); g.roots = o.value("roots", std::string(""));
            g.stiffness = o.value("stiffness", g.stiffness); g.damping = o.value("damping", g.damping); g.gravity = o.value("gravity", g.gravity);
            g.radius = o.value("radius", g.radius); g.wind = o.value("wind", 0.f); g.falloff = o.value("falloff", 0.f); g.blend = o.value("blend", 1.f);
            g.limit = o.value("limit", 180.f); g.loc = o.value("loc", 0.f); g.iters = std::clamp(o.value("iters", 2), 1, 8); g.subs = std::clamp(o.value("subs", 2), 1, 8); g.selfCol = o.value("selfCol", false);
            sp.groups.push_back(g);
        }
        if (j.contains("colliders")) for (auto& o : j["colliders"]) {
            CSprings::Collider c;
            c.type = std::clamp(o.value("type", 0), 0, 2); c.bone = o.value("bone", std::string("")); c.bone2 = o.value("bone2", std::string(""));
            if (o.contains("off")) arr3(o["off"], c.off);
            if (o.contains("off2")) arr3(o["off2"], c.off2);
            if (o.contains("nrm")) arr3(o["nrm"], c.nrm);
            c.rad = o.value("rad", .1f);
            sp.colliders.push_back(c);
        }
    } catch (...) { sp.groups.clear(); sp.colliders.clear(); }
    if (sp.groups.empty()) { CSprings::Group g; g.name = "Legacy"; g.roots = sp.bones; g.stiffness = sp.stiffness; g.damping = sp.damping; g.gravity = sp.gravity; sp.groups.push_back(g); }
}
std::string springsSerialize(const CSprings& sp) {
    json j; j["v"] = 1; j["groups"] = json::array(); j["colliders"] = json::array();
    for (auto& g : sp.groups) {
        json o; o["name"] = g.name; o["enabled"] = g.enabled; o["roots"] = g.roots;
        o["stiffness"] = g.stiffness; o["damping"] = g.damping; o["gravity"] = g.gravity; o["radius"] = g.radius;
        o["wind"] = g.wind; o["falloff"] = g.falloff; o["blend"] = g.blend; o["limit"] = g.limit; o["loc"] = g.loc;
        o["iters"] = g.iters; o["subs"] = g.subs; o["selfCol"] = g.selfCol;
        j["groups"].push_back(o);
    }
    for (auto& c : sp.colliders) {
        json o; o["type"] = c.type; o["bone"] = c.bone; o["bone2"] = c.bone2;
        o["off"] = json::array({c.off.x, c.off.y, c.off.z}); o["off2"] = json::array({c.off2.x, c.off2.y, c.off2.z}); o["nrm"] = json::array({c.nrm.x, c.nrm.y, c.nrm.z});
        o["rad"] = c.rad;
        j["colliders"].push_back(o);
    }
    return j.dump();
}

// ---- Batch FH: debug draw (lines/boxes/spheres/rays/text) ----------------------------------
void dbgLine(vec3 a, vec3 b, vec3 c, float life) { if (world.dbgPrims.size() < 4096) world.dbgPrims.push_back({0, a, b, 0, c, life > 0 ? life : 3.f, life > 0 ? life : 0}); }
void dbgBox(vec3 center, vec3 size, vec3 c, float life) { if (world.dbgPrims.size() < 4096) world.dbgPrims.push_back({1, center, size, 0, c, life > 0 ? life : 3.f, life > 0 ? life : 0}); }
void dbgSphere(vec3 center, float r, vec3 c, float life) { if (world.dbgPrims.size() < 4096) world.dbgPrims.push_back({2, center, {}, r, c, life > 0 ? life : 3.f, life > 0 ? life : 0}); }
void dbgRay(vec3 origin, vec3 dir, float len, vec3 c, float life) { if (world.dbgPrims.size() < 4096) world.dbgPrims.push_back({3, origin, dir, len, c, life > 0 ? life : 3.f, life > 0 ? life : 0}); }
void dbgText(vec3 p, const std::string& s, vec3 c, float life) { if (world.dbgTexts.size() < 512) world.dbgTexts.push_back({p, s, c, life > 0 ? life : 3.f}); }
void dbgFlush() {
    if (!cvarGetBool("dev.debugDraw", true)) return;
    auto seg = [&](vec3 a, vec3 b, vec3 c) { renderer.line(a, b, rgba(c.x, c.y, c.z, .9f)); };
    for (auto& d : world.dbgPrims) {
        float fade = d.ttl > 0 ? std::clamp(d.life / std::max(.01f, d.ttl), 0.f, 1.f) : 1.f;
        vec3 c = d.c * (.35f + .65f * fade);
        if (d.kind == 0) seg(d.a, d.b, c);
        else if (d.kind == 1) {
            vec3 h = d.b * .5f;
            vec3 cn[8] = {d.a + vec3(-h.x, -h.y, -h.z), d.a + vec3(h.x, -h.y, -h.z), d.a + vec3(h.x, -h.y, h.z), d.a + vec3(-h.x, -h.y, h.z), d.a + vec3(-h.x, h.y, -h.z), d.a + vec3(h.x, h.y, -h.z), d.a + vec3(h.x, h.y, h.z), d.a + vec3(-h.x, h.y, h.z)};
            const int E[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (auto& e2 : E) seg(cn[e2[0]], cn[e2[1]], c);
        } else if (d.kind == 2) {
            const int NS = 20;
            for (int plane = 0; plane < 3; plane++) for (int i = 0; i < NS; i++) {
                auto pt = [&](int k) { float a2 = (k % NS) * 6.2831853f / NS; float ca = std::cos(a2) * d.r, sa = std::sin(a2) * d.r; return plane == 0 ? vec3(d.a.x + ca, d.a.y, d.a.z + sa) : plane == 1 ? vec3(d.a.x + ca, d.a.y + sa, d.a.z) : vec3(d.a.x, d.a.y + ca, d.a.z + sa); };
                seg(pt(i), pt(i + 1), c);
            }
        } else if (d.kind == 3) {
            vec3 dir = normalize(d.b); vec3 tip = d.a + dir * d.r;
            seg(d.a, tip, c);
            vec3 side = std::fabs(dir.y) < .9f ? normalize(cross(dir, vec3(0, 1, 0))) : normalize(cross(dir, vec3(1, 0, 0)));
            float hl = std::min(.18f, d.r * .22f);
            seg(tip, tip - dir * hl + side * hl * .5f, c); seg(tip, tip - dir * hl - side * hl * .5f, c);
            seg(tip, tip - dir * hl + cross(dir, side) * hl * .5f, c); seg(tip, tip - dir * hl - cross(dir, side) * hl * .5f, c);
        }
    }
}
void debugTextOverlay(const mat4& vp, float w, float h) {
    if (world.dbgTexts.empty() || w <= 0 || h <= 0) return;
    auto* dl = ImGui::GetForegroundDrawList();
    for (auto& t : world.dbgTexts) {
        vec4 cp = vp * vec4(t.p.x, t.p.y, t.p.z, 1);
        if (cp.w <= .01f) continue;
        float nx = cp.x / cp.w, ny = cp.y / cp.w;
        if (nx < -1.05f || nx > 1.05f || ny < -1.05f || ny > 1.05f) continue;
        ImVec2 sp((nx * .5f + .5f) * w, (.5f - ny * .5f) * h);
        ImU32 col = IM_COL32(un8(t.c.x), un8(t.c.y), un8(t.c.z), 235);
        dl->AddText(ImVec2(sp.x + 1, sp.y + 1), IM_COL32(0, 0, 0, 160), t.s.c_str());
        dl->AddText(sp, col, t.s.c_str());
    }
}

}
