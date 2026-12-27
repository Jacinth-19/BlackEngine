// Black Editor - 3D viewport: fly camera, picking, gizmos, floating toolbar, overlays
#include "runtime/cvar.h" // Batch FJ safe-area overlay reads dev.safeArea
namespace blk {
static bool proj(vec3 p, V2& o) { vec4 c = ed.view.proj * ed.view.view * vec4(p, 1); if (c.w < .05f) return false; o = {ed.vpPos.x + (c.x / c.w * .5f + .5f) * ed.vpSize.x, ed.vpPos.y + (.5f - c.y / c.w * .5f) * ed.vpSize.y}; return true; }
static vec3 mouseRay() { auto m = ImGui::GetIO().MousePos; float nx = (m.x - ed.vpPos.x) / ed.vpSize.x * 2 - 1, ny = 1 - (m.y - ed.vpPos.y) / ed.vpSize.y * 2; vec4 w = inverse(ed.view.proj * ed.view.view) * vec4(nx, ny, 1, 1); return normalize(w.xyz() / w.w - ed.view.cam); }
static void axisGizmo(V2 c) { auto d = ImGui::GetWindowDrawList(); struct A { vec3 v; ImU32 c; const char* l; bool neg; float z; V2 p; }; ImU32 R = C(0xee4a5b), G = C(0x86d13d), B = C(0x3f8ef0); A a[6] = {{{1, 0, 0}, R, "X", false}, {{0, 1, 0}, G, "Y", false}, {{0, 0, 1}, B, "Z", false}, {{-1, 0, 0}, R, "-X", true}, {{0, -1, 0}, G, "-Y", true}, {{0, 0, -1}, B, "-Z", true}}; for (auto& x : a) { vec3 v = xfDir(ed.view.view, x.v); x.z = v.z; x.p = {c.x + v.x * 27, c.y - v.y * 27}; } std::sort(a, a + 6, [](const A& x, const A& y) { return x.z < y.z; }); for (auto& x : a) { if (!x.neg) d->AddLine(c, x.p, x.c, 2); d->AddCircleFilled(x.p, 7, x.neg ? (x.c & 0xffffff) | 0x70000000 : x.c); if (x.neg) d->AddCircle(x.p, 7, x.c, 0, 1.2f); else { V2 t = ui.semi->CalcTextSizeA(11, 1e9f, 0, x.l); d->AddText(ui.semi, 11, {x.p.x - t.x / 2, x.p.y - t.y / 2}, C(0x101010), x.l); } ImGui::SetCursorScreenPos({x.p.x - 7, x.p.y - 7}); if (ImGui::InvisibleButton(x.l, {14, 14})) { auto e = cur(); vec3 t = e ? e->world.pos() : ed.cam.p + ed.cam.f() * 6; float dist = length(ed.cam.p - t); if (std::fabs(x.v.y) > .5f) ed.cam.pitch = -x.v.y * 1.55f; else ed.cam.aim(-x.v); ed.cam.p = t - ed.cam.f() * dist; } } }
static bool roundBtn(const char* id, const char* ic, V2 p, bool& held) { auto d = ImGui::GetWindowDrawList(); ImGui::SetCursorScreenPos({p.x - 13, p.y - 13}); bool r = ImGui::InvisibleButton(id, {26, 26}); held = ImGui::IsItemActive(); d->AddCircleFilled(p, 13, ImGui::IsItemHovered() || held ? C(0xd4d4d6, .5f) : C(0xc4c4c8, .3f)); V2 t = ImGui::CalcTextSize(ic); d->AddText({p.x - t.x / 2, p.y - t.y / 2}, C(0xffffff), ic); return r; }
static void dropAsset(const std::string& a) { vec3 dir = mouseRay(), cam = ed.view.cam; auto h = world.pick(cam, dir); vec3 at = h.hit && h.t < 60 ? h.p : dir.y < -.02f ? cam + dir * std::min(40.f, -cam.y / dir.y) : cam + dir * 6; auto e = h.ent ? world.get(h.ent) : nullptr; if (ends(a, ".bmdl")) spawnModel(a, at); else if (ends(a, ".prefab.json")) prefabInstantiate(a, at); else if (ends(a, ".blevel")) openLevel(a); else if (e && ends(a, ".lua")) { e->add<CScript>().path = a; ed.sel = {e->id}; commit(); } else if (auto u = a.rfind('_'); e && ends(a, ".btex") && u != std::string::npos && e->get<CMesh>()) { e->get<CMesh>()->texture = fs::path(a.substr(0, u)).filename().string(); ed.sel = {e->id}; commit(); } }
static bool gizmo(V2 o, V2 s) { ed.gizmoDrag = false; auto e = cur(); auto& io = ImGui::GetIO(); if (!e || world.playing) return false; ImGuizmo::SetOrthographic(false); ImGuizmo::SetDrawlist(); ImGuizmo::SetRect(o.x, o.y, s.x, s.y); mat4 m = e->world, before = m; float v = ed.op == ImGuizmo::TRANSLATE ? ed.snapT : ed.op == ImGuizmo::ROTATE ? ed.snapR : ed.snapS, sn[3] = {v, v, v}; bool snap = ed.snap != io.KeyCtrl; static bool was = false;
    if (ed.gizmo && ImGuizmo::Manipulate(ed.view.view.m, ed.view.proj.m, ed.op, ed.local || ed.op == ImGuizmo::SCALE ? ImGuizmo::LOCAL : ImGuizmo::WORLD, m.m, nullptr, snap ? sn : nullptr)) { mat4 delta = m * inverse(before); for (int id : ed.sel) { auto x = world.get(id); if (!x) continue; bool under = false; for (auto p = world.get(x->parent); p; p = world.get(p->parent)) under |= isSel(p->id); if (under) continue; mat4 w = x == e ? m : delta * x->world, l = w; if (auto p = world.get(x->parent)) l = inverse(p->world) * w; x->pos = l.pos(); if (ed.op == ImGuizmo::ROTATE) x->rot = matEuler(l); if (ed.op == ImGuizmo::SCALE) x->scale = {length(l.col(0)), length(l.col(1)), length(l.col(2))}; } world.updateTransforms(); } bool u = ImGuizmo::IsUsing(); ed.gizmoDrag = u; /* Batch FE: feTick teleports dragged bodies */ if (was && !u) commit(); was = u; return u || ImGuizmo::IsOver(); }
static void flyCamera(float dt, bool hov, bool act) { auto& io = ImGui::GetIO(); auto& c = ed.cam; if (ed.navT < 1) { ed.navT = std::min(1.f, ed.navT + dt * 5); float k = ed.navT * ed.navT * (3 - 2 * ed.navT); c.p = lerp(ed.navFrom, ed.navTo, k); } auto K = [](ImGuiKey k) { return ImGui::IsKeyDown(k) ? 1.f : 0.f; };
    if (act && ImGui::IsMouseDown(1)) { c.yaw -= io.MouseDelta.x * .004f; c.pitch = std::clamp(c.pitch - io.MouseDelta.y * .004f, -1.55f, 1.55f); float v = c.speed * (io.KeyShift ? 3 : 1) * dt; c.p += c.f() * (v * (K(ImGuiKey_W) - K(ImGuiKey_S))) + c.r() * (v * (K(ImGuiKey_D) - K(ImGuiKey_A))) + vec3(0, v * (K(ImGuiKey_E) - K(ImGuiKey_Q)), 0); if (io.MouseWheel) c.speed = std::clamp(c.speed * std::pow(1.15f, io.MouseWheel), .3f, 60.f); } else if (hov && io.MouseWheel) c.p += c.f() * (io.MouseWheel * .7f); if (act && ImGui::IsMouseDown(2)) c.p += c.r() * (-io.MouseDelta.x * .01f) + c.u() * (io.MouseDelta.y * .01f);
    if (act && io.KeyAlt && ImGui::IsMouseDown(0)) { auto e = cur(); vec3 t = e ? e->world.pos() : c.p + c.f() * 6; float l = length(c.p - t); c.yaw -= io.MouseDelta.x * .006f; c.pitch = std::clamp(c.pitch - io.MouseDelta.y * .006f, -1.5f, 1.5f); c.p = t - c.f() * l; } }
static void toolbar(V2 o) { V2 t{o.x + 9, o.y + 8}, b{24, 22}; auto d = ImGui::GetWindowDrawList(); d->AddRectFilled(t, {t.x + 311, t.y + 30}, C(0x141416, .94f), 7); auto at = [&](float x) { ImGui::SetCursorScreenPos({t.x + x, t.y + 4}); }; at(4); if (iconBtn("mv", PH_ARROWS_OUT_CARDINAL, b, ed.op == ImGuizmo::TRANSLATE)) ed.op = ImGuizmo::TRANSLATE; tip("Move (W)"); at(31); if (iconBtn("ro", PH_ARROWS_CLOCKWISE, b, ed.op == ImGuizmo::ROTATE)) ed.op = ImGuizmo::ROTATE; tip("Rotate (E)"); at(58); if (iconBtn("sc", PH_ARROWS_OUT_SIMPLE, b, ed.op == ImGuizmo::SCALE)) ed.op = ImGuizmo::SCALE; tip("Scale (3)"); at(90); if (iconBtn("wo", ed.local ? PH_CUBE_FOCUS "  Local" : PH_GLOBE "  World", {66, 22}, false)) ed.local = !ed.local; tip("Gizmo space (X)"); at(162); if (iconBtn("sn", PH_MAGNET, b, ed.snap)) ed.snap = !ed.snap; tip("Snap. Hold Ctrl to invert"); at(186); if (iconBtn("sm", PH_CARET_DOWN, {18, 22}, false)) ImGui::OpenPopup("snapm"); at(210); if (iconBtn("wf", PH_CUBE, b, ed.wire)) ed.wire = !ed.wire; tip("Selection bounds"); at(236); if (iconBtn("sh", PH_CUBE_FOCUS, b, ed.shade == 0)) ed.shade = !ed.shade; tip("Post effects on or off"); at(261); if (iconBtn("sv", PH_CARET_DOWN, {18, 22}, false)) ImGui::OpenPopup("viewm"); at(288); if (iconBtn("fe", PH_ATOM, b, ed.physEdit)) feSet(!ed.physEdit); tip(world.playing ? "Edit-time physics (unavailable while playing)" : "Edit-time physics: simulate bodies while placing (drag to pose)");
    if (ImGui::BeginPopup("snapm")) { ImGui::SetNextItemWidth(90); ImGui::DragFloat("Move (m)", &ed.snapT, .01f, .01f, 10, "%.3g"); ImGui::SetNextItemWidth(90); ImGui::DragFloat("Rotate", &ed.snapR, .5f, 1, 90, "%.3g"); ImGui::SetNextItemWidth(90); ImGui::DragFloat("Scale", &ed.snapS, .01f, .01f, 2, "%.3g"); ImGui::EndPopup(); }
    if (ImGui::BeginPopup("viewm")) { ImGui::MenuItem("Grid", "G", &ed.grid); ImGui::MenuItem("Light and camera icons", nullptr, &ed.icons); ImGui::MenuItem("Selection bounds", nullptr, &ed.wire); { const char* dmN[] = {"Shaded", "Unlit", "Albedo", "Normals", "Roughness", "Metallic", "AO", "Emission", "Mipmaps"}; ImGui::SetNextItemWidth(130); if (ImGui::Combo("Draw mode", &ed.drawMode, dmN, 9)) prefsSave(); if (ImGui::IsItemHovered()) tip("Scene-view material inspection (Scene tab only)"); } ImGui::Separator(); ImGui::SetNextItemWidth(130); ImGui::SliderFloat("Render scale", &renderer.quality.scale, .4f, 1.f, "%.2f"); ImGui::SetNextItemWidth(130); { const char* fm[] = {"Off", "Ultra quality 1.3x", "Quality 1.5x", "Balanced 1.7x", "Performance 2x", "Ultra perf. 3x"}; int m = fsrMode(); if (ImGui::Combo("FSR upscale", &m, fm, 6)) fsrSetMode(m); } if (fsrMode()) { ImGui::SetNextItemWidth(130); float sh = fsrSharpness(); if (ImGui::SliderFloat("FSR sharpen", &sh, 0.f, 1.f, "%.2f")) fsrSetSharpness(sh); } ImGui::SetNextItemWidth(130); ImGui::DragFloat("Camera speed", &ed.cam.speed, .1f, .3f, 60, "%.1f m/s"); ImGui::MenuItem("Sculpt terrain", nullptr, &ed.sculpt); if (ed.sculpt) { const char* sm[] = {"Raise", "Lower", "Smooth", "Flatten"}; ImGui::SetNextItemWidth(130); ImGui::Combo("Brush mode", &ed.sculptMode, sm, 4); ImGui::SetNextItemWidth(130); ImGui::SliderFloat("Brush size", &ed.brushSize, 1, 60, "%.1f m"); ImGui::SetNextItemWidth(130); ImGui::SliderFloat("Brush strength", &ed.brushStrength, .1f, 30, "%.1f"); } ImGui::EndPopup(); } }
static bool brushRingOn = false, brushRingErase = false;
static int brushRingEnt = -1;
static vec3 brushRingC;
static float brushRingR = 6;
static void foliagePaint(bool hov, bool giz);
static void fabricPlayTick(bool hov, bool giz);
static void voxelPaint3D(bool hov, bool giz);
static void skinPaint3D(bool hov, bool giz);
void viewport(float dt) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V2(0, 0)); ImGuiWindowClass wc; wc.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoWindowMenuButton; ImGui::SetNextWindowClass(&wc); bool open = ImGui::Begin(PH_CUBE "  Viewport###Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse); ImGui::PopStyleVar(); if (!open) { ImGui::End(); return; }
    auto& io = ImGui::GetIO(); auto d = ImGui::GetWindowDrawList(); V2 o = ed.vpPos = ImGui::GetCursorScreenPos(), s = ImGui::GetContentRegionAvail(); s.x = std::max(64.f, s.x); s.y = std::max(64.f, s.y); ed.vpSize = s; renderer.resize((uint32_t)s.x, (uint32_t)s.y); float asp = s.x / s.y;
    d->AddImage((ImTextureID)renderer.output(), o, {o.x + s.x, o.y + s.y}); ImGui::SetNextItemAllowOverlap(); ImGui::InvisibleButton("scene", s, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle); bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive(); if (ImGui::BeginDragDropTarget()) { if (auto p = ImGui::AcceptDragDropPayload("ASSET")) dropAsset((char*)p->Data); ImGui::EndDragDropTarget(); }
    d->PushClipRect(o, {o.x + s.x, o.y + s.y}, true);
    bool gameCam = ed.gameView || (world.playing && !ed.eject && !ed.sceneTab);
    { float tw1 = ImGui::CalcTextSize(PH_CUBE "  Scene").x + 20, tw2 = ImGui::CalcTextSize(PH_GAME_CONTROLLER "  Game").x + 20; V2 tp1{o.x + 9, o.y + 44}, tp2{o.x + 9 + tw1 + 6, o.y + 44}; /* Unity-style: view tabs top-left under the toolbar, clear of the axis gizmo (top-right) */
      auto pill = [&](V2 tp, float tw, const char* label, bool on, const char* id) { ImGui::SetCursorScreenPos(tp); ImGui::InvisibleButton(id, {tw, 24}); bool hov2 = ImGui::IsItemHovered(); d->AddRectFilled(tp, {tp.x + tw, tp.y + 24}, on ? C(0x2f6fb8, .92f) : C(0x141416, hov2 ? .85f : .6f), 6); d->AddRect(tp, {tp.x + tw, tp.y + 24}, C(0xffffff, on ? .35f : .12f), 6, 0, 1.f); V2 t = ImGui::CalcTextSize(label); d->AddText({tp.x + (tw - t.x) / 2, tp.y + 4}, on ? C(0xffffff) : C(0xb8bcc2), label); return ImGui::IsItemClicked(); };
      if (pill(tp1, tw1, PH_CUBE "  Scene", !gameCam, "tabScene")) { ed.gameView = false; ed.sceneTab = true; gameCam = false; }
      if (pill(tp2, tw2, PH_GAME_CONTROLLER "  Game", gameCam, "tabGame")) { ed.gameView = true; ed.sceneTab = false; gameCam = true; } }
    if (gameCam) { if (world.playing) { if (hov && ImGui::IsMouseClicked(0) && !uiInputCaptured) capture(); drawHud(d, o, s); } if (!world.camera(ed.view, asp)) { ed.view.cam = ed.cam.p; ed.view.view = lookAt(ed.cam.p, ed.cam.p + ed.cam.f(), {0, 1, 0}); ed.view.proj = perspective(60 * DEG, asp, .05f, 500); } if (world.playing) { const char* m = uiInputCaptured ? "Esc releases the mouse   F8 flies around while it runs" : "Click to control the game"; V2 t = ImGui::CalcTextSize(m); d->AddText({o.x + s.x / 2 - t.x / 2, o.y + s.y - 22}, C(0xffffff, .45f), m); } d->PopClipRect(); ImGui::End(); return; }
    flyCamera(dt, hov, act); auto& c = ed.cam; ed.view.cam = c.p; ed.view.view = lookAt(c.p, c.p + c.f(), {0, 1, 0}); ed.view.proj = perspective(60 * DEG, asp, .05f, 500);
    int iconHit = 0; if (ed.icons) for (auto& e : world.ents) { bool L = e->get<CLight>(), S = e->get<CSky>(), K = e->get<CCamera>(); if ((!L && !S && !K) || !e->visible) continue; vec3 wp = S ? vec3(0, 3, 0) + e->world.pos() : e->world.pos(); V2 p; if (length(wp - c.p) > 40 || length(wp - c.p) < .3f || !proj(wp, p)) continue; float al = isSel(e->id) ? 1.f : .82f; d->AddCircleFilled(p, 11, C(0x0b0b0c, al)); d->AddCircle(p, 11, isSel(e->id) ? GREEN : C(0xd8d8d8, .85f), 0, 1.3f); const char* ic = S ? PH_SUN : L ? PH_SUN_DIM : PH_VIDEO_CAMERA; V2 t = ImGui::CalcTextSize(ic); d->AddText({p.x - t.x / 2, p.y - t.y / 2}, L || S ? C(0xffe9b8) : C(0xe0c4ff), ic); float dx = io.MousePos.x - p.x, dy = io.MousePos.y - p.y; if (dx * dx + dy * dy < 121) iconHit = e->id; }
    bool giz = gizmo(o, s); if (hov && ImGui::IsMouseClicked(0) && !giz && !io.KeyAlt) { int id = iconHit ? iconHit : world.pick(c.p, mouseRay()).ent; if (!io.KeyCtrl) ed.sel.clear(); if (id) { ed.sel.push_back(id); ed.scrollTo = id; for (auto p = world.get(world.get(id)->parent); p; p = world.get(p->parent)) p->open = true; } } if (ed.sculpt && hov && !io.KeyAlt) { Entity* te = nullptr; for (int id : ed.sel) if (auto e2 = world.get(id); e2 && e2->get<CTerrain>()) te = e2; if (te) { auto tc = te->get<CTerrain>(); auto hit = world.pick(c.p, mouseRay()); bool down = ImGui::IsMouseDown(0) && !giz && hit.hit && hit.ent == te->id; if (down) { vec3 lp = xfPoint(inverse(te->world), hit.p); if (!ed.sculpting) { ed.sculpting = true; ed.sculptFlatY = terrainHeightAt(*tc, lp.x, lp.z); } terrainBrush(*tc, lp.x, lp.z, ed.brushSize, ed.sculptMode, ed.brushStrength * dt, io.KeyShift, ed.sculptFlatY); terrainEnsure(*te, true); } else if (ed.sculpting) { ed.sculpting = false; terrainEncode(*tc); terrainEnsure(*te, true); if (te->get<CBody>()) { world.removeBody(*te); world.addBody(*te); } commit(); } } }
    brushRingOn = false;
    if (ed.sculpt && hov && !io.KeyAlt) { Entity* te2 = nullptr; for (int id : ed.sel) if (auto e2 = world.get(id); e2 && e2->get<CTerrain>()) te2 = e2; if (te2) { auto hit2 = world.pick(c.p, mouseRay()); if (hit2.hit && hit2.ent == te2->id) { brushRingOn = true; brushRingEnt = te2->id; brushRingC = xfPoint(inverse(te2->world), hit2.p); brushRingR = ed.brushSize; brushRingErase = false; } } }
    if (ed.grassPaint && hov && !io.KeyAlt && !world.playing) { Entity* te = nullptr; for (int id : ed.sel) if (auto e2 = world.get(id); e2 && e2->get<CTerrain>()) te = e2; if (te) { auto tc = te->get<CTerrain>(); auto hit = world.pick(c.p, mouseRay()); static bool gstroking = false; bool down = ImGui::IsMouseDown(0) && !giz && hit.hit && hit.ent == te->id; if (down) { vec3 lp = xfPoint(inverse(te->world), hit.p); terrainGrassPaint(*tc, lp.x, lp.z, ed.brushSize, ed.brushStrength * dt * (io.KeyShift ? -1.f : 1.f) * .12f); gstroking = true; brushRingOn = true; brushRingEnt = te->id; brushRingC = lp; brushRingR = ed.brushSize; brushRingErase = io.KeyShift; } else if (gstroking) { gstroking = false; terrainGrassEncode(*tc); terrainEnsure(*te, true); commit(); LOGI("[terrain] grass density mask painted"); } } }
    foliagePaint(hov, giz); fabricPlayTick(hov, giz);
    voxelPaint3D(hov, giz);
    skinPaint3D(hov, giz);
    d->PopClipRect(); toolbar(o); axisGizmo({o.x + s.x - 48, o.y + 48}); bool h1, h2, h3; roundBtn("pan", PH_ARROWS_OUT_CARDINAL, {o.x + s.x - 48, o.y + 108}, h1); if (h1) c.p += c.r() * (-io.MouseDelta.x * .01f) + c.u() * (io.MouseDelta.y * .01f); tip("Drag to pan"); roundBtn("zoom", PH_MAGNIFYING_GLASS, {o.x + s.x - 48, o.y + 141}, h2); if (h2) c.p += c.f() * (-io.MouseDelta.y * .03f); tip("Drag to zoom"); if (roundBtn("keys", PH_KEYBOARD, {o.x + s.x - 48, o.y + 174}, h3)) ed.keysOpen = !ed.keysOpen; tip("Shortcuts"); if (world.playing) d->AddText({o.x + 10, o.y + s.y - 22}, GREEN, "Flying around a running game. F8 returns to the player."); if (ed.physEdit && !world.playing) d->AddText({o.x + 10, o.y + s.y - 22}, TEAL, "Edit-time physics live - drag objects to pose them. View menu: Bake transforms keeps the poses."); ImGui::End();
}
// ---- Pose editor (Batch ER): pose-to-pose authoring over a skeletal model ----
// Base pose = rest pose or a clip frame; per-joint Euler edits preview live in
// the viewport (the real instance is hidden while posing), and Save writes only
// edited joints to content/poses/<name>.pose.json, which the Animator's Pose
// field blends at runtime (animation.cpp poseLoad).
struct PoseSession {
    int entId = -1;
    std::vector<quat> base;
    std::vector<vec3> euler;
    std::vector<char> dirty;
    int selJoint = -1, clipIdx = 0, baseMode = 0;
    float frameF = 0;
    std::string filter, poseName, status, statusErr;
    std::vector<std::string> poseFiles;
    bool poseScanned = false;
    int poseSel = -1;
};
static PoseSession poseS;
static Entity* poseTarget() {
    if (!ed.showPose || world.playing) return nullptr;
    Entity* e = cur();
    if (!e || !e->get<CModel>()) e = nullptr;
    if (!e) for (auto& x : world.ents) if (auto cm = x->get<CModel>()) { auto* g = renderer.model(cm->path); if (g && !g->joints.empty()) { e = x.get(); break; } }
    if (!e) return nullptr;
    auto* g = renderer.model(e->get<CModel>()->path);
    return (g && !g->joints.empty()) ? e : nullptr;
}
static void poseLoadBase(Model* g) {
    int nj = (int)g->joints.size();
    poseS.base.assign(nj, quat());
    const Clip* clip = nullptr;
    int fr = 0;
    if (poseS.baseMode == 1 && !g->clips.empty()) {
        poseS.clipIdx = std::clamp(poseS.clipIdx, 0, (int)g->clips.size() - 1);
        clip = &g->clips[poseS.clipIdx];
        fr = std::clamp((int)std::lround(poseS.frameF), 0, (int)clip->frames - 1);
    }
    for (int j = 0; j < nj; j++) {
        quat q;
        if (clip && (size_t)(fr * nj + j) < clip->q.size()) q = clip->q[fr * nj + j];
        else q = quat(g->joints[j].q[0], g->joints[j].q[1], g->joints[j].q[2], g->joints[j].q[3]);
        float l2 = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
        poseS.base[j] = l2 > 1e-8f ? normalize(q) : quat();
    }
    poseS.euler.assign(nj, {});
    poseS.dirty.assign(nj, 0);
    for (int j = 0; j < nj; j++) poseS.euler[j] = matEuler(trs({0, 0, 0}, poseS.base[j], {1, 1, 1}));
}
static void poseWin() {
    if (!ed.showPose) return;
    ImGui::SetNextWindowSize({430, 580}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_BONE "  Pose editor###pose", &ed.showPose)) { ImGui::End(); return; }
    Entity* e = poseTarget();
    if (!e) { textC(DIM, "Select an entity with a skeletal Model (CModel), or open a scene that has one."); ImGui::End(); return; }
    auto* cm = e->get<CModel>();
    Model* g = renderer.model(cm->path);
    int nj = (int)g->joints.size();
    if (poseS.entId != e->id || (int)poseS.base.size() != nj) {
        poseS.entId = e->id; poseS.clipIdx = 0; poseS.frameF = 0; poseS.baseMode = 0; poseS.selJoint = -1; poseS.status.clear(); poseS.statusErr.clear();
        poseLoadBase(g);
    }
    char hb[256]; snprintf(hb, sizeof hb, "%s  ·  %s  ·  %d joints", e->name.c_str(), cm->path.c_str(), nj); textC(TXT, hb);
    { const char* bm[] = {"Rest pose", "Clip frame"}; ImGui::SetNextItemWidth(150); if (ImGui::Combo("Base pose", &poseS.baseMode, bm, 2)) poseLoadBase(g); }
    if (poseS.baseMode == 1) {
        if (!g->clips.empty()) {
            poseS.clipIdx = std::clamp(poseS.clipIdx, 0, (int)g->clips.size() - 1);
            ImGui::SetNextItemWidth(220);
            if (ImGui::BeginCombo("Clip", g->clips[poseS.clipIdx].name.c_str())) { for (int i = 0; i < (int)g->clips.size(); i++) if (ImGui::Selectable(g->clips[i].name.c_str(), i == poseS.clipIdx)) { poseS.clipIdx = i; poseS.frameF = 0; poseLoadBase(g); } ImGui::EndPopup(); }
            float mf = (float)std::max(0, (int)g->clips[poseS.clipIdx].frames - 1);
            ImGui::SetNextItemWidth(220);
            if (ImGui::DragFloat("Frame", &poseS.frameF, 1, 0, mf, "%.0f")) poseLoadBase(g);
        } else textC(DIM, "Model has no clips - rest pose only.");
    }
    ImGui::SetNextItemWidth(230); ImGui::InputTextWithHint("##jfilter", "Filter joints...", &poseS.filter); ImGui::SameLine(); textC(DIM, "changing base resets edits");
    ImGui::BeginChild("pjoints", {0, 170}, true);
    for (int j = 0; j < nj; j++) {
        const std::string& nm = g->joints[j].name;
        if (!poseS.filter.empty() && nm.find(poseS.filter) == std::string::npos) continue;
        int depth = 0; for (int p = g->joints[j].parent; p >= 0; p = g->joints[p].parent) depth++;
        std::string lab = std::string(depth * 2, ' ') + nm + (poseS.dirty[j] ? " *" : "");
        if (ImGui::Selectable(lab.c_str(), poseS.selJoint == j)) poseS.selJoint = j;
    }
    ImGui::EndChild();
    if (poseS.selJoint >= 0 && poseS.selJoint < nj) {
        int j = poseS.selJoint;
        char jb[160]; snprintf(jb, sizeof jb, "Joint: %s%s", g->joints[j].name, poseS.dirty[j] ? " *" : ""); textC(TXT, jb);
        vec3 eu = poseS.euler[j];
        if (ImGui::DragFloat3("Rotation (deg XYZ)", &eu.x, .5f, -180, 180, "%.1f")) { poseS.euler[j] = eu; poseS.dirty[j] = 1; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Reset joint")) { poseS.euler[j] = matEuler(trs({0, 0, 0}, poseS.base[j], {1, 1, 1})); poseS.dirty[j] = 0; }
    } else textC(DIM, "Pick a joint, then rotate it. The pose previews live in the viewport.");
    if (ImGui::SmallButton("Reset all edits")) { for (int j = 0; j < nj; j++) { poseS.euler[j] = matEuler(trs({0, 0, 0}, poseS.base[j], {1, 1, 1})); poseS.dirty[j] = 0; } }
    ImGui::Separator();
    textC(TXT, "Pose library (content/poses/)");
    ImGui::SetNextItemWidth(210); ImGui::InputTextWithHint("##poname", "Pose name", &poseS.poseName);
    ImGui::SameLine();
    if (ImGui::Button("Save pose")) {
        std::string nm = poseS.poseName;
        for (char& c : nm) if (c == '/' || c == '\\') c = '_';
        if (nm.empty()) { poseS.status = "Name the pose first."; poseS.statusErr = "1"; }
        else {
            json pj = json::object();
            int cnt = 0;
            for (int j = 0; j < nj; j++) if (poseS.dirty[j]) { quat q = normalize(fromEuler(poseS.euler[j])); pj[g->joints[j].name] = {{"q", {q.x, q.y, q.z, q.w}}}; cnt++; }
            std::error_code ec; fs::create_directories(projectRoot() + "/content/poses", ec);
            std::string path = projectRoot() + "/content/poses/" + nm + ".pose.json";
            if (bpWriteAbs(path, pj.dump(2))) { poseS.status = "Saved " + nm + ".pose.json (" + std::to_string(cnt) + " joints)"; poseS.statusErr.clear(); poseS.poseScanned = false; }
            else { poseS.status = "Could not write " + path; poseS.statusErr = "1"; }
        }
    }
    if (!poseS.poseScanned) {
        poseS.poseFiles.clear(); poseS.poseSel = -1;
        std::error_code ec;
        for (auto& de : fs::directory_iterator(projectRoot() + "/content/poses", ec)) { std::string fn = de.path().filename().string(); if (ends(fn, ".pose.json")) poseS.poseFiles.push_back(fn); }
        std::sort(poseS.poseFiles.begin(), poseS.poseFiles.end());
        poseS.poseScanned = true;
    }
    if (!poseS.poseFiles.empty()) {
        poseS.poseSel = std::clamp(poseS.poseSel, 0, (int)poseS.poseFiles.size() - 1);
        ImGui::SetNextItemWidth(230);
        if (ImGui::BeginCombo("##poselist", poseS.poseFiles[poseS.poseSel].c_str())) { for (int i = 0; i < (int)poseS.poseFiles.size(); i++) if (ImGui::Selectable(poseS.poseFiles[i].c_str(), i == poseS.poseSel)) poseS.poseSel = i; ImGui::EndPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Load pose")) {
            json pj = json::parse(bpReadAbs(projectRoot() + "/content/poses/" + poseS.poseFiles[poseS.poseSel]), nullptr, false);
            int cnt = 0;
            if (pj.is_object()) for (auto& [name, v] : pj.items()) {
                int idx = g->joint(name);
                if (idx < 0 || !v.is_object() || !v.contains("q") || v["q"].size() != 4) continue;
                quat q((float)v["q"][0], (float)v["q"][1], (float)v["q"][2], (float)v["q"][3]);
                poseS.euler[idx] = matEuler(trs({0, 0, 0}, normalize(q), {1, 1, 1})); poseS.dirty[idx] = 1; cnt++;
            }
            poseS.status = "Loaded " + std::to_string(cnt) + " joints from " + poseS.poseFiles[poseS.poseSel]; poseS.statusErr = cnt ? "" : "1";
        }
    }
    if (!poseS.status.empty()) { if (!poseS.statusErr.empty()) ImGui::TextColored(ImVec4(.9f, .4f, .4f, 1), "%s", poseS.status.c_str()); else ImGui::TextColored(ImVec4(.4f, .85f, .5f, 1), "%s", poseS.status.c_str()); }
    ImGui::Separator();
    textC(DIM, "Saved poses play via the Animator's Pose (json) + Pose weight fields. Pose edits are session-only (not undoable, not saved into the level).");
    ImGui::End();
}
static void posePreviewSubmit() {
    Entity* e = poseTarget();
    if (!e || poseS.entId != e->id) return;
    auto* cm = e->get<CModel>();
    Model* g = renderer.model(cm->path);
    if (!g) return;
    int nj = (int)g->joints.size();
    if ((int)poseS.base.size() != nj || (int)poseS.euler.size() != nj) return;
    std::vector<quat> G(nj);
    std::vector<vec3> P(nj);
    std::vector<mat4> pal(nj);
    for (int j = 0; j < nj; j++) {
        quat lq = poseS.dirty[j] ? normalize(fromEuler(poseS.euler[j])) : poseS.base[j];
        vec3 lt{g->joints[j].t[0], g->joints[j].t[1], g->joints[j].t[2]};
        int p = g->joints[j].parent;
        if (p < 0) { G[j] = lq; P[j] = lt; } else { G[j] = normalize(G[p] * lq); P[j] = P[p] + rotate(G[p], lt); }
        mat4 ib; memcpy(ib.m, g->joints[j].ibm, 64);
        pal[j] = trs(P[j], G[j], {1, 1, 1}) * ib;
    }
    InstanceData i; i.model = e->world; i.tint = vec4(cm->tint, 1); i.misc = {(float)renderer.joints(pal), 0, e->flash, 0};
    if (auto* a = e->get<CAnimator>()) i.misc.y = a->blink;
    vec3 c = xfPoint(e->world, g->mesh.center);
    float ms = std::max({length(e->world.col(0)), length(e->world.col(1)), length(e->world.col(2))});
    for (size_t s = 0; s < g->mesh.subs.size(); s++) renderer.draw(&g->mesh, (int)s, &g->mats[g->mesh.subs[s].mat], i, cm->shadows, c, g->mesh.radius * ms);
}
static void outline(Entity& x) { if (x.get<CMesh>() || x.get<CModel>()) { vec3 lo, hi; world.bounds(x, lo, hi); renderer.box(x.world, lo, hi, rgba(.85f, .87f, .9f, .75f)); }
    if (auto ch = x.get<CCharacter>()) for (int k = 0; k < 24; k++) { float a = k * PI / 12, b = a + PI / 12; for (float y : {0.f, ch->height}) { auto P = [&](float t) { return x.world.pos() + vec3(std::cos(t) * ch->radius, y, std::sin(t) * ch->radius); }; renderer.line(P(a), P(b), rgba(.95f, .48f, .36f, .9f), true); } }
    if (auto l = x.get<CLight>()) for (int ax = 0; ax < 3; ax++) for (int k = 0; k < 48; k++) { auto P = [&](int j) { float a = j * PI / 24; vec3 v; v[ax] = std::cos(a) * l->radius; v[(ax + 1) % 3] = std::sin(a) * l->radius; return x.world.pos() + v; }; renderer.line(P(k), P(k + 1), rgba(.95f, .78f, .4f, .35f)); }
    if (auto cm = x.get<CCamera>()) { float f = std::tan(cm->fov * DEG * .5f); uint32_t c = rgba(.75f, .5f, .95f, .9f); vec3 q[4]; for (int k = 0; k < 4; k++) { q[k] = xfPoint(x.world, {(k == 0 || k == 3 ? -1 : 1) * f * 1.6f, (k < 2 ? 1 : -1) * f, 1}); renderer.line(x.world.pos(), q[k], c); } for (int k = 0; k < 4; k++) renderer.line(q[k], q[(k + 1) % 4], c); } for (int k : x.kids) if (auto c = world.get(k)) outline(*c); }

// ---- Foliage painter (Batch ET): scatter/erase model instances on the
// selected terrain. Instances are real CModel entities under a "Foliage"
// folder child of the terrain entity; heights sampled with terrainHeightAt.
struct FolSess {
    int mode = 0; // 0 paint, 1 erase
    bool active = false, alignSlope = false, scanned = false, stroking = false, hasStamp = false, statusErr = false;
    std::string model = "models/potted_plant_04.bmdl", status;
    float radius = 6, scaleMin = .8f, scaleMax = 1.3f;
    int density = 3, painted = 0, erased = 0;
    vec3 lastStamp;
    std::vector<std::string> bmdls;
};
static FolSess folS;
static float folRand() { static uint32_t s = 987654321u; s = s * 1664525u + 1013904223u; return (s >> 8) * (1.f / 16777216.f); }
static Entity* selTerrainEnt() {
    Entity* t = nullptr;
    for (int id : ed.sel) if (auto e = world.get(id); e && e->get<CTerrain>()) t = e;
    if (!t) for (auto& e : world.ents) if (e->get<CTerrain>()) { t = e.get(); break; }
    return t;
}
static Entity* foliageFolder(Entity* te, bool create) {
    for (auto& x : world.ents) if (x->parent == te->id && x->name == "Foliage") return x.get();
    return create ? world.create("Foliage", te->id) : nullptr;
}
static void foliageStamp(Entity* te, CTerrain* tc, Entity* folder, vec3 lp) {
    float half = tc->size * .5f - .3f;
    std::string base = folS.model;
    size_t sl = base.rfind('/'); if (sl != std::string::npos) base = base.substr(sl + 1);
    if (ends(base, ".bmdl")) base.resize(base.size() - 5);
    for (int i = 0; i < folS.density; i++) {
        float a = folRand() * 2 * PI, rr = folS.radius * sqrtf(folRand());
        float lx = std::clamp(lp.x + std::cos(a) * rr, -half, half), lz = std::clamp(lp.z + std::sin(a) * rr, -half, half);
        Entity* n = world.create(base, folder->id);
        n->pos = {lx, terrainHeightAt(*tc, lx, lz), lz};
        vec3 rot{0, folRand() * 360.f, 0};
        if (folS.alignSlope) {
            float e = std::max(tc->size / 128.f, .05f);
            float dhx = terrainHeightAt(*tc, lx + e, lz) - terrainHeightAt(*tc, lx - e, lz), dhz = terrainHeightAt(*tc, lx, lz + e) - terrainHeightAt(*tc, lx, lz - e);
            rot.x = -std::atan2(dhz, 2 * e) * 57.29578f;
            rot.z = std::atan2(dhx, 2 * e) * 57.29578f;
        }
        n->rot = rot;
        float s = lerp(folS.scaleMin, folS.scaleMax, folRand());
        n->scale = {s, s, s};
        n->add<CModel>().path = folS.model;
        folS.painted++;
    }
}

// ---- FabricPlay interactive tools (mouse play on a CFabric cloth) -------------
struct FabSess {
    bool playing = false, stroking = false, recording = false, replaying = false, loaded = false, hasGrab = false;
    int tool = 0, entId = 0, tickN = 0, prevLiquid = -1;
    float brushR = .18f, brushStrength = 1;
    FabricState st; FabricGraph graph; std::vector<float> restLen; std::vector<vec3> basePos;
    vec3 grabLocal, grabWorld;
    std::vector<std::vector<uint8_t>> undoAlive;
    std::vector<json> ops; double recStart = 0, replayT = 0; size_t replayIdx = 0;
    std::string status; bool statusErr = false;
};
static FabSess fabS;
static void fabricRestLen() {
    fabS.restLen.resize(fabS.graph.edges.size());
    for (size_t i = 0; i < fabS.graph.edges.size(); i++) fabS.restLen[i] = length(fabS.basePos[fabS.graph.edges[i].second] - fabS.basePos[fabS.graph.edges[i].first]);
}
static bool fabricLoadSession(Entity* e) {
    auto* f = e->get<CFabric>(); if (!f) return false;
    FabricState fit; bool haveFit = fabricFitState(*f, fit);
    if (!fabricDecode(f->state, fabS.st)) { if (!haveFit) return false; fabS.st = fit; }
    fabS.graph = fabricBuildGraph(fabS.st);
    fabS.basePos = (haveFit && fit.faces == fabS.st.faces && fit.pos.size() == fabS.st.pos.size()) ? fit.pos : fabS.st.pos;
    fabricRestLen();
    fabS.entId = e->id; fabS.loaded = true; fabS.stroking = false; fabS.hasGrab = false; fabS.undoAlive.clear();
    return true;
}
static void fabricStoreSession(bool commitIt) {
    auto* e = world.get(fabS.entId); if (!e) return; auto* f = e->get<CFabric>(); if (!f) return;
    f->state = fabricEncode(fabS.st); f->dirty = true; fabricEnsure(*e);
    if (commitIt) commit();
}
static void fabricResetPristine() {
    auto* e = world.get(fabS.entId); if (!e) return; auto* f = e->get<CFabric>(); if (!f) return;
    FabricState fresh; if (!fabricFitState(*f, fresh)) return;
    fabS.st = fresh; fabS.graph = fabricBuildGraph(fabS.st); fabS.basePos = fresh.pos; fabricRestLen(); fabS.undoAlive.clear();
}
static void fabricRepairSession() {
    auto* e = world.get(fabS.entId); if (!e) return;
    fabricResetPristine(); fabricStoreSession(true); fabricRefreshTexture(e);
    fabS.status = "Repaired - cloth restored."; fabS.statusErr = false; LOGI("FabricPlay repaired");
}
static void fabricUndoTear() {
    if (fabS.undoAlive.empty()) { fabS.status = "Nothing to undo."; fabS.statusErr = true; return; }
    fabS.st.alive = fabS.undoAlive.back(); fabS.undoAlive.pop_back();
    fabricStoreSession(true); if (auto* e = world.get(fabS.entId)) fabricRefreshTexture(e);
    fabS.status = "Tear undone."; fabS.statusErr = false;
}
static void fabricPushUndo() {
    fabS.undoAlive.push_back(fabS.st.alive);
    if (fabS.undoAlive.size() > 24) fabS.undoAlive.erase(fabS.undoAlive.begin());
}
static void fabricRecordOp(int tool, const vec3& c, const vec3& t, float r, float a, int liq) {
    if (!fabS.recording) return;
    json op; op["t"] = now() - fabS.recStart; op["k"] = tool; op["c"] = {c.x, c.y, c.z}; op["g"] = {t.x, t.y, t.z}; op["r"] = r; op["a"] = a; op["lq"] = liq;
    fabS.ops.push_back(op);
}
static void fabricApplyOp(const json& op, Entity* e, CFabric* f, const FabPresetInfo& pi, int tick) {
    int tool = op.value("k", 0); float r = op.value("r", fabS.brushR), a = op.value("a", .1f);
    vec3 c{op["c"][0].get<float>(), op["c"][1].get<float>(), op["c"][2].get<float>()};
    std::vector<vec3> puff;
    if (tool == 0) { vec3 tg{op["g"][0].get<float>(), op["g"][1].get<float>(), op["g"][2].get<float>()}; fabricPullStep(fabS.st, fabS.graph, fabS.restLen, pi.tear, pi.tearAt * f->strength, f->tearSize, f->ladderLen, c, tg, r, a, &puff); }
    else if (tool == 1) fabricRubStep(fabS.st, c, r, a, pi.rub == 2);
    else if (tool == 2) fabricSoakPaint(fabS.st, c, r, a);
    else if (tool == 3) fabricFireStep(fabS.st, c, r, a, pi.burn == 1, f->flameSize, tick);
    fabricSoakStep(fabS.st, fabS.graph, pi.absorb * f->flow, f->drying, f->runLen, .033f);
    for (auto& pc : puff) world.burst(xfPoint(e->world, pc), vec3(0, .4f, 0), 16, vec3(1, 1, 1), .7f, 1.2f, .05f, 1.f, .35f);
}
static void fabricEndStroke() {
    if (!fabS.stroking) return;
    fabS.stroking = false; fabS.hasGrab = false;
    auto* e = world.get(fabS.entId); if (!e) return; auto* f = e->get<CFabric>(); if (!f) return;
    if (fabS.prevLiquid >= 0) { f->liquid = fabS.prevLiquid; fabS.prevLiquid = -1; }
    if (fabS.recording) f->recording = json(fabS.ops).dump();
    fabricStoreSession(true); fabricRefreshTexture(e);
    fabS.status = "Stroke done - " + std::to_string(fabricAliveCount(fabS.st)) + "/" + std::to_string(fabS.st.faces.size()) + " faces intact."; fabS.statusErr = false;
}
static void fabricTickReplay() {
    auto* e = world.get(fabS.entId); auto* f = e ? e->get<CFabric>() : nullptr;
    if (!e || !f) { fabS.replaying = false; return; }
    auto& pi = fabricPresetInfo(f->fabric);
    fabS.replayT += ImGui::GetIO().DeltaTime;
    int applied = 0;
    while (fabS.replayIdx < fabS.ops.size() && fabS.ops[fabS.replayIdx].value("t", 0.0) <= fabS.replayT && applied < 10) {
        fabricApplyOp(fabS.ops[fabS.replayIdx], e, f, pi, (int)fabS.replayIdx);
        fabS.replayIdx++; applied++;
    }
    f->dirty = true; fabricEnsure(*e);
    if (fabS.replayIdx >= fabS.ops.size()) {
        fabS.replaying = false; fabricStoreSession(true); fabricRefreshTexture(e);
        fabS.status = "Recording replayed (" + std::to_string(fabS.ops.size()) + " steps)."; fabS.statusErr = false;
        LOGI("FabricPlay replay done");
    }
}
static void fabricPlayTick(bool hov, bool giz) {
    if (fabS.replaying) fabricTickReplay();
    if (!fabS.playing || world.playing) { if (fabS.stroking) fabricEndStroke(); fabS.playing = false; return; }
    auto* e = world.get(fabS.entId); auto* f = e ? e->get<CFabric>() : nullptr;
    if (!e || !f || !fabS.loaded) { fabS.playing = false; fabS.loaded = false; return; }
    auto& pi = fabricPresetInfo(f->fabric);
    auto& io = ImGui::GetIO();
    if (ImGui::IsKeyPressed(ImGuiKey_1)) fabS.tool = 0; else if (ImGui::IsKeyPressed(ImGuiKey_2)) fabS.tool = 1;
    else if (ImGui::IsKeyPressed(ImGuiKey_3)) fabS.tool = 2; else if (ImGui::IsKeyPressed(ImGuiKey_4)) fabS.tool = 3;
    if (ImGui::IsKeyPressed(ImGuiKey_Z)) fabricUndoTear();
    if (ImGui::IsKeyPressed(ImGuiKey_R)) fabricRepairSession();
    if (ImGui::IsKeyPressed(ImGuiKey_Space)) {
        if (fabS.replaying) { fabS.replaying = false; fabricStoreSession(true); if (auto* re = world.get(fabS.entId)) fabricRefreshTexture(re); fabS.status = "Recording paused."; fabS.statusErr = false; }
        else {
            if (fabS.ops.empty() && !f->recording.empty()) { auto pj = json::parse(f->recording, nullptr, false); if (!pj.is_discarded() && pj.is_array()) fabS.ops = pj; }
            if (!fabS.ops.empty()) { fabricResetPristine(); fabS.replaying = true; fabS.replayIdx = 0; fabS.replayT = 0; fabS.status = "Playing recording..."; fabS.statusErr = false; }
        }
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { fabS.playing = false; if (fabS.stroking) fabricEndStroke(); return; }
    fabricSoakStep(fabS.st, fabS.graph, pi.absorb * f->flow, f->drying, f->runLen, io.DeltaTime * .5f);
    if (!hov || io.KeyAlt) { if (fabS.stroking) fabricEndStroke(); return; }
    auto hit = world.pick(ed.cam.p, mouseRay());
    bool onCloth = hit.hit && hit.ent == e->id;
    if (onCloth) { vec3 lp = xfPoint(inverse(e->world), hit.p); brushRingOn = true; brushRingEnt = e->id; brushRingC = lp; brushRingR = fabS.brushR; brushRingErase = fabS.tool == 3; }
    bool down = ImGui::IsMouseDown(0) && !giz && onCloth;
    if (!down) { if (fabS.stroking) fabricEndStroke(); return; }
    if (!fabS.stroking) {
        fabS.stroking = true; fabricPushUndo(); fabS.hasGrab = false;
        if (fabS.tool == 2 && io.KeyCtrl && f->liquid != 0) { fabS.prevLiquid = f->liquid; f->liquid = 0; }
    }
    vec3 lp = xfPoint(inverse(e->world), hit.p);
    std::vector<vec3> puff;
    float dt = std::min(io.DeltaTime, .05f);
    if (fabS.tool == 0) {
        if (!fabS.hasGrab) { fabS.grabLocal = lp; fabS.grabWorld = hit.p; fabS.hasGrab = true; }
        vec3 dir = mouseRay(); float tt = std::max(0.f, dot(fabS.grabWorld - ed.cam.p, dir));
        vec3 tl = xfPoint(inverse(e->world), ed.cam.p + dir * tt);
        float k = .4f * fabS.brushStrength * std::clamp(dt * 60.f, .25f, 1.25f);
        fabricPullStep(fabS.st, fabS.graph, fabS.restLen, pi.tear, pi.tearAt * f->strength, f->tearSize, f->ladderLen, fabS.grabLocal, tl, fabS.brushR, k, &puff);
        fabricRecordOp(0, fabS.grabLocal, tl, fabS.brushR, k, f->liquid);
    } else if (fabS.tool == 1) {
        float amt = dt * 2.2f * fabS.brushStrength * (pi.rub == 2 ? 1.4f : 1.f);
        fabricRubStep(fabS.st, lp, fabS.brushR, amt, pi.rub == 2);
        fabricRecordOp(1, lp, lp, fabS.brushR, amt, f->liquid);
    } else if (fabS.tool == 2) {
        float amt = dt * 3.f * fabS.brushStrength * f->flow;
        fabricSoakPaint(fabS.st, lp, fabS.brushR, amt);
        fabricRecordOp(2, lp, lp, fabS.brushR, amt, f->liquid);
    } else {
        float amt = dt * 2.5f * fabS.brushStrength;
        fabricFireStep(fabS.st, lp, fabS.brushR, amt, pi.burn == 1, f->flameSize, fabS.tickN++);
        if (fabS.tickN % 3 == 0) world.burst(hit.p, vec3(0, 1, 0), 2, vec3(1, .55f, .15f), .5f * f->flameSize, .35f, .05f, .6f, -.5f);
        fabricRecordOp(3, lp, lp, fabS.brushR, amt, f->liquid);
    }
    for (auto& pc : puff) world.burst(xfPoint(e->world, pc), vec3(0, .4f, 0), 16, vec3(1, 1, 1), .7f, 1.2f, .05f, 1.f, .35f);
    fabricSoakStep(fabS.st, fabS.graph, pi.absorb * f->flow, f->drying, f->runLen, dt);
    f->dirty = true; fabricEnsure(*e);
}

static void foliagePaint(bool hov, bool giz) {
    if (!folS.active || world.playing) { folS.stroking = false; return; }
    Entity* te = hov ? selTerrainEnt() : nullptr;
    if (!te || ImGui::GetIO().KeyAlt) { if (folS.stroking) { folS.stroking = false; commit(); } return; }
    auto* tc = te->get<CTerrain>();
    auto hit = world.pick(ed.cam.p, mouseRay());
    if (!(hit.hit && hit.ent == te->id)) { if (folS.stroking) { folS.stroking = false; commit(); } return; }
    vec3 lp = xfPoint(inverse(te->world), hit.p);
    brushRingOn = true; brushRingEnt = te->id; brushRingC = lp; brushRingR = folS.radius; brushRingErase = folS.mode == 1;
    if (!(ImGui::IsMouseDown(0) && !giz)) { if (folS.stroking) { folS.stroking = false; commit(); } return; }
    if (!folS.stroking) { folS.stroking = true; folS.painted = 0; folS.erased = 0; folS.hasStamp = false; }
    if (folS.mode == 0) {
        if (!renderer.model(folS.model)) { folS.status = "Could not load foliage model: " + folS.model; folS.statusErr = true; return; }
        vec3 d = lp - folS.lastStamp;
        if (!folS.hasStamp || sqrtf(d.x * d.x + d.z * d.z) > folS.radius * .55f) { foliageStamp(te, tc, foliageFolder(te, true), lp); folS.lastStamp = lp; folS.hasStamp = true; folS.status.clear(); folS.statusErr = false; }
    } else {
        Entity* f = foliageFolder(te, false);
        if (f) { auto kids = f->kids; for (int id : kids) { auto* k = world.get(id); if (!k) continue; vec3 wp = k->world.pos(); vec3 dd = wp - hit.p; if (dd.x * dd.x + dd.z * dd.z <= folS.radius * folS.radius) { world.destroy(id); folS.erased++; } } }
    }
}

// ---- Voxel editor 3D paint (Batch EU): drag on the volume surface to
// paint/erase cells (place = hit cell stepped along the hit normal).
struct VoxSess {
    bool active = false, stroking = false, sliceDirty = false, dirtyStroke = false, hasLast = false, hoverValid = false;
    int mat = 3; // selected material (0 = erase/air)
    int axis = 1, slice = 10; // slice view state (window in editor.cpp)
    int strokeEnt = -1, hoverEnt = -1, hoverCell[3] = {0, 0, 0}, lastCell[3] = {0, 0, 0};
};
static VoxSess voxS;
static Entity* selVoxelEnt() {
    Entity* t = nullptr;
    for (int id : ed.sel) if (auto e = world.get(id); e && e->get<CVoxel>()) t = e;
    if (!t) for (auto& e : world.ents) if (e->get<CVoxel>()) { t = e.get(); break; }
    return t;
}

// ---- Skinning weight painter (Batch EW): drag on a model in bind pose to
// paint one bone's influence (mode add/erase/set), falloff by radius.
// Results persist to <model>.weights.json (applied at load by the runtime).
struct SkinSess {
    bool active = false, stroking = false, showW = true, hoverValid = false;
    int bone = 16, mode = 0, hoverEnt = -1;
    float radius = .12f, strength = .5f;
    vec3 hoverP, lastP; bool hasLast = false;
    char boneFilter[64] = "";
};
static SkinSess skinS;
static Entity* selSkinEnt(Model** outM = nullptr) {
    Entity* t = nullptr;
    for (int id : ed.sel) if (auto e = world.get(id); e && e->get<CModel>()) t = e;
    if (!t) for (auto& e : world.ents) if (e->get<CModel>()) { t = e.get(); break; }
    if (outM) *outM = nullptr;
    if (t && outM) { auto* md = renderer.model(t->get<CModel>()->path); if (md && !md->mesh.cpuV.empty()) *outM = md; }
    return t;
}
static float skinBoneW(const Vertex& v, int bone) { for (int k = 0; k < 4; k++) if (v.j[k] == bone) return v.w[k] / 255.f; return 0; }
static void skinDab(Model* md, vec3 c, float radius, int bone, int mode, float amt) {
    for (auto& v : md->mesh.cpuV) {
        vec3 p{v.p[0], v.p[1], v.p[2]};
        float d = length(p - c); if (d > radius) continue;
        float fall = std::cos(std::min(d / radius, 1.f) * 1.5708f);
        float w[4] = {v.w[0] / 255.f, v.w[1] / 255.f, v.w[2] / 255.f, v.w[3] / 255.f};
        int j[4] = {v.j[0], v.j[1], v.j[2], v.j[3]};
        int slot = -1; float sum = 0;
        for (int k = 0; k < 4; k++) { if (j[k] == bone) slot = k; sum += w[k]; }
        if (sum < .01f) { slot = 0; j[0] = bone; w[0] = 1; w[1] = w[2] = w[3] = 0; sum = 1; }
        float cur = slot >= 0 ? w[slot] : 0;
        float tgt = mode == 0 ? cur + amt * fall : mode == 1 ? cur - amt * fall : cur + (1 - cur) * fall * amt;
        tgt = std::clamp(tgt, 0.f, 1.f);
        if (slot < 0) { if (tgt <= .004f) continue; slot = 0; float mn = 2; for (int k = 0; k < 4; k++) if (w[k] < mn) { mn = w[k]; slot = k; } j[slot] = bone; }
        float others = 0; for (int k = 0; k < 4; k++) if (k != slot) others += w[k];
        w[slot] = tgt;
        if (others > .001f) { float sc = (1 - tgt) / others; for (int k = 0; k < 4; k++) if (k != slot) w[k] *= sc; }
        else if (tgt < .01f) w[slot] = 1;
        for (int k = 0; k < 4; k++) if (w[k] < .004f) { w[k] = 0; }
        int bi = 0; for (int k = 1; k < 4; k++) if (w[k] > w[bi]) bi = k;
        if (w[bi] <= 0) { j[bi] = bone; w[bi] = 1; }
        for (int a = 0; a < 4; a++) for (int b = a + 1; b < 4; b++) if (w[b] > w[a]) { std::swap(w[a], w[b]); std::swap(j[a], j[b]); }
        for (int k = 0; k < 4; k++) { v.j[k] = (uint8_t)j[k]; v.w[k] = uint8_t(std::clamp(w[k], 0.f, 1.f) * 255.f + .5f); }
    }
}
static void skinPaint3D(bool hov, bool giz) {
    auto endStroke = [&]() {
        if (!skinS.stroking) return; skinS.stroking = false; skinS.hasLast = false;
        Model* md = nullptr; selSkinEnt(&md);
        if (md) {
            auto* cm = world.get(skinS.hoverEnt) ? world.get(skinS.hoverEnt)->get<CModel>() : nullptr;
            if (cm && weightsWriteSidecar(cm->path, md->mesh.cpuV)) {
                gpu.waitIdle(); gpu.destroy(md->mesh.vb);
                md->mesh.vb = gpu.upload(md->mesh.cpuV.data(), md->mesh.cpuV.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
                LOGI("[skinw] saved %s", weightsPathFor(cm->path).c_str());
            }
        }
    };
    if (!skinS.active || world.playing || ed.sculpt || folS.active || voxS.active) { endStroke(); skinS.hoverValid = false; return; }
    Model* md = nullptr; Entity* te = hov ? selSkinEnt(&md) : nullptr;
    if (!te || !md || ImGui::GetIO().KeyAlt) { endStroke(); skinS.hoverValid = false; return; }
    auto hit = world.pick(ed.cam.p, mouseRay());
    if (!(hit.hit && hit.ent == te->id)) { endStroke(); skinS.hoverValid = false; return; }
    vec3 lp = xfPoint(inverse(te->world), hit.p);
    skinS.hoverValid = true; skinS.hoverEnt = te->id; skinS.hoverP = hit.p;
    if (!(ImGui::IsMouseDown(0) && !giz)) { endStroke(); return; }
    if (skinS.hasLast && length(lp - skinS.lastP) < skinS.radius * .25f) return;
    skinS.lastP = lp; skinS.hasLast = true; skinS.stroking = true;
    skinDab(md, lp, skinS.radius, skinS.bone, skinS.mode, skinS.strength);
}
static void voxelPaint3D(bool hov, bool giz) {
    auto endStroke = [&]() {
        if (!voxS.stroking) return;
        voxS.stroking = false; voxS.hasLast = false;
        if (auto* se = world.get(voxS.strokeEnt)) if (auto* v = se->get<CVoxel>()) { voxelEncode(*v); voxelEnsure(*se, true); }
        if (voxS.dirtyStroke) { voxS.dirtyStroke = false; commit(); }
    };
    if (!voxS.active || world.playing || ed.sculpt || folS.active || skinS.active) { endStroke(); voxS.hoverValid = false; return; }
    Entity* ve = hov ? selVoxelEnt() : nullptr;
    if (!ve || ImGui::GetIO().KeyAlt) { endStroke(); voxS.hoverValid = false; return; }
    auto* v = ve->get<CVoxel>();
    auto hit = world.pick(ed.cam.p, mouseRay());
    if (!(hit.hit && hit.ent == ve->id) || !voxelData(*v)) { endStroke(); voxS.hoverValid = false; return; }
    vec3 lp = xfPoint(inverse(ve->world), hit.p);
    int c[3]; if (!voxelCellAt(*v, lp, c)) { endStroke(); voxS.hoverValid = false; return; }
    int tc[3] = {c[0], c[1], c[2]};
    if (voxS.mat > 0) {
        vec3 ln = normalize(xfDir(inverse(ve->world), hit.n));
        int ax = 0;
        if (std::fabs(ln.y) > std::fabs(ln.x)) ax = 1;
        if (std::fabs(ln.z) > std::fabs(ln[ax])) ax = 2;
        tc[ax] += ln[ax] >= 0 ? 1 : -1;
    }
    voxS.hoverValid = true; voxS.hoverEnt = ve->id;
    voxS.hoverCell[0] = tc[0]; voxS.hoverCell[1] = tc[1]; voxS.hoverCell[2] = tc[2];
    if (!(ImGui::IsMouseDown(0) && !giz)) { endStroke(); return; }
    if (!voxS.stroking) { voxS.stroking = true; voxS.strokeEnt = ve->id; voxS.dirtyStroke = false; voxS.hasLast = false; }
    if (voxS.hasLast && tc[0] == voxS.lastCell[0] && tc[1] == voxS.lastCell[1] && tc[2] == voxS.lastCell[2]) return;
    voxS.lastCell[0] = tc[0]; voxS.lastCell[1] = tc[1]; voxS.lastCell[2] = tc[2]; voxS.hasLast = true;
    if (voxelSet(*v, tc[0], tc[1], tc[2], voxS.mat)) { voxS.dirtyStroke = true; voxelEnsure(*ve, true); }
}

// ---- Particle/VFX designer session (Batch EV): module-stack editing over
// the fx graph JSON (resolved by fxResolve at runtime).
struct FxModEd { bool on = true; float a = 0, b = 0; };
struct FxSess {
    int entId = -1; std::string graph; bool live = false;
    FxModEd emitter{true, 24, 0}, velocity{true, 2.2f, 1}, lifetime{true, .8f, 0}, sizem{true, .06f, 0}, gravitym{true, 3, 0}, burst{false, 0, 40};
    bool colorOn = true; vec3 color{1, .75f, .35f};
    char pathBuf[128] = "";
};
static FxSess fxS;
static Entity* selVfxEnt() {
    Entity* t = nullptr;
    for (int id : ed.sel) if (auto e = world.get(id); e && e->get<CVfx>()) t = e;
    if (!t) for (auto& e : world.ents) if (e->get<CVfx>()) { t = e.get(); break; }
    return t;
}
void overlayLines() { if (ed.showParticles && fxS.live && !world.playing) world.fxUpdate(std::min(ImGui::GetIO().DeltaTime, .05f)); if (world.playing && !ed.eject) return; posePreviewSubmit();
    if (brushRingOn) if (auto* te = world.get(brushRingEnt)) if (auto* tc = te->get<CTerrain>()) { vec3 prev; vec3 rc{brushRingErase ? 1.f : 1.f, brushRingErase ? .4f : .85f, .3f}; for (int i = 0; i <= 48; i++) { float a = i * PI / 24; vec3 lp{brushRingC.x + std::cos(a) * brushRingR, 0, brushRingC.z + std::sin(a) * brushRingR}; lp.y = terrainHeightAt(*tc, lp.x, lp.z) + .07f; vec3 wp = xfPoint(te->world, lp); if (i) renderer.streak(prev, wp, .035f, rc, 1); prev = wp; } }
    if (ed.safeShow) { auto* fdl = ImGui::GetForegroundDrawList(); std::string sa = cvarGetString("dev.safeArea", "0,0,1,1"); float sx = 0, sy = 0, sw = 1, sh = 1; sscanf(sa.c_str(), "%f,%f,%f,%f", &sx, &sy, &sw, &sh); V2 p0{ed.vpPos.x + sx * ed.vpSize.x, ed.vpPos.y + sy * ed.vpSize.y}; V2 p1{p0.x + sw * ed.vpSize.x, p0.y + sh * ed.vpSize.y}; fdl->AddRect(p0, p1, IM_COL32(80, 220, 255, 230), 0, 0, 2.f); fdl->AddRectFilled({p0.x, p0.y - 16}, {p0.x + 92, p0.y}, IM_COL32(80, 220, 255, 210)); fdl->AddText({p0.x + 4, p0.y - 13}, IM_COL32(0, 30, 40, 255), "SAFE AREA"); }
    if (voxS.hoverValid) if (auto* ve = world.get(voxS.hoverEnt)) if (auto* vc = ve->get<CVoxel>()) { vec3 mn{-vc->gx * vc->cell * .5f + voxS.hoverCell[0] * vc->cell, voxS.hoverCell[1] * vc->cell, -vc->gz * vc->cell * .5f + voxS.hoverCell[2] * vc->cell}; vec3 mx = mn + vec3(vc->cell); uint32_t hcol = rgba(1.f, voxS.mat == 0 ? .35f : .9f, .35f, 1); auto P = [&](int i2) { return xfPoint(ve->world, {(i2 & 1) ? mx.x : mn.x, (i2 & 2) ? mx.y : mn.y, (i2 & 4) ? mx.z : mn.z}); }; const int E12[12][2] = {{0, 1}, {0, 2}, {0, 4}, {1, 3}, {1, 5}, {2, 3}, {2, 6}, {3, 7}, {4, 5}, {4, 6}, {5, 7}, {6, 7}}; for (auto& e2 : E12) renderer.line(P(e2[0]), P(e2[1]), hcol); }
    if (ed.showParticles) if (auto* ve2 = selVfxEnt()) if (auto* fx2 = ve2->get<CVfx>()) { json fj2 = json::parse(readText(fx2->graph), nullptr, false); if (!fj2.is_object()) fj2 = json::object(); FxParams P2 = fxResolve(*fx2, fj2); vec3 o2 = ve2->world.pos(); uint32_t gc = rgba(P2.color.x, P2.color.y, P2.color.z, 1); float hgt = std::min(P2.speed * P2.life * .8f, 6.f); renderer.line(o2, o2 + vec3(0, hgt, 0), gc, true); for (int k = 0; k < 4; k++) { float an = k * 1.5708f + .785f; renderer.line(o2, o2 + vec3(std::cos(an) * P2.spread * hgt * .7f, hgt, std::sin(an) * P2.spread * hgt * .7f), gc, true); } float rr = std::max(P2.size * 8, .2f); for (int k = 0; k < 16; k++) { float a1 = k * .3927f, a2 = a1 + .3927f; renderer.line(o2 + vec3(std::cos(a1) * rr, 0, std::sin(a1) * rr), o2 + vec3(std::cos(a2) * rr, 0, std::sin(a2) * rr), gc, true); } float gl = std::clamp(std::fabs(P2.gravity) * .35f, 0.f, 3.f); if (gl > .01f) renderer.line(o2, o2 + vec3(0, P2.gravity >= 0 ? -gl : gl, 0), P2.gravity >= 0 ? rgba(1, .5f, .25f, 1) : rgba(.4f, .8f, 1, 1), true); }
    if (ed.showSkinW && skinS.showW) { Model* smd = nullptr; if (auto* se2 = selSkinEnt(&smd)) { int stride = std::max(1, (int)smd->mesh.cpuV.size() / 6000); float sc2 = length(xfDir(se2->world, vec3(1, 0, 0))); for (size_t vi = 0; vi < smd->mesh.cpuV.size(); vi += stride) { float wb = skinBoneW(smd->mesh.cpuV[vi], skinS.bone); vec3 wp2 = xfPoint(se2->world, smd->mesh.cpuP[vi]); renderer.sprite(wp2, std::max(skinS.radius * .09f * sc2, .006f), {wb, .12f + .1f * (1 - wb), 1 - wb}, .35f + .6f * wb); } } }
    if (skinS.hoverValid) { vec3 sc3 = ed.cam.r(), su3 = ed.cam.u(); float rr3 = skinS.radius; if (auto* he = world.get(skinS.hoverEnt)) rr3 *= std::max(length(xfDir(he->world, vec3(1, 0, 0))), .001f); vec3 prev3; for (int i = 0; i <= 32; i++) { float a = i * .19635f; vec3 pt = skinS.hoverP + (sc3 * std::cos(a) + su3 * std::sin(a)) * rr3; if (i) renderer.streak(prev3, pt, .02f, vec3(1, .55f, .2f), 1); prev3 = pt; } }
    for (int i : ed.sel) if (auto e = world.get(i); e && e->get<CCloth>()) clothDebug(*e);
    for (auto& e : world.ents) if (e->get<CPath>()) { auto s = splineOf(*e); if (s.p.size() < 2) continue; vec3 prev = s.pointAt(0); for (int i = 1; i <= 48; i++) { vec3 cur = s.pointAt(i / 48.f); renderer.streak(prev, cur, .025f, vec3(.2f, .85f, .75f), 1); prev = cur; } for (auto& pt : s.p) renderer.streak(pt + vec3(-.09f, 0, 0), pt + vec3(.09f, 0, 0), .03f, vec3(1, .7f, .3f), 1); } if (ed.grid) { vec3 c{std::round(ed.cam.p.x), .002f, std::round(ed.cam.p.z)}; int R = std::clamp(int(ed.cam.p.y * 3) + 24, 24, 180); for (int i = -R; i <= R; i++) { float fd = 1.f - std::pow(std::fabs((float)i) / R, 2.f) * .85f; bool M = std::fmod(std::fabs(c.x + i), 10.f) < .1f, N = std::fmod(std::fabs(c.z + i), 10.f) < .1f; renderer.line({c.x + i, .002f, c.z - R}, {c.x + i, .002f, c.z + R}, rgba(1, 1, 1, (M ? .17f : .055f) * fd)); renderer.line({c.x - R, .002f, c.z + i}, {c.x + R, .002f, c.z + i}, rgba(1, 1, 1, (N ? .17f : .055f) * fd)); } } if (ed.wire) for (int id : ed.sel) if (auto e = world.get(id)) outline(*e);
    if (ed.wire) { static MaterialGpu hullMat; static bool hullOk = false; if (!hullOk) { MaterialPush p; p.base = {1, .52f, .16f, 1}; p.shading = 5; hullMat = renderer.material("", "", "", p); hullOk = true; }
        for (int id : ed.sel) if (auto e = world.get(id)) { vec3 lo, hi; world.bounds(*e, lo, hi); float hw = std::clamp(length(hi - lo) * .02f, .008f, .2f);
            if (auto md = e->get<CModel>()) if (auto g = renderer.model(md->path)) { InstanceData i; i.model = e->world; i.tint = {1, 1, 1, 1}; i.misc = {-1, 0, e->flash, hw}; if (auto a = e->get<CAnimator>(); a && a->palette.size() == g->joints.size() && !a->palette.empty()) { i.misc.x = (float)renderer.joints(a->palette); i.misc.y = a->blink; } for (size_t si = 0; si < g->mesh.subs.size(); si++) renderer.hull(&g->mesh, (int)si, &hullMat, i); }
            else if (auto m = e->get<CMesh>()) { auto* g = m->gen ? &m->gen->mesh : renderer.shape(m->shape); InstanceData i; i.model = e->world; i.tint = {1, 1, 1, 1}; i.misc = {-1, 0, e->flash, hw}; renderer.hull(g, 0, &hullMat, i); } } } }
}
