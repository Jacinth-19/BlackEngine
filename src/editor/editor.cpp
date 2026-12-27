// Black Editor - panels, menus, main loop. The viewport lives in viewport.inl.
#include "editor/state.h"
#include "runtime/voxel.h"
#include "editor/viewport.inl"
#include "runtime/aiassist.h"
#include "runtime/savegame.h"
#include "runtime/gi.h" /* Batch FD: giStats for Jobs & Memory */
#include "runtime/cvar.h"
void fhLuaEval(const std::string& code); /* script.cpp */
#include <sstream>
#include <cstdio>
namespace blk {
static void findRefs(const std::string& rel); // Batch FH: inspector Referenced By
// Batch EO: rebindable editor shortcuts. Bindings persist in UserSettings.keys as
// chord lists ("Ctrl+Shift+S;Alt+F4"); empty string = explicitly unbound.
struct KeyAction { const char* id; const char* label; const char* def; };
static const KeyAction KEYACTIONS[] = {
    {"playToggle", "Play / Stop", "Ctrl+P"}, {"eject", "Camera: play / edit toggle", "F8"}, {"palette", "Command palette", "Ctrl+K"},
    {"save", "Save level", "Ctrl+S"}, {"saveAs", "Save level as...", "Ctrl+Shift+S"},
    {"undo", "Undo", "Ctrl+Z"}, {"redo", "Redo", "Ctrl+Y;Ctrl+Shift+Z"},
    {"duplicate", "Duplicate", "Ctrl+D"}, {"selectAll", "Select all", "Ctrl+A"},
    {"copy", "Copy", "Ctrl+C"}, {"cut", "Cut", "Ctrl+X"}, {"paste", "Paste", "Ctrl+V"},
    {"bookmark1", "Camera bookmark 1", "Ctrl+1"}, {"bookmark2", "Camera bookmark 2", "Ctrl+2"}, {"bookmark3", "Camera bookmark 3", "Ctrl+3"}, {"bookmark4", "Camera bookmark 4", "Ctrl+4"},
    {"gizmoToggle", "Toggle gizmo", "Q"}, {"toolMove", "Move tool", "W;1"}, {"toolRotate", "Rotate tool", "E;2"}, {"toolScale", "Scale tool", "R;3"},
    {"gizmoLocal", "Gizmo local / world", "X"}, {"grid", "Toggle grid", "G"}, {"focus", "Frame selection", "F"}, {"rename", "Rename entity", "F2"},
    {"delete", "Delete selection", "Delete;Backspace"},
};
static const std::pair<const char*, ImGuiKey> SPECKEYS[] = {
    {"F1", ImGuiKey_F1}, {"F2", ImGuiKey_F2}, {"F3", ImGuiKey_F3}, {"F4", ImGuiKey_F4}, {"F5", ImGuiKey_F5}, {"F6", ImGuiKey_F6}, {"F7", ImGuiKey_F7}, {"F8", ImGuiKey_F8}, {"F9", ImGuiKey_F9}, {"F10", ImGuiKey_F10}, {"F11", ImGuiKey_F11}, {"F12", ImGuiKey_F12},
    {"Space", ImGuiKey_Space}, {"Tab", ImGuiKey_Tab}, {"Backspace", ImGuiKey_Backspace}, {"Delete", ImGuiKey_Delete}, {"Insert", ImGuiKey_Insert}, {"Home", ImGuiKey_Home}, {"End", ImGuiKey_End}, {"PageUp", ImGuiKey_PageUp}, {"PageDown", ImGuiKey_PageDown},
    {"Left", ImGuiKey_LeftArrow}, {"Right", ImGuiKey_RightArrow}, {"Up", ImGuiKey_UpArrow}, {"Down", ImGuiKey_DownArrow},
    {"Grave", ImGuiKey_GraveAccent}, {"Minus", ImGuiKey_Minus}, {"Equal", ImGuiKey_Equal}, {"LeftBracket", ImGuiKey_LeftBracket}, {"RightBracket", ImGuiKey_RightBracket},
    {"Semicolon", ImGuiKey_Semicolon}, {"Apostrophe", ImGuiKey_Apostrophe}, {"Comma", ImGuiKey_Comma}, {"Period", ImGuiKey_Period}, {"Slash", ImGuiKey_Slash}, {"Backslash", ImGuiKey_Backslash},
    {"Keypad0", ImGuiKey_Keypad0}, {"Keypad1", ImGuiKey_Keypad1}, {"Keypad2", ImGuiKey_Keypad2}, {"Keypad3", ImGuiKey_Keypad3}, {"Keypad4", ImGuiKey_Keypad4}, {"Keypad5", ImGuiKey_Keypad5}, {"Keypad6", ImGuiKey_Keypad6}, {"Keypad7", ImGuiKey_Keypad7}, {"Keypad8", ImGuiKey_Keypad8}, {"Keypad9", ImGuiKey_Keypad9},
    {"KeypadEnter", ImGuiKey_KeypadEnter}, {"KeypadMultiply", ImGuiKey_KeypadMultiply}, {"KeypadDivide", ImGuiKey_KeypadDivide}, {"KeypadAdd", ImGuiKey_KeypadAdd}, {"KeypadSubtract", ImGuiKey_KeypadSubtract}, {"KeypadDecimal", ImGuiKey_KeypadDecimal}, {"KeypadEqual", ImGuiKey_KeypadEqual},
};
static ImGuiKey keyByName(const std::string& n) {
    if (n.size() == 1) { char c = n[0]; if (c >= 'A' && c <= 'Z') return (ImGuiKey)(ImGuiKey_A + (c - 'A')); if (c >= 'a' && c <= 'z') return (ImGuiKey)(ImGuiKey_A + (c - 'a')); if (c >= '0' && c <= '9') return (ImGuiKey)(ImGuiKey_0 + (c - '0')); }
    for (auto& p : SPECKEYS) if (n == p.first) return p.second;
    return ImGuiKey_None;
}
static std::string nameOfKey(ImGuiKey k) {
    if (k >= ImGuiKey_A && k <= ImGuiKey_Z) return std::string(1, char('A' + (k - ImGuiKey_A)));
    if (k >= ImGuiKey_0 && k <= ImGuiKey_9) return std::string(1, char('0' + (k - ImGuiKey_0)));
    for (auto& p : SPECKEYS) if (k == p.second) return p.first;
    return "";
}
static bool parseChord(const std::string& s, ImGuiKey& k, bool& c, bool& sh, bool& a) {
    c = sh = a = false; k = ImGuiKey_None; size_t at = 0;
    while (at <= s.size()) { size_t plus = s.find('+', at); std::string tok = s.substr(at, plus == std::string::npos ? std::string::npos : plus - at);
        if (tok == "Ctrl") c = true; else if (tok == "Shift") sh = true; else if (tok == "Alt") a = true; else if (tok == "Super") a = true;
        else { k = keyByName(tok); if (k == ImGuiKey_None) return false; }
        if (plus == std::string::npos) break; at = plus + 1; }
    return k != ImGuiKey_None;
}
static std::string bindingOf(const char* id) {
    auto it = userSettings.keys.find(id); if (it != userSettings.keys.end()) return it->second;
    for (auto& a : KEYACTIONS) if (!strcmp(a.id, id)) return a.def;
    return "";
}
static std::string firstChord(const std::string& s) { size_t p = s.find(';'); return p == std::string::npos ? s : s.substr(0, p); }
static bool gCapturingKey = false;
static int eoCapAction = -1; /* Batch EO: shortcut capture state (file scope so it resets when the window closes) */
static bool act(const char* id) {
    if (gCapturingKey) return false;
    std::string b = bindingOf(id); if (b.empty()) return false;
    auto& io = ImGui::GetIO(); size_t at = 0;
    while (at <= b.size()) { size_t semi = b.find(';', at); std::string one = b.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
        ImGuiKey k; bool c, sh, al;
        if (parseChord(one, k, c, sh, al) && io.KeyCtrl == c && io.KeyShift == sh && io.KeyAlt == al && ImGui::IsKeyPressed(k, false)) return true;
        if (semi == std::string::npos) break; at = semi + 1; }
    return false;
}
static void setBinding(const char* id, const std::string& chord) { userSettings.keys[id] = chord; userSettings.save(); }
void editorStyle() { if (const char* et = getenv("BLACK_EDITOR_THEME")) ed.theme = !strcmp(et, "light") ? 1 : 0; auto& io = ImGui::GetIO(); io.ConfigFlags |= ImGuiConfigFlags_DockingEnable; io.ConfigWindowsMoveFromTitleBarOnly = true; io.ConfigDragClickToInputText = true; auto& s = ImGui::GetStyle(); if (ed.theme == 1) ImGui::StyleColorsLight(); else ImGui::StyleColorsDark(); s.WindowRounding = 8; s.ChildRounding = 6; s.FrameRounding = 5; s.PopupRounding = 8; s.GrabRounding = 4; s.TabRounding = 0; s.ScrollbarRounding = 4; s.ScrollbarSize = 9; s.WindowBorderSize = 0; s.ChildBorderSize = 0; s.FrameBorderSize = 0; s.PopupBorderSize = 1; s.TabBorderSize = 0; s.TabBarBorderSize = 0; s.TabBarOverlineSize = 0; s.DockingSeparatorSize = 2; s.WindowPadding = {10, 8}; s.FramePadding = {8, 4}; s.ItemSpacing = {8, 5}; s.ItemInnerSpacing = {6, 4}; s.IndentSpacing = 14; s.WindowMenuButtonPosition = ImGuiDir_None; s.DockingNodeHasCloseButton = false; s.SeparatorTextBorderSize = 1; s.WindowTitleAlign = {.02f, .5f};
    auto S = [&](int i, uint32_t r, float a = 1) { s.Colors[i] = ImGui::ColorConvertU32ToFloat4(C(r, a)); }; struct PalTab { int i; uint32_t c; }; PalTab t[] = {{ImGuiCol_Text, 0xdededf}, {ImGuiCol_TextDisabled, 0x7d7d80}, {ImGuiCol_WindowBg, 0x111112}, {ImGuiCol_PopupBg, 0x1a1a1c}, {ImGuiCol_Border, 0x2c2c2f}, {ImGuiCol_FrameBg, 0x1e1e20}, {ImGuiCol_FrameBgHovered, 0x28282b}, {ImGuiCol_FrameBgActive, 0x303034}, {ImGuiCol_TitleBg, 0x0b0b0c}, {ImGuiCol_TitleBgActive, 0x0b0b0c}, {ImGuiCol_TitleBgCollapsed, 0x0b0b0c}, {ImGuiCol_ScrollbarGrab, 0x3a3a3d}, {ImGuiCol_ScrollbarGrabHovered, 0x4a4a4e}, {ImGuiCol_ScrollbarGrabActive, 0x5a5a5e}, {ImGuiCol_CheckMark, 0xf0f0f2}, {ImGuiCol_SliderGrab, 0x6a6a70}, {ImGuiCol_SliderGrabActive, 0x8a8a90}, {ImGuiCol_Button, 0x242426}, {ImGuiCol_ButtonHovered, 0x313134}, {ImGuiCol_ButtonActive, 0x3c3c40}, {ImGuiCol_Header, 0x2b2b2e}, {ImGuiCol_HeaderHovered, 0x252528}, {ImGuiCol_HeaderActive, 0x343438}, {ImGuiCol_Separator, 0x232325}, {ImGuiCol_SeparatorHovered, 0x46464a}, {ImGuiCol_SeparatorActive, 0x5a5a60}, {ImGuiCol_Tab, 0x0b0b0c}, {ImGuiCol_TabHovered, 0x1c1c1e}, {ImGuiCol_TabSelected, 0x111112}, {ImGuiCol_TabDimmed, 0x0b0b0c}, {ImGuiCol_TabDimmedSelected, 0x111112}, {ImGuiCol_DockingEmptyBg, 0x0b0b0c}, {ImGuiCol_DragDropTarget, 0x9fd668}, {ImGuiCol_TextSelectedBg, 0x3c5f8a}}; PalTab lt[] = {{ImGuiCol_Text, 0x1c1c1e}, {ImGuiCol_TextDisabled, 0x8e8e93}, {ImGuiCol_WindowBg, 0xededee}, {ImGuiCol_PopupBg, 0xf7f7f8}, {ImGuiCol_Border, 0xc6c6cb}, {ImGuiCol_FrameBg, 0xffffff}, {ImGuiCol_FrameBgHovered, 0xe2e2e6}, {ImGuiCol_FrameBgActive, 0xc9c9d1}, {ImGuiCol_TitleBg, 0xd9d9de}, {ImGuiCol_TitleBgActive, 0xd9d9de}, {ImGuiCol_TitleBgCollapsed, 0xd9d9de}, {ImGuiCol_ScrollbarGrab, 0xb4b4ba}, {ImGuiCol_ScrollbarGrabHovered, 0x9c9ca4}, {ImGuiCol_ScrollbarGrabActive, 0x8a8a92}, {ImGuiCol_CheckMark, 0x1c1c1e}, {ImGuiCol_SliderGrab, 0x6a6a72}, {ImGuiCol_SliderGrabActive, 0x4a4a52}, {ImGuiCol_Button, 0xe3e3e7}, {ImGuiCol_ButtonHovered, 0xd1d1d7}, {ImGuiCol_ButtonActive, 0xb5b5bf}, {ImGuiCol_Header, 0xdcdce2}, {ImGuiCol_HeaderHovered, 0xcacad2}, {ImGuiCol_HeaderActive, 0xaeaeb8}, {ImGuiCol_Separator, 0xd0d0d5}, {ImGuiCol_SeparatorHovered, 0xa9a9b2}, {ImGuiCol_SeparatorActive, 0x8e8e96}, {ImGuiCol_Tab, 0xd9d9de}, {ImGuiCol_TabHovered, 0xc6c6cd}, {ImGuiCol_TabSelected, 0xededee}, {ImGuiCol_TabDimmed, 0xd9d9de}, {ImGuiCol_TabDimmedSelected, 0xededee}, {ImGuiCol_DockingEmptyBg, 0xd9d9de}, {ImGuiCol_DragDropTarget, 0x3f9d62}, {ImGuiCol_TextSelectedBg, 0x9fc3e8}}; PalTab* tab = ed.theme == 1 ? lt : t; int tn = ed.theme == 1 ? int(sizeof(lt) / sizeof(lt[0])) : int(sizeof(t) / sizeof(t[0])); for (int ti = 0; ti < tn; ti++) S(tab[ti].i, tab[ti].c); for (int i : {ImGuiCol_ChildBg, ImGuiCol_ScrollbarBg, ImGuiCol_ResizeGrip, ImGuiCol_NavCursor}) S(i, 0, 0); S(ImGuiCol_DockingPreview, 0x3f9d62, .5f); S(ImGuiCol_ModalWindowDimBg, 0, .45f); applyThemeColors(); ImGui::GetIO().FontGlobalScale = ed.uiScale; }
// ---- hierarchy ---------------------------------------------------------------------------------------------
static void row(Entity& e, int depth, bool flat) {
    auto L = lookOf(e); auto d = ImGui::GetWindowDrawList(); ImGui::PushID(e.id); V2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = 22, x = p.x + 6 + depth * 14; bool s = isSel(e.id); bool click = ImGui::InvisibleButton("r", {std::max(10.f, w), h}); bool hov = ImGui::IsItemHovered(); if (ed.scrollTo == e.id) { ImGui::SetScrollHereY(); ed.scrollTo = 0; } if (s || hov) d->AddRectFilled(p, {p.x + w, p.y + h}, s ? cSelRow : cHoverRow, 4); if (depth && !flat) { d->AddLine({x - 8, p.y - 2}, {x - 8, p.y + h / 2}, cGuide); d->AddLine({x - 8, p.y + h / 2}, {x - 2, p.y + h / 2}, cGuide); }
    float ty = p.y + (h - ImGui::GetFontSize()) / 2; bool kids = !flat && !e.kids.empty(); if (kids) d->AddText(ui.regular, 11, {x - 1, p.y + 4}, GREY, e.open ? PH_CARET_DOWN : PH_CARET_RIGHT); float a = e.visible && !e.isTemplate ? 1.f : .4f; auto fade = [&](ImU32 c) { return (c & 0xffffff) | ImU32((c >> 24) * a) << 24; }; d->PushClipRect(p, {p.x + w - 4, p.y + h}, true); d->AddText({x + 14, ty}, fade(L.col), L.icon); if (ed.renaming == e.id) { ImGui::SetCursorScreenPos({x + 32, p.y + 1}); ImGui::SetNextItemWidth(170); static int renFocusId = 0; if (renFocusId != e.id) { renFocusId = e.id; ImGui::SetKeyboardFocusHere(); }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { ed.renaming = 0; renFocusId = 0; }
        else { bool ent = ImGui::InputText("##rn", ed.renameBuf, sizeof ed.renameBuf, ImGuiInputTextFlags_EnterReturnsTrue); if (ent || ImGui::IsItemDeactivatedAfterEdit()) { if (ed.renameBuf[0] && std::string(ed.renameBuf) != e.name) { e.name = ed.renameBuf; commit(); } ed.renaming = 0; renFocusId = 0; } } }
    else d->AddText({x + 34, ty}, fade(TXT), e.name.c_str());
    float nx = x + 34 + ImGui::CalcTextSize(e.name.c_str()).x + 7; if (e.isTemplate) L.note = "template"; if (L.note != e.name) d->AddText({nx, ty}, fade(DIM), L.note.c_str()); d->PopClipRect();
    if (click) { auto& io = ImGui::GetIO(); if (kids && io.MousePos.x < x + 13) e.open = !e.open; else if (io.KeyCtrl) { if (s) ed.sel.erase(std::find(ed.sel.begin(), ed.sel.end(), e.id)); else ed.sel.push_back(e.id); } else ed.sel = {e.id}; } if (hov && ImGui::IsMouseDoubleClicked(0)) focus();
    if (ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("ENT", &e.id, 4); ImGui::Text("%s %s", L.icon, e.name.c_str()); ImGui::EndDragDropSource(); } if (ImGui::BeginDragDropTarget()) { if (auto pl = ImGui::AcceptDragDropPayload("ENT")) { world.reparent(*(int*)pl->Data, e.id); e.open = true; commit(); } ImGui::EndDragDropTarget(); }
    bool gone = false; if (ImGui::BeginPopupContextItem("ctx")) { if (!isSel(e.id)) ed.sel = {e.id}; if (ImGui::MenuItem(PH_CROSSHAIR "  Focus", "F")) focus(); if (ImGui::MenuItem(e.visible ? PH_EYE_SLASH "  Hide" : PH_EYE "  Show")) { e.visible = !e.visible; commit(); } if (ImGui::MenuItem(PH_STAMP "  Template (spawned by scripts)", nullptr, e.isTemplate)) { e.isTemplate = !e.isTemplate; commit(); } if (ImGui::MenuItem(PH_PENCIL_SIMPLE "  Rename", "F2")) { ed.renaming = e.id; snprintf(ed.renameBuf, sizeof ed.renameBuf, "%s", e.name.c_str()); }
    { auto* rt = prefabRootOf(&e); if (!rt) { if (ImGui::MenuItem(PH_PACKAGE "  Create Prefab...")) { ed.prefabNewOpen = true; ed.prefabNewId = e.id; snprintf(ed.prefabName, sizeof ed.prefabName, "%s", e.name.c_str()); } } else { bool isRoot = e.get<CPrefab>() != nullptr; if (ImGui::MenuItem(PH_PACKAGE "  Edit Prefab")) prefabQueue("open", rt->id); if (ImGui::MenuItem(PH_FLOPPY_DISK "  Apply to Prefab")) prefabQueue("apply", rt->id); if (ImGui::MenuItem(PH_ARROW_COUNTER_CLOCKWISE "  Revert Instance")) { prefabQueue("revert", rt->id); gone = true; } if (isRoot && ImGui::MenuItem(PH_X "  Unpack Prefab")) prefabQueue("unpack", rt->id); } }
    if (ImGui::MenuItem(PH_COPY "  Copy", "Ctrl+C")) { ed.clipId = e.id; LOGI("copied %s", e.name.c_str()); }
    if (ImGui::MenuItem(PH_SCISSORS "  Cut", "Ctrl+X")) { if (auto* nc = world.clone(e.id, e.parent)) ed.clipId = nc->id; world.destroy(e.id); commit(); gone = true; }
    if (ed.clipId && world.get(ed.clipId) && ImGui::MenuItem(PH_CLIPBOARD_TEXT "  Paste as child", "Ctrl+V")) { if (auto* ne = world.clone(ed.clipId, e.id)) { ed.sel = {ne->id}; commit(); } gone = true; }
    if (e.parent && ImGui::MenuItem(PH_ARROW_ELBOW_LEFT_UP "  Move to top level")) { world.reparent(e.id, 0); commit(); gone = true; } else if (ImGui::MenuItem(PH_COPY "  Duplicate", "Ctrl+D")) { duplicate(); gone = true; } else if (ImGui::MenuItem(PH_PLUS "  Add child")) { e.open = true; spawn("Empty", {}, {}, e.id); commit(); gone = true; } else { ImGui::Separator(); if (ImGui::MenuItem(PH_TRASH "  Delete", "Del")) { gone = true; removeSel(); } } ImGui::EndPopup(); }
    ImGui::PopID(); if (gone || !kids || !e.open) return; auto ks = e.kids; for (int k : ks) if (auto c = world.get(k)) row(*c, depth + 1, false);
}
static void hierarchy() { if (ImGui::Begin(PH_LIST "  Hierarchy###Hierarchy")) { ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##s", "Search", ed.hSearch, sizeof ed.hSearch); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, V2(8, 2)); ImGui::PushStyleColor(ImGuiCol_ChildBg, cChildBg); ImGui::BeginChild("tree", {0, 0}); ImGui::Dummy({1, 1}); std::vector<int> roots; bool f = ed.hSearch[0];
        if (f) { for (auto& e : world.ents) if (match(e->name, ed.hSearch) || match(lookOf(*e).note, ed.hSearch)) roots.push_back(e->id); for (int i : roots) if (auto e = world.get(i)) row(*e, 0, f); }
        else if (ed.scenes.size() > 1) {
            for (int si = 0; si < (int)ed.scenes.size(); si++) {
                auto& sc = ed.scenes[si]; roots.clear();
                for (auto& e : world.ents) if (!world.get(e->parent) && sceneOfId(e->id) == si) roots.push_back(e->id);
                if (roots.empty()) continue;
                ImGui::PushID(si);
                if (si == ed.activeScene) ImGui::PushStyleColor(ImGuiCol_Button, TEAL);
                if (ImGui::Button((std::string(si == ed.activeScene ? "> " : "  ") + fs::path(sc.path).filename().string() + (sc.dirty ? " *" : "")).c_str(), {-1, 0})) { ed.activeScene = si; world.levelPath = sc.path; }
                if (si == ed.activeScene) ImGui::PopStyleColor();
                for (int i : roots) if (auto e = world.get(i)) row(*e, 0, f);
                ImGui::PopID();
            }
        }
        else { for (auto& e : world.ents) if (!world.get(e->parent)) roots.push_back(e->id); for (int i : roots) if (auto e = world.get(i)) row(*e, 0, f); }
        ImGui::InvisibleButton("rest", {std::max(10.f, ImGui::GetContentRegionAvail().x), std::max(24.f, ImGui::GetContentRegionAvail().y)}); if (ImGui::IsItemClicked()) ed.sel.clear(); if (ImGui::BeginDragDropTarget()) { if (auto pl = ImGui::AcceptDragDropPayload("ENT")) { world.reparent(*(int*)pl->Data, 0); commit(); } ImGui::EndDragDropTarget(); } ImGui::EndChild(); ImGui::PopStyleColor(); ImGui::PopStyleVar(); } ImGui::End(); }
// ---- inspector ---------------------------------------------------------------------------------------------
static const float LABEL = 112;
// Three number fields, each with its axis on a coloured tab: X red, Y green, Z blue, the colours of the gizmo.
static bool axes(vec3& v) {
    static const char* N[] = {"X", "Y", "Z"}; static const uint32_t K[] = {0xd9534a, 0x6fae3f, 0x4585e0}; auto d = ImGui::GetWindowDrawList(); float gap = 4, tab = 15, w = std::floor((ImGui::GetContentRegionAvail().x - 2 * gap) / 3); bool ch = false; ImGui::BeginGroup();
    for (int i = 0; i < 3; i++) { if (i) ImGui::SameLine(0, gap); V2 p = ImGui::GetCursorScreenPos(); float h = ImGui::GetFrameHeight(); ImGui::PushID(i); ImGui::SetCursorScreenPos({p.x + tab, p.y}); ImGui::SetNextItemWidth(w - tab); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, V2(3, ImGui::GetStyle().FramePadding.y)); ch |= ImGui::DragFloat("##a", &v[i], .01f, 0, 0, "%.4g"); if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW); ImGui::PopStyleVar(); d->AddRectFilled(p, {p.x + tab + 4, p.y + h}, C(0x1e1e20), 5); d->AddRectFilled(p, {p.x + tab, p.y + h}, C(K[i]), 5, ImDrawFlags_RoundCornersLeft); V2 z = ui.semi->CalcTextSizeA(12, 1e9f, 0, N[i]); d->AddText(ui.semi, 12, {p.x + (tab - z.x) / 2, p.y + (h - z.y) / 2}, C(0xffffff), N[i]); ImGui::PopID(); }
    ImGui::EndGroup(); return ch; }
struct InspV : Visitor {
    const char* flt; bool changed = false; explicit InspV(const char* f_) : flt(f_) {} bool begin(const char* k) { if (!match(k, flt)) return false; ImGui::PushID(k); ImGui::AlignTextToFramePadding(); textC(C(0xb9b9bc), k); ImGui::SameLine(LABEL); ImGui::SetNextItemWidth(-1); return true; } void end(bool now_ = false) { if (now_ || ImGui::IsItemDeactivatedAfterEdit()) changed = true; ImGui::PopID(); }
    void f(const char* k, bool& v) override { if (begin(k)) end(ImGui::Checkbox("##v", &v)); } void f(const char* k, float& v, float lo, float hi, float st) override { if (!begin(k)) return; bool lim = lo != 0 || hi != 0; ImGui::DragFloat("##v", &v, st, lo, lim ? hi : 0, "%.4g", lim ? ImGuiSliderFlags_AlwaysClamp : 0); end(); } void f(const char* k, int& v, const char* const* n, int c) override { if (begin(k)) end(ImGui::Combo("##v", &v, n, c)); } void f(const char* k, int& v) override { if (begin(k)) end(ImGui::DragInt("##v", &v, 1.f)); }
    void f(const char* k, vec3& v, bool col) override { if (!begin(k)) return; vec3 shown = v; for (int i = 0; i < 3; i++) if (std::fabs(shown[i]) < 1e-4f) shown[i] = 0; if (col) ImGui::ColorEdit3("##v", &v.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs); else if (axes(shown)) v = shown; end(); }
    void f(const char* k, std::string& v, const char* as) override { if (!begin(k)) return; ImGui::InputText("##v", &v); bool ch = ImGui::IsItemDeactivatedAfterEdit(); if (*as && ImGui::BeginDragDropTarget()) { if (auto p = ImGui::AcceptDragDropPayload("ASSET")) { std::string s = (char*)p->Data; if (!strcmp(as, "tex")) { auto u = s.rfind('_'); if (ends(s, ".btex") && u != std::string::npos) { v = fs::path(s.substr(0, u)).filename().string(); ch = true; } } else if (ends(s, as)) { v = s; ch = true; } } ImGui::EndDragDropTarget(); } end(ch); } void f(const char* k, std::vector<int>& v, const char* as) override {
        if (!begin(k)) return;
        int gw = 0, gh = 0; if (as && strncmp(as, "tilegrid:", 9) == 0) { const char* s = as + 9; gw = atoi(s); const char* xx = strchr(s, 'x'); if (xx) gh = atoi(xx + 1); }
        bool ch = false;
        ImGui::NewLine();
        ImGui::TextUnformatted("Brush"); ImGui::SameLine(); ImGui::SetNextItemWidth(80); ImGui::DragInt("##tilebrush", &ed.tileBrush, 1.f, 0, 100000);
        ImGui::SameLine(); if (ImGui::Button("Fill")) { for (auto& t2 : v) t2 = ed.tileBrush; ch = true; }
        ImGui::SameLine(); if (ImGui::Button("Clear")) { for (auto& t2 : v) t2 = 0; ch = true; }
        if (gw > 0 && gh > 0 && (int)v.size() == gw * gh) {
            float avail = ImGui::GetContentRegionAvail().x; float cell = std::clamp(avail / std::max(gw, 1), 15.f, 30.f);
            for (int cy2 = 0; cy2 < gh; cy2++) { for (int cx2 = 0; cx2 < gw; cx2++) { int idx = cy2 * gw + cx2; uint32_t raw = (uint32_t)v[idx]; char lb[16]; snprintf(lb, sizeof lb, "%s", (raw & 0x1FFFFFFFu) ? std::to_string(raw & 0x1FFFFFFFu).c_str() : ".");
                ImGui::PushID(idx);
                if (raw & 0x1FFFFFFFu) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.25f, .45f, .3f, 1));
                bool clickedCell = ImGui::Button(lb, {cell, cell * .8f}); if (clickedCell) { if (ImGui::GetIO().KeyAlt) { v[idx] = 0; } else { v[idx] = ed.tileBrush; } ch = true; }
                if (raw & 0x1FFFFFFFu) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(1)) { v[idx] = 0; ch = true; }
                ImGui::PopID(); if (cx2 + 1 < gw) ImGui::SameLine(0, 2); } }
            textC(DIM, (std::to_string(gw) + "x" + std::to_string(gh) + " tiles (click = brush; brush 0 erases)").c_str());
        } else textC(DIM, "Set Grid W/H to match the tile count to edit here");
        end(ch);
    } };
static bool section(const char* icon, ImU32 col, const char* name, bool* close, bool open = true) { ImGui::PushID(name); auto st = ImGui::GetStateStorage(); auto id = ImGui::GetID("o"); bool o = st->GetBool(id, open); V2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x; auto d = ImGui::GetWindowDrawList(); if (ImGui::InvisibleButton("h", {close ? w - 24 : w, 22})) st->SetBool(id, o = !o); d->AddRectFilled(p, {p.x + w, p.y + 22}, ImGui::IsItemHovered() ? C(0x29292c) : C(0x212123), 4); d->AddText(ui.semi, 12, {p.x + 10, p.y + 4}, TXT, o ? PH_CARET_DOWN : PH_CARET_RIGHT); d->AddText({p.x + 26, p.y + 3}, col, icon); d->AddText({p.x + 50, p.y + 3}, TXT, name); if (close) { ImGui::SameLine(0, 2); if (iconBtn("x", PH_X, {22, 22}, false)) *close = true; } ImGui::PopID(); return o; }
static std::string friendly(const std::string& f) { if (f == "start") return "When the game starts (or it appears)"; if (f == "update") return "Every frame"; if (f == "late_update") return "Every frame, after animation"; if (f.rfind("on_", 0) == 0) { std::string s = f.substr(3); std::replace(s.begin(), s.end(), '_', ' '); return "When it gets " + s; } return "Its own: " + f + "()"; }
struct AnyV : Visitor { const char* q; bool hit = false; void t(const char* k) { hit |= match(k, q); } void f(const char* k, bool&) override { t(k); } void f(const char* k, float&, float, float, float) override { t(k); } void f(const char* k, int&, const char* const*, int) override { t(k); } void f(const char* k, int&) override { t(k); } void f(const char* k, vec3&, bool) override { t(k); } void f(const char* k, std::string&, const char*) override { t(k); } void f(const char* k, std::vector<int>&, const char*) override { t(k); } };
static bool drives(Entity& e) { bool ch = false, cl = false; auto sc = e.get<CScript>(); auto an = e.get<CAnimator>(); if (section(PH_PLAY, DIM, "What drives it", sc ? &cl : nullptr)) { if (sc) { ImGui::AlignTextToFramePadding(); textC(DIM, "Script"); ImGui::SameLine(0, 2); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 58); ImGui::PushStyleColor(ImGuiCol_FrameBg, 0); ImGui::InputTextWithHint("##sc", "scripts/name.lua", &sc->path); ch |= ImGui::IsItemDeactivatedAfterEdit(); if (ImGui::BeginDragDropTarget()) { if (auto p = ImGui::AcceptDragDropPayload("ASSET"); p && ends((char*)p->Data, ".lua")) { sc->path = (char*)p->Data; ch = true; } ImGui::EndDragDropTarget(); } ImGui::PopStyleColor(); ImGui::SameLine(0, 4); if (ImGui::Button("Code")) openCode(sc->path); if (!sc->path.empty() && !ImGui::GetIO().WantTextInput) for (auto& h : hooks(sc->path)) { ImGui::Dummy({8, 0}); ImGui::SameLine(); textC(DIM, friendly(h).c_str()); } }
        auto dot = [&](const char* a, const std::string& b) { V2 p = ImGui::GetCursorScreenPos(); ImGui::GetWindowDrawList()->AddCircleFilled({p.x + 12, p.y + 8}, 2.4f, TXT); ImGui::Dummy({18, 0}); ImGui::SameLine(); textC(TXT, a); if (!b.empty()) { ImGui::SameLine(0, 6); textC(DIM, b.c_str()); } }; if (an) dot("Animated by a state machine", an->graph); if (auto c = e.get<CCloth>()) dot("Simulated as cloth", c->fabric ? FABRICS[c->fabric] : "Custom fabric"); if (e.get<CCharacter>()) dot("Moved by a character controller", ""); if (auto b = e.get<CBody>()) dot(b->type == 1 ? "Falls and collides" : b->type == 2 ? "Pushes physics when it moves" : "Solid, never moves", ""); ImGui::Dummy({0, 1}); } if (cl) { if (world.playing) world.script->stop(e); e.c[C_SCRIPT].reset(); ch = true; } return ch; }
static void prefabBanner(Entity& e) {
    auto* rt = prefabRootOf(&e); if (!rt) return;
    auto* pf = rt->get<CPrefab>(); std::string src = pf ? pf->source : "";
    bool missing = src.empty() || !fs::exists(vfs().projectDir + "/" + src);
    ImGui::Separator();
    textC(TEAL, (std::string(PH_PACKAGE) + "  Prefab instance" + (rt == &e ? "" : " (inside instance)")).c_str());
    textC(DIM, ("source: " + (src.empty() ? std::string("<none>") : src)).c_str());
    static int cId = -1; static std::string cSrc; static double cT = 0; static std::vector<std::string> cLines;
    if (rt->id != cId || src != cSrc || now() - cT > 1.0) { cId = rt->id; cSrc = src; cT = now(); cLines = missing ? std::vector<std::string>() : prefabDiffLines(rt); }
    if (missing) textC(C(0xe06c60), "prefab source file missing");
    else { char buf[128]; snprintf(buf, sizeof buf, "%zu override(s) vs prefab", cLines.size()); textC(DIM, buf); }
    if (ImGui::SmallButton("Edit prefab")) { if (!missing) prefabQueue("open", rt->id); }
    ImGui::SameLine(); if (ImGui::SmallButton("Apply")) { if (!missing) prefabQueue("apply", rt->id); }
    ImGui::SameLine(); if (ImGui::SmallButton("Revert")) { if (!missing) prefabQueue("revert", rt->id); }
    ImGui::SameLine(); if (ImGui::SmallButton("Unpack")) prefabQueue("unpack", rt->id);
    if (!cLines.empty() && ImGui::BeginChild("pfovr", {0, 92}, true)) { for (auto& l : cLines) textC(DIM, l.c_str()); ImGui::EndChild(); }
    ImGui::Separator();
}
static void prefabStageWin() {
    if (ed.prefabStage.empty()) return;
    auto* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos({vp->Pos.x + vp->Size.x * .5f, vp->Pos.y + 36}, ImGuiCond_Always, {.5f, 0});
    ImGui::SetNextWindowBgAlpha(.94f);
    if (ImGui::Begin(PH_PACKAGE "  Prefab Stage###prefabstage", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
        textC(DIM, ("editing " + ed.prefabStage).c_str());
        if (ImGui::Button(PH_FLOPPY_DISK "  Save prefab")) save(ed.prefabStage);
        ImGui::SameLine();
        if (ImGui::Button(PH_CHECK "  Done - back to scene")) prefabCloseStage(true);
    }
    ImGui::End();
}
static void inspector() { prefabPendingExec(); if (ImGui::Begin(PH_SLIDERS_HORIZONTAL "  Inspector###Inspector")) { auto e = cur(); if (!e) { ImGui::Dummy({0, 6}); ImGui::PushTextWrapPos(0); textC(DIM, "Select something in the hierarchy or the viewport."); ImGui::PopTextWrapPos(); ImGui::End(); return; } ImGui::PushID(e->id); bool ch = false; if (ed.sel.size() > 1) textC(DIM, (std::to_string(ed.sel.size()) + " selected, editing the last one").c_str()); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 86); ImGui::InputText("##name", &e->name); ch |= ImGui::IsItemDeactivatedAfterEdit(); ImGui::SameLine(); ch |= ImGui::Checkbox("Visible", &e->visible); ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##p", "Find a property...", ed.pSearch, sizeof ed.pSearch); const char* f = ed.pSearch; prefabBanner(*e); { ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 110); char nb2[256]; snprintf(nb2, 256, "%s", e->notes.c_str()); if (ImGui::InputTextWithHint("##notes", "Entity notes (saved in level)", nb2, 256)) { e->notes = nb2; ch = true; } ImGui::SameLine(); if (ImGui::SmallButton("Referenced By")) findRefs(e->name); }
    ImGui::BeginChild("comps", {0, 0});
        if ((e->get<CScript>() || e->get<CAnimator>() || e->get<CBody>() || e->get<CCharacter>() || e->get<CCloth>()) && !*f) ch |= drives(*e); if (!*f || match("Position Rotation Scale", f)) if (section(PH_ARROWS_OUT_CARDINAL, GREY, "Transform", nullptr, true)) { InspV v(f); v.f("Position", e->pos, false); v.f("Rotation", e->rot, false); v.f("Scale", e->scale, false); ch |= v.changed; }
        static const ImU32 cc[] = {TEAL, ORANGE, BLUE, GREY, PINK, YELLOW, YELLOW, PURPLE, CORAL, CORAL, BLUE, BLUE, GREEN, C(0x86d96b), PINK, GREY, GREY, GREY, GREY, GREY, GREY, GREY, GREY, TEAL, CORAL, GREEN, TEAL, PINK, YELLOW, TEAL, PINK, TEAL, TEAL, TEAL, TEAL, TEAL, TEAL, TEAL, TEAL}; for (int n = 0; n < C_COUNT; n++) { static const int ord[C_COUNT] = {C_CLOTH, C_PCG, C_MESH, C_MODEL, C_ANIMATOR, C_FOOTIK, C_ATTACH, C_LIGHT, C_SKY, C_CAMERA, C_BODY, C_BODY2D, C_INDICATOR, C_CHARACTER, C_GLASS, C_SCRIPT, C_VFX, C_OCEAN, C_VIDEO, C_TERRAIN, C_VOXEL, C_DECAL, C_SPRINGS, C_HAIR, C_NPC, C_PATH, C_VOLUME, C_POSTVOL, C_NAVAGENT, C_RAGDOLL, C_MORPH, C_TIMELINE, C_JOINT, C_SPRITE, C_SPRANIM, C_TILEMAP, C_VATCROWD, C_PREFAB, C_FABRIC}; int i = ord[n]; if (!e->c[i] || i == C_SCRIPT || i == C_PREFAB) continue; bool x = false; if (*f) { AnyV a; a.q = f; e->c[i]->visit(a); if (!a.hit) continue; } if (section(componentIcon(i), cc[i], componentName(i), &x)) { ImGui::PushID(i); if (i == C_ANIMATOR && !*f) { auto an = e->get<CAnimator>(); if (ImGui::Button("Edit Graph")) openGraph(an->graph); ImGui::SameLine(); if (ImGui::Button("Controller")) openCtrl(an->graph.empty() ? "anim/controller.json" : an->graph); if (!an->layers.empty()) { ImGui::SameLine(); textC(DIM, an->state.c_str()); } } if (i == C_MODEL && !*f) { if (ImGui::Button(PH_PERSON "  Paint Weights")) ed.showSkinW = true; } if (i == C_VFX && !*f) { auto vx = e->get<CVfx>(); (void)vx; if (ImGui::Button(PH_SPARKLE "  Edit Effect")) ed.showParticles = true; } if (i == C_CLOTH && !*f) { auto c = e->get<CCloth>(); if (!world.playing) { if (ImGui::Button(c->preview ? PH_PAUSE "  Stop preview" : PH_PLAY "  Preview")) c->preview = !c->preview; tip("Simulate this cloth without playing the level"); ImGui::SameLine(); } if (ImGui::Button(PH_ARROW_COUNTER_CLOCKWISE "  Reset")) clothReset(*e); int nv, nt, nk; bool z; float cap; clothInfo(*e, nv, nt, nk, z, cap); textC(DIM, (std::to_string(nv) + " points, " + std::to_string(nt) + " triangles drawn" + (z ? ", asleep" : nk ? ", " + std::to_string(nk) + " contacts" : "")).c_str()); if (cap < .98f) { char b[96]; snprintf(b, sizeof b, "Runs at %.0f%% stiffness: raise steps or cell size", cap * 100); textC(YELLOW, b); } }
            if (i == C_PCG && !*f) { auto pc = e->get<CPCG>(); pcgEnsure(*e); if (ImGui::Button(PH_DICE_SIX "  New seed")) { pc->seed = float(1 + int(std::fmod(now() * 1000., 900000.))); ch = true; } ImGui::SameLine(); if (ImGui::Button(PH_ARROW_CLOCKWISE "  Rebuild")) pcgEnsure(*e, true); textC(DIM, (std::to_string(pc->parts) + " parts, " + std::to_string(pcgTriangles(*pc)) + " triangles").c_str()); } if (i == C_TERRAIN && !*f) { auto tc = e->get<CTerrain>(); terrainEnsure(*e); if (ImGui::Button(PH_DICE_SIX "  New seed")) { tc->seed = float(1 + int(std::fmod(now() * 1000., 900000.))); terrainRegen(*tc); terrainEnsure(*e, true); ch = true; } ImGui::SameLine(); if (ImGui::Button(PH_ARROW_CLOCKWISE "  Regenerate")) { terrainRegen(*tc); terrainEnsure(*e, true); ch = true; } ImGui::SameLine(); if (ImGui::Button("Flatten")) { terrainFlattenAll(*tc, 0); terrainEncode(*tc); terrainEnsure(*e, true); ch = true; } textC(DIM, (std::to_string(tc->tris) + " triangles").c_str()); } if (i == C_VOXEL && !*f) { auto vc = e->get<CVoxel>(); voxelEnsure(*e); if (ImGui::Button(PH_DICE_SIX "  Regenerate")) { voxelRegen(*vc); voxelEncode(*vc); voxelEnsure(*e, true); ch = true; } ImGui::SameLine(); if (ImGui::Button("Clear (air)")) { voxelData(*vc); for (auto& c : vc->vox) c = 0; voxelEncode(*vc); voxelEnsure(*e, true); ch = true; } textC(DIM, (std::to_string(vc->solids) + " solid cells \xc2\xb7 " + std::to_string(vc->tris) + " triangles").c_str()); }
            InspV v(f); e->c[i]->visit(v); ch |= v.changed; ImGui::PopID(); ImGui::Dummy({0, 1}); } if (x) { world.removeBody(*e); e->c[i].reset(); ch = true; } }
        for (int pi = 0; pi < (int)e->pcomps.size(); pi++) { auto& pc = e->pcomps[pi]; std::string hdr = std::string(pluginCompName(pc.type)) + " (plugin)"; if (ImGui::CollapsingHeader(hdr.c_str())) { ImGui::PushID(1000 + pi); json sch = json::parse(pluginCompSchema(pc.type), nullptr, false); if (sch.is_array()) for (auto& fd : sch) { std::string nm = fd.value("name", std::string()), tp = fd.value("type", std::string("float")); if (nm.empty() || !pc.fields.is_object()) continue; if (tp == "float" || tp == "int") { float v = pc.fields.value(nm, 0.0); float mn = fd.value("min", -1e9f), mx = fd.value("max", 1e9f); if (ImGui::DragFloat(nm.c_str(), &v, tp == "int" ? 1.f : .01f, mn, mx)) { pc.fields[nm] = tp == "int" ? (double)(int)v : (double)v; ch = true; } } else if (tp == "bool") { bool v = pc.fields.value(nm, false); if (ImGui::Checkbox(nm.c_str(), &v)) { pc.fields[nm] = v; ch = true; } } else if (tp == "string") { std::string v = pc.fields.value(nm, std::string()); ImGui::SetNextItemWidth(150); if (ImGui::InputText(nm.c_str(), &v)) { pc.fields[nm] = v; ch = true; } } else if (tp == "color") { float c4[4] = {1, 1, 1, 1}; if (pc.fields[nm].is_array() && pc.fields[nm].size() >= 3) { c4[0] = pc.fields[nm][0]; c4[1] = pc.fields[nm][1]; c4[2] = pc.fields[nm][2]; } if (ImGui::ColorEdit3(nm.c_str(), c4)) { pc.fields[nm] = {c4[0], c4[1], c4[2]}; ch = true; } } } if (ImGui::Button("Remove component")) { pluginCompRemove(*e, pi); ch = true; pi--; } ImGui::PopID(); } } if (!*f) { ImGui::Dummy({0, 4}); if (ImGui::Button(PH_PLUS "  Add component", {-1, 0})) ImGui::OpenPopup("addc"); if (ImGui::BeginPopup("addc")) { for (int i = 0; i < C_COUNT; i++) if (!e->c[i]) { textC(cc[i], componentIcon(i)); ImGui::SameLine(34); if (ImGui::MenuItem(componentName(i))) { e->c[i] = makeComponent(i); ch = true; } } for (int t = 0; t < pluginCompTypeCount(); t++) if (ImGui::MenuItem(pluginCompName(t))) { pluginCompAdd(*e, t); ch = true; } ImGui::EndPopup(); } } ImGui::EndChild(); ImGui::PopID(); if (ch) commit(); } ImGui::End(); }
// ---- assets, console, statistics ---------------------------------------------------------------------------
static void findRefs(const std::string& rel) { ed.refs.clear(); ed.refsTarget = rel; ed.refsOpen = true;
    std::string fn = fs::path(rel).filename().string(), stem = fs::path(rel).stem().string(); std::string base = vfs().projectDir; std::error_code ec;
    for (auto& de : fs::recursive_directory_iterator(base, ec)) { if (ec) break; if (de.is_directory()) continue; std::string rp = fs::relative(de.path(), base, ec).generic_string(); if (rp == rel) continue;
        std::string ext = de.path().extension().string(); if (ext != ".blevel" && ext != ".lua" && ext != ".json") continue;
        std::error_code e2; if (de.file_size(e2) > 2000000) continue;
        std::string txt = readText(rp); if (txt.find(fn) != std::string::npos || txt.find(stem) != std::string::npos) ed.refs.push_back(rp); }
    LOGI("references to %s: %zu file(s)", fn.c_str(), ed.refs.size()); }
static bool createAssetFile(int kind, const std::string& name) { std::string nm = name.empty() ? "Untitled" : name;
    std::string relDir = ed.dir.empty() ? nm : ed.dir + "/" + nm; std::error_code ec;
    auto uniqRel = [&](const std::string& r) { std::string q = r; int n = 1; while (fs::exists(vfs().projectDir + "/" + q, ec)) q = r + " " + std::to_string(n++); return q; };
    if (kind == 0) { std::string r = uniqRel(relDir); fs::create_directories(vfs().projectDir + "/" + r, ec); if (!ec) { LOGI("created folder %s/", r.c_str()); return true; } LOGW("could not create folder %s", r.c_str()); return false; }
    std::string ext = kind == 1 ? ".lua" : kind == 2 ? ".blevel" : kind == 3 ? ".json" : ".txt";
    std::string r = uniqRel(relDir + ext);
    std::string content = kind == 1 ? "-- " + nm + "\n\nfunction start()\n\nend\n\nfunction update(dt)\n\nend\n"
        : kind == 2 ? "{\"version\":1,\"entities\":[{\"name\":\"Sky\",\"components\":{\"Sky and sun\":{}}},{\"name\":\"Camera\",\"pos\":[0,2,8],\"rot\":[0,180,0],\"components\":{\"Camera\":{}}}]}"
        : kind == 3 ? "{\n  \n}\n" : "";
    if (writeText(r, content)) { LOGI("created %s", r.c_str()); return true; } LOGW("could not create %s", r.c_str()); return false; }
static void assets() { if (ImGui::Begin(PH_FOLDER_OPEN "  Assets###Assets")) { std::string base = vfs().projectDir;
        { static std::string lastDir = "\x01init"; if (ed.dir != lastDir) { if (!ed.dirHistNav && lastDir != "\x01init") { ed.dirBack.push_back(lastDir); if (ed.dirBack.size() > 60) ed.dirBack.erase(ed.dirBack.begin()); ed.dirFwd.clear(); } ed.dirHistNav = false; lastDir = ed.dir; } }
        if (!ed.dirBack.empty()) { if (iconBtn("bk", PH_ARROW_LEFT, {24, 24}, false)) { ed.dirFwd.push_back(ed.dir); ed.dir = ed.dirBack.back(); ed.dirBack.pop_back(); ed.dirHistNav = true; } } else iconBtn("bk", PH_ARROW_LEFT, {24, 24}, false);
        tip("Back"); ImGui::SameLine();
        if (!ed.dirFwd.empty()) { if (iconBtn("fw", PH_ARROW_RIGHT, {24, 24}, false)) { ed.dirBack.push_back(ed.dir); ed.dir = ed.dirFwd.back(); ed.dirFwd.pop_back(); ed.dirHistNav = true; } } else iconBtn("fw", PH_ARROW_RIGHT, {24, 24}, false);
        tip("Forward"); ImGui::SameLine();
        if (iconBtn("cr", PH_FILE_PLUS, {24, 24}, false)) ImGui::OpenPopup("createa"); tip("Create asset");
        if (ImGui::BeginPopup("createa")) { auto CI = [&](const char* t, int k, const char* def) { if (ImGui::MenuItem(t)) { ed.createKind = k; ed.createOpen = true; snprintf(ed.createName, sizeof ed.createName, "%s", def); } };
            CI(PH_FOLDER_PLUS "  New Folder", 0, "NewFolder"); CI(PH_FILE_CODE "  New Lua Script", 1, "NewScript"); CI(PH_MAP_TRIFOLD "  New Level", 2, "NewLevel"); CI(PH_BRACKETS_CURLY "  New JSON", 3, "data"); CI(PH_FILE_TEXT "  New Text File", 4, "notes"); ImGui::EndPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("content")) ed.dir = ""; std::string acc, dirNow = ed.dir; for (auto part : fs::path(dirNow)) { acc = acc.empty() ? part.string() : acc + "/" + part.string(); ImGui::SameLine(0, 5); textC(DIM, "/"); ImGui::SameLine(0, 5); if (ImGui::Button(part.string().c_str())) ed.dir = acc; } float W = ImGui::GetContentRegionMax().x; ImGui::SameLine(std::max(200.f, W - 308)); ImGui::SetNextItemWidth(98); const char* fl[] = {"All", "Levels", "Models", "Textures", "Scripts", "Animation", "Sounds"}; ImGui::Combo("##f", &ed.aFilter, fl, 7); ImGui::SameLine(); ImGui::SetNextItemWidth(164); ImGui::InputTextWithHint("##s", "Search", ed.aSearch, sizeof ed.aSearch); ImGui::SameLine(); if (iconBtn("up", PH_FOLDER, {24, 24}, false)) ed.dir = fs::path(ed.dir).parent_path().string(); tip("Up one folder");
        static ImVec2 gridMin{0, 0}, gridMax{0, 0}; { auto& io = ImGui::GetIO(); if (io.MouseWheel != 0 && ImGui::IsMouseHoveringRect(gridMin, gridMax)) { float wh = io.MouseWheel; ed.assetSize = std::clamp(ed.assetSize + wh * ed.assetSize * .12f, 54.f, 220.f); io.MouseWheel = 0; } } /* scroll wheel over the Assets grid = item size (scroll up = bigger); the panel still scrolls via its scrollbar */
        ImGui::BeginChild("grid"); gridMin = ImGui::GetWindowPos(); gridMax = {gridMin.x + ImGui::GetWindowSize().x, gridMin.y + ImGui::GetWindowSize().y}; struct It { std::string path, name; bool dir; }; static std::vector<It> items; static double next = 0; static std::string key; std::string k = ed.dir + "|" + ed.aSearch + "|" + std::to_string(ed.aFilter); if (now() > next || k != key) { key = k; next = now() + 1; items.clear(); std::error_code ec; bool deep = ed.aSearch[0] || ed.aFilter; auto add = [&](const fs::directory_entry& e) { std::string rel = fs::relative(e.path(), base, ec).generic_string(), n = e.path().filename().string(); bool dir = e.is_directory(); if (ends(n, ".meta.json") || ends(n, ".import.json")) return; /* importer sidecars are not assets */ auto a = atype(n); if (dir ? deep : !a) return; if (ed.aFilter && std::string(a->name) != fl[ed.aFilter]) return; if (match(n, ed.aSearch)) items.push_back({rel, n, dir}); }; if (deep) for (auto& e : fs::recursive_directory_iterator(base, ec)) add(e); else for (auto& e : fs::directory_iterator(fs::path(base) / ed.dir, ec)) add(e); std::sort(items.begin(), items.end(), [](auto& a, auto& b) { return a.dir != b.dir ? a.dir > b.dir : a.name < b.name; }); }
        float cw = ed.assetSize, x = 0, av = ImGui::GetContentRegionAvail().x; auto d = ImGui::GetWindowDrawList(); std::string go; ImGui::Dummy({0, 1}); for (auto& i : items) { if (x + cw > av && x > 0) x = 0; if (x > 0) ImGui::SameLine(0, 13); x += cw + 13; ImGui::PushID(i.path.c_str()); V2 p = ImGui::GetCursorScreenPos(); ImGui::InvisibleButton("c", {cw, cw + 26}); bool h = ImGui::IsItemHovered();
        if (!i.dir && ImGui::BeginPopupContextItem("actx")) { if (ImGui::MenuItem(PH_LINK "  Find References")) findRefs(i.path); if (ImGui::MenuItem(PH_ARROW_SQUARE_OUT "  Copy Path")) { ImGui::SetClipboardText(i.path.c_str()); LOGI("copied %s", i.path.c_str()); } ImGui::EndPopup(); } auto a = atype(i.name); ImU32 col = i.dir ? C(0xa8a8ae) : a->col; d->AddRectFilled(p, {p.x + cw, p.y + 76}, h ? cCardBgHover : cCardBg, 6); const char* ic = i.dir ? PH_FOLDER_SIMPLE : a->icon; float th = cw * .8f + 8; bool drew = false;
        bool vis = ImGui::IsRectVisible(p, {p.x + cw, p.y + cw + 26});
        if (!drew && !i.dir && vis) { if (auto tid = thumbGet(i.path)) { d->AddImage(tid, {p.x + 3, p.y + 3}, {p.x + cw - 3, p.y + th - 3}); drew = true; } }
        if (!drew) { V2 t = ui.regular->CalcTextSizeA(30, 1e9f, 0, ic); d->AddText(ui.regular, 30, {p.x + (cw - t.x) / 2, p.y + (th - t.y) / 2 - 4}, col, ic);
            if (!i.dir && a && std::string(a->ext) == ".bmdl") { static std::map<std::string, std::string> binfo; auto bi = binfo.find(i.path); if (bi == binfo.end()) { std::vector<uint8_t> fb; std::string inf = "model"; if (readFile(i.path, fb) && fb.size() >= 56 && !memcmp(fb.data(), "BMDL", 4)) { uint32_t nv, ni, nj, nc; memcpy(&nv, fb.data() + 8, 4); memcpy(&ni, fb.data() + 12, 4); memcpy(&nj, fb.data() + 24, 4); memcpy(&nc, fb.data() + 28, 4); char bb[96]; snprintf(bb, 96, "%u tris \xc2\xb7 %u joints \xc2\xb7 %u clips", ni / 3, nj, nc); inf = bb; } bi = binfo.emplace(i.path, inf).first; } V2 bt = ui.regular->CalcTextSizeA(11.5f, 1e9f, 0, bi->second.c_str()); d->AddText(ui.regular, 11.5f, {p.x + (cw - bt.x) / 2, p.y + th - 16}, DIM, bi->second.c_str()); } }
        if (!i.dir) d->AddRectFilled({p.x + 4, p.y + th}, {p.x + cw - 4, p.y + th + 2}, col); V2 n = ui.regular->CalcTextSizeA(12.5f, 1e9f, 0, i.name.c_str()); d->PushClipRect(p, {p.x + cw, p.y + th + 26}, true); d->AddText(ui.regular, 12.5f, {p.x + std::max(0.f, (cw - n.x) / 2), p.y + th + 6}, i.path == world.levelPath ? GREEN : TXT, i.name.c_str()); d->PopClipRect(); if (h) { if (n.x > cw) ImGui::SetTooltip("%s", i.name.c_str()); if (ImGui::IsMouseDoubleClicked(0)) go = i.path; } if (!i.dir && ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("ASSET", i.path.c_str(), i.path.size() + 1); ImGui::Text("%s %s", ic, i.name.c_str()); ImGui::EndDragDropSource(); } ImGui::PopID(); } if (items.empty()) textC(DIM, "Nothing here."); if (!go.empty()) { if (fs::is_directory(fs::path(base) / go)) ed.dir = go; else openAsset(go); } ImGui::EndChild(); } ImGui::End(); }
static void console() { if (ImGui::Begin(PH_TERMINAL "  Console###Console")) { const char* lv[] = {"All", "Warnings", "Errors", "Scripts"}; ImGui::SetNextItemWidth(110); ImGui::Combo("##l", &ed.logFilter, lv, 4); ImGui::SameLine(); ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##s", "Search", ed.cSearch, sizeof ed.cSearch); ImGui::SameLine(); if (ImGui::Button("Clear")) { std::lock_guard<std::mutex> g(logMutex()); logLines().clear(); } ImGui::SameLine(); ImGui::Checkbox("Follow", &ed.scrollLog); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, V2(8, 2)); ImGui::BeginChild("log"); std::vector<LogLine> L; { std::lock_guard<std::mutex> g(logMutex()); for (auto& l : logLines()) if ((ed.logFilter == 0 || l.level == ed.logFilter) && match(l.text, ed.cSearch)) L.push_back(l); } ImGuiListClipper cl; cl.Begin((int)L.size()); while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; i++) { auto& l = L[i]; ImU32 c = l.level == 2 ? C(0xff6b5e) : l.level == 1 ? YELLOW : l.level == 3 ? BLUE : C(0xb4b4b8); char t[24]; snprintf(t, 24, "%7.2f", l.time); textC(C(0x55555a), t); ImGui::SameLine(0, 10); textC(c, l.text.c_str()); } if (ed.scrollLog) ImGui::SetScrollHereY(1); ImGui::EndChild(); ImGui::PopStyleVar(); } ImGui::End(); }
static void statistics() { if (ImGui::Begin(PH_CHART_LINE "  Statistics###Statistics")) { ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, V2(8, 1)); { auto dl = ImGui::GetWindowDrawList(); V2 go = ImGui::GetCursorScreenPos(); float gw = ImGui::GetContentRegionAvail().x, gh = 54; ImGui::Dummy({gw, gh}); dl->AddRectFilled(go, {go.x + gw, go.y + gh}, cChildBg, 4); float mx = 33.f; for (float fv : ed.frameHist) mx = std::max(mx, fv); int nn = (int)ed.frameHist.size(); for (int i2 = 0; i2 < nn; i2++) { float fh = ed.frameHist[i2] / mx * (gh - 6); float fx = go.x + gw - (nn - i2) * (gw / 240.f); dl->AddLine({fx, go.y + gh - fh}, {fx, go.y + gh}, ed.frameHist[i2] > 20.f ? C(0xff6b5e) : GREEN, 1.5f); } ImGui::SetCursorScreenPos({go.x + 6, go.y + 2}); textC(DIM, "frame ms, last 240"); } auto r = [](const char* k, const char* f, auto... a) { textC(DIM, k); ImGui::SameLine(98); ImGui::Text(f, a...); }; r("Frame", "%.0f fps, %.2f ms (worst %.1f ms)", ed.fps, 1000 / std::max(.1f, ed.fps), ed.worstShow); size_t bud = 0, us = gpu.memUsed(&bud); r("GPU memory", "%zu / %zu MB", us >> 20, bud >> 20); r("Entities", "%zu", world.ents.size()); r("Physics", "%d bodies, %d active, %.2f ms", world.stats.bodies, world.stats.active, world.stats.phys); r("GPU", "%.2f ms at %ux%u", gpu.gpuMs, renderer.rw, renderer.rh); r("Drawing", "%d calls, %d objects, %.0fk tris", renderer.stats.draws, renderer.stats.instances, renderer.stats.tris / 1000.f); r("Lights", "%d", renderer.stats.lights); r("Animation", "%.2f ms", world.stats.anim); if (clothStats.cloths) { r("Cloth", "%d of %d, %d points, %.1f ms", clothStats.active, clothStats.cloths, clothStats.verts, clothStats.gpuMs); r("Cloth work", "%d barriers, %d tears", clothStats.barriers, clothStats.tears); } r("Scripts", "%.2f ms", world.stats.script); r("Device", "%s", gpu.gpuName.c_str()); r("GPU type", "%s", gpu.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "Integrated" : gpu.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? "Discrete" : gpu.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? "Software (CPU)" : "Virtual/other"); r("Quality", "%s", renderer.quality.mobile ? "Mobile path" : "Desktop path"); r("Upscaling", "%s", fsrModeName(fsrMode()));
    textC(DIM, "Jobs & threads"); unsigned hw = std::thread::hardware_concurrency();
    r("Logical cores", "%u", hw); r("Physics workers", "%d (Jolt job pool)", std::clamp((int)hw - 1, 1, 7)); r("GI bake workers", "%d + prefetch thread", std::clamp((int)hw / 2, 1, 6)); r("Background task", "%s", ed.task ? ed.taskName.c_str() : "idle"); textC(DIM, "Zones (self-timed; Tracy server for the timeline)"); for (auto& [zn, zs] : zoneStats()) r(zn.c_str(), "%.2f ms avg %.2f max %.2f", zs.last, zs.avg, zs.mx); ImGui::PopStyleVar(); } ImGui::End(); }
// ---- code editor and animation graph -------------------------------------------------------------------------
static void codeWin() { if (!ed.codeOpen) return; ImGui::SetNextWindowPos(ed.vpPos + V2(24, 56), ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({760, 560}, ImGuiCond_FirstUseEver); std::string t = PH_FILE_CODE "  " + ed.codePath + (ed.code != ed.codeSaved ? " *" : "") + "###code"; if (ImGui::Begin(t.c_str(), &ed.codeOpen)) {
        { std::error_code ec; auto mt = fs::last_write_time(thumbFsPath(ed.codePath), ec); if (!ec && mt != ed.codeMtime) { std::string disk = readText(ed.codePath); if (!disk.empty() && disk != ed.codeSaved) { ImGui::PushStyleColor(ImGuiCol_Text, YELLOW); ImGui::TextUnformatted(PH_WARNING "  This file changed on disk"); ImGui::PopStyleColor(); ImGui::SameLine(); if (ImGui::Button("Reload")) { ed.code = ed.codeSaved = disk; ed.codeMtime = mt; } ImGui::SameLine(); if (ImGui::Button("Keep mine")) ed.codeMtime = mt; } else ed.codeMtime = mt; } }
        bool sv = ImGui::Button(PH_FLOPPY_DISK "  Save") || (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && act("save")); if (sv && writeText(ed.codePath, ed.code)) { ed.codeSaved = ed.code; { std::error_code ec2; ed.codeMtime = fs::last_write_time(thumbFsPath(ed.codePath), ec2); } ed.hooks.erase(ed.codePath); if (world.playing) { std::vector<int> ids; for (auto& e : world.ents) if (auto s = e->get<CScript>(); s && s->path == ed.codePath && s->ref != -2) ids.push_back(e->id); for (int i : ids) if (auto e = world.get(i)) { world.script->stop(*e); world.script->start(*e); } } LOGI("saved %s%s", ed.codePath.c_str(), world.playing ? " and reloaded it in the running game" : ""); } ImGui::SameLine(); if (ImGui::Button(PH_ARROW_SQUARE_OUT "  External")) { const char* ce = getenv("BLACK_CODE_EDITOR"); const char* ee = getenv("EDITOR"); std::string cmd = ce && *ce ? ce : ee && *ee ? ee : "code"; std::string fp = vfs().projectDir + "/" + ed.codePath;
#ifdef _WIN32
        std::string full = quote(cmd) + " " + quote(fp);
#else
        std::string full = (cmd.find(' ') == std::string::npos ? quote(cmd) : cmd) + " " + quote(fp) + " >/dev/null 2>&1 &";
#endif
        if (std::system(full.c_str())) LOGW("external editor failed to launch: %s", full.c_str()); else LOGI("opened %s in external editor (%s)", ed.codePath.c_str(), cmd.c_str()); }
    ImGui::SameLine(); textC(DIM, "Ctrl+S. Reloads live while the game runs."); ImGui::PushFont(ui.mono, 14); ImGui::InputTextMultiline("##c", &ed.code, {-1, -1}, ImGuiInputTextFlags_AllowTabInput); ImGui::PopFont(); } ImGui::End(); }
struct GNode { const char* id; const char* title; ImU32 c; V2 def; float w, h; int layer; };
static bool writeTga(const std::string& path, int S, const std::function<void(int,int,uint8_t*)>& px) { std::vector<uint8_t> b; b.resize(18 + S * S * 4); b[2] = 2; b[12] = S & 255; b[13] = S >> 8; b[14] = S & 255; b[15] = S >> 8; b[16] = 32; b[17] = 0x28; for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) px(x, y, &b[18 + (y * S + x) * 4]); return writeText(path, std::string((const char*)b.data(), b.size())); }
static void sgWin() { if (!ed.sgOpen) return; ImGui::SetNextWindowPos(ed.vpPos + V2(120, 90), ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({720, 620}, ImGuiCond_FirstUseEver); std::string t = PH_MAGIC_WAND "  Shader graph: " + ed.sgPath + "###sg"; if (ImGui::Begin(t.c_str(), &ed.sgOpen)) {
    static const char* subs[] = {"satin", "chiffon", "ivory veil", "glitter gold", "skin", "eye", "hair", "cloth.cotton", "cloth.wool", "cloth.silk", "shoe.leather", "shoe.sneaker", "shoe.heel", "foam", "dissolve", "skin.sweat", "skin.dirt", "condensation", "custom"}; std::string sub = ed.sg.value("sub", std::string("custom")); int si = 18; for (int i = 0; i < 18; i++) if (sub == subs[i]) si = i;
    ImGui::Text("Subgraph preset"); ImGui::SameLine(); ImGui::SetNextItemWidth(180); if (ImGui::BeginCombo("##sub", subs[si])) { for (int i = 0; i < 19; i++) if (ImGui::Selectable(subs[i], i == si)) { ed.sg["sub"] = subs[i]; if (i == 0) { ed.sgBase[0] = .949f; ed.sgBase[1] = .918f; ed.sgBase[2] = .859f; ed.sgAmt = 1; ed.sgRough = .29f; } if (i == 1) { ed.sgBase[0] = .973f; ed.sgBase[1] = .953f; ed.sgBase[2] = .914f; ed.sgAmt = 1; ed.sgRough = .54f; } if (i == 2) { ed.sgBase[0] = .96f; ed.sgBase[1] = .94f; ed.sgBase[2] = .90f; ed.sgAmt = .8f; ed.sgRough = .5f; } if (i == 3) { ed.sgBase[0] = .83f; ed.sgBase[1] = .69f; ed.sgBase[2] = .35f; ed.sgAmt = 1; ed.sgRough = .38f; } if (i == 4) { ed.sgBase[0] = .87f; ed.sgBase[1] = .62f; ed.sgBase[2] = .50f; ed.sgAmt = .85f; ed.sgRough = .55f; } if (i == 5) { ed.sgBase[0] = .48f; ed.sgBase[1] = .30f; ed.sgBase[2] = .10f; ed.sgAmt = 1; ed.sgRough = .12f; } if (i == 6) { ed.sgBase[0] = .14f; ed.sgBase[1] = .10f; ed.sgBase[2] = .07f; ed.sgAmt = 1; ed.sgRough = .38f; } if (i == 7) { ed.sgBase[0] = .58f; ed.sgBase[1] = .52f; ed.sgBase[2] = .44f; ed.sgAmt = .6f; ed.sgRough = .9f; } if (i == 8) { ed.sgBase[0] = .42f; ed.sgBase[1] = .40f; ed.sgBase[2] = .37f; ed.sgAmt = .7f; ed.sgRough = 1; } if (i == 9) { ed.sgBase[0] = .82f; ed.sgBase[1] = .76f; ed.sgBase[2] = .68f; ed.sgAmt = .8f; ed.sgRough = .35f; } if (i == 10) { ed.sgBase[0] = .34f; ed.sgBase[1] = .21f; ed.sgBase[2] = .13f; ed.sgAmt = .9f; ed.sgRough = .5f; } if (i == 11) { ed.sgBase[0] = .85f; ed.sgBase[1] = .85f; ed.sgBase[2] = .86f; ed.sgAmt = .8f; ed.sgRough = .95f; } if (i == 12) { ed.sgBase[0] = .09f; ed.sgBase[1] = .07f; ed.sgBase[2] = .08f; ed.sgAmt = 1; ed.sgRough = .18f; } if (i == 13) { ed.sgBase[0] = .92f; ed.sgBase[1] = .96f; ed.sgBase[2] = .98f; ed.sgAmt = .9f; ed.sgRough = .25f; } if (i == 14) { ed.sgBase[0] = 1.f; ed.sgBase[1] = 1.f; ed.sgBase[2] = 1.f; ed.sgAmt = 1; ed.sgRough = .5f; } if (i == 15) { ed.sgBase[0] = .88f; ed.sgBase[1] = .63f; ed.sgBase[2] = .5f; ed.sgAmt = 1; ed.sgRough = .22f; } if (i == 16) { ed.sgBase[0] = .8f; ed.sgBase[1] = .56f; ed.sgBase[2] = .42f; ed.sgAmt = 1; ed.sgRough = .82f; } if (i == 17) { ed.sgBase[0] = 1.f; ed.sgBase[1] = 1.f; ed.sgBase[2] = 1.f; ed.sgAmt = 1; ed.sgRough = .15f; } } ImGui::EndCombo(); }
    ImGui::ColorEdit3("Base color", ed.sgBase); ImGui::SliderFloat("Amount (alpha)", &ed.sgAmt, 0, 1); ImGui::SliderFloat("Roughness", &ed.sgRough, .03f, 1);
    if (ed.sg.contains("subfile")) textC(DIM, ("subgraph inherits from: " + ed.sg.value("subfile", std::string())).c_str());
    { // node canvas: parameter nodes feeding Output; drag headers, positions persist in the .sg.json "nodes"
      ImGui::BeginChild("##sgnodes", {0, 296}, true); ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 org = ImGui::GetWindowPos();
      struct ND { const char* id; float dx, dy; }; static const ND nds[] = {{"base", 12, 12}, {"pattern", 12, 84}, {"rough", 12, 156}, {"amt", 12, 228}, {"out", 452, 120}};
      const float NW = 196, NH = 56;
      auto npos = [&](const ND& n) -> ImVec2 { json& nn = ed.sg["nodes"]; if (!nn.is_object()) nn = json::object(); if (!nn.contains(n.id) || !nn[n.id].is_array() || nn[n.id].size() < 2) nn[n.id] = {n.dx, n.dy}; return {nn[n.id][0].get<float>(), nn[n.id][1].get<float>()}; };
      for (auto& n : nds) { if (std::string(n.id) == "out") continue; ImVec2 a = org + npos(n) + ImVec2{NW, 28}, b = org + npos(nds[4]) + ImVec2{0, 28}; float k = std::max(30.f, (b.x - a.x) * .5f); dl->AddBezierCubic(a, {a.x + k, a.y}, {b.x - k, b.y}, b, IM_COL32(150, 160, 190, 220), 2); }
      std::string nmNow = ed.sg.value("name", fs::path(ed.sgPath).stem().string());
      for (auto& n : nds) { ImVec2 p = org + npos(n), q = {p.x + NW, p.y + NH}; bool isOut = std::string(n.id) == "out";
          dl->AddRectFilled(p, q, IM_COL32(27, 27, 30, 255), 6); dl->AddRectFilled(p, {p.x + NW, p.y + 20}, isOut ? IM_COL32(150, 100, 40, 255) : IM_COL32(52, 92, 140, 255), 6);
          const char* ttl = n.id == std::string("base") ? "Base color" : n.id == std::string("pattern") ? "Pattern / subgraph" : n.id == std::string("rough") ? "Roughness" : n.id == std::string("amt") ? "Amount" : "Output";
          dl->AddText(ImGui::GetFont(), 13, {p.x + 8, p.y + 3}, IM_COL32(240, 240, 245, 255), ttl);
          std::string val = n.id == std::string("base") ? std::to_string(int(ed.sgBase[0] * 255)) + ", " + std::to_string(int(ed.sgBase[1] * 255)) + ", " + std::to_string(int(ed.sgBase[2] * 255)) : n.id == std::string("pattern") ? ed.sg.value("sub", std::string("custom")) : n.id == std::string("rough") ? std::to_string(ed.sgRough) : n.id == std::string("amt") ? std::to_string(ed.sgAmt) : "tex/" + nmNow + ".btex";
          dl->AddText(ImGui::GetFont(), 13, {p.x + 8, p.y + 28}, IM_COL32(200, 205, 220, 255), val.c_str());
          if (isOut) { dl->AddRectFilled({p.x + 8, p.y + 46}, {p.x + 40, p.y + 50}, IM_COL32(ed.sgBase[0] * 255, ed.sgBase[1] * 255, ed.sgBase[2] * 255, 255), 2); }
          ImGui::SetCursorScreenPos(p); std::string bid = std::string("##nd") + n.id; if (ImGui::InvisibleButton(bid.c_str(), {NW, 20}) && ImGui::IsItemActive()) { ImVec2 d = ImGui::GetIO().MouseDelta; json& nn = ed.sg["nodes"]; ImVec2 np = npos(n) + d; nn[n.id] = {np.x, np.y}; } }
      ImGui::SetCursorScreenPos({org.x, org.y + 296}); ImGui::EndChild(); }
    textC(DIM, "Bake writes tex/<name>.btex (base color + amount) and tex/<name>_orm.btex (roughness), then the editor reloads them. Attach with the Mesh component's Shader graph field; Fresnel tint amount is its Graph fresnel field.");
    std::string nm = ed.sg.value("name", fs::path(ed.sgPath).stem().string());
    if (ImGui::Button(PH_FLOPPY_DISK "  Save graph")) { ed.sg["name"] = nm; ed.sg["base"] = {ed.sgBase[0], ed.sgBase[1], ed.sgBase[2]}; ed.sg["amt"] = std::round(ed.sgAmt * 1000) / 1000.; ed.sg["rough"] = std::round(ed.sgRough * 1000) / 1000.; writeText(ed.sgPath, ed.sg.dump(2)); LOGI("saved shader graph %s", ed.sgPath.c_str()); }
    ImGui::SameLine();
    if (ImGui::Button(PH_FIRE "  Bake textures")) { ed.sg["name"] = nm; ed.sg["base"] = {ed.sgBase[0], ed.sgBase[1], ed.sgBase[2]}; ed.sg["amt"] = ed.sgAmt; ed.sg["rough"] = ed.sgRough; writeText(ed.sgPath, ed.sg.dump(2));
        std::string dir = vfs().projectDir + "/tex/"; const int S = 256; static uint32_t seed = 12345;
        auto weave = [&](int x, int y) { seed = seed * 1664525u + 1013904223u; float n = ((seed >> 24) & 255) / 255.f - .5f; return 1 + n * .03f + std::sin(x * .39f) * std::sin(y * .39f) * .015f; };
        std::string patK = ed.sg.value("sub", std::string("custom"));
        if (ed.sg.contains("subfile") && ed.sg["subfile"].is_string()) { json par = json::parse(readText(vfs().projectDir + "/" + ed.sg["subfile"].get<std::string>()), nullptr, false); if (!par.is_discarded() && par.contains("sub")) patK = par.value("sub", patK); }
        auto hh = [](int x, int y) { uint32_t n = (uint32_t)(x * 374761393 + y * 668265263); n = (n ^ (n >> 13)) * 1274126177u; return (float)((n ^ (n >> 16)) & 0xffff) / 65535.f; };
        auto pat = [&](int x, int y) -> float {
            if (patK == "glitter gold") return 1 + (hh(x, y) - .5f) * .1f + (hh(x / 2, y / 2) > .985f ? .9f : 0.f);
            if (patK == "skin") return 1 + std::sin(x * .05f) * std::sin(y * .043f) * .06f - (hh(x, y) > .93f ? .13f : 0.f) + (hh(x / 7, y / 7) - .5f) * .08f;
            if (patK == "eye") { float dx = x - 128.f, dy = y - 128.f, r = std::sqrt(dx * dx + dy * dy), a = std::atan2(dy, dx); return 1 + std::sin(a * 90 + r * .35f) * .16f + (hh(x / 10, y / 10) - .5f) * .12f; }
            if (patK == "foam") { float b1 = pow(std::max(sin(x * .45f) * sin(y * .5f), 0.f), 2.f), b2 = pow(std::max(sin((x + y) * .33f), 0.f), 3.f); return .72f + b1 * .4f + b2 * .18f + (hh(x, y) - .5f) * .1f; } /* bubble cells: bright domes over darker web, roughness varies for a wet sheen */
            if (patK == "skin.sweat") return .94f - (hh(x / 3, y / 3) > .78f ? .13f : 0.f) + (hh(x, y) - .5f) * .05f; /* droplet cells: slightly darker, and smoother via ORM rough*w = wet beads */
            if (patK == "skin.dirt") { float b = hh(x / 9, y / 9) * .6f + hh(x / 3, y / 3) * .4f; float g = std::clamp((b - .5f) / .35f, 0.f, 1.f); return 1.03f - g * .52f + (hh(x, y) - .5f) * .05f; } /* grime blotches darken the skin */
            if (patK == "condensation") return 1 + (hh(x / 2, y / 2) - .5f) * .12f + (hh(x / 6, y / 6) > .9f ? .18f : 0.f); /* albedo near 1; the droplet alpha (below) does the work */
            if (patK == "hair") return 1 + std::sin(x * 1.9f + std::sin(y * .05f) * 2.5f) * .14f + (hh(x, y) - .5f) * .08f;
            if (patK == "cloth.wool") return 1 + (hh(x / 5, y / 5) - .5f) * .3f + (hh(x, y) - .5f) * .2f;
            if (patK == "cloth.silk") return 1 + std::sin((x + y) * .75f) * .07f + (hh(x / 12, y / 12) - .5f) * .08f;
            if (patK == "shoe.leather") return 1 + std::sin(x * .3f + std::sin(y * .2f) * 4) * std::sin(y * .26f + std::sin(x * .17f) * 4) * .14f + (hh(x, y) - .5f) * .07f;
            if (patK == "shoe.sneaker") return ((x % 8 < 2 && y % 8 < 2) ? .8f : 1.f) + std::sin(x * .39f) * std::sin(y * .39f) * .06f + (hh(x, y) - .5f) * .06f;
            if (patK == "shoe.heel") return 1 + std::sin(x * .021f) * std::sin(y * .017f) * .03f;
            return weave(x, y); };
        std::string tga = dir + nm + ".tga"; writeTga(tga, S, [&](int x, int y, uint8_t* p) { float w = pat(x, y); p[0] = uint8_t(std::clamp(ed.sgBase[2] * w, 0.f, 1.f) * 255); p[1] = uint8_t(std::clamp(ed.sgBase[1] * w, 0.f, 1.f) * 255); p[2] = uint8_t(std::clamp(ed.sgBase[0] * w, 0.f, 1.f) * 255); float av = patK == "dissolve" ? (hh(x, y) + hh(x / 2, y / 2)) * .5f : patK == "condensation" ? (std::clamp((hh(x / 3, y / 3) * .65f + hh(x, y) * .35f - .62f) / .3f, 0.f, 1.f) * .9f + .06f) /* droplet alpha: dense beads over a faint frost */ : std::clamp(ed.sgAmt, 0.f, 1.f); p[3] = uint8_t(std::clamp(av, 0.f, 1.f) * 255); }); /* dissolve: per-pixel noise in alpha drives the Mesh Dissolve amount */
        std::string tgao = dir + nm + "_orm.tga"; writeTga(tgao, S, [&](int x, int y, uint8_t* p) { float w = pat(x, y); p[0] = 255; p[1] = uint8_t(std::clamp(ed.sgRough * w, 0.f, 1.f) * 255); p[2] = 0; p[3] = 255; });
        std::string cook = binPath("blackcook");
        int r1 = std::system((quote(cook) + " texture " + quote(tga) + " " + quote(dir + nm + ".btex") + " col 256").c_str());
        int r2 = std::system((quote(cook) + " texture " + quote(tgao) + " " + quote(dir + nm + "_orm.btex") + " orm 256").c_str());
        std::error_code ec; fs::remove(tga, ec); fs::remove(tgao, ec);
        renderer.textureBust("tex/" + nm + ".btex"); renderer.textureBust("tex/" + nm + "_orm.btex");
        LOGI("baked %s (.btex %s, _orm %s)", nm.c_str(), r1 ? "failed" : "ok", r2 ? "failed" : "ok"); }
    ImGui::SameLine(); textC(DIM, ("output: tex/" + nm + ".btex").c_str());
} ImGui::End(); }
static void dlgWin() { if (!ed.dlgOpen) return; ImGui::SetNextWindowPos(ed.vpPos + V2(80, 70), ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({860, 620}, ImGuiCond_FirstUseEver); std::string t = PH_FILE_CODE "  Dialogue graph: " + ed.dlgPath + "###dlg"; if (ImGui::Begin(t.c_str(), &ed.dlgOpen)) {
    if (!ed.dlg.is_object()) ed.dlg = json::object(); if (!ed.dlg.contains("nodes") || !ed.dlg["nodes"].is_object()) ed.dlg["nodes"] = json::object(); if (!ed.dlg.contains("start")) ed.dlg["start"] = "n1";
    auto& nodes = ed.dlg["nodes"];
    std::vector<std::string> ids; for (auto& [k, v] : nodes.items()) ids.push_back(k);
    ImGui::BeginChild("##dlgnodes", {0, 250}, true); ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 org = ImGui::GetWindowPos();
    const float NW = 196, NH = 62;
    auto npos = [&](const std::string& id, int idx) -> ImVec2 { json& n = nodes[id]; if (!n.contains("_pos") || !n["_pos"].is_array() || n["_pos"].size() < 2) n["_pos"] = {(float)(12 + (idx % 4) * 212), (float)(12 + (idx / 4) * 82)}; return {n["_pos"][0].get<float>(), n["_pos"][1].get<float>()}; };
    auto idxOf = [&](const std::string& id2) { for (int i = 0; i < (int)ids.size(); i++) if (ids[i] == id2) return i; return -1; };
    for (auto& id : ids) { json& n = nodes[id]; int ia = idxOf(id);
        auto linkTo = [&](const std::string& to) { int ib = idxOf(to); if (ib < 0) return; ImVec2 a = org + npos(id, ia) + ImVec2{NW, 20}, b = org + npos(to, ib) + ImVec2{0, 20}; float k = std::max(30.f, std::fabs(b.x - a.x) * .5f); dl->AddBezierCubic(a, {a.x + k, a.y}, {b.x - k, b.y}, b, IM_COL32(150, 160, 190, 220), 2); };
        if (n.contains("next") && n["next"].is_string()) linkTo(n["next"].get<std::string>()); if (n.contains("choices") && n["choices"].is_array()) for (auto& c : n["choices"]) if (c.is_object() && c.contains("next")) linkTo(c.value("next", std::string())); }
    for (int ii = 0; ii < (int)ids.size(); ii++) { const std::string& id = ids[ii]; json& n = nodes[id]; ImVec2 p = org + npos(id, ii), q = {p.x + NW, p.y + NH}; bool sel = ed.dlgSel == id;
        dl->AddRectFilled(p, q, sel ? IM_COL32(48, 52, 66, 255) : IM_COL32(27, 27, 30, 255), 6); dl->AddRect(p, q, sel ? IM_COL32(120, 170, 255, 255) : IM_COL32(70, 72, 86, 255), 6); dl->AddRectFilled(p, {p.x + NW, p.y + 20}, IM_COL32(52, 92, 140, 255), 6);
        dl->AddText(ImGui::GetFont(), 13, {p.x + 8, p.y + 3}, IM_COL32(240, 240, 245, 255), (id + (id == ed.dlg.value("start", std::string()) ? "  [start]" : "")).c_str());
        std::string sub = n.value("speaker", std::string()) + ": " + n.value("text", std::string()); if (sub.size() > 27) sub.resize(27); dl->AddText(ImGui::GetFont(), 12, {p.x + 8, p.y + 27}, IM_COL32(200, 205, 220, 255), sub.c_str());
        ImGui::SetCursorScreenPos(p); if (ImGui::InvisibleButton(("##dn" + id).c_str(), {NW, NH})) ed.dlgSel = id;
        if (ImGui::IsItemActive()) { ImVec2 d = ImGui::GetIO().MouseDelta; if (d.x || d.y) { ImVec2 np = npos(id, ii) + d; n["_pos"] = {np.x, np.y}; } } }
    ImGui::SetCursorScreenPos({org.x, org.y + 250}); ImGui::EndChild();
    static char bSpk[128] = "", bTxt[1024] = "", bVoice[256] = "", bNext[64] = "", bChoices[512] = "", bFx[256] = ""; static std::string lastSel = "\1";
    if (ed.dlgSel != lastSel) { lastSel = ed.dlgSel; if (nodes.contains(ed.dlgSel)) { json& n = nodes[ed.dlgSel]; auto cp = [&](char* dst, size_t cap, const char* k) { std::string v = n.value(k, std::string()); strncpy(dst, v.c_str(), cap - 1); dst[cap - 1] = 0; }; cp(bSpk, sizeof bSpk, "speaker"); cp(bTxt, sizeof bTxt, "text"); cp(bVoice, sizeof bVoice, "voice"); cp(bNext, sizeof bNext, "next"); cp(bFx, sizeof bFx, "effects"); std::string ch; if (n.contains("choices") && n["choices"].is_array()) for (auto& c : n["choices"]) { if (!ch.empty()) ch += ";"; ch += c.value("text", std::string()) + ">" + c.value("next", std::string()); } strncpy(bChoices, ch.c_str(), sizeof bChoices - 1); bChoices[sizeof bChoices - 1] = 0; } }
    if (nodes.contains(ed.dlgSel)) { json& sn = nodes[ed.dlgSel];
        if (ImGui::InputText("Speaker", bSpk, sizeof bSpk)) sn["speaker"] = bSpk;
        if (ImGui::InputTextMultiline("Text", bTxt, sizeof bTxt, {0, 54})) sn["text"] = bTxt;
        if (ImGui::InputText("Voice (wav path)", bVoice, sizeof bVoice)) sn["voice"] = bVoice;
        static const char* EMOS[] = {"neutral", "warm", "happy", "sad", "angry", "fearful"}; int ei = 0; std::string cur = sn.value("emotion", std::string("neutral")); for (int i = 0; i < 6; i++) if (cur == EMOS[i]) ei = i;
        ImGui::SetNextItemWidth(180); if (ImGui::BeginCombo("Emotion", EMOS[ei])) { for (int i = 0; i < 6; i++) if (ImGui::Selectable(EMOS[i], i == ei)) sn["emotion"] = EMOS[i]; ImGui::EndCombo(); }
        if (ImGui::InputText("Next node", bNext, sizeof bNext)) sn["next"] = bNext;
        if (ImGui::InputText("Effects (give:item:n,quest:id,track:kind:t,flag:k=v)", bFx, sizeof bFx)) { if (bFx[0]) sn["effects"] = bFx; else sn.erase("effects"); }
        if (ImGui::InputText("Choices (label>next; ...)", bChoices, sizeof bChoices)) { json arr = json::array(); std::string cs = bChoices; size_t at = 0; while (at <= cs.size()) { size_t c = cs.find(';', at); std::string part = cs.substr(at, c == std::string::npos ? std::string::npos : c - at); size_t gt = part.find('>'); if (gt != std::string::npos) arr.push_back({{"text", part.substr(0, gt)}, {"next", part.substr(gt + 1)}}); if (c == std::string::npos) break; at = c + 1; } sn["choices"] = arr; }
        if (ImGui::Button("Set as start")) ed.dlg["start"] = ed.dlgSel;
        ImGui::SameLine(); if (ImGui::Button("Delete node")) { nodes.erase(ed.dlgSel); ed.dlgSel.clear(); }
    }
    if (ImGui::Button(PH_FILE_PLUS "  New node")) { int k = 1; std::string id; do id = "n" + std::to_string(k++); while (nodes.contains(id)); nodes[id] = {{"speaker", ""}, {"text", ""}, {"voice", ""}, {"emotion", "neutral"}, {"next", ""}}; ed.dlgSel = id; }
    ImGui::SameLine(); if (ImGui::Button(PH_FLOPPY_DISK "  Save dialogue")) { writeText(ed.dlgPath, ed.dlg.dump(2)); LOGI("saved dialogue %s", ed.dlgPath.c_str()); }
    textC(DIM, "Runtime: dialogue.lua (dlg.play). Voice wav envelope drives anim.face via faceAudio; emotion sets brow.");
} ImGui::End(); }
static void graphWin() { if (!ed.graphOpen) return; ImGui::SetNextWindowPos(ed.vpPos + V2(24, 56), ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({850, 430}, ImGuiCond_FirstUseEver); std::string t = PH_GRAPH "  " + ed.graphPath + "###graph"; if (ImGui::Begin(t.c_str(), &ed.graphOpen)) { CAnimator* an = nullptr; Model* md = nullptr; for (auto& e : world.ents) if (auto a = e->get<CAnimator>(); a && a->graph == ed.graphPath && (!an || isSel(e->id))) { an = a; if (auto m = e->get<CModel>()) md = renderer.model(m->path); } bool ch = false; if (ImGui::Button(PH_FLOPPY_DISK "  Save")) { writeText(ed.graphPath, ed.graph.dump(2)); LOGI("saved %s", ed.graphPath.c_str()); } ImGui::SameLine(); textC(DIM, an ? "Weights are live from the character in the level." : "No character in this level uses this graph."); ImGui::PushStyleColor(ImGuiCol_ChildBg, cChildBg); ImGui::BeginChild("cv", {0, 0}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse); auto d = ImGui::GetWindowDrawList(); V2 o = ImGui::GetWindowPos(), s = ImGui::GetWindowSize(); for (float x = 0; x < s.x; x += 24) for (float y = 0; y < s.y; y += 24) d->AddRectFilled({o.x + x, o.y + y}, {o.x + x + 1.5f, o.y + y + 1.5f}, cCanvasDot);
        auto& loco = ed.graph["locomotion"]; if (!loco.is_object()) loco = json::object(); static const GNode ns[] = {{"idle", "Idle", BLUE, {16, 14}, 178, 78, 0}, {"walk", "Walk", BLUE, {16, 112}, 178, 104, 1}, {"run", "Run", BLUE, {16, 236}, 178, 104, 2}, {"blend", "Speed blend", GREEN, {250, 112}, 170, 62, -1}, {"air", "In the air", ORANGE, {250, 236}, 170, 78, 3}, {"aim", "Aim and recoil", PURPLE, {472, 112}, 160, 62, -2}, {"feet", "Foot IK", PINK, {472, 220}, 168, 62, -3}, {"out", "Pose", TXT, {690, 150}, 100, 32, -4}}; auto pos = [&](const GNode& n) { V2 p = n.def; if (ed.graph.contains("ui") && ed.graph["ui"].contains(n.id)) p = {ed.graph["ui"][n.id][0], ed.graph["ui"][n.id][1]}; return V2{o.x + p.x, o.y + p.y}; }; auto wt = [&](int l) { return an && l >= 0 && l < (int)an->layers.size() ? an->layers[l].weight : 0.f; };
        auto link = [&](int a, int b, float w) { V2 p = pos(ns[a]), q = pos(ns[b]); p = {p.x + ns[a].w, p.y + 15}; q = {q.x, q.y + 15}; float k = std::max(30.f, std::fabs(q.x - p.x) * .5f); d->AddBezierCubic(p, {p.x + k, p.y}, {q.x - k, q.y}, q, w > .02f ? C(0x9fd668, .35f + .65f * w) : C(0x4a4a50), 1.5f + w * 2); d->AddCircleFilled(p, 4, C(0x8a8a90)); d->AddCircleFilled(q, 4, C(0x8a8a90)); }; float on = an ? 1.f : 0.f; link(0, 3, wt(0)); link(1, 3, wt(1)); link(2, 3, wt(2)); link(3, 5, on * (1 - wt(3))); link(4, 5, wt(3)); link(5, 6, on); link(6, 7, on);
        for (int i = 0; i < 8; i++) { auto& n = ns[i]; V2 p = pos(n); d->AddRectFilled(p, {p.x + n.w, p.y + n.h}, C(0x1b1b1e), 7); d->AddRectFilled(p, {p.x + n.w, p.y + 28}, C(0x28282c), 7, ImDrawFlags_RoundCornersTop); d->AddRectFilled({p.x, p.y + 27}, {p.x + n.w, p.y + 29}, n.c); d->AddText(ui.semi, 14, {p.x + 10, p.y + 6}, TXT, n.title); ImGui::PushID(i); ImGui::SetCursorScreenPos(p); ImGui::InvisibleButton("mv", {n.w, 27}); if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 2)) { auto dl = ImGui::GetIO().MouseDelta; ed.graph["ui"][n.id] = {p.x - o.x + dl.x, p.y - o.y + dl.y}; } auto put = [&](float y) { ImGui::SetCursorScreenPos({p.x + 10, p.y + y}); ImGui::SetNextItemWidth(n.w - 20); }; char b[64] = "";
            if (n.layer >= 0) { json& st = i == 4 ? ed.graph["air"] : loco[n.id]; if (!st.is_object()) st = json::object(); std::string cl = st.value("clip", std::string(i == 4 ? "run" : n.id)); put(36); if (ImGui::BeginCombo("##c", cl.c_str())) { if (md) for (auto& c : md->clips) if (ImGui::Selectable(c.name.c_str(), c.name == cl)) { st["clip"] = c.name; ch = true; } ImGui::EndCombo(); } if (i == 1 || i == 2) { float v = st.value("speed", i == 1 ? 1.5f : 4.4f); put(62); if (ImGui::DragFloat("##s", &v, .01f, .1f, 12, "%.2f m/s")) { st["speed"] = v; ch = true; } } float w = wt(n.layer), y = p.y + n.h - 9; d->AddRectFilled({p.x + 10, y}, {p.x + n.w - 10, y + 3}, C(0x2e2e33), 2); d->AddRectFilled({p.x + 10, y}, {p.x + 10 + (n.w - 20) * w, y + 3}, GREEN, 2); } else if (i == 3) snprintf(b, 64, "%.2f m/s", an ? std::sqrt(an->sF * an->sF + an->sR * an->sR) : 0.f); else if (i == 5) snprintf(b, 64, "Weight  %.2f", an ? an->aimW : 0.f); else if (i == 6) snprintf(b, 64, "Plants feet on ground"); d->AddText({p.x + 10, p.y + 36}, DIM, b); ImGui::PopID(); } if (ch) for (auto& e : world.ents) if (auto a = e->get<CAnimator>(); a && a->graph == ed.graphPath) a->g = ed.graph; ImGui::EndChild(); ImGui::PopStyleColor(); } ImGui::End(); }
// ---- commands, title bar, menus --------------------------------------------------------------------------------
struct Cmd { std::string icon, name, key; std::function<void()> run; };
static std::vector<Cmd> commands() { std::vector<Cmd> c = {{PH_PLAY, world.playing ? "Stop" : "Play", "Ctrl+P", [] { world.playing ? stopPlay() : startPlay(); }}, {PH_APP_WINDOW, "Play in its own window", "", playWindow}, {PH_FLOPPY_DISK, "Save level", "Ctrl+S", [] { save(world.levelPath); }}, {PH_ANDROID_LOGO, "Build Android APK", "", [] { android("all"); }}, {PH_GEAR, "Project settings", "", [] { pjSync(); ed.projOpen = true; }}, {PH_GEAR, "Preferences", "", [] { ed.prefsOpen = true; }}, {PH_GRADUATION_CAP, "Getting started", "", [] { ed.tutOpen = true; }}, {PH_MAGIC_WAND, "Engine AI assistant", "", [] { ed.aiOpen = true; }}, {PH_PERSON, "Face graph", "", [] { openFace("face/greeting.face.json"); }}, {PH_GRAPH, "Animation controller", "", [] { std::string gp = "anim/controller.json"; if (auto e = cur()) if (auto a = e->get<CAnimator>(); a && !a->graph.empty()) gp = a->graph; openCtrl(gp); }}, {PH_GEAR, "Build profiles", "", [] { ed.bpOpen = true; }}, {PH_ARROW_U_UP_LEFT, "Undo", "Ctrl+Z", [] { undo(-1); }}, {PH_ARROW_U_UP_RIGHT, "Redo", "Ctrl+Y", [] { undo(1); }}, {PH_CROSSHAIR, "Focus selection", "F", focus}, {PH_DOWNLOAD_SIMPLE, "Import a model", "", [] { ed.importOpen = true; }}, {PH_PACKAGE, "Create prefab from selection", "", [] { if (auto e = cur()) { ed.prefabNewOpen = true; ed.prefabNewId = e->id; snprintf(ed.prefabName, sizeof ed.prefabName, "%s", e->name.c_str()); } }}}; for (int i = 0; i < 18; i++) c.push_back({PH_PLUS, std::string("Create ") + CREATE[i], "", [i] { create(i); }}); return c; }
static void vsWin() {
    if (!ed.vsOpen) return;
    ImGui::SetNextWindowPos(ed.vpPos + V2(140, 120), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({640, 500}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Visual Script Debugger", &ed.vsOpen)) { ImGui::End(); return; }
    ImGui::SetNextItemWidth(320); ImGui::InputText("Graph", &ed.vsPath);
    ImGui::SameLine(); if (ImGui::Button("Open")) openVs(ed.vsPath);
    if (ImGui::Button(vsdbgBreakMode() ? "Continue" : "Break mode")) vsdbgSetBreakMode(!vsdbgBreakMode());
    ImGui::SameLine(); if (ImGui::Button("Step")) vsdbgStep();
    ImGui::SameLine(); if (ImGui::Button("Clear trace")) vsdbgClear();
    if (!world.playing) textC(YELLOW, "Play the scene to debug a running vscript.lua graph; click [ ] to toggle breakpoints.");
    ImGui::Separator();
    if (ed.vs.is_object() && ed.vs.contains("nodes") && ed.vs["nodes"].is_object()) {
        ImGui::BeginChild("vsnodes", {0, 150});
        for (auto& [id, n] : ed.vs["nodes"].items()) {
            ImGui::PushID(id.c_str());
            bool brk = vsdbgIsBreak(id);
            if (ImGui::Button(brk ? "[x]" : "[ ]", {34, 0})) vsdbgSetBreak(id, !brk);
            ImGui::SameLine();
            std::string ty = n.is_object() ? n.value("type", std::string("?")) : "?";
            std::string lbl = n.is_object() ? n.value("text", std::string("")) : "";
            ImGui::Text("%s  %s %s", id.c_str(), ty.c_str(), lbl.c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    ImGui::SeparatorText("Trace");
    ImGui::BeginChild("vstrace");
    for (auto& msg : vsdbgTrace()) textC(TXT, msg.c_str());
    if (ed.scrollLog) ImGui::SetScrollHereY(1);
    ImGui::EndChild();
    ImGui::End();
}
static void bpSyncBuffers() { if (ed.profiles.empty()) return; auto& p = ed.profiles[ed.bpSel]; snprintf(ed.bpName, sizeof ed.bpName, "%s", p.name.c_str()); snprintf(ed.bpDefines, sizeof ed.bpDefines, "%s", p.defines.c_str()); snprintf(ed.bpInputmap, sizeof ed.bpInputmap, "%s", p.inputmap.c_str()); ed.bpSynced = true; }
static void bpWin() {
    if (!ed.bpOpen) return;
    if (!ed.bpLoaded) { bpLoadProfiles(); bpSyncBuffers(); }
    if (ed.profiles.empty()) return;
    ed.bpSel = std::clamp(ed.bpSel, 0, (int)ed.profiles.size() - 1);
    if (!ed.bpSynced) bpSyncBuffers();
    ImGui::SetNextWindowPos(ed.vpPos + V2(170, 100), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({780, 660}, ImGuiCond_FirstUseEver);
    std::string t = PH_GEAR "  Build profiles###bp";
    if (ImGui::Begin(t.c_str(), &ed.bpOpen)) {
        auto& p = ed.profiles[ed.bpSel];
        ImGui::BeginChild("bplist", {0, 112}, true);
        for (int i = 0; i < (int)ed.profiles.size(); i++) { auto& pr = ed.profiles[i]; std::string label = pr.name + "   ·   " + BP_PLATFORMS[pr.platform] + (pr.mainMenu ? "   ·   menu" : ""); if (ImGui::Selectable(label.c_str(), i == ed.bpSel)) { ed.bpSel = i; bpSyncBuffers(); } }
        ImGui::EndChild();
        if (ImGui::Button(PH_PLUS "  New profile")) { BPProfile np; np.scenes = p.scenes.empty() ? std::vector<std::string>{project.startLevel} : p.scenes; np.platform = p.platform; np.quality = p.quality; np.defines = p.defines; np.inputmap = p.inputmap; np.mainMenu = p.mainMenu; ed.profiles.push_back(np); ed.bpSel = (int)ed.profiles.size() - 1; bpSyncBuffers(); }
        ImGui::SameLine(); if (ImGui::Button(PH_COPY "  Duplicate")) { BPProfile cp = p; cp.name += " copy"; ed.profiles.insert(ed.profiles.begin() + ed.bpSel + 1, cp); ed.bpSel++; bpSyncBuffers(); }
        ImGui::SameLine(); if (ImGui::Button(PH_TRASH "  Delete") && ed.profiles.size() > 1) { ed.profiles.erase(ed.profiles.begin() + ed.bpSel); ed.bpSel = std::clamp(ed.bpSel, 0, (int)ed.profiles.size() - 1); bpSyncBuffers(); }
        ImGui::Separator();
        ImGui::SetNextItemWidth(300); if (ImGui::InputText("Name", ed.bpName, sizeof ed.bpName)) p.name = ed.bpName;
        ImGui::SetNextItemWidth(300); if (ImGui::BeginCombo("Platform", BP_PLATFORMS[p.platform])) { for (int i = 0; i < 4; i++) if (ImGui::Selectable(BP_PLATFORMS[i], i == p.platform)) p.platform = i; ImGui::EndCombo(); }
        ImGui::SetNextItemWidth(300); if (ImGui::BeginCombo("Quality preset", BP_QUALITIES[p.quality])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(BP_QUALITIES[i], i == p.quality)) p.quality = i; ImGui::EndCombo(); }
        ImGui::SameLine(); textC(DIM, "(player settings — Auto uses engine defaults)");
        ImGui::Checkbox("Main menu at boot (menu shell with Play + scene list)", &p.mainMenu);
        ImGui::SeparatorText("Scenes — first one is the boot scene");
        for (int i = 0; i < (int)p.scenes.size(); i++) {
            ImGui::PushID(i);
            if (i == 0) { ImGui::TextUnformatted(PH_STAR); ImGui::SameLine(); } else { ImGui::Dummy({16, 0}); ImGui::SameLine(); }
            std::string sc = p.scenes[i]; bool miss = !fs::exists(fs::path(vfs().projectDir) / sc);
            ImGui::TextUnformatted(sc.c_str());
            if (miss) { ImGui::SameLine(); ImGui::TextColored(ImVec4(.9f, .55f, .3f, 1), "(missing)"); }
            ImGui::SameLine(); ImGui::SetCursorPosX(std::max(ImGui::GetWindowWidth() - 104.f, 60.f));
            if (i > 0 && iconBtn("up", PH_CARET_UP, {28, 20}, false)) std::swap(p.scenes[i], p.scenes[i - 1]);
            ImGui::SameLine(); if (i + 1 < (int)p.scenes.size() && iconBtn("dn", PH_CARET_DOWN, {28, 20}, false)) std::swap(p.scenes[i], p.scenes[i + 1]);
            ImGui::SameLine(); if (iconBtn("rm", PH_X, {28, 20}, false)) { p.scenes.erase(p.scenes.begin() + i); ImGui::PopID(); break; }
            ImGui::PopID();
        }
        ImGui::SetNextItemWidth(340); ImGui::InputTextWithHint("##scene", "levels/harbour.blevel", ed.bpScene, sizeof ed.bpScene);
        ImGui::SameLine(); if (ImGui::Button(PH_PLUS "  Add scene") && ed.bpScene[0]) { p.scenes.push_back(ed.bpScene); ed.bpScene[0] = 0; }
        ImGui::SeparatorText("Scripting / input");
        ImGui::SetNextItemWidth(430); if (ImGui::InputTextWithHint("Defines", "SHIPPING;DEBUG_HUD", ed.bpDefines, sizeof ed.bpDefines)) p.defines = ed.bpDefines;
        ImGui::SameLine(); if (ImGui::Button("Input actions...")) ed.inputOpen = true;
        ImGui::SetNextItemWidth(340); if (ImGui::InputText("Inputmap file", ed.bpInputmap, sizeof ed.bpInputmap)) p.inputmap = ed.bpInputmap;
        textC(DIM, "Defines separated by ; or , — query in Lua: game.define(\"SHIPPING\"), game.defines(), game.preset().");
        textC(DIM, "Inputmap file is relative to content/ (default inputmap.json).");
        ImGui::Separator();
        if (ImGui::Button(PH_FLOPPY_DISK "  Apply to project")) { bpApplyProfile(p); bpSaveProfiles(); }
        ImGui::SameLine(); if (ImGui::Button(PH_PLAY "  Build")) { if (ed.task) LOGW("a task is already running"); else bpBuild(p); }
        ImGui::SameLine(); if (ImGui::Button(PH_FILE_CODE "  Write build script")) { std::string sp = bpWriteScript(p); LOGI("build script written: %s", sp.c_str()); }
        if (ed.task) { ImGui::SameLine(); ImGui::TextDisabled("running: %s...", ed.taskName.c_str()); }
        textC(DIM, "Apply writes black.project.json (boot scene, quality, defines, inputmap, main menu) — the player boots with these settings.");
        textC(DIM, "Build uses the configured engine build dir (build/<preset> or ~/build/<preset>) and streams output to the Console. Android runs blackdroid (build + package APK).");
    }
    ImGui::End();
}
static void palette() { if (ed.palOpen) { ImGui::OpenPopup("pal"); ed.palOpen = false; ed.palette[0] = 0; ed.palSel = 0; } auto vp = ImGui::GetMainViewport(); if (!ImGui::IsPopupOpen("pal")) return; ImGui::SetNextWindowPos({vp->Pos.x + vp->Size.x / 2 - 260, vp->Pos.y + 90}); ImGui::SetNextWindowSize({520, 400}); if (!ImGui::BeginPopup("pal", ImGuiWindowFlags_NoMove)) return; if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); ImGui::SetNextItemWidth(-1); if (ImGui::InputTextWithHint("##q", "Search entities, assets and commands", ed.palette, sizeof ed.palette)) ed.palSel = 0; std::vector<Cmd> r; for (auto& c : commands()) if (match(c.name, ed.palette)) r.push_back(c);
    if (ed.palette[0]) { for (auto& e : world.ents) if (match(e->name, ed.palette) && r.size() < 60) { int id = e->id; auto L = lookOf(*e); r.push_back({L.icon, e->name, L.note, [id] { ed.sel = {id}; ed.scrollTo = id; focus(); }}); } std::error_code ec; for (auto& f : fs::recursive_directory_iterator(vfs().projectDir, ec)) { std::string n = f.path().filename().string(); auto a = atype(n); if (a && match(n, ed.palette) && r.size() < 90) { std::string rel = fs::relative(f.path(), vfs().projectDir, ec).generic_string(); r.push_back({a->icon, n, a->name, [rel] { openAsset(rel); }}); } } } if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) ed.palSel++; if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) ed.palSel--; ed.palSel = std::clamp(ed.palSel, 0, std::max(0, (int)r.size() - 1)); bool ent = ImGui::IsKeyPressed(ImGuiKey_Enter); std::function<void()> go;
    ImGui::BeginChild("res"); for (int i = 0; i < (int)r.size(); i++) { ImGui::PushID(i); V2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x; if (ImGui::Selectable("##r", i == ed.palSel, 0, {0, 22}) || (ent && i == ed.palSel)) go = r[i].run; auto d = ImGui::GetWindowDrawList(); d->AddText({p.x + 8, p.y + 3}, C(0xa8a8ae), r[i].icon.c_str()); d->AddText({p.x + 34, p.y + 3}, TXT, r[i].name.c_str()); d->AddText({p.x + w - ImGui::CalcTextSize(r[i].key.c_str()).x - 8, p.y + 3}, DIM, r[i].key.c_str()); ImGui::PopID(); } ImGui::EndChild(); if (go || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); if (go) go(); }
// Closing with unsaved work asks first, however the window is closed.
static void confirmDialog() {
    if (ed.confirmOpen && !ImGui::IsPopupOpen("Switch scene?")) ImGui::OpenPopup("Switch scene?");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5f, .5f});
    if (ImGui::BeginPopupModal("Switch scene?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        bool rec = ed.confirmKind == "recover"; if (rec) ImGui::Text("A newer autosave backup exists for %s.", world.levelPath.c_str()); else ImGui::Text("Save changes to %s first?", world.levelPath.c_str());
        textC(DIM, rec ? "Restore the backup, or discard it and keep the saved scene." : ed.confirmKind == "new" ? "You are starting a new scene." : "You are opening another scene.");
        ImGui::Dummy({0, 6});
        if (ImGui::Button(rec ? "Restore autosave" : "Save and continue", {150, 0})) { confirmScene(true); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button(rec ? "Discard backup" : "Don't save", {110, 0})) { confirmScene(false); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {90, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ed.confirmOpen = false; ed.confirmKind.clear(); ed.confirmPath.clear(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}
static void quitDialog() { if (glfwWindowShouldClose(ed.win)) { glfwSetWindowShouldClose(ed.win, 0); ed.quit = true; } if (ed.quit && !ed.dirty) { ed.leave = true; return; } if (ed.quit) { ed.quit = false; ImGui::OpenPopup("Save changes?"); } ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5f, .5f}); if (ImGui::BeginPopupModal("Save changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) { ImGui::Text("%s has changes that are not saved.", world.levelPath.c_str()); if (world.playing) textC(DIM, "The game is stopped before saving."); ImGui::Dummy({0, 6}); if (ImGui::Button("Save", {96, 0})) { if (world.playing) stopPlay(); if (ed.scenes.empty()) save(world.levelPath); else saveAllScenes(); ed.leave = !ed.dirty; ImGui::CloseCurrentPopup(); } ImGui::SameLine(); if (ImGui::Button("Don't save", {96, 0})) { ed.leave = true; ImGui::CloseCurrentPopup(); } ImGui::SameLine(); if (ImGui::Button("Cancel", {96, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); } }
#ifndef __APPLE__
static const float TITLE = 28; // the editor draws its own window chrome so it looks the same on every desktop
static void titleBar(float w) { auto d = ImGui::GetWindowDrawList(); V2 p = ImGui::GetWindowPos(); d->AddRectFilled(p, {p.x + w, p.y + TITLE}, world.playing ? (ed.theme ? C(0xcfe0f2) : C(0x24344d)) : cTitleBar); ImU32 cs[] = {C(0xff5f57), C(0xfebc2e), C(0x28c840)}; bool act = glfwGetWindowAttrib(ed.win, GLFW_FOCUSED), big = glfwGetWindowAttrib(ed.win, GLFW_MAXIMIZED); auto mp = ImGui::GetIO().MousePos; bool over = mp.x >= p.x + 4 && mp.x < p.x + 62 && mp.y >= p.y && mp.y < p.y + TITLE; static const char* tip[] = {"Close", "Minimize", "Maximize"}; for (int i = 0; i < 3; i++) { V2 c{p.x + 14 + i * 19.f, p.y + 14}; d->AddCircleFilled(c, 5.8f, act || over ? cs[i] : C(0x4a4c4c));
        if (over) { ImU32 k = C(0x000000, .62f); float r = 2.6f; if (i == 0) d->AddLine({c.x - r, c.y - r}, {c.x + r, c.y + r}, k, 1.3f), d->AddLine({c.x - r, c.y + r}, {c.x + r, c.y - r}, k, 1.3f); if (i == 1 || i == 2) d->AddLine({c.x - 3.2f, c.y}, {c.x + 3.2f, c.y}, k, 1.5f); if (i == 2 && !big) d->AddLine({c.x, c.y - 3.2f}, {c.x, c.y + 3.2f}, k, 1.5f); } ImGui::SetCursorScreenPos({c.x - 8, c.y - 8}); ImGui::PushID(i); if (ImGui::InvisibleButton("tl", {16, 16})) { if (i == 0) ed.quit = true; if (i == 1) glfwIconifyWindow(ed.win); if (i == 2) glfwGetWindowAttrib(ed.win, GLFW_MAXIMIZED) ? glfwRestoreWindow(ed.win) : glfwMaximizeWindow(ed.win); } if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", i == 2 && big ? "Restore" : tip[i]); ImGui::PopID(); } std::string t = project.name + " - " + world.levelPath + (ed.dirty ? " *" : "") + (ed.scenes.size() > 1 ? " (+" + std::to_string(ed.scenes.size() - 1) + " more scenes)" : "") + " - Black Editor"; d->AddText(ui.semi, 13.5f, {p.x + 70, p.y + 6}, cTitleText, t.c_str()); ImGui::SetCursorScreenPos({p.x + 70, p.y}); ImGui::InvisibleButton("drag", {w - 70, TITLE}); if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) big ? glfwRestoreWindow(ed.win) : glfwMaximizeWindow(ed.win); static double gx, gy; if (ImGui::IsItemActivated()) glfwGetCursorPos(ed.win, &gx, &gy); if (ImGui::IsItemActive()) { double x, y; int wx, wy; glfwGetCursorPos(ed.win, &x, &y); glfwGetWindowPos(ed.win, &wx, &wy); if (x != gx || y != gy) glfwSetWindowPos(ed.win, wx + int(x - gx), wy + int(y - gy)); } }
static void resizeEdges(int w, int h) { static int mode = 0; auto& io = ImGui::GetIO(); if (uiInputCaptured) return; bool r = io.MousePos.x > w - 5 && io.MousePos.x <= w, b = io.MousePos.y > h - 5 && io.MousePos.y <= h; int m = (r ? 1 : 0) | (b ? 2 : 0), k = mode ? mode : m; if (k) ImGui::SetMouseCursor(k == 3 ? ImGuiMouseCursor_ResizeNWSE : k == 1 ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS); if (ImGui::IsMouseClicked(0)) mode = m; if (!ImGui::IsMouseDown(0)) mode = 0; if (mode) { int ww, hh; glfwGetWindowSize(ed.win, &ww, &hh); int nw = mode & 1 ? std::max(960, (int)io.MousePos.x + 1) : ww, nh = mode & 2 ? std::max(560, (int)io.MousePos.y + 1) : hh; if (nw != ww || nh != hh) glfwSetWindowSize(ed.win, nw, nh); } }
#else
static const float TITLE = 0; static void titleBar(float) {} static void resizeEdges(int, int) {}
#endif

// ---- layout presets, undo history, camera bookmarks (Jasper-style editor systems) ----
static std::string layoutDir() { return projectRoot() + "/.blackeditor/layouts"; }
static std::string filteredIni() { size_t sz = 0; const char* p = ImGui::SaveIniSettingsToMemory(&sz); std::string ini(p ? p : "", sz); /* 1.93: buffer owned by the ImGui context - do not free */ std::string out; bool skip = false; std::istringstream ss(ini); std::string line; while (std::getline(ss, line)) { if (!line.empty() && line[0] == '[') skip = line.find("###") != std::string::npos; if (!skip) { out += line; out += '\n'; } } return out; }
static std::string layoutIniHash() { std::string s2 = filteredIni(); unsigned long long h = 1469598103934665603ULL; for (unsigned char c : s2) { h ^= c; h *= 1099511628211ULL; } char b[32]; snprintf(b, sizeof b, "%llx", h); return b; }
static void saveLayoutPreset(const std::string& name) { std::error_code ec; fs::create_directories(layoutDir(), ec); std::string fn; for (char c : name) fn += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') ? c : '_'; if (fn.empty()) fn = "Layout"; json j; j["name"] = name; j["ini"] = filteredIni(); j["variant"] = ed.layoutVariant; j["panels"] = {{"Hierarchy", ed.showHierarchy}, {"Inspector", ed.showInspector}, {"Assets", ed.showAssets}, {"Console", ed.showConsole}, {"Statistics", ed.showStats}}; writeText(layoutDir() + "/" + fn + ".layout.json", j.dump(2)); ed.layoutName = name; ed.layoutBase = layoutIniHash(); ed.layoutDirty = false; LOGI("saved layout preset %s", name.c_str()); }
static void applyLayoutNow(const std::string& name, const std::string& ini, const json& panels, int variant) { if (!ini.empty()) { ImGui::LoadIniSettingsFromMemory(ini.c_str(), ini.size()); ed.laid = true; } else { ed.layoutVariant = variant; ed.laid = false; ed.layoutBase.clear(); }
    if (panels.is_object()) { ed.showHierarchy = panels.value("Hierarchy", true); ed.showInspector = panels.value("Inspector", true); ed.showAssets = panels.value("Assets", true); ed.showConsole = panels.value("Console", true); ed.showStats = panels.value("Statistics", true); }
    ed.layoutName = name; ed.layoutDirty = false; if (!ini.empty()) ed.layoutBase = layoutIniHash(); }
static void applyLayoutPreset(const std::string& name, const std::string& ini, const json& panels, int variant) { if (ed.layoutDirty && name != ed.layoutName && !ini.empty()) { ed.layoutConfirm = true; ed.layoutPendingName = name; ed.layoutPendingIni = ini; ed.layoutPendingPanels = panels; ed.layoutVariant = variant; return; } applyLayoutNow(name, ini, panels, variant); }
static void layoutMenu() { if (ImGui::MenuItem("  Default")) applyLayoutPreset("Default", "", json(), 0); if (ImGui::MenuItem("  Wide")) applyLayoutPreset("Wide", "", json(), 1); if (ImGui::MenuItem("  Compact (no Statistics)")) { ed.showStats = false; applyLayoutPreset("Compact", "", json(), 0); }
    ImGui::Separator(); ImGui::TextDisabled("  Saved presets");
    std::error_code ec; if (fs::exists(layoutDir(), ec)) { std::vector<std::string> files; for (auto& f : fs::directory_iterator(layoutDir(), ec)) if (f.path().extension() == ".json") files.push_back(f.path().string()); std::sort(files.begin(), files.end());
        for (auto& fp : files) { json j = json::parse(bpReadAbs(fp), nullptr, false); if (!j.is_object()) continue; std::string nm = j.value("name", std::string("Layout")); if (ImGui::MenuItem(("  " + nm).c_str())) applyLayoutPreset(nm, j.value("ini", std::string()), j.value("panels", json()), j.value("variant", 0)); } }
    ImGui::Separator(); ImGui::SetNextItemWidth(150); ImGui::InputTextWithHint("##lname", "Preset name", ed.layoutNameBuf, sizeof ed.layoutNameBuf); ImGui::SameLine(); if (ImGui::MenuItem("Save current")) saveLayoutPreset(ed.layoutNameBuf[0] ? std::string(ed.layoutNameBuf) : ed.layoutName); }
static void undoWin() { if (!ed.undoOpen) return; ImGui::SetNextWindowSize({380, 420}, ImGuiCond_FirstUseEver); if (!ImGui::Begin(PH_CLOCK_COUNTER_CLOCKWISE "  Undo History###undo", &ed.undoOpen)) { ImGui::End(); return; }
    if (ImGui::Button(PH_ARROW_U_UP_LEFT "  Undo")) undo(-1); ImGui::SameLine(); if (ImGui::Button(PH_ARROW_U_UP_RIGHT "  Redo")) undo(1);
    ImGui::Separator(); ImGui::BeginChild("hist", {0, 0});
    for (int i = (int)ed.hist.size() - 1; i >= 0; i--) { char b[128]; snprintf(b, sizeof b, "#%d  %zu KB%s", i, ed.hist[i].size() / 1024, i == ed.hi ? "  <- current" : ""); if (ImGui::Selectable(b, i == ed.hi)) { while (ed.hi > i) undo(-1); while (ed.hi < i) undo(1); } }
    ImGui::EndChild(); ImGui::End(); }
static void bkWin() { if (!ed.bkOpen) return; ImGui::SetNextWindowSize({380, 320}, ImGuiCond_FirstUseEver); if (!ImGui::Begin(PH_BOOKMARK "  Bookmarks###bk", &ed.bkOpen)) { ImGui::End(); return; }
    textC(DIM, "Ctrl+1..4 jump to a bookmark. Saved in editor preferences.");
    if (ImGui::Button(PH_BOOKMARK "  Bookmark current camera")) { char b[64]; snprintf(b, sizeof b, "Bookmark %zu", ed.bk.size() + 1); ed.bk.push_back({b, ed.cam}); prefsSave(); }
    ImGui::Separator();
    for (int i = 0; i < (int)ed.bk.size(); i++) { ImGui::PushID(i); if (ImGui::Button("Go")) ed.cam = ed.bk[i].second; ImGui::SameLine(); ImGui::TextUnformatted(ed.bk[i].first.c_str()); ImGui::SameLine(); char tb[32]; snprintf(tb, sizeof tb, "Delete##%d", i); if (ImGui::Button(tb)) { ed.bk.erase(ed.bk.begin() + i); prefsSave(); ImGui::PopID(); break; } ImGui::PopID(); }
    ImGui::End(); }
static void layoutWin() { if (!ed.layoutConfirm) return; if (!ImGui::IsPopupOpen("Switch layout?")) ImGui::OpenPopup("Switch layout?"); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5f, .5f});
    if (ImGui::BeginPopupModal("Switch layout?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text("The current layout (%s) has unsaved changes.", ed.layoutName.c_str()); textC(DIM, "Switching discards them unless you save the current layout first."); ImGui::Dummy({0, 6});
        if (ImGui::Button("Save current and switch", {195, 0})) { saveLayoutPreset(ed.layoutName); applyLayoutNow(ed.layoutPendingName, ed.layoutPendingIni, ed.layoutPendingPanels, ed.layoutVariant); ed.layoutConfirm = false; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Switch anyway", {130, 0})) { applyLayoutNow(ed.layoutPendingName, ed.layoutPendingIni, ed.layoutPendingPanels, ed.layoutVariant); ed.layoutConfirm = false; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", {90, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ed.layoutConfirm = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup(); } }
static void menu(int i) { auto M = [](const char* n, const char* k = nullptr, bool en = true) { return ImGui::MenuItem(n, k, false, en); };
    if (i == 0) { if (M(PH_FILE_PLUS "  New scene...")) ed.newOpen = true; if (ImGui::BeginMenu(PH_FOLDER_OPEN "  Open level")) { std::error_code ec; std::vector<std::string> l; for (auto& f : fs::directory_iterator(fs::path(vfs().projectDir) / "levels", ec)) l.push_back(f.path().filename().string()); std::sort(l.begin(), l.end()); for (auto& f : l) if (M(ends(f, ".autosave") ? (f + "  (autosave backup)").c_str() : f.c_str())) openLevel("levels/" + f); ImGui::EndMenu(); } if (M(PH_FLOPPY_DISK "  Save", firstChord(bindingOf("save")).c_str())) save(world.levelPath); if (M(PH_FLOPPY_DISK_BACK "  Save as...")) { ed.saveAsOpen = true; ed.saveAs = world.levelPath; } ImGui::Separator(); if (M(PH_DOWNLOAD_SIMPLE "  Import a model...")) ed.importOpen = true; ImGui::Separator(); if (M(PH_SIGN_OUT "  Quit")) ed.quit = true; }
    if (i == 1) { if (M(PH_ARROW_U_UP_LEFT "  Undo", firstChord(bindingOf("undo")).c_str(), ed.hi > 0)) undo(-1); if (M(PH_ARROW_U_UP_RIGHT "  Redo", firstChord(bindingOf("redo")).c_str(), ed.hi + 1 < (int)ed.hist.size())) undo(1); ImGui::Separator(); if (M(PH_COPY "  Duplicate", firstChord(bindingOf("duplicate")).c_str(), cur())) duplicate(); if (M(PH_TRASH "  Delete", firstChord(bindingOf("delete")).c_str(), cur())) removeSel(); if (M(PH_SELECTION_ALL "  Select all", firstChord(bindingOf("selectAll")).c_str())) selectAll(); ImGui::Separator(); if (M(PH_GEAR "  Preferences...")) ed.prefsOpen = true; }
    if (i == 2) { const char* ic[] = {PH_CUBE, PH_CIRCLE, PH_CYLINDER, PH_CIRCLE_NOTCH, PH_SQUARE, PH_SUN_DIM, PH_VIDEO_CAMERA, PH_APP_WINDOW, PH_PACKAGE, PH_PERSON, PH_CLOUD_SUN, PH_CIRCLE_DASHED, PH_T_SHIRT, PH_FLAG, PH_WIND, PH_DRESS, PH_BUILDINGS, PH_SPARKLE, PH_BEZIER_CURVE, PH_CLOUD_FOG}; for (int k = 0; k < 20; k++) { if (k == 5 || k == 7 || k == 10 || k == 12 || k == 16 || k == 18) ImGui::Separator(); if (M((std::string(ic[k]) + "  " + CREATE[k]).c_str())) create(k); } }
    if (i == 3) { ImGui::MenuItem("Auto save scenes", nullptr, &ed.autoSave); ImGui::MenuItem("Scenes...", nullptr, &ed.showScenes); if (M(PH_FLOPPY_DISK "  Auto save now")) { if (world.playing) stopPlay(); save(world.levelPath); } ImGui::Separator(); ImGui::MenuItem("Grid", "G", &ed.grid); ImGui::MenuItem("Light and camera icons", nullptr, &ed.icons); ImGui::MenuItem("Selection bounds", nullptr, &ed.wire); ImGui::Separator(); { bool pe = ed.physEdit; if (ImGui::MenuItem("Edit-time physics", nullptr, &pe)) feSet(pe); } if (ed.physEdit && M("  Bake transforms")) feBake(); if (M("Reset layout")) { ed.laid = false; ed.layoutVariant = 0; ed.layoutName = "Default"; ed.layoutBase.clear(); }
        ImGui::Separator(); ImGui::TextDisabled(" Theme");
        if (ImGui::MenuItem("  Dark theme", nullptr, ed.theme == 0)) { ed.theme = 0; editorStyle(); prefsSave(); }
        if (ImGui::MenuItem("  Light theme", nullptr, ed.theme == 1)) { ed.theme = 1; editorStyle(); prefsSave(); }
        if (ImGui::BeginMenu("  Layouts")) { layoutMenu(); ImGui::EndMenu(); } }
    if (i == 4) { auto T = [](const char* n, bool* b) { ImGui::MenuItem(n, nullptr, b); };
        T("  Hierarchy", &ed.showHierarchy); T("  Inspector", &ed.showInspector); T("  Assets", &ed.showAssets); T("  Console", &ed.showConsole); T("  Statistics", &ed.showStats); T(PH_GAUGE "  Profiler", &ed.showProfiler);
        ImGui::Separator(); T(PH_WRENCH "  Scene Check", &ed.showCheck); T(PH_CUBE "  Mesh Audit", &ed.showAudit); T(PH_SPEAKER_HIGH "  Audio Mixer", &ed.showMixer); T(PH_FLOPPY_DISK "  Saved Data", &ed.showSaved); T(PH_NOTEBOOK "  Localization", &ed.showLoc); T(PH_ROCKET_LAUNCH "  Test Runner", &ed.showTests); T(PH_DEVICE_MOBILE "  Device Profiles", &ed.showDevices); T(PH_BUG "  Crash Reports", &ed.showCrashes); T(PH_SPARKLE "  Post Presets", &ed.showPost); T(PH_STACK "  Systems", &ed.showSystems); T(PH_PAINT_BUCKET "  Shader Library", &ed.showShaders); T(PH_LIGHTBULB "  Lighting", &ed.showLighting); T(PH_FILM_STRIP "  Timeline", &ed.showTimeline); T(PH_GAME_CONTROLLER "  Platform", &ed.showPlatform);
        ImGui::Separator(); T("  Undo history", &ed.undoOpen); T("  Bookmarks", &ed.bkOpen);
        ImGui::Separator(); T(PH_FILE_CODE "  Code editor", &ed.codeOpen); T(PH_MAGIC_WAND "  Shader graph", &ed.sgOpen); T(PH_FILE_CODE "  Dialogue graph", &ed.dlgOpen); T(PH_GRAPH "  Animator graph", &ed.graphOpen); T(PH_PERSON "  Face graph", &ed.faceOpen); T(PH_PERSON "  Animation controller", &ed.ctrlOpen);
        ImGui::Separator(); T("  Visual script debugger", &ed.vsOpen); T("  Engine AI assistant", &ed.aiOpen); T("  Input actions", &ed.inputOpen); T("  Build profiles", &ed.bpOpen); T("  Project settings", &ed.projOpen); T("  Preferences", &ed.prefsOpen); T("  Shortcuts", &ed.keysOpen); T("  Project Hub", &ed.hubOpen); T(PH_BONE "  Pose editor", &ed.showPose); T(PH_CUBE "  Avatar / Humanoid", &ed.showAvatar); T(PH_MOUNTAINS "  Terrain tools", &ed.showTerrain); T(PH_CUBE "  Voxel editor", &ed.showVoxel); T("  Getting started", &ed.tutOpen); }
    if (i == 5) { ImGui::TextDisabled(" Plugins"); for (int t = 0; t < pluginToolCount(); t++) if (M(pluginToolName(t))) pluginToolRun(t); if (pluginToolCount() == 0) ImGui::TextDisabled("  (no plugins loaded)"); ImGui::Separator(); if (M("  Input actions...")) ed.inputOpen = true; if (M(PH_GEAR "  Project settings...")) { pjSync(); ed.projOpen = true; } if (M(PH_GEAR "  Build profiles...")) ed.bpOpen = true; if (M(PH_MAGIC_WAND "  Engine AI assistant")) ed.aiOpen = true; if (M(PH_PERSON "  Face graph...")) { std::string fp = "face/greeting.face.json"; if (auto e = cur()) if (auto a = e->get<CAnimator>(); a && !a->faceGraph.empty()) fp = a->faceGraph; openFace(fp); } if (M("  Visual script debugger...")) { ed.vsOpen = true; vsdbgSetBreakMode(true); } if (M("Bake navmesh")) navBake(); if (ImGui::MenuItem("Show navmesh", nullptr, &ed.navShow)) navSetDebug(ed.navShow); if (M(PH_ANDROID_LOGO "  Build Android APK", nullptr, !ed.task)) android("all"); if (M(PH_PACKAGE "  Repackage APK (content only)", nullptr, !ed.task)) android("package"); if (M(PH_DEVICE_MOBILE "  Install and run on phone", nullptr, !ed.task)) android("run"); ImGui::Separator(); if (M(PH_CODE "  Script editor", nullptr, !ed.codePath.empty())) ed.codeOpen = true; if (M(PH_SPARKLE "  Particle / VFX designer")) ed.showParticles = true; if (M(PH_PERSON "  Skinning weights")) ed.showSkinW = true; if (M(PH_MAGIC_WAND "  Texture synthesis")) ed.showTexS = true; if (M(PH_WIND "  Noise graph")) ed.showNoiseG = true; if (M(PH_CHART_LINE "  Frame debugger...")) { ed.showFrameDbg = true; renderer.fdArmed = true; } if (M(PH_CPU "  Jobs & memory...")) ed.showJobs = true; if (M(PH_SPEAKER_HIGH "  Sound browser...")) ed.showSounds = true; if (M(PH_RECORD "  Input recorder...")) ed.showFF = true; if (M(PH_SPARKLE "  SpringFX (spring bones)...")) ed.showSprings = true;
        if (M(PH_SPARKLE "  Title Designer...")) ed.showTitle = true; if (M(PH_GIT_BRANCH "  Version Control...")) ed.showVC = true; if (M(PH_IMAGE "  Image Viewer...")) ed.showImgView = true; if (M(PH_TEXT_AA "  Bitmap Font Inspector...")) ed.showFontInsp = true; if (M(PH_MOUNTAINS "  Height Import...")) ed.showHeight = true; if (M(PH_CIRCLE "  Loading Screen...")) ed.showLoading = true; if (M(PH_PACKAGE "  Build Report...")) ed.showBuildRep = true;
        if (M(PH_CHART_LINE "  Animation Statistics...")) ed.showAnimStats = true; if (M(PH_CHART_LINE "  GameStats...")) ed.showGameStats = true; if (M(PH_CIRCLE_DASHED "  Shadow Budgets...")) ed.showShadowBud = true; if (M(PH_FILM_STRIP "  Dopesheet...")) ed.showDope = true; if (M(PH_GRID_FOUR "  Lattice Deformers...")) ed.showLattice = true; if (M(PH_PERSON "  Avatar Masks...")) ed.showMask = true; if (M(PH_PERSON "  Morph Targets...")) ed.showMorphs = true; if (M(PH_BONE "  Ragdoll...")) ed.showRagdoll = true; if (M(PH_APERTURE "  Post Authoring...")) ed.showPostAuth = true; if (M(PH_WAVES "  Fluid / Dye...")) ed.showFluid = true; if (M(PH_USERS "  Crowd...")) ed.showCrowd = true; if (M(PH_TERMINAL "  Console Variables...")) ed.showCvars = true; if (M(PH_GEAR "  Import settings")) ed.showImport = true; if (M(PH_T_SHIRT "  FabricPlay...")) ed.showFabric = true; if (M(PH_MAGIC_WAND "  Shader graph")) openSg(ed.sgPath.empty() ? "shaders/satin.sg.json" : ed.sgPath); if (M(PH_GRAPH "  Animation graph")) openGraph(ed.graphPath.empty() ? "anim/player.json" : ed.graphPath); if (M(PH_GRAPH "  Animation controller...")) { std::string gp = "anim/controller.json"; if (auto e = cur()) if (auto a = e->get<CAnimator>(); a && !a->graph.empty()) gp = a->graph; openCtrl(gp); } } if (i == 6) { if (M(PH_GRADUATION_CAP "  Getting started")) ed.tutOpen = true; if (M(PH_KEYBOARD "  Shortcuts")) ed.keysOpen = true; ImGui::Separator(); if (M(PH_GEAR "  Project settings...")) { pjSync(); ed.projOpen = true; } if (M(PH_GEAR "  Preferences...")) ed.prefsOpen = true; if (M(PH_INFO "  About Black Engine")) ed.aboutOpen = true; } }
static void topBar(float w) { V2 p = ImGui::GetWindowPos(); p.y += TITLE; auto d = ImGui::GetWindowDrawList(); d->AddRectFilled(p, {p.x + w, p.y + 22}, cTopBar); d->AddText(ui.semi, 19, {p.x + 13, p.y - 1}, cTextHi, "B"); float x = p.x + 38; static bool anyOpen = false; bool nowOpen = false; static const char* names[] = {"File", "Edit", "Create", "View", "Window", "Tools", "Help"}; for (int i = 0; i < 7; i++) { float bw = ImGui::CalcTextSize(names[i]).x + 16; V2 bp{x, p.y + 1}; ImGui::SetCursorScreenPos(bp); bool isOpen = ImGui::IsPopupOpen(names[i]); if (iconBtn((std::string("b") + names[i]).c_str(), names[i], {bw, 20}, isOpen, TXT, cHoverBg) || (anyOpen && !isOpen && ImGui::IsMouseHoveringRect(bp, {bp.x + bw, bp.y + 20}, false))) ImGui::OpenPopup(names[i]); if (ImGui::IsPopupOpen(names[i])) { ImGui::SetNextWindowPos({bp.x, p.y + 23}); if (ImGui::BeginPopup(names[i])) { nowOpen = true; menu(i); ImGui::EndPopup(); } } x += bw + 3; } anyOpen = nowOpen;
    ImGui::SetCursorScreenPos({p.x + 330, p.y}); if (iconBtn("sv", PH_FLOPPY_DISK, {26, 22}, false)) save(world.levelPath); if (ed.dirty) d->AddCircleFilled({p.x + 352, p.y + 5}, 2.2f, TXT); tip("Save level"); x = p.x + w * .5f - 24; auto at = [&](float o) { ImGui::SetCursorScreenPos({x + o, p.y + 2}); }; at(0); if (iconBtn("pl", world.playing ? PH_STOP : PH_PLAY, {22, 18}, true, C(0xd4f7dc), world.playing ? C(0xa83a34) : C(0x1f7a3f))) { world.playing ? stopPlay() : startPlay(); } tip((std::string(world.playing ? "Stop (" : "Play (") + firstChord(bindingOf("playToggle")) + ")").c_str()); at(25); if (iconBtn("pa", PH_PAUSE, {22, 18}, ed.paused)) { ed.paused = !ed.paused; audioPause(ed.paused); } tip("Pause"); at(50); if (iconBtn("st", PH_SKIP_FORWARD, {22, 18}, false, ed.paused ? TXT : C(0x5a5a5e))) ed.step = ed.paused; tip("One frame, while paused"); at(82); if (iconBtn("wi", PH_PLAY "  Window", {74, 18}, false)) playWindow(); tip("Play in its own window");
    at(160); if (iconBtn("sel", PH_CURSOR, {22, 18}, !ed.gizmo)) ed.gizmo = false; tip("Select tool (Q)");
    at(185); if (iconBtn("mv2", PH_ARROWS_OUT_CARDINAL, {22, 18}, ed.gizmo && ed.op == ImGuizmo::TRANSLATE)) { ed.gizmo = true; ed.op = ImGuizmo::TRANSLATE; } tip("Move (W)");
    at(210); if (iconBtn("ro2", PH_ARROWS_CLOCKWISE, {22, 18}, ed.gizmo && ed.op == ImGuizmo::ROTATE)) { ed.gizmo = true; ed.op = ImGuizmo::ROTATE; } tip("Rotate (E)");
    at(235); if (iconBtn("sc2", PH_ARROWS_OUT, {22, 18}, ed.gizmo && ed.op == ImGuizmo::SCALE)) { ed.gizmo = true; ed.op = ImGuizmo::SCALE; } tip("Scale (R)");
    float sx = p.x + w - 176; d->AddRectFilled({sx, p.y + 2}, {p.x + w - 3, p.y + 20}, cSearchBg, 4); d->AddText({sx + 5, p.y + 2}, DIM, PH_MAGNIFYING_GLASS "  Search"); d->AddText({p.x + w - ImGui::CalcTextSize("Ctrl+K").x - 9, p.y + 2}, DIM, "Ctrl+K"); ImGui::SetCursorScreenPos({sx, p.y + 2}); if (ImGui::InvisibleButton("sr", {170, 18})) ed.palOpen = true; }
static void tutWin() {
    if (!ed.tutOpen) return;
    ImGui::SetNextWindowSize({560, 640}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_GRADUATION_CAP "  Getting started###tut", &ed.tutOpen)) { ImGui::End(); return; }
    ImGui::PushFont(ui.semi, 22); ImGui::TextUnformatted("Getting started"); ImGui::PopFont();
    textC(DIM, "A Unity-style tour of Black Engine. Everything here is live: press a scene button to open it.");
    ImGui::SeparatorText("1 · Open a scene");
    textC(DIM, "Hierarchy (left) selects entities, the viewport flies with right-mouse + WASD/QE, the Inspector edits components. Ctrl+K searches everything.");
    if (ImGui::Button("Open the adventure prototype")) openLevelNow("levels/adventure.blevel");
    ImGui::SameLine(); if (ImGui::Button("Open Harbour Dusk")) openLevelNow("levels/harbour.blevel");
    ImGui::SameLine(); if (ImGui::Button("Open systems tour")) openLevelNow("levels/systems.blevel");
    ImGui::SeparatorText("2 · Play it like a game");
    textC(DIM, "Ctrl+P plays in the viewport; the Window button runs the standalone player. The player boots into the main menu (Play, scenes, Settings, Quit) when Project Settings enables it. WASD move, mouse look, Space jump, Shift sprint, E interact, mouse fire, Esc menu, F3 performance readout.");
    if (ImGui::Button("Project settings")) { pjSync(); ed.projOpen = true; }
    ImGui::SameLine(); if (ImGui::Button("Preferences")) ed.prefsOpen = true;
    ImGui::SeparatorText("3 · Build the world");
    textC(DIM, "Create menu spawns meshes, lights, characters, cloth, PCG buildings, splines and more. Windows dock anywhere: Script editor (saving reloads the running game), Shader graph, Animation graph, Dialogue graph and Visual script debugger (Tools).");
    ImGui::SeparatorText("4 · Script it (Lua)");
    textC(DIM, "Entity scripts in content/scripts with start/update/late hooks. Input actions are data (Tools > Input actions): input.down(\"jump\") works on keyboard, gamepad, mouse and touch alike. sound.master(v) sets master volume; game.store persists numbers.");
    ImGui::SeparatorText("5 · Ship it");
    textC(DIM, "Tools > Build profiles writes reproducible build scripts (Windows/macOS/Android/desktop) and applies boot scene, quality, defines and the main menu to black.project.json. Windows PC builds stage through inno_setup/Glasshouse.iss (Inno Setup); Android builds and installs a real APK via blackdroid.");
    ImGui::SeparatorText("6 · Where settings live");
    textC(DIM, "Project defaults: black.project.json (Project Settings). Player choices: saved/settings.json (main-menu Settings). Editor choices: saved/editor_prefs.json (Preferences). Full tour: docs/getting_started.md in the engine repo.");
    if (ImGui::Checkbox("Open this tour when the editor starts", &ed.tutOnOpen)) prefsSave();
    ImGui::End();
}
// ---- face graph editor: text/audio/emotion nodes -> face solver -----------------------------------
static void faceWin() {
    if (!ed.faceOpen) return;
    ImGui::SetNextWindowPos(ed.vpPos + V2(200, 120), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({760, 560}, ImGuiCond_FirstUseEver);
    std::string t = PH_PERSON "  Face graph: " + ed.facePath + "###face";
    if (!ImGui::Begin(t.c_str(), &ed.faceOpen)) { ImGui::End(); return; }
    if (!ed.face.is_object()) ed.face = json::object();
    if (!ed.face.contains("nodes") || !ed.face["nodes"].is_array()) ed.face["nodes"] = json::array();
    auto& nodes = ed.face["nodes"];
    ImGui::SetNextItemWidth(300); ImGui::InputText("Graph file", &ed.facePath);
    ImGui::SameLine(); if (ImGui::Button("Open")) openFace(ed.facePath);
    ImGui::SameLine(); if (ImGui::Button(PH_FLOPPY_DISK "  Save")) { writeText(ed.facePath, ed.face.dump(2)); LOGI("saved face graph %s", ed.facePath.c_str()); }
    ImGui::SameLine(); if (ImGui::Button("Assign to selected")) { if (auto e = cur()) if (auto a = e->get<CAnimator>(); a) { a->faceGraph = ed.facePath; a->faceLoaded = ""; commit(); LOGI("face graph assigned to %s", e->name.c_str()); } else textC(DIM, "selection has no Animator"); }
    textC(DIM, "Text nodes drive visemes, audio nodes ride the wav envelope, emotion nodes bias the brow - all merged into the face solver.");
    /* node chain canvas */
    ImGui::BeginChild("##facecv", {0, 168}, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    { auto d = ImGui::GetWindowDrawList(); V2 org = ImGui::GetWindowPos();
      auto boxAt = [&](int idx) { return V2{org.x + 12 + (idx % 4) * 172, org.y + 12 + (idx / 4) * 68}; };
      int n = (int)nodes.size();
      for (int i = 0; i < n; i++) { std::string ty = nodes[i].value("type", std::string("text"));
          ImU32 col = ty == "audio" ? C(0xf0934a) : ty == "emotion" ? C(0xec7fb1) : C(0x67b3f5);
          V2 p = boxAt(i), q = {p.x + 152, p.y + 26}, r = boxAt(i + 1);
          if (i + 1 <= n) { float k = std::max(24.f, (r.x - q.x) * .5f); d->AddBezierCubic(q, {q.x + k, q.y}, {r.x - k, r.y + 26}, {r.x, r.y + 26}, C(0x8a8a90), 1.5f); }
          d->AddRectFilled(p, {p.x + 152, p.y + 56}, i == ed.faceSel ? C(0x2c2c33) : C(0x1b1b1e), 6);
          d->AddRectFilled(p, {p.x + 152, p.y + 22}, col, 6, ImDrawFlags_RoundCornersTop);
          d->AddText(ui.semi, 13, {p.x + 8, p.y + 3}, C(0x101012), ty.c_str());
          std::string sum = ty == "text" ? nodes[i].value("text", std::string("")) : ty == "audio" ? nodes[i].value("path", std::string("")) : nodes[i].value("name", std::string(""));
          if (sum.size() > 24) sum = sum.substr(0, 24) + "...";
          d->AddText(ui.regular, 12, {p.x + 8, p.y + 30}, TXT, sum.c_str());
          ImGui::PushID(i); ImGui::SetCursorScreenPos(p); if (ImGui::InvisibleButton("sel", {152, 56})) ed.faceSel = i; ImGui::PopID(); }
      V2 p = boxAt(n); d->AddRectFilled(p, {p.x + 152, p.y + 56}, C(0x1f7a3f), 6);
      d->AddText(ui.semi, 13, {p.x + 8, p.y + 3}, C(0xffffff), "Face solver");
      d->AddText(ui.regular, 12, {p.x + 8, p.y + 30}, C(0xd8f7dc), "jaw / lip / brow");
    }
    ImGui::EndChild();
    ed.faceSel = std::clamp(ed.faceSel, 0, std::max(0, (int)nodes.size() - 1));
    if (!nodes.empty()) {
        auto& node = nodes[ed.faceSel];
        if (!node.is_object()) node = json::object();
        const char* types[] = {"text", "audio", "emotion"};
        std::string ty = node.value("type", std::string("text"));
        int ti = ty == "audio" ? 1 : ty == "emotion" ? 2 : 0;
        ImGui::SetNextItemWidth(160); if (ImGui::BeginCombo("Node type", types[ti])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(types[i], i == ti)) node["type"] = types[i]; ImGui::EndCombo(); }
        ImGui::SameLine(); ImGui::TextDisabled("node %d of %d", ed.faceSel + 1, (int)nodes.size());
        if (ti == 0) { std::string tv = node.value("text", std::string("")); ImGui::SetNextItemWidth(-1); if (ImGui::InputText("Dialogue text (renders on screen via the dialogue graph; drives visemes here)", &tv)) node["text"] = tv; }
        else if (ti == 1) { std::string tv = node.value("path", std::string("")); ImGui::SetNextItemWidth(420); if (ImGui::InputText("Audio file (wav, PCM16)", &tv)) node["path"] = tv; }
        else { const char* emos[] = {"neutral", "warm", "joy", "sad", "angry", "fearful", "surprised", "disgust", "tired"};
            std::string em = node.value("name", std::string("neutral")); int ei = 0; for (int i = 0; i < 9; i++) if (em == emos[i]) ei = i;
            ImGui::SetNextItemWidth(180); if (ImGui::BeginCombo("Emotion", emos[ei])) { for (int i = 0; i < 9; i++) if (ImGui::Selectable(emos[i], i == ei)) node["name"] = emos[i]; ImGui::EndCombo(); } }
        float w = node.value("weight", 1.f); ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("Node weight", &w, 0, 2, "%.2f")) node["weight"] = w;
    }
    if (ImGui::Button(PH_PLUS "  Text node")) { nodes.push_back({{"type", "text"}, {"text", ""}, {"weight", 1}}); ed.faceSel = (int)nodes.size() - 1; }
    ImGui::SameLine(); if (ImGui::Button(PH_PLUS "  Audio node")) { nodes.push_back({{"type", "audio"}, {"path", "audio/mira_line1.wav"}, {"weight", 1}}); ed.faceSel = (int)nodes.size() - 1; }
    ImGui::SameLine(); if (ImGui::Button(PH_PLUS "  Emotion node")) { nodes.push_back({{"type", "emotion"}, {"name", "joy"}, {"weight", 1}}); ed.faceSel = (int)nodes.size() - 1; }
    ImGui::SameLine(); if (ImGui::Button(PH_TRASH "  Remove node") && !nodes.empty()) { nodes.erase(nodes.begin() + ed.faceSel); ed.faceSel = std::max(0, ed.faceSel - 1); }
    textC(DIM, "Audio2Face-3D clips: convert an export with tools/a2f_import.py, assign via the Animator 'Face clip (Audio2Face)' field.");
    ImGui::End();
}
// ---- Engine AI assistant (Aura-style): chat + gated tool proposals ----------------------------------
static std::string aiSceneSummary() {
    char b[512]; snprintf(b, sizeof b, "Level: %s | %zu entities | %zu selected", world.levelPath.c_str(), world.ents.size(), ed.sel.size());
    std::string s = b;
    if (auto e = cur()) { s += " | selected: " + e->name + " ["; bool first = true; for (int i = 0; i < C_COUNT; i++) if (e->c[i]) { if (!first) s += ","; s += componentName(i); first = false; } s += "]"; }
    return s;
}
static std::string aiJsonStr(const std::string& t, const char* k) {
    std::string pat = std::string("\"") + k + "\""; size_t i = t.find(pat); if (i == std::string::npos) return "";
    i = t.find(':', i); if (i == std::string::npos) return "";
    i = t.find('"', i); if (i == std::string::npos) return "";
    size_t j = t.find('"', i + 1); if (j == std::string::npos) return "";
    return t.substr(i + 1, j - i - 1);
}
static void aiApplyTool() {
    if (ed.aiTool == "create_entity") { int k = ed.aiToolKind == "sphere" ? 1 : ed.aiToolKind == "cylinder" ? 2 : ed.aiToolKind == "light" ? 5 : ed.aiToolKind == "camera" ? 6 : ed.aiToolKind == "crate" ? 8 : 0;
        create(k); ed.aiLog.push_back({"tool", std::string("created: ") + CREATE[k]}); }
    else if (ed.aiTool == "open_level" && !ed.aiToolLevel.empty()) { openLevelNow(ed.aiToolLevel); ed.aiLog.push_back({"tool", "opened " + ed.aiToolLevel}); }
    else if (ed.aiTool == "delete_selected") { removeSel(); ed.aiLog.push_back({"tool", "selection deleted"}); }
    ed.aiToolPending = false;
}
static void aiWin() {
    if (!ed.aiOpen) return;
    ImGui::SetNextWindowPos(ed.vpPos + V2(320, 90), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({640, 660}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_MAGIC_WAND "  Engine AI assistant###ai", &ed.aiOpen)) { ImGui::End(); return; }
    { std::string out, err;
      if (aiPoll(out, err)) {
          if (out.empty()) ed.aiLog.push_back({"error", err.empty() ? "no reply" : err});
          else { ed.aiLog.push_back({"assistant", out});
              std::string tool = aiJsonStr(out, "tool");
              if (!tool.empty()) { ed.aiTool = tool; ed.aiToolKind = aiJsonStr(out, "kind"); ed.aiToolLevel = aiJsonStr(out, "level");
                  if (tool == "scene_summary") ed.aiLog.push_back({"tool", aiSceneSummary()});
                  else if (tool == "create_entity" || tool == "open_level" || tool == "delete_selected") { ed.aiToolPending = true; ed.aiToolDesc = tool + (ed.aiToolKind.empty() ? "" : " · " + ed.aiToolKind) + (ed.aiToolLevel.empty() ? "" : " · " + ed.aiToolLevel); } }
          }
      } }
    const char* provs[] = {"Ollama (local)", "LM Studio (local)", "OpenAI-compatible (custom)"};
    ImGui::SetNextItemWidth(230); if (ImGui::BeginCombo("Provider", provs[ed.aiProvider])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(provs[i], i == ed.aiProvider)) { ed.aiProvider = i;
        if (i == 0) { snprintf(ed.aiBase, sizeof ed.aiBase, "http://127.0.0.1:11434"); snprintf(ed.aiModel, sizeof ed.aiModel, "llama3.1"); }
        if (i == 1) { snprintf(ed.aiBase, sizeof ed.aiBase, "http://127.0.0.1:1234/v1"); ed.aiModel[0] = 0; } } ImGui::EndCombo(); }
    const char* modes[] = {"Ask", "Plan", "Agent"};
    ImGui::SameLine(); ImGui::SetNextItemWidth(110); if (ImGui::BeginCombo("Mode", modes[ed.aiMode])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(modes[i], i == ed.aiMode)) ed.aiMode = i; ImGui::EndCombo(); }
    ImGui::SetNextItemWidth(430); ImGui::InputText("Base URL", ed.aiBase, sizeof ed.aiBase);
    ImGui::SetNextItemWidth(240); ImGui::InputTextWithHint("Model", "e.g. llama3.1", ed.aiModel, sizeof ed.aiModel);
    ImGui::SameLine(); textC(DIM, ed.aiProvider == 1 ? "(LM Studio: load a model first)" : "(Ollama: run `ollama pull llama3.1`)");
    ImGui::SetNextItemWidth(320); ImGui::InputTextWithHint("API key (memory only)", "or env BLACK_AI_API_KEY", ed.aiKey, sizeof ed.aiKey, ImGuiInputTextFlags_Password);
    ImGui::SameLine(); if (ImGui::Button("Save provider settings")) { aiCfgSave(); LOGI("ai config saved (key is never written)"); }
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x); textC(DIM, "Local models: Ollama :11434, LM Studio :1234/v1. Cloud APIs need an http:// base URL here - keys stay in memory/env, never in the repo."); ImGui::PopTextWrapPos();
    ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x); textC(DIM, aiSceneSummary().c_str()); ImGui::PopTextWrapPos();
    float logH = std::max(120.f, ImGui::GetContentRegionAvail().y - 90);
    ImGui::BeginChild("ailog", {0, logH}, true);
    for (auto& m : ed.aiLog) { std::string line = m.first == "you" ? ("You: " + m.second) : m.first == "error" ? ("Error: " + m.second) : m.first == "tool" ? ("[tool] " + m.second) : m.second;
        if (m.first == "error") ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.95f, .5f, .45f, 1));
        ImGui::TextWrapped("%s", line.c_str());
        if (m.first == "error") ImGui::PopStyleColor();
        ImGui::Dummy({0, 3}); }
    if (aiBusy()) ImGui::TextDisabled("Thinking...");
    ImGui::SetScrollHereY(1);
    ImGui::EndChild();
    if (ed.aiToolPending) { ImGui::TextColored(ImVec4(.95f, .8f, .4f, 1), "Proposed action: %s", ed.aiToolDesc.c_str());
        if (ImGui::Button(PH_PLAY "  Apply")) { aiApplyTool(); }
        ImGui::SameLine(); if (ImGui::Button("Dismiss")) ed.aiToolPending = false; }
    auto doSend = [&] { std::string user = ed.aiInput; if (user.empty() || aiBusy()) return;
        ed.aiLog.push_back({"you", user}); ed.aiInput[0] = 0;
        AiConfig cfg; cfg.type = ed.aiProvider == 0 ? 0 : 1; cfg.base = ed.aiBase; cfg.model = ed.aiModel;
        if (ed.aiKey[0]) cfg.key = ed.aiKey; else if (const char* e = getenv("BLACK_AI_API_KEY")) cfg.key = e;
        std::string sys = "You are the built-in copilot of the Black Engine editor (Aura-style). Help the user build their game.\nScene context: " + aiSceneSummary() + "\nYou may propose ONE tool as a fenced json block: {\"tool\":\"create_entity\",\"kind\":\"box|sphere|cylinder|crate|light|camera\"} or {\"tool\":\"open_level\",\"level\":\"levels/name.blevel\"} or {\"tool\":\"scene_summary\"} or {\"tool\":\"delete_selected\"}.";
        if (ed.aiMode == 1) sys += " First give a short plan, then the tool block if an action is needed.";
        else if (ed.aiMode == 2) sys += " Be decisive: when an action would help, include exactly one tool block.";
        else sys += " Answer questions; include a tool block only when asked to change the scene.";
        aiChatAsync(cfg, sys, user); };
    ImGui::SetNextItemWidth(-90); bool enter = ImGui::InputTextWithHint("##aiin", "Ask the copilot... (Enter to send)", ed.aiInput, sizeof ed.aiInput, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine(); if (ImGui::Button("Send", {76, 0}) || enter) doSend();
    ImGui::End();
}
// ---- animation controller editor: states + parameter transitions ------------------------------------
static void ctrlWin() {
    if (!ed.ctrlOpen) return;
    ImGui::SetNextWindowPos(ed.vpPos + V2(150, 100), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({840, 660}, ImGuiCond_FirstUseEver);
    std::string t = PH_GRAPH "  Animation controller: " + ed.ctrlPath + "###ctrl";
    if (!ImGui::Begin(t.c_str(), &ed.ctrlOpen)) { ImGui::End(); return; }
    if (!ed.ctrl.is_object()) ed.ctrl = json::object();
    if (!ed.ctrl.contains("states") || !ed.ctrl["states"].is_array()) ed.ctrl["states"] = json::array();
    if (!ed.ctrl.contains("transitions") || !ed.ctrl["transitions"].is_array()) ed.ctrl["transitions"] = json::array();
    if (ed.ctrl["states"].empty()) ed.ctrl["states"].push_back({{"name", "Idle"}, {"clip", "idle"}, {"speed", 1}, {"loop", true}});
    auto& states = ed.ctrl["states"];
    auto& trans = ed.ctrl["transitions"];
    auto sname = [&](int i) { return (i >= 0 && i < (int)states.size()) ? states[i].value("name", std::string("State")) : std::string("(none)"); };
    auto sidx = [&](const std::string& n) { for (int i = 0; i < (int)states.size(); i++) if (states[i].value("name", std::string("")) == n) return i; return -1; };
    /* animator + model using this graph, for live state/params and the clip list */
    CAnimator* an = nullptr; Model* md = nullptr;
    for (auto& e : world.ents) if (auto a = e->get<CAnimator>(); a && a->graph == ed.ctrlPath && (!an || isSel(e->id))) { an = a; if (auto m = e->get<CModel>()) md = renderer.model(m->path); }
    ImGui::SetNextItemWidth(300); ImGui::InputText("Controller file", &ed.ctrlPath);
    ImGui::SameLine(); if (ImGui::Button("Open")) openCtrl(ed.ctrlPath);
    ImGui::SameLine(); if (ImGui::Button(PH_FLOPPY_DISK "  Save")) { writeText(ed.ctrlPath, ed.ctrl.dump(2)); for (auto& e : world.ents) if (auto a = e->get<CAnimator>(); a && a->graph == ed.ctrlPath) { a->g = ed.ctrl; a->loaded = ed.ctrlPath; a->ctrlCur = ""; a->ctrlFrom = ""; a->ctrlFade = 1; } LOGI("saved animation controller %s", ed.ctrlPath.c_str()); }
    ImGui::SameLine(); if (ImGui::Button("Assign to selected")) { if (auto e = cur()) if (auto a = e->get<CAnimator>(); a) { a->graph = ed.ctrlPath; a->loaded = ""; a->ctrlCur = ""; commit(); LOGI("controller assigned to %s", e->name.c_str()); } else textC(DIM, "selection has no Animator"); }
    { std::string live = an ? ("Live state: " + an->state) : "No character in this level uses this controller yet (Assign to selected, then Play).";
      ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x); textC(DIM, live.c_str()); ImGui::PopTextWrapPos(); }
    /* start state */
    { std::string st = ed.ctrl.value("start", sname(0));
      ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo("Start state", st.c_str())) { for (int i = 0; i < (int)states.size(); i++) if (ImGui::Selectable(sname(i).c_str(), sname(i) == st)) ed.ctrl["start"] = sname(i); ImGui::EndCombo(); }
      ImGui::SameLine(); textC(DIM, "Speed + Grounded params are fed automatically; custom params via Lua anim.param(ent, name, v)."); }
    /* state canvas with transition arrows */
    ImGui::BeginChild("##ctrlcv", {0, 168}, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    { auto d = ImGui::GetWindowDrawList(); V2 org = ImGui::GetWindowPos();
      auto boxAt = [&](int idx) { return V2{org.x + 12 + (idx % 4) * 196, org.y + 12 + (idx / 4) * 72}; };
      std::string start = ed.ctrl.value("start", sname(0));
      for (auto& tr : trans) { if (!tr.is_object()) continue; std::string fn = tr.value("from", std::string("*")), tn = tr.value("to", std::string(""));
          int fi = fn == "*" ? sidx(start) : sidx(fn), ti = sidx(tn);
          if (fi < 0 || ti < 0 || fi == ti) continue;
          V2 a = boxAt(fi) + V2{176, 26}, b = boxAt(ti); float k = std::max(24.f, (b.x - a.x) * .5f);
          d->AddBezierCubic(a, {a.x + k, a.y}, {b.x - k, b.y + 26}, {b.x, b.y + 26}, C(0x8a8a90), 1.5f);
          d->AddTriangleFilled({b.x, b.y + 26}, {b.x - 8, b.y + 20}, {b.x - 8, b.y + 32}, C(0xc0c0c8)); }
      for (int i = 0; i < (int)states.size(); i++) { std::string nm = sname(i), cl = states[i].value("clip", std::string(""));
          bool isStart = nm == start, isCur = an && an->state == nm;
          V2 p = boxAt(i);
          d->AddRectFilled(p, {p.x + 176, p.y + 56}, i == ed.ctrlSel ? C(0x2c2c33) : C(0x1b1b1e), 6);
          d->AddRectFilled(p, {p.x + 176, p.y + 22}, isCur ? C(0x9fd668) : isStart ? C(0xf2c25b) : C(0x67b3f5), 6, ImDrawFlags_RoundCornersTop);
          std::string head = nm + (isStart ? " [start]" : "") + (isCur ? " [live]" : "");
          d->AddText(ui.semi, 13, {p.x + 8, p.y + 3}, C(0x101012), head.c_str());
          d->AddText(ui.regular, 12, {p.x + 8, p.y + 30}, TXT, cl.c_str());
          ImGui::PushID(i); ImGui::SetCursorScreenPos(p); if (ImGui::InvisibleButton("sel", {176, 56})) ed.ctrlSel = i; ImGui::PopID(); }
    }
    ImGui::EndChild();
    /* selected state editor */
    ed.ctrlSel = std::clamp(ed.ctrlSel, 0, std::max(0, (int)states.size() - 1));
    if (!states.empty()) {
        auto& st = states[ed.ctrlSel];
        if (!st.is_object()) st = json::object();
        std::string nm = st.value("name", std::string("Idle"));
        ImGui::SetNextItemWidth(200); if (ImGui::InputText("State name", &nm)) { std::string old = st.value("name", std::string("")); if (nm != old && !nm.empty()) { for (auto& tr : trans) { if (tr.value("from", std::string("")) == old) tr["from"] = nm; if (tr.value("to", std::string("")) == old) tr["to"] = nm; } if (ed.ctrl.value("start", std::string("")) == old) ed.ctrl["start"] = nm; st["name"] = nm; } }
        ImGui::SameLine(); textC(DIM, "renaming rewires transitions");
        std::string cl = st.value("clip", std::string(""));
        ImGui::SetNextItemWidth(260);
        if (md && !md->clips.empty()) { if (ImGui::BeginCombo("Clip", cl.c_str())) { for (auto& c : md->clips) if (ImGui::Selectable(c.name.c_str(), c.name == cl)) st["clip"] = c.name; ImGui::EndCombo(); } }
        else if (ImGui::InputText("Clip", &cl)) st["clip"] = cl;
        float sp = st.value("speed", 1.f); ImGui::SetNextItemWidth(200); if (ImGui::DragFloat("Speed", &sp, .02f, .1f, 4, "%.2f")) st["speed"] = sp;
        bool lp = st.value("loop", true); ImGui::SameLine(); if (ImGui::Checkbox("Loop", &lp)) st["loop"] = lp;
        ImGui::SameLine(); if (ImGui::Button("Set as start")) ed.ctrl["start"] = st.value("name", std::string("Idle"));
    }
    if (ImGui::Button(PH_PLUS "  State")) { int k = 1; std::string nm; do nm = "State" + std::to_string(k++); while (sidx(nm) >= 0); states.push_back({{"name", nm}, {"clip", "idle"}, {"speed", 1}, {"loop", true}}); ed.ctrlSel = (int)states.size() - 1; }
    ImGui::SameLine(); if (ImGui::Button(PH_TRASH "  Delete state") && states.size() > 1) { std::string nm = sname(ed.ctrlSel); states.erase(states.begin() + ed.ctrlSel); for (int i = (int)trans.size() - 1; i >= 0; i--) if (trans[i].value("from", std::string("")) == nm || trans[i].value("to", std::string("")) == nm) trans.erase(trans.begin() + i); if (ed.ctrl.value("start", std::string("")) == nm) ed.ctrl["start"] = sname(0); ed.ctrlSel = std::max(0, ed.ctrlSel - 1); }
    ImGui::Separator();
    /* transitions editor */
    ImGui::Text("Transitions"); ImGui::SameLine(); textC(DIM, "evaluated top to bottom each frame; first match wins");
    if (!trans.empty()) {
        ed.ctrlTrSel = std::clamp(ed.ctrlTrSel, 0, (int)trans.size() - 1);
        auto& tr = trans[ed.ctrlTrSel];
        if (!tr.is_object()) tr = json::object();
        auto& trRef = trans[ed.ctrlTrSel];
        std::string sum = trRef.value("from", std::string("*")) + " -> " + trRef.value("to", std::string(""));
        ImGui::SetNextItemWidth(320);
        if (ImGui::BeginCombo("Transition", sum.c_str())) { for (int i = 0; i < (int)trans.size(); i++) { std::string s2 = trans[i].value("from", std::string("*")) + " -> " + trans[i].value("to", std::string("")); if (ImGui::Selectable(s2.c_str(), i == ed.ctrlTrSel)) ed.ctrlTrSel = i; } ImGui::EndCombo(); }
        /* re-fetch after possible selection change */
        auto& tr2 = trans[ed.ctrlTrSel];
        std::string fn = tr2.value("from", std::string("*"));
        ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo("From", fn.c_str())) { if (ImGui::Selectable("* (any)", fn == "*")) tr2["from"] = "*"; for (int i = 0; i < (int)states.size(); i++) if (ImGui::Selectable(sname(i).c_str(), sname(i) == fn)) tr2["from"] = sname(i); ImGui::EndCombo(); }
        std::string tn = tr2.value("to", std::string(""));
        ImGui::SameLine(); ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo("To", tn.c_str())) { for (int i = 0; i < (int)states.size(); i++) if (ImGui::Selectable(sname(i).c_str(), sname(i) == tn)) tr2["to"] = sname(i); ImGui::EndCombo(); }
        bool useExit = tr2.contains("exitTime");
        if (ImGui::Checkbox("Use exit time (clip normalised time)", &useExit)) { if (useExit) { tr2["exitTime"] = .85f; tr2.erase("param"); tr2.erase("op"); tr2.erase("value"); } else { tr2.erase("exitTime"); tr2["param"] = "Speed"; tr2["op"] = ">"; tr2["value"] = .1f; } }
        if (useExit) { float et = tr2.value("exitTime", .85f); ImGui::SetNextItemWidth(220); if (ImGui::SliderFloat("Exit time", &et, 0, 1, "%.2f")) tr2["exitTime"] = et; }
        else { std::string pn = tr2.value("param", std::string("Speed")); ImGui::SetNextItemWidth(200); if (ImGui::InputText("Parameter", &pn)) tr2["param"] = pn;
            const char* ops[] = {">", "<", ">=", "<=", "=="}; std::string op = tr2.value("op", std::string(">")); int oi = 0; for (int i = 0; i < 5; i++) if (op == ops[i]) oi = i;
            ImGui::SameLine(); ImGui::SetNextItemWidth(80); if (ImGui::BeginCombo("##op", ops[oi])) { for (int i = 0; i < 5; i++) if (ImGui::Selectable(ops[i], i == oi)) tr2["op"] = ops[i]; ImGui::EndCombo(); }
            float tv = tr2.value("value", 0.f); ImGui::SameLine(); ImGui::SetNextItemWidth(180); if (ImGui::DragFloat("##tv", &tv, .02f, -10, 10, "%.2f")) tr2["value"] = tv; }
        float fd = tr2.value("fade", .2f); ImGui::SetNextItemWidth(220); if (ImGui::SliderFloat("Fade (s)", &fd, 0, 1, "%.2f")) tr2["fade"] = fd;
    }
    if (ImGui::Button(PH_PLUS "  Transition")) { std::string from = sname(ed.ctrlSel), to = states.size() > 1 ? sname(ed.ctrlSel == 0 ? 1 : 0) : from; trans.push_back({{"from", from}, {"to", to}, {"param", "Speed"}, {"op", ">"}, {"value", .1f}, {"fade", .2f}}); ed.ctrlTrSel = (int)trans.size() - 1; }
    ImGui::SameLine(); if (ImGui::Button(PH_TRASH "  Delete transition") && !trans.empty()) { trans.erase(trans.begin() + ed.ctrlTrSel); ed.ctrlTrSel = std::clamp(ed.ctrlTrSel, 0, std::max(0, (int)trans.size() - 1)); }
    ImGui::Separator();
    /* live parameters of the character using this controller */
    if (an) { ImGui::Text("Live parameters"); ImGui::SameLine(); textC(DIM, "(custom ones are editable - Lua anim.param writes the same table)");
        for (auto& [pn, pv] : an->params) { bool auto_fed = pn == "Speed" || pn == "Grounded"; ImGui::SetNextItemWidth(220); if (auto_fed) ImGui::Text("%s = %.3f (auto)", pn.c_str(), pv); else if (ImGui::DragFloat(pn.c_str(), &pv, .02f, -100, 100, "%.3f")) an->params[pn] = pv; } }
    else textC(DIM, "Parameters appear here while a character using this controller is in the level (Speed/Grounded always; custom ones once Lua sets them).");
    ImGui::End();
}

// ---- Batch EY: import settings (sidecars + project defaults) -------------------
struct ImportS {
    bool scanned = false;
    std::vector<std::string> assets;
    std::string sel, status;
    bool isModel = false;
    std::string tSource; int tKind = 0, tMax = 1024; float tStrength = 1;
    std::string mSource, mAnim, mSkip, mNode; int mTris = 20000, mTexmax = 1024; float mScale = 1;
    std::vector<std::string> clips; std::vector<char> clipOn;
};
static ImportS impS;
static std::string impProjPath(const std::string& rel) { return vfs().projectDir + "/" + rel; }
static json impReadJson(const std::string& path) { std::ifstream f(path); if (!f) return json::object(); try { json j; f >> j; return j.is_object() ? j : json::object(); } catch (...) { return json::object(); } }
static bool impWriteJson(const std::string& path, const json& j) { std::error_code ec; fs::create_directories(fs::path(path).parent_path(), ec); std::ofstream f(path); if (!f) return false; f << j.dump(2) << "\n"; return true; }
static int impDefGet(const char* k, int dflt) { auto j = impReadJson(projectRoot() + "/saved/import_defaults.json"); return j.contains(k) && j[k].is_number_integer() ? (int)j[k] : dflt; }
static int impDefTris() { return impDefGet("tris", 20000); }
static int impDefTexmax() { return impDefGet("texmax", 1024); }
static std::vector<std::string> impGlbClips(const std::string& path) {
    std::vector<std::string> out; std::ifstream f(path, std::ios::binary); if (!f) return out;
    std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()), js;
    if (all.size() > 20 && all.compare(0, 4, "glTF") == 0) { uint32_t len = 0; memcpy(&len, all.data() + 12, 4); if (20 + (size_t)len <= all.size()) js = all.substr(20, len); }
    else js = all;
    try { auto j = json::parse(js); if (j.contains("animations")) for (auto& a : j["animations"]) out.push_back(a.value("name", std::string("clip"))); } catch (...) {}
    return out;
}
static void impScan() {
    impS.assets.clear(); std::error_code ec;
    for (auto& e : fs::directory_iterator(fs::path(vfs().projectDir) / "tex", ec)) { std::string n = e.path().filename().string(); if (ends(n, ".btex")) impS.assets.push_back("tex/" + n); }
    for (auto& e : fs::directory_iterator(fs::path(vfs().projectDir) / "models", ec)) { std::string n = e.path().filename().string(); if (ends(n, ".bmdl")) impS.assets.push_back("models/" + n); }
    std::sort(impS.assets.begin(), impS.assets.end());
    impS.scanned = true;
}
static void impLoadSel() {
    impS.clips.clear(); impS.clipOn.clear();
    impS.isModel = impS.sel.rfind("models/", 0) == 0;
    std::string ap = impProjPath(impS.sel);
    auto side = impReadJson(ap + ".import.json");
    auto meta = impReadJson(ap + ".meta.json");
    std::string metaSrc = meta.contains("source") && meta["source"].is_string() ? meta["source"].get<std::string>() : "";
    if (!impS.isModel) {
        impS.tSource = side.value("source", metaSrc);
        std::string k = side.value("texKind", std::string(""));
        if (k.empty()) { std::string fn = fs::path(impS.sel).filename().string(); k = ends(fn, "_orm.btex") ? "orm" : ends(fn, "_nrm.btex") ? "nrm" : "col"; }
        impS.tKind = k == "nrm" ? 1 : k == "orm" ? 2 : k == "sprnrm" ? 3 : 0;
        impS.tMax = side.value("max", 1024);
        impS.tStrength = side.value("strength", 1.f);
    } else {
        impS.mSource = side.value("source", metaSrc);
        if (impS.mSource.empty()) { std::string stem = fs::path(impS.sel).stem().string(); for (const char* ext : {".glb", ".gltf", ".fbx", ".usda", ".usdc"}) { std::string cand = impProjPath("models/" + stem + ext); if (fs::exists(cand)) { impS.mSource = cand; break; } } }
        impS.mAnim = side.value("anim", std::string(""));
        impS.mTris = side.value("tris", impDefTris());
        impS.mTexmax = side.value("texmax", impDefTexmax());
        impS.mScale = side.value("scale", 1.f);
        impS.mNode = side.value("node", std::string(""));
        impS.mSkip.clear(); if (side.contains("skip") && side["skip"].is_array()) for (auto& s2 : side["skip"]) { if (!impS.mSkip.empty()) impS.mSkip += ","; impS.mSkip += s2.get<std::string>(); }
        auto names = impGlbClips(impS.mAnim.empty() ? impS.mSource : impS.mAnim);
        for (auto& n : names) { bool on = true; if (side.contains("clips") && side["clips"].contains(n)) on = side["clips"][n].get<bool>(); impS.clips.push_back(n); impS.clipOn.push_back(on ? 1 : 0); }
    }
    impS.status = side.empty() ? "defaults (no saved settings)" : "loaded " + impS.sel + ".import.json";
}
static json impSidecar() {
    json j; j["version"] = 1;
    if (!impS.isModel) { static const char* K[4] = {"col", "nrm", "orm", "sprnrm"}; j["kind"] = "texture"; j["source"] = impS.tSource; j["texKind"] = K[impS.tKind]; j["max"] = impS.tMax; j["strength"] = impS.tStrength; }
    else { j["kind"] = "model"; j["source"] = impS.mSource; j["anim"] = impS.mAnim; j["tris"] = impS.mTris; j["texmax"] = impS.mTexmax; j["scale"] = impS.mScale; j["node"] = impS.mNode; json sk = json::array(); size_t p2 = 0; while (p2 <= impS.mSkip.size()) { size_t q = impS.mSkip.find(',', p2); if (q == std::string::npos) q = impS.mSkip.size(); std::string t = impS.mSkip.substr(p2, q - p2); if (!t.empty()) sk.push_back(t); if (q >= impS.mSkip.size()) break; p2 = q + 1; } j["skip"] = sk; json cl = json::object(); for (size_t i = 0; i < impS.clips.size(); i++) cl[impS.clips[i]] = (bool)impS.clipOn[i]; j["clips"] = cl; }
    return j;
}
static std::string impCookCmd() {
    std::string cook = binPath("blackcook"), out = impProjPath(impS.sel);
    if (!impS.isModel) {
        static const char* K[4] = {"col", "nrm", "orm", "sprnrm"};
        std::string c = quote(cook) + " texture " + quote(impS.tSource) + " " + quote(out) + " " + K[impS.tKind];
        if (impS.tKind == 3) c += " " + std::to_string(impS.tStrength) + " " + std::to_string(impS.tMax);
        else c += " " + std::to_string(std::max(16, impS.tMax));
        return c;
    }
    std::string c = quote(cook) + " model " + quote(impS.mSource) + " " + quote(out) + " --tris " + std::to_string(std::max(100, impS.mTris)) + " --texmax " + std::to_string(std::max(64, impS.mTexmax)) + " --scale " + std::to_string(impS.mScale);
    if (!impS.mAnim.empty()) c += " --anim " + quote(impS.mAnim);
    size_t p2 = 0; while (p2 <= impS.mSkip.size()) { size_t q = impS.mSkip.find(',', p2); if (q == std::string::npos) q = impS.mSkip.size(); std::string t = impS.mSkip.substr(p2, q - p2); if (!t.empty()) c += " --skip " + quote(t); if (q >= impS.mSkip.size()) break; p2 = q + 1; }
    if (!impS.mNode.empty()) c += " --node " + quote(impS.mNode);
    bool anyOff = false; std::string on; for (size_t i = 0; i < impS.clips.size(); i++) { if (impS.clipOn[i]) { if (!on.empty()) on += ","; on += impS.clips[i]; } else anyOff = true; }
    if (anyOff) c += " --clips " + quote(on);
    return c;
}

static void dialogs() { auto ctr = ImGui::GetMainViewport()->GetCenter(); auto dlg = [&](bool& o, const char* n) { if (!o) return false; ImGui::SetNextWindowPos(ctr, ImGuiCond_Appearing, {.5f, .5f}); bool r = ImGui::Begin(n, &o, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse); if (!r) ImGui::End(); return r; };
    if (!ed.keysOpen && eoCapAction >= 0) { eoCapAction = -1; gCapturingKey = false; }
    if (dlg(ed.keysOpen, "Shortcuts")) { const char* k[][2] = {{"Right mouse + WASD QE", "Fly. Shift is faster, wheel changes speed"}, {"Middle mouse", "Pan"}, {"Alt + left mouse", "Orbit the selection"}, {"Ctrl while dragging", "Snap"}}; for (auto& x : k) { ImGui::TextUnformatted(x[0]); ImGui::SameLine(190); textC(DIM, x[1]); }
        ImGui::SeparatorText("Keyboard shortcuts (rebindable)");
        static std::string capMsg;
        if (eoCapAction >= 0) { auto& io = ImGui::GetIO();
            if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { eoCapAction = -1; gCapturingKey = false; capMsg.clear(); }
            else for (int ki = 1; ki < (int)ImGuiKey_COUNT; ki++) { ImGuiKey kk = (ImGuiKey)ki; std::string nm = nameOfKey(kk); if (nm.empty() || !ImGui::IsKeyDown(kk)) continue;
                std::string chord; if (io.KeyCtrl) chord += "Ctrl+"; if (io.KeyShift) chord += "Shift+"; if (io.KeyAlt) chord += "Alt+"; chord += nm;
                std::string conflict;
                for (auto& a2 : KEYACTIONS) { if (!strcmp(a2.id, KEYACTIONS[eoCapAction].id)) continue; std::string b2 = bindingOf(a2.id); size_t at = 0; while (at <= b2.size()) { size_t semi = b2.find(';', at); if (b2.substr(at, semi == std::string::npos ? std::string::npos : semi - at) == chord) conflict = a2.label; if (semi == std::string::npos) break; at = semi + 1; } }
                if (conflict.empty()) { setBinding(KEYACTIONS[eoCapAction].id, chord); capMsg = std::string(KEYACTIONS[eoCapAction].label) + " now on " + chord; LOGI("shortcut: %s", capMsg.c_str()); }
                else capMsg = chord + " is already bound to " + conflict;
                eoCapAction = -1; gCapturingKey = false; break; }
        }
        for (int i = 0; i < (int)(sizeof(KEYACTIONS) / sizeof(KEYACTIONS[0])); i++) { auto& a = KEYACTIONS[i]; ImGui::PushID(i);
            ImGui::TextUnformatted(a.label); ImGui::SameLine(205);
            if (eoCapAction == i) ImGui::TextColored(ImVec4(1, .8f, .3f, 1), "press keys...  (Esc cancels)");
            else { std::string b = bindingOf(a.id); bool mod = b != a.def; ImGui::TextUnformatted(b.empty() ? "(none)" : (b + (mod ? " *" : "")).c_str()); ImGui::SameLine(345);
                if (ImGui::SmallButton("Rebind")) { eoCapAction = i; gCapturingKey = true; capMsg.clear(); }
                ImGui::SameLine(); if (ImGui::SmallButton("Reset")) { userSettings.keys.erase(a.id); userSettings.save(); }
                ImGui::SameLine(); if (ImGui::SmallButton("Clear")) setBinding(a.id, ""); }
            ImGui::PopID(); }
        if (!capMsg.empty()) textC(DIM, capMsg.c_str());
        if (ImGui::SmallButton("Reset all shortcuts")) { userSettings.keys.clear(); userSettings.save(); capMsg = "All shortcuts reset to defaults."; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Export catalog (YAML)")) { std::string y = "# Black Engine shortcut catalog: action-id: keys  # label\n"; for (auto& a : KEYACTIONS) y += std::string(a.id) + ": " + bindingOf(a.id) + "  # " + a.label + "\n"; writeText(vfs().projectDir + "/shortcuts.yaml", y); capMsg = "Catalog written to content/shortcuts.yaml"; }
        ImGui::SameLine();
        if (ImGui::SmallButton("Import catalog")) { std::string t = readText("shortcuts.yaml"); int n = 0; auto trimS = [](std::string v) { size_t a = v.find_first_not_of(" \t\r"); if (a == std::string::npos) return std::string(); return v.substr(a, v.find_last_not_of(" \t\r") - a + 1); };
            if (!t.empty()) { std::stringstream ss(t); std::string line; while (std::getline(ss, line)) { std::string ln = trimS(line); if (ln.empty() || ln[0] == '#') continue; auto cpos = ln.find(':'); if (cpos == std::string::npos) continue; std::string id = trimS(ln.substr(0, cpos)); std::string keys = ln.substr(cpos + 1); auto hpos = keys.find('#'); if (hpos != std::string::npos) keys = keys.substr(0, hpos); keys = trimS(keys); for (auto& a : KEYACTIONS) if (id == a.id) { setBinding(a.id, keys); n++; } } }
            capMsg = "Imported " + std::to_string(n) + " bindings from content/shortcuts.yaml"; }
        ImGui::End(); }
    if (dlg(ed.hubOpen, "Project Hub")) {
        static std::vector<HubEntry> recents; static bool recInit = false;
        static std::string scanDir, openAsk, newPath, newName, hubStatus, hubErr;
        static std::vector<HubFound> found; static bool scanned = false, createArmed = false;
        if (!recInit) { recents = hubRecents(); recInit = true; }
        if (scanDir.empty()) scanDir = engineRoot() + "/projects";
        ImGui::TextUnformatted("Open a project, continue recent work, or start something new.");
        ImGui::Separator();
        if (!openAsk.empty()) {
            if (ed.dirty) {
                ImGui::TextWrapped("Opening %s starts a new editor. This scene has unsaved changes.", openAsk.c_str());
                if (ImGui::Button("Save & open in new editor")) { save(world.levelPath); hubRememberProject(openAsk); hubSpawnEditor(openAsk, ""); ed.leave = true; openAsk.clear(); }
                ImGui::SameLine();
                if (ImGui::Button("Open without saving")) { hubRememberProject(openAsk); hubSpawnEditor(openAsk, ""); ed.leave = true; openAsk.clear(); }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) openAsk.clear();
            } else {
                ImGui::TextWrapped("Opening %s starts a new editor process for that project.", openAsk.c_str());
                if (ImGui::Button("Open in a new editor")) { hubRememberProject(openAsk); hubSpawnEditor(openAsk, ""); ed.leave = true; openAsk.clear(); }
                ImGui::SameLine();
                if (ImGui::Button("Cancel")) openAsk.clear();
            }
            ImGui::Separator();
        }
        ImGui::TextUnformatted("Recent projects");
        if (recents.empty()) textC(DIM, "No recent projects yet. Projects you open are remembered here.");
        else {
            float bw = ImGui::GetContentRegionAvail().x;
            for (int i = 0; i < (int)recents.size(); i++) {
                auto& e = recents[i];
                ImGui::PushID(i);
                bool missing = !fs::exists(fs::path(e.path) / "black.project.json");
                if (missing) ImGui::TextDisabled("%s  (missing)", e.name.c_str());
                else if (ImGui::Button((e.name + "##rec").c_str(), ImVec2(bw * 0.5f, 0))) openAsk = e.path;
                ImGui::SameLine();
                ImGui::TextDisabled("%s", hubFmtTime(e.last).c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("Remove")) { recents.erase(recents.begin() + i); hubSaveRecents(recents); ImGui::PopID(); break; }
                ImGui::TextDisabled("%s", e.path.c_str());
                ImGui::PopID();
            }
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Discover projects");
        ImGui::SetNextItemWidth(340); ImGui::InputTextWithHint("##scandir", "Folder to scan", &scanDir);
        ImGui::SameLine();
        if (ImGui::Button("Scan")) { found = hubDiscover(scanDir); scanned = true; }
        if (scanned) {
            if (found.empty()) textC(DIM, "No projects found here (a project folder contains black.project.json and content/).");
            for (int i = 0; i < (int)found.size(); i++) {
                ImGui::PushID(1000 + i);
                if (ImGui::SmallButton("Open")) openAsk = found[i].path;
                ImGui::SameLine(); ImGui::TextUnformatted(found[i].name.c_str());
                ImGui::SameLine(); ImGui::TextDisabled("%s", found[i].path.c_str());
                ImGui::PopID();
            }
        }
        ImGui::Separator();
        ImGui::TextUnformatted("New project");
        ImGui::SetNextItemWidth(340); ImGui::InputTextWithHint("##newpath", "Project folder (relative = projects/<name>)", &newPath);
        ImGui::SetNextItemWidth(340); ImGui::InputTextWithHint("##newname", "Project name", &newName);
        static int hubTpl = 0; ImGui::SetNextItemWidth(280); ImGui::Combo("Template", &hubTpl, "Blank\03D starter (sky, sun, ground)\02D starter (pixel-perfect camera)\0");
        if (!createArmed) {
            if (ImGui::Button("Create project")) createArmed = true;
        } else {
            std::string eff = newPath;
            if (!eff.empty() && !fs::path(eff).is_absolute()) eff = (fs::path(engineRoot()) / "projects" / eff).string();
            if (newName.empty() && !eff.empty()) newName = hubBaseNameOf(eff);
            ImGui::TextWrapped("Create '%s' at %s? Writes black.project.json and a starter level, then opens it.", newName.c_str(), eff.c_str());
            if (ImGui::Button("Yes, create it")) {
                createArmed = false;
                std::string err;
                if (hubScaffold(eff, newName, hubTpl, err)) {
                    hubStatus = "Created " + eff; hubErr.clear();
                    hubRememberProject(eff); recents = hubRecents(); openAsk = eff;
                } else { hubStatus = err; hubErr = "1"; }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) createArmed = false;
        }
        if (!hubStatus.empty()) { if (!hubErr.empty()) ImGui::TextColored(ImVec4(0.9f, .4f, .4f, 1), "%s", hubStatus.c_str()); else ImGui::TextColored(ImVec4(.4f, .85f, .5f, 1), "%s", hubStatus.c_str()); }
        ImGui::Separator();
        textC(DIM, "Projects are process-global: opening one starts a fresh editor on its start scene.");
        ImGui::End(); }
    if (dlg(ed.aboutOpen, "About Black Engine")) { ImGui::PushFont(ui.semi, 40); ImGui::TextUnformatted("B"); ImGui::PopFont(); ImGui::TextUnformatted("Black Engine 1.0"); textC(DIM, "Vulkan PBR renderer, Jolt physics, Lua 5.4, Dear ImGui docking, Phosphor icons.");
        textC(DIM, gpu.gpuName.c_str()); { char b[256]; snprintf(b, sizeof b, "%s %s  ·  %zu scenes  ·  boot scene: %s", project.name.c_str(), project.version.c_str(), project.scenes.size(), project.startLevel.c_str()); textC(DIM, b); }
        textC(DIM, "Player settings live in the main menu (saved/settings.json); project defaults in Project Settings."); ImGui::End(); }
    if (dlg(ed.projOpen, "Project Settings")) {
        auto fld = [&](const char* n, char* buf, size_t cap) { ImGui::SetNextItemWidth(320); ImGui::InputText(n, buf, cap); };
        ImGui::TextDisabled("Identity"); fld("Product name", ed.pjName, sizeof ed.pjName); fld("Company", ed.pjCompany, sizeof ed.pjCompany);
        fld("Version", ed.pjVersion, sizeof ed.pjVersion); fld("Bundle id", ed.pjBundle, sizeof ed.pjBundle);
        textC(DIM, "Version feeds the Windows installer and Android versionName; bundle id is the app identity (Android uses android.package).");
        ImGui::SeparatorText("Player");
        const char* qs[] = {"Auto", "Desktop", "Mobile"};
        ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo("Quality preset", qs[ed.pjQuality])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(qs[i], i == ed.pjQuality)) ed.pjQuality = i; ImGui::EndCombo(); }
        ed.pjBoot = std::clamp(ed.pjBoot, 0, std::max(0, (int)project.scenes.size() - 1));
        if (!project.scenes.empty()) { ImGui::SetNextItemWidth(340); if (ImGui::BeginCombo("Boot scene (first in scene list)", project.scenes[ed.pjBoot].c_str())) { for (int i = 0; i < (int)project.scenes.size(); i++) if (ImGui::Selectable(project.scenes[i].c_str(), i == ed.pjBoot)) ed.pjBoot = i; ImGui::EndCombo(); } }
        ImGui::Checkbox("Main menu at boot", &ed.pjMainMenu);
        ImGui::SetNextItemWidth(130); ImGui::InputInt("Window width", &ed.pjWinW); ImGui::SameLine(); ImGui::SetNextItemWidth(130); ImGui::InputInt("Window height", &ed.pjWinH);
        ImGui::Checkbox("Fullscreen at boot (desktop)", &ed.pjFullscreen);
        textC(DIM, "Scene order, defines and build profiles stay in Tools > Build profiles.");
        ImGui::SeparatorText("Scripting / input");
        fld("Defines", ed.pjDefines, sizeof ed.pjDefines); fld("Inputmap file", ed.pjInputmap, sizeof ed.pjInputmap);
        ImGui::Separator();
        if (ImGui::Button(PH_FLOPPY_DISK "  Apply to project", {170, 0})) pjApply();
        ImGui::SameLine(); if (ImGui::Button("Close", {110, 0})) ed.projOpen = false;
        textC(DIM, "Writes black.project.json — the player and builds read identity, window and quality from there.");
        ImGui::End(); }
    if (dlg(ed.prefsOpen, "Preferences")) {
        bool ch = false;
        ImGui::TextDisabled("Autosave"); if (ImGui::Checkbox("Auto-save scenes", &ed.autoSave)) ch = true;
        ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("Auto-save every (seconds)", &ed.autoEvery, 15, 1800, "%.0f")) ed.autoT = 0; if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
        ImGui::SeparatorText("Gizmo snapping"); ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("Translate step (m)", &ed.snapT, 0, 2, "%.2f")) ch = true;
        ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("Rotate step (deg)", &ed.snapR, 0, 90, "%.0f")) ch = true;
        ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("Scale step", &ed.snapS, 0, 1, "%.2f")) ch = true;
        ImGui::SeparatorText("Viewport"); if (ImGui::Checkbox("Show grid", &ed.grid)) ch = true; if (ImGui::Checkbox("Light and camera icons", &ed.icons)) ch = true;
        ImGui::SeparatorText("Appearance");
        if (ImGui::RadioButton("Dark theme", ed.theme == 0)) { ed.theme = 0; editorStyle(); ch = true; }
        ImGui::SameLine();
        if (ImGui::RadioButton("Light theme", ed.theme == 1)) { ed.theme = 1; editorStyle(); ch = true; }
        ImGui::SetNextItemWidth(240); if (ImGui::SliderFloat("UI scale", &ed.uiScale, 0.8f, 1.5f, "%.2f")) ImGui::GetIO().FontGlobalScale = ed.uiScale; if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
        { char lb[192]; snprintf(lb, sizeof lb, "Layout preset: %s%s", ed.layoutName.c_str(), ed.layoutDirty ? " (modified)" : ""); ImGui::TextDisabled("%s", lb); }
        ImGui::SeparatorText("Startup"); if (ImGui::Checkbox("Open Getting Started when the editor starts", &ed.tutOnOpen)) ch = true;
        if (ImGui::Button("Reset layout")) ed.laid = false;
        ImGui::TextDisabled("Preferences save to saved/editor_prefs.json");
        if (ch) prefsSave();
        ImGui::End(); }
    if (dlg(ed.inputOpen, "Input Actions")) { textC(DIM, "Named actions stored in content/inputmap.json. In Lua: input.down/pressed/released(\"jump\"), input.axis(\"MoveX\"). The combo sets the primary key; mouse and gamepad come from the legacy button bits."); static std::vector<std::string> kNames; static std::vector<const char*> kPtrs; static std::vector<int> kCodes; if (kNames.empty()) { kNames.push_back("<none>"); kPtrs.push_back(kNames.back().c_str()); kCodes.push_back(-1); auto addK = [&](int c) { kNames.push_back(inputKeyName(c)); kPtrs.push_back(kNames.back().c_str()); kCodes.push_back(c); }; for (int c = 'A'; c <= 'Z'; c++) addK(c); for (int c = '0'; c <= '9'; c++) addK(c); for (int c : {32, 256, 257, 258, 259, 262, 263, 264, 265, 340, 344, 341, 345, 342, 346}) addK(c); for (int c = 290; c <= 301; c++) addK(c); } static bool dirty = false; for (auto& a : inputMapList()) { ImGui::PushID(a.name.c_str()); ImGui::TextUnformatted(a.name.c_str()); ImGui::SameLine(180); std::string all; for (size_t i = 0; i < a.keys.size(); i++) { if (i) all += ", "; all += inputKeyName(a.keys[i]); } if (a.legacy) all += all.empty() ? " (button bit)" : " + button bit"; if (all.empty()) all = "<none>"; int sel = 0; for (size_t i = 0; i < kCodes.size(); i++) if (!a.keys.empty() && kCodes[i] == a.keys[0]) sel = (int)i; ImGui::SetNextItemWidth(150); if (ImGui::Combo("##k", &sel, kPtrs.data(), (int)kPtrs.size())) { std::vector<int> keys = a.keys; if (kCodes[sel] < 0) keys.clear(); else if (keys.empty()) keys.push_back(kCodes[sel]); else keys[0] = kCodes[sel]; inputMapSetKeys(a.name, keys); dirty = true; } ImGui::SameLine(); textC(DIM, all.c_str()); ImGui::PopID(); } static std::string newAct; ImGui::SetNextItemWidth(180); ImGui::InputTextWithHint("##na", "New action name", &newAct); ImGui::SameLine(); if (ImGui::Button("Add action") && !newAct.empty()) { inputMapSetKeys(newAct, {}); newAct.clear(); dirty = true; } if (ImGui::Button("Save inputmap.json", {220, 0})) { inputMapSave(); dirty = false; } if (dirty) { ImGui::SameLine(); textC(YELLOW, "unsaved changes"); } ImGui::End(); }
    if (dlg(ed.importOpen, "Import a model")) { static int tris = impDefTris(), texmax = impDefTexmax(); ImGui::SetNextItemWidth(420); ImGui::InputTextWithHint("File", "/path/to/model.glb or .gltf", &ed.importPath); ImGui::SetNextItemWidth(160); ImGui::InputInt("Triangle budget", &tris, 1000); ImGui::SetNextItemWidth(160); ImGui::InputInt("Texture max", &texmax, 256); textC(DIM, "Builds 3 LODs, packs tangents and compresses textures to ASTC for phones. Defaults: Tools > Import settings."); if (ImGui::Button("Import") && !ed.importPath.empty()) { runTask("Import", quote(binPath("blackcook")) + " model " + quote(ed.importPath) + " " + quote(vfs().projectDir + "/models/" + fs::path(ed.importPath).stem().string() + ".bmdl") + " --tris " + std::to_string(std::max(100, tris)) + " --texmax " + std::to_string(std::max(64, texmax))); ed.importOpen = false; } ImGui::End(); }
    if (dlg(ed.saveAsOpen, "Save level as")) { ImGui::SetNextItemWidth(320); ImGui::InputText("##p", &ed.saveAs); ImGui::SameLine(); if (ImGui::Button("Save")) { if (!ends(ed.saveAs, ".blevel")) ed.saveAs += ".blevel"; save(ed.saveAs); ed.saveAsOpen = false; } ImGui::End(); }
    if (dlg(ed.prefabNewOpen, "Create prefab")) { ImGui::SetNextItemWidth(320); ImGui::InputText("Name", ed.prefabName, sizeof ed.prefabName); textC(DIM, "Writes prefabs/<name>.prefab.json and links this entity as an instance."); if (ImGui::Button("Create prefab")) { if (auto* r = world.get(ed.prefabNewId)) prefabCreate(r, ed.prefabName); ed.prefabNewOpen = false; } ImGui::SameLine(); if (ImGui::Button("Cancel")) ed.prefabNewOpen = false; ImGui::End(); }
    if (dlg(ed.newOpen, "New scene")) { static std::string n = "levels/untitled.blevel"; ImGui::SetNextItemWidth(320); ImGui::InputText("##p", &n); if (ed.dirty) textC(YELLOW, "You will be asked to save the current scene first."); { const char* tpl[] = {"Blank", "Basic (sky, floor, camera)", "Landscape (sky, ground, sun, camera)"}; ImGui::SetNextItemWidth(320); ImGui::Combo("Template", &ed.newTemplate, tpl, 3); } if (ImGui::Button("Create")) { if (!ends(n, ".blevel")) n += ".blevel"; requestNewLevel(n); ed.newOpen = false; } ImGui::End(); } }


static void keys() { auto& io = ImGui::GetIO();
    if (glfwGetKey(ed.win, GLFW_KEY_ESCAPE) == GLFW_PRESS && uiInputCaptured) release();
    if (world.playing && act("eject")) { ed.eject = !ed.eject; if (ed.eject) { release(); ed.cam.p = ed.view.cam; ed.cam.aim(-inverse(ed.view.view).col(2)); } else capture(); }
    if (act("playToggle")) { world.playing ? stopPlay() : startPlay(); return; }
    if (uiInputCaptured) return;
    if (act("palette")) ed.palOpen = true;
    if (io.WantTextInput) return;
    if (act("saveAs")) { ed.saveAsOpen = true; ed.saveAs = world.levelPath; }
    else if (act("save")) save(world.levelPath);
    if (act("undo")) undo(-1);
    if (act("redo")) undo(1);
    if (act("duplicate")) duplicate();
    if (act("selectAll")) selectAll();
    if (act("copy") && cur()) { ed.clipId = cur()->id; LOGI("copied %s", cur()->name.c_str()); }
    if (act("cut") && cur()) { if (auto* nc = world.clone(cur()->id, cur()->parent)) ed.clipId = nc->id; removeSel(); }
    if (act("paste") && ed.clipId && world.get(ed.clipId)) { if (auto* ne = world.clone(ed.clipId, cur() ? cur()->parent : 0)) { ed.sel = {ne->id}; commit(); } }
    if (act("bookmark1") && ed.bk.size() > 0) ed.cam = ed.bk[0].second;
    if (act("bookmark2") && ed.bk.size() > 1) ed.cam = ed.bk[1].second;
    if (act("bookmark3") && ed.bk.size() > 2) ed.cam = ed.bk[2].second;
    if (act("bookmark4") && ed.bk.size() > 3) ed.cam = ed.bk[3].second;
    if (ImGui::IsMouseDown(1)) return;
    if (act("gizmoToggle")) ed.gizmo = !ed.gizmo;
    if (act("toolMove")) { ed.gizmo = true; ed.op = ImGuizmo::TRANSLATE; }
    if (act("toolRotate")) { ed.gizmo = true; ed.op = ImGuizmo::ROTATE; }
    if (act("toolScale")) { ed.gizmo = true; ed.op = ImGuizmo::SCALE; }
    if (act("gizmoLocal")) ed.local = !ed.local;
    if (act("grid")) ed.grid = !ed.grid;
    if (act("focus")) focus();
    if (act("rename") && cur()) { ed.renaming = cur()->id; snprintf(ed.renameBuf, sizeof ed.renameBuf, "%s", cur()->name.c_str()); }
    if (act("delete") && cur()) removeSel(); }
static void layout(ImGuiID id, V2 sz) { ed.laid = true; ImGui::DockBuilderRemoveNode(id); ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace); ImGui::DockBuilderSetNodeSize(id, sz); ImGuiID L, R, B, S, m = id; ImGui::DockBuilderSplitNode(m, ImGuiDir_Left, (ed.layoutVariant == 1 ? 200.f : 251.f) / sz.x, &L, &m); ImGui::DockBuilderSplitNode(m, ImGuiDir_Right, (ed.layoutVariant == 1 ? 240.f : 293.f) / (sz.x - (ed.layoutVariant == 1 ? 200.f : 251.f)), &R, &m); ImGui::DockBuilderSplitNode(m, ImGuiDir_Down, ed.layoutVariant == 1 ? .30f : .375f, &B, &m); ImGui::DockBuilderSplitNode(R, ImGuiDir_Down, ed.layoutVariant == 1 ? .12f : .145f, &S, &R); ImGui::DockBuilderDockWindow("Hierarchy", L); ImGui::DockBuilderDockWindow("Viewport", m); ImGui::DockBuilderDockWindow("Assets", B); ImGui::DockBuilderDockWindow("Console", B); ImGui::DockBuilderDockWindow("Inspector", R); ImGui::DockBuilderDockWindow("Statistics", S); ImGui::DockBuilderFinish(id); }
void editorInit(GLFWwindow* w, const std::string& level, const std::string& select, bool play) { ed.win = w; prefsLoad(); hubRememberProject(projectRoot()); editorStyle(); aiCfgLoad();
    { static std::string iniPath = projectRoot() + "/.blackeditor/imgui.ini"; std::error_code ec; fs::create_directories(fs::path(iniPath).parent_path(), ec); ImGui::GetIO().IniFilename = iniPath.c_str(); if (fs::exists(iniPath, ec)) ed.laid = true; }
    if (const char* ad = getenv("BLACK_ASSETS_DIR")) ed.dir = ad; if (ed.tutOnOpen) ed.tutOpen = true;
    if (const char* dm = getenv("BLACK_EDITOR_DRAW")) ed.drawMode = std::clamp(atoi(dm), 0, 8); if (const char* ep = getenv("BLACK_EDITOR_PAGE"); ep) { /* headless captures: BLACK_EDITOR_PAGE=tut|proj|prefs */
        if (!strcmp(ep, "tut")) ed.tutOpen = true; else if (!strcmp(ep, "proj")) { pjSync(); ed.projOpen = true; } else if (!strcmp(ep, "prefs")) ed.prefsOpen = true; else if (!strcmp(ep, "hub")) ed.hubOpen = true; else if (!strcmp(ep, "pose")) ed.showPose = true; else if (!strcmp(ep, "timeline")) ed.showTimeline = true; else if (!strcmp(ep, "avatar")) ed.showAvatar = true; else if (!strcmp(ep, "terrain")) ed.showTerrain = true; else if (!strcmp(ep, "voxel")) ed.showVoxel = true; else if (!strcmp(ep, "particles")) ed.showParticles = true; else if (!strcmp(ep, "skinweights")) ed.showSkinW = true; else if (!strcmp(ep, "texture")) { ed.showTexS = true; ed.showNoiseG = true; }
        else if (!strcmp(ep, "import")) ed.showImport = true; else if (!strcmp(ep, "fabric")) ed.showFabric = true; else if (!strncmp(ep, "fabricprobe", 11)) ed.fabricProbe = atoi(ep + 11); else if (!strcmp(ep, "scenes")) ed.showScenes = true; else if (!strncmp(ep, "msprobe", 7)) ed.msProbe = atoi(ep + 7); else if (!strcmp(ep, "framedebug")) { ed.showFrameDbg = true; renderer.fdArmed = true; } else if (!strcmp(ep, "fdprobe")) { ed.showFrameDbg = true; ed.fdProbe = true; renderer.fdArmed = true; }
        else if (!strcmp(ep, "springs")) ed.showSprings = true; else if (!strcmp(ep, "sprprobe")) { ed.showSprings = true; ed.sprProbe = true; } else if (!strcmp(ep, "jobs")) ed.showJobs = true; else if (!strcmp(ep, "jobsprobe")) { ed.showJobs = true; ed.jobsProbe = true; }
        else if (!strcmp(ep, "title")) ed.showTitle = true; else if (!strcmp(ep, "vc")) ed.showVC = true; else if (!strcmp(ep, "imgview")) ed.showImgView = true; else if (!strcmp(ep, "fontinsp")) ed.showFontInsp = true; else if (!strcmp(ep, "height")) ed.showHeight = true; else if (!strcmp(ep, "loading")) ed.showLoading = true; else if (!strcmp(ep, "buildrep")) ed.showBuildRep = true; else if (!strcmp(ep, "animstats")) ed.showAnimStats = true; else if (!strcmp(ep, "gamestats")) ed.showGameStats = true; else if (!strcmp(ep, "shadowbud")) ed.showShadowBud = true; else if (!strcmp(ep, "dopesheet")) ed.showDope = true; else if (!strcmp(ep, "lattice")) ed.showLattice = true; else if (!strcmp(ep, "mask")) ed.showMask = true; else if (!strcmp(ep, "morphs")) ed.showMorphs = true; else if (!strcmp(ep, "ragdoll")) ed.showRagdoll = true; else if (!strcmp(ep, "postauth")) ed.showPostAuth = true; else if (!strcmp(ep, "fluid")) ed.showFluid = true; else if (!strcmp(ep, "crowd")) ed.showCrowd = true; else if (!strcmp(ep, "cvars")) ed.showCvars = true; else if (!strcmp(ep, "fhprobe")) { ed.fhProbe = true; ed.showSprings = true; } else if (!strcmp(ep, "fjprobe")) ed.fjProbe = true;
        else if (!strcmp(ep, "sounds")) ed.showSounds = true; else if (!strcmp(ep, "soundprobe")) { ed.showSounds = true; ed.soundProbe = true; }
        else if (!strcmp(ep, "ff")) ed.showFF = true; else if (!strcmp(ep, "ffprobe")) { ed.showFF = true; ed.ffProbe = true; }
        else if (!strcmp(ep, "physprobe")) ed.physProbe = true; else if (!strcmp(ep, "fe")) feSet(true);
        else if (!strcmp(ep, "prefab")) ed.prefabProbeStage = true; else if (!strcmp(ep, "prefabtest")) ed.prefabProbeTest = true; else if (!strcmp(ep, "prefabinst")) ed.prefabProbeInst = true;
        else if (!strcmp(ep, "face")) openFace(ed.facePath); else if (!strcmp(ep, "ai")) ed.aiOpen = true;
        else if (!strcmp(ep, "ctrl")) openCtrl("anim/controller.json"); else if (!strcmp(ep, "undo")) ed.undoOpen = true; else if (!strcmp(ep, "bk")) ed.bkOpen = true; }
    openLevel(level); if (auto e = world.find(select)) { ed.sel = {e->id}; for (auto p = world.get(e->parent); p; p = world.get(p->parent)) p->open = true; } if (play || ed.fhProbe || ed.fjProbe) startPlay(); if (ed.prefabProbeStage) prefabProbeStageOpen(); if (ed.prefabProbeTest) prefabSelfTest(true); if (ed.prefabProbeInst) prefabSelfTest(false); if (ed.fabricProbe) fabricProbeTest(ed.fabricProbe); if (ed.msProbe) msProbeTest(ed.msProbe); }
void editorShutdown() { if (world.playing) stopPlay(); }

// ---- Jasper-ported tool windows (Dec 2026) ---------------------------------------------------------------------
static void sceneCheckWin() { if (!ed.showCheck) return; ImGui::SetNextWindowSize({540, 430}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_WRENCH "  Scene Check###check", &ed.showCheck)) {
    if (ImGui::Button(PH_PLAY "  Run checks")) { ed.checkIssues.clear(); ed.checkRan = true; int cams = 0, skies = 0;
        for (auto& e : world.ents) { if (e->isTemplate) continue; bool any = false; for (int i = 0; i < C_COUNT; i++) if (e->c[i]) any = true;
            if (e->get<CCamera>()) cams++; if (e->get<CSky>()) skies++;
            if (!any) ed.checkIssues.push_back({e->id, "empty entity — no components"});
            std::error_code ec;
            if (auto m = e->get<CModel>(); m && !m->path.empty() && !fs::exists(thumbFsPath(m->path), ec)) ed.checkIssues.push_back({e->id, "missing model: " + m->path});
            if (auto sc = e->get<CScript>(); sc && !sc->path.empty() && !fs::exists(thumbFsPath(sc->path), ec)) ed.checkIssues.push_back({e->id, "missing script: " + sc->path});
            if (auto m2 = e->get<CMesh>(); m2 && !m2->texture.empty() && !fs::exists(thumbFsPath("tex/" + m2->texture + "_col.btex"), ec)) ed.checkIssues.push_back({e->id, "missing texture: " + m2->texture});
            if (auto an = e->get<CAnimator>(); an && !an->graph.empty() && !fs::exists(thumbFsPath(an->graph), ec)) ed.checkIssues.push_back({e->id, "missing anim graph: " + an->graph}); }
        if (!cams) ed.checkIssues.push_back({-1, "no Camera in scene — Game view uses a fallback"});
        if (cams > 1) ed.checkIssues.push_back({-1, std::to_string(cams) + " cameras in scene"});
        if (!skies) ed.checkIssues.push_back({-1, "no Sky and sun — default lighting applies"});
        LOGI("scene check: %zu issue(s)", ed.checkIssues.size()); }
    ImGui::SameLine(); textC(DIM, ed.checkRan ? (std::to_string(ed.checkIssues.size()) + " issue(s)").c_str() : "not run yet"); ImGui::Separator();
    ImGui::BeginChild("issues", {0, 0});
    for (auto& [eid, msg] : ed.checkIssues) { std::string who = eid >= 0 && world.get(eid) ? world.get(eid)->name : "Scene"; if (ImGui::Selectable((PH_WARNING "  " + who + ": " + msg).c_str(), false)) { if (eid >= 0) { ed.sel = {eid}; ed.scrollTo = eid; } } }
    if (ed.checkRan && ed.checkIssues.empty()) textC(GREEN, "No problems found.");
    ImGui::EndChild(); } ImGui::End(); }
static void meshAuditWin() { if (!ed.showAudit) return; ImGui::SetNextWindowSize({440, 380}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_CUBE "  Mesh Audit###audit", &ed.showAudit)) {
    auto r = [](const char* k, const char* f, auto... a) { textC(DIM, k); ImGui::SameLine(130); ImGui::Text(f, a...); };
    auto e = cur(); if (!e) textC(DIM, "Select an entity with a model, mesh or cloth.");
    else if (auto m = e->get<CModel>()) { r("Entity", "%s", e->name.c_str()); r("Model", "%s", m->path.c_str());
        if (auto* g = m->path.empty() ? nullptr : renderer.model(thumbFsPath(m->path))) { r("Vertices", "%zu", g->mesh.cpuP.size()); r("Triangles", "%zu", g->mesh.cpuI.size() / 3); r("Submeshes", "%zu", g->mesh.subs.size()); r("Materials", "%zu", g->matDesc.size()); r("Joints", "%zu", g->joints.size()); r("Clips", "%zu", g->clips.size()); r("Bounds min", "%.2f %.2f %.2f", g->mesh.bmin.x, g->mesh.bmin.y, g->mesh.bmin.z); r("Bounds max", "%.2f %.2f %.2f", g->mesh.bmax.x, g->mesh.bmax.y, g->mesh.bmax.z); r("Radius", "%.2f m", g->mesh.radius);
            ImGui::Separator(); textC(DIM, "Materials");
            for (size_t i = 0; i < g->matDesc.size(); i++) { auto& d = g->matDesc[i]; ImGui::Text("  %s  rgb(%.2f %.2f %.2f)", d.name[0] ? d.name : "(unnamed)", d.base[0], d.base[1], d.base[2]); } }
        else textC(CORAL, "Model failed to load"); }
    else if (auto m = e->get<CMesh>()) { r("Entity", "%s", e->name.c_str()); r("Shape", "%s", SHAPES[std::clamp(m->shape, 0, 6)]);
        auto* g = m->gen ? &m->gen->mesh : renderer.shape(m->shape); if (g) { r("Triangles", "%zu", g->cpuI.size() / 3); r("Bounds min", "%.2f %.2f %.2f", g->bmin.x, g->bmin.y, g->bmin.z); r("Bounds max", "%.2f %.2f %.2f", g->bmax.x, g->bmax.y, g->bmax.z); } }
    else if (e->get<CCloth>()) { int nv = 0, nt = 0, nk = 0; bool z = false; float cap = 0; clothInfo(*e, nv, nt, nk, z, cap); r("Cloth points", "%d", nv); r("Cloth triangles", "%d", nt); r("Contacts", "%d", nk); r("Stiffness cap", "%.0f%%", cap * 100); }
    else textC(DIM, "No mesh, model or cloth on the selection.");
} ImGui::End(); }
static void mixerWin() { if (!ed.showMixer) return; ImGui::SetNextWindowSize({470, 480}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_SPEAKER_HIGH "  Audio Mixer###mixer", &ed.showMixer)) {
    static float vol[4] = {1, 1, 1, 1}; static bool muted[4] = {false, false, false, false}; static int soloBus = -1, selBus = 0; static bool initDone = false;
    static float fadeSec = 1.5f; static char snapName[64] = "";
    if (!initDone) { initDone = true; for (int b = 0; b < 4; b++) vol[b] = audioBusVolGet(b); }
    auto saveSnaps = [] { std::error_code ec; fs::create_directories(vfs().projectDir + "/content/audio", ec); std::ofstream o(vfs().projectDir + "/content/audio/snapshots.json"); o << audioSnapshotsJSON(); };
    float mv = audioMaster; textC(TXT, "Master"); ImGui::SameLine(90); ImGui::SetNextItemWidth(-1); if (ImGui::SliderFloat("##mv", &mv, 0, 1.6f)) audioMasterSet(mv);
    ImGui::Separator();
    for (int b = 0; b < 4; b++) { ImGui::PushID(b); if (ImGui::SmallButton(audioBusName(b))) selBus = b; ImGui::SameLine(90); ImGui::SetNextItemWidth(150); ImGui::SliderFloat("##v", &vol[b], 0, 1.6f);
        float eff = (muted[b] || (soloBus >= 0 && soloBus != b)) ? 0.f : vol[b]; audioBusVol(b, eff);
        ImGui::SameLine(); bool m = muted[b]; if (ImGui::Checkbox("M", &m)) muted[b] = m; ImGui::SameLine(); bool sl = soloBus == b; if (ImGui::Checkbox("S##s", &sl)) soloBus = sl ? b : -1;
        char db[24]; snprintf(db, 24, "%.1f dB", vol[b] > .001f ? 20.f * log10f(vol[b]) : -60.f); ImGui::SameLine(); textC(DIM, db); ImGui::PopID(); }
    ImGui::Separator(); ImGui::Text("%s bus effects", audioBusName(selBus));
    float eqDb = audioBusEqGet(selBus), eqF = audioBusEqFreqGet(selBus);
    ImGui::Text("EQ gain"); ImGui::SameLine(90); ImGui::SetNextItemWidth(200); if (ImGui::SliderFloat("##eq", &eqDb, -12, 12)) audioBusEq(selBus, eqDb, eqF);
    float lfr = log10f(std::max(eqF, 20.f)); ImGui::Text("EQ freq"); ImGui::SameLine(90); ImGui::SetNextItemWidth(200); if (ImGui::SliderFloat("##eqf", &lfr, 1.7f, 4.08f)) audioBusEq(selBus, eqDb, powf(10.f, lfr));
    float wet = audioBusVerbGet(selBus); ImGui::Text("Reverb"); ImGui::SameLine(90); ImGui::SetNextItemWidth(200); if (ImGui::SliderFloat("##wb", &wet, 0, 1)) audioBusVerb(selBus, wet);
    ImGui::Separator(); textC(TXT, "Snapshots"); textC(DIM, " (bus level/EQ/reverb -> content/audio/snapshots.json)");
    ImGui::SetNextItemWidth(170); ImGui::InputTextWithHint("##sn", "Snapshot name", snapName, sizeof snapName); ImGui::SameLine();
    if (ImGui::Button("Capture") && snapName[0]) { audioSnapshot(snapName); saveSnaps(); }
    ImGui::SameLine(); ImGui::Text("Fade"); ImGui::SameLine(); ImGui::SetNextItemWidth(100); ImGui::SliderFloat("##fd", &fadeSec, .05f, 5.f);
    auto names = audioSnapshotNames();
    if (names.empty()) textC(DIM, "No snapshots yet — set levels, type a name, Capture.");
    for (auto& n : names) { ImGui::PushID(n.c_str()); ImGui::Text("%s", n.c_str()); ImGui::SameLine(250); if (ImGui::SmallButton("Apply")) audioApplySnapshot(n, fadeSec); ImGui::SameLine(); if (ImGui::SmallButton("Delete")) { audioSnapshotDelete(n); saveSnaps(); } ImGui::PopID(); }
    ImGui::Separator(); textC(DIM, "Buses route: gain -> EQ -> reverb -> limiter. M mutes, S solos (editor level state).");
} ImGui::End(); }
static void savedWin() { if (!ed.showSaved) return; ImGui::SetNextWindowSize({540, 340}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_FLOPPY_DISK "  Saved Data###saved", &ed.showSaved)) {
    textC(DIM, "Save slots in saves/ (written by save.write(slot) in game).");
    auto slots = saveListSlots();
    if (slots.empty()) textC(DIM, "No save slots yet.");
    for (auto& m : slots) { ImGui::PushID(m.slot); int mm = int(m.playtime) / 60, ss = int(m.playtime) % 60; ImGui::Text("Slot %d  %s", m.slot, m.name.empty() ? "(unnamed save)" : m.name.c_str()); ImGui::SameLine(320); textC(DIM, (m.level + " · " + std::to_string(mm) + ":" + (ss < 10 ? "0" : "") + std::to_string(ss)).c_str()); ImGui::SameLine(); if (ImGui::SmallButton("Delete")) { std::error_code ec; std::string p = vfs().writeDir + "/saves/slot" + std::to_string(m.slot) + ".json"; if (fs::remove(p, ec)) LOGI("deleted save slot %d", m.slot); else LOGW("could not delete slot %d", m.slot); } ImGui::PopID(); }
} ImGui::End(); }
static void locWin() { if (!ed.showLoc) return; ImGui::SetNextWindowSize({620, 440}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_NOTEBOOK "  Localization Tables###loc", &ed.showLoc)) {
    std::string dir = vfs().projectDir + "/loc"; std::vector<std::string> files; std::error_code ec;
    for (auto& de : fs::directory_iterator(dir, ec)) if (de.path().extension() == ".json") files.push_back(de.path().filename().string()); std::sort(files.begin(), files.end());
    if (files.empty()) textC(DIM, "No loc/*.json tables in this project.");
    else { if (ed.locFile.empty() || std::find(files.begin(), files.end(), ed.locFile) == files.end()) ed.locFile = files[0];
        static std::string loadedFor; if (loadedFor != ed.locFile) { loadedFor = ed.locFile; ed.locData = json::parse(readText("loc/" + ed.locFile), nullptr, false); if (!ed.locData.is_object()) ed.locData = json::object(); ed.locSaved = ed.locData.dump(); ed.locDirty = false; }
        ImGui::SetNextItemWidth(160); if (ImGui::BeginCombo("##lf", ed.locFile.c_str())) { for (auto& f : files) if (ImGui::Selectable(f.c_str(), f == ed.locFile)) { ed.locFile = f; loadedFor.clear(); } ImGui::EndCombo(); }
        ImGui::SameLine(); ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##ls", "Search keys", ed.locSearch, sizeof ed.locSearch);
        ImGui::SameLine(); if (ImGui::Button(PH_FLOPPY_DISK "  Save") && ed.locDirty) { if (writeText("loc/" + ed.locFile, ed.locData.dump(2))) { ed.locSaved = ed.locData.dump(); ed.locDirty = false; LOGI("saved loc/%s", ed.locFile.c_str()); } }
        ImGui::Separator(); ImGui::BeginChild("loct", {0, 0});
        for (auto& [k, v] : ed.locData.items()) { if (ed.locSearch[0] && !match(k, ed.locSearch)) continue; if (!v.is_string()) continue; ImGui::PushID(k.c_str()); textC(TXT, k.c_str()); ImGui::SameLine(210); ImGui::SetNextItemWidth(-1); std::string val = v.get<std::string>(); if (ImGui::InputText("##v", &val)) { ed.locData[k] = val; ed.locDirty = ed.locData.dump() != ed.locSaved; } ImGui::PopID(); }
        ImGui::EndChild(); }
} ImGui::End(); }
static void testWin() { if (!ed.showTests) return; ImGui::SetNextWindowSize({460, 300}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_ROCKET_LAUNCH "  Test Runner###tests", &ed.showTests)) {
    std::string er = engineRoot(), pr = projectRoot();
    auto btn = [&](const char* label, const std::string& cmd) { if (ImGui::Button(label, {-1, 36})) runTask(label, cmd); };
    btn("Run full CI (13 checks)", "cd " + quote(er) + " && bash tools/ci.sh");
    btn("Validate current level", "cd " + quote(pr) + " && " + quote(er + "/bin/blackplayer") + " --validate --level " + quote(world.levelPath) + " --size 640x360");
    btn("Systems smoke test", "cd " + quote(pr) + " && " + quote(er + "/bin/blackplayer") + " --level levels/systems.blevel --frames 300 --size 640x360");
    ImGui::Separator(); textC(TXT, "Individual CI lanes (no rebuild)");
    { struct TL2 { const char* n; const char* lane; }; static const TL2 tls[] = {{"Systems (systest)", "systest"}, {"Migration (migtest)", "migtest"}, {"Flow (flowtest)", "flowtest"}, {"Adventure (advtest)", "advtest"}, {"Shoe (shoetest)", "shoetest"}, {"Parlour (parlourtest)", "parlourtest"}, {"Golden capture", "golden"}, {"Loc check", "loccheck"}};
      for (auto& t : tls) btn(t.n, "cd " + quote(er) + " && BLACK_CI_LANES=" + t.lane + " bash tools/ci.sh --skip-build"); }
    btn("All tests (no build)", "cd " + quote(er) + " && bash tools/ci.sh --skip-build");
    ImGui::Separator(); textC(DIM, "Output streams into the Console. Full CI = build + systest/migtest/flow/advance/shoe/parlour, golden capture, loccheck, packaging (tools/ci.sh).");
} ImGui::End(); }
static void deviceWin() { if (!ed.showDevices) return; ImGui::SetNextWindowSize({540, 360}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_DEVICE_MOBILE "  Device Profiles###devices", &ed.showDevices)) {
    ImGui::Text("Current GPU: %s", gpu.gpuName.c_str()); textC(DIM, "Applying a profile updates Settings (preset, upscaling, shadows) and saves them.");
    struct DP { const char* n; const char* d; int preset, fsr, shadow; bool taa; float scale, sharp; };
    static const DP dps[] = {{"Intel UHD 24EU Mobile", "720p-768p, 15W shared memory — Mobile path + FSR Quality 1.5x", 2, 2, 1024, true, 1.f, .25f},
        {"Battery saver", "Mobile path — FSR Performance 2x, 80% render scale, no TAA", 2, 4, 1024, false, .8f, .25f},
        {"Balanced (Auto)", "Auto preset — Ultra Quality 1.3x upscaling", 0, 1, 2048, true, 1.f, .2f},
        {"Desktop discrete", "Desktop path — no upscaling, 4096 shadow map", 1, 0, 4096, true, 1.f, .25f}};
    for (auto& dp : dps) { ImGui::PushID(dp.n); ImGui::TextUnformatted(dp.n); ImGui::SameLine(); if (ImGui::Button("Apply")) { auto& st = userSettings; st.qualityPreset = dp.preset; st.fsr = dp.fsr; st.fsrSet = true; st.shadowSize = dp.shadow; st.taa = dp.taa; st.scale = dp.scale; st.fsrSharp = dp.sharp; st.sharpSet = true; st.apply(); st.save(); LOGI("device profile applied: %s", dp.n); } textC(DIM, dp.d); ImGui::PopID(); ImGui::Dummy({0, 4}); }
    ImGui::Separator(); textC(TXT, "Safe area simulation (viewport overlay; also read by Lua game.safeArea())");
    ImGui::Checkbox("Show safe area in Scene view", &ed.safeShow);
    { struct SP { const char* n; float x, y, w, h; }; static const SP sps[] = {{"Full frame", 0, 0, 1, 1}, {"Phone notch (portrait)", .06f, .075f, .88f, .85f}, {"Phone hole-punch (landscape)", .045f, .05f, .91f, .9f}, {"Legacy title safe", .05f, .05f, .9f, .9f}};
      static float saX = 0, saY = 0, saW = 1, saH = 1;
      for (auto& sp : sps) { ImGui::PushID(sp.n); if (ImGui::Button(sp.n, {230, 0})) { saX = sp.x; saY = sp.y; saW = sp.w; saH = sp.h; char buf[96]; snprintf(buf, sizeof buf, "%.3f,%.3f,%.3f,%.3f", saX, saY, saW, saH); cvarSet("dev.safeArea", buf); ed.safeShow = true; LOGI("safe area: %s (%s)", sp.n, buf); } ImGui::PopID(); }
      auto sf = [&](const char* n, float& v) { ImGui::SetNextItemWidth(90); if (ImGui::SliderFloat(n, &v, 0, 1, "%.3f")) { char buf[96]; snprintf(buf, sizeof buf, "%.3f,%.3f,%.3f,%.3f", saX, saY, saW, saH); cvarSet("dev.safeArea", buf); } };
      ImGui::TextDisabled("Custom insets (x, y, w, h fractions)"); sf("X", saX); sf("Y", saY); sf("W", saW); sf("H", saH);
      ImGui::TextDisabled("dev.safeArea:"); ImGui::SameLine(); ImGui::TextUnformatted(cvarGetString("dev.safeArea", "0,0,1,1").c_str()); }
} ImGui::End(); }
static void crashWin() { if (!ed.showCrashes) return; ImGui::SetNextWindowSize({560, 420}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_BUG "  Crash Reports###crash", &ed.showCrashes)) {
    std::vector<fs::path> files; std::error_code ec; for (auto& de : fs::directory_iterator(crashDir(), ec)) if (de.path().extension() == ".txt") files.push_back(de.path());
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) { std::error_code e1, e2; return fs::last_write_time(a, e1) > fs::last_write_time(b, e2); });
    textC(DIM, (crashDir() + " — " + std::to_string(files.size()) + " report(s)").c_str()); ImGui::SameLine(); if (ImGui::Button("Refresh")) {}
    if (files.empty()) textC(DIM, "No crash reports yet (crash-*.txt appear here after a crash).");
    ImGui::BeginChild("cl", {0, 220});
    for (auto& f : files) { if (ImGui::Selectable(f.filename().string().c_str())) { ed.crashName = f.filename().string(); std::ifstream in(f); std::stringstream ss2; ss2 << in.rdbuf(); ed.crashText = ss2.str(); } }
    ImGui::EndChild();
    if (!ed.crashName.empty()) { ImGui::Separator(); textC(TXT, ed.crashName.c_str()); ImGui::BeginChild("ct", {0, 0}); ImGui::TextUnformatted(ed.crashText.c_str()); ImGui::EndChild(); }
} ImGui::End(); }
static void postWin() { if (!ed.showPost) return; ImGui::SetNextWindowSize({460, 380}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_SPARKLE "  Post Presets###post", &ed.showPost)) {
    CSky* sky = nullptr; for (auto& e : world.ents) if (auto s = e->get<CSky>()) { sky = s; break; }
    if (!sky) textC(DIM, "No Sky and sun entity in this scene.");
    else { struct PP { const char* n; float bloom, sat, con, exp, grain, ca; };
        static const PP pps[] = {{"Cinematic", .9f, .92f, 1.12f, 1.f, 1.4f, .004f}, {"Vibrant", .5f, 1.3f, 1.06f, 1.03f, .6f, .001f}, {"Muted / pastel", .7f, .8f, .95f, 1.05f, .8f, .002f}, {"Clean digital", .6f, 1.05f, 1.f, 1.f, 0.f, 0.f}, {"Noir grain", .8f, 0.f, 1.2f, .92f, 2.2f, .006f}};
        for (auto& pp : pps) { ImGui::PushID(pp.n); if (ImGui::Button(pp.n, {-1, 30})) { sky->bloom = pp.bloom; sky->saturation = pp.sat; sky->contrast = pp.con; sky->exposure = pp.exp; sky->grain = pp.grain; sky->ca = pp.ca; commit(); LOGI("post preset applied: %s", pp.n); } ImGui::PopID(); }
        ImGui::Separator(); char cur[192]; snprintf(cur, sizeof cur, "Current: bloom %.2f · saturation %.2f · contrast %.2f · exposure %.2f · grain %.2f · CA %.4f", sky->bloom, sky->saturation, sky->contrast, sky->exposure, sky->grain, sky->ca); textC(DIM, cur); }
} ImGui::End(); }
static void systemsWin() { if (!ed.showSystems) return; ImGui::SetNextWindowSize({440, 420}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_STACK "  Systems###systems", &ed.showSystems)) {
    textC(DIM, "Click a system to select every entity using it.");
    for (int i = 0; i < C_COUNT; i++) { int n = 0; for (auto& e : world.ents) if (e->c[i]) n++; if (!n) continue; ImGui::PushID(i); char buf[128]; snprintf(buf, sizeof buf, "%s  %s — %d", componentIcon(i), componentName(i), n); if (ImGui::Selectable(buf)) { ed.sel.clear(); for (auto& e : world.ents) if (e->c[i]) ed.sel.push_back(e->id); if (!ed.sel.empty()) ed.scrollTo = ed.sel[0]; LOGI("%d entities selected (%s)", n, componentName(i)); } ImGui::PopID(); }
} ImGui::End(); }
static void refsWin() { if (!ed.refsOpen) return; ImGui::SetNextWindowSize({480, 340}, ImGuiCond_FirstUseEver); std::string t = PH_LINK "  References to " + fs::path(ed.refsTarget).filename().string() + "###refs"; if (ImGui::Begin(t.c_str(), &ed.refsOpen)) {
    textC(DIM, (ed.refsTarget + "  ·  " + std::to_string(ed.refs.size()) + " file(s)").c_str());
    for (auto& r : ed.refs) { if (ImGui::Selectable(r.c_str())) { if (ends(r, ".blevel")) openLevel(r); else openCode(r); } }
    if (ed.refs.empty()) textC(DIM, "No .blevel/.lua/.json file mentions it.");
} ImGui::End(); }
static void createWin() { if (ed.createOpen) { ImGui::OpenPopup("createAsset"); ed.createOpen = false; ed.createModal = true; }
    if (!ed.createModal) return;
    if (ImGui::BeginPopupModal("createAsset", &ed.createModal, ImGuiWindowFlags_AlwaysAutoResize)) { const char* kinds[] = {"Folder", "Lua Script", "Level", "JSON", "Text"};
        ImGui::Text("New %s in %s/", kinds[ed.createKind], ed.dir.empty() ? "content" : ed.dir.c_str()); ImGui::SetNextItemWidth(320); ImGui::InputText("##cn", ed.createName, sizeof ed.createName);
        ImGui::SameLine(); if (ImGui::Button("Create")) { createAssetFile(ed.createKind, ed.createName); ed.createModal = false; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine(); if (ImGui::Button("Cancel")) { ed.createModal = false; ImGui::CloseCurrentPopup(); } ImGui::EndPopup(); } }


static void shaderWin() { if (!ed.showShaders) return; ImGui::SetNextWindowSize({540, 580}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_PAINT_BUCKET "  Shader Library###shaders", &ed.showShaders)) {
    Entity* e = cur(); CMesh* mm = e ? e->get<CMesh>() : nullptr;
    if (!e) textC(DIM, "Select an entity with a Mesh component to apply shaders and presets.");
    else { std::string b = "Target: " + e->name + (mm ? "" : " (no Mesh component)"); textC(TXT, b.c_str()); }
    ImGui::Separator(); textC(TXT, "Global Values  (F.globals[slot] in GLSL; Lua globals.set(name, r, g, b, a))");
    static char gname[64] = "";
    ImGui::SetNextItemWidth(170); ImGui::InputText("##gname", gname, sizeof gname); ImGui::SameLine();
    if (ImGui::Button("Add global") && gname[0]) { renderer.setGlobal(gname, {0, 0, 0, 0}); gname[0] = 0; }
    for (int gi = 0; gi < (int)renderer.globalList.size(); gi++) { auto& g = renderer.globalList[gi]; ImGui::PushID(9100 + gi); char gl[96]; snprintf(gl, sizeof gl, "%s  [slot %d]", g.name.c_str(), g.slot); ImGui::Text("%s", gl); ImGui::SameLine(190); float fv[4] = {g.v.x, g.v.y, g.v.z, g.v.w}; ImGui::SetNextItemWidth(200); if (ImGui::DragFloat4("##gv", fv, .01f)) renderer.setGlobal(g.name, {fv[0], fv[1], fv[2], fv[3]}); ImGui::SameLine(); if (ImGui::SmallButton("X")) { renderer.removeGlobal(g.name); ImGui::PopID(); break; } ImGui::PopID(); }
    if (renderer.globalList.empty()) textC(DIM, "No globals yet. Name them here or from Lua, then reference by slot in Mesh > Global slot.");
    ImGui::Separator(); textC(TXT, "Shading models");
    static const char* shd[8] = {"Physically based metal/rough workflow (GGX).", "Wrapped diffuse + red terminator bleed + thin-feature transmission.", "Sheen response for hair cards and fur.", "Glossy cornea: tight specular, dark falloff.", "Transparent tinted glass (blend pass).", "Unlit/emissive only: signs, holograms, debug views.", "Sheen fabric for cloth and garments.", "Planar reflection pass."};
    for (int i = 0; i < 8; i++) { ImGui::PushID(i); char b[64]; snprintf(b, 64, "%s%s", SHADINGS[i], mm && mm->shading == i ? "  (current)" : ""); if (ImGui::Button(b, {170, 0}) && mm) { mm->shading = i; commit(); LOGI("shader library: %s shading -> %s", e->name.c_str(), SHADINGS[i]); } ImGui::SameLine(); textC(DIM, shd[i]); ImGui::PopID(); }
    ImGui::Separator(); textC(TXT, "Material presets");
    struct MP { const char* n; const char* d; int sh; vec3 col; vec3 emi; float rgh, met, glow, opa, til, nrm, dis; };
    static const MP mps[] = {
        {"Human Skin", "soft subsurface-look skin", 1, {1.f, .72f, .60f}, {0, 0, 0}, .55f, 0, 0, 1, 2, 1, 0},
        {"Glossy Eye", "wet cornea highlight", 3, {1, 1, 1}, {0, 0, 0}, .08f, 0, 0, 1, 1, .3f, 0},
        {"Hair Sheen", "dark brown hair cards", 2, {.35f, .22f, .12f}, {0, 0, 0}, .35f, 0, 0, 1, 2, .7f, 0},
        {"Clear Glass", "thin transparent pane", 4, {.9f, .97f, 1.f}, {0, 0, 0}, .05f, 0, 0, .3f, 1, .2f, 0},
        {"Ice", "blue translucent ice", 4, {.65f, .85f, 1.f}, {0, 0, 0}, .15f, 0, 0, .6f, 2, .4f, 0},
        {"Polished Mirror", "first-surface planar mirror", 7, {1, 1, 1}, {0, 0, 0}, .05f, 1, 0, 1, 1, 0, 0},
        {"Brushed Steel", "mid-grey metal, fine grain", 0, {.75f, .77f, .80f}, {0, 0, 0}, .38f, 1, 0, 1, 4, .6f, 0},
        {"Painted Metal", "glossy red paint coat", 0, {.65f, .15f, .10f}, {0, 0, 0}, .45f, .2f, 0, 1, 3, .5f, 0},
        {"Wet Stone", "dark slick rock", 0, {.32f, .33f, .35f}, {0, 0, 0}, .3f, 0, 0, 1, 3, 1.6f, 0},
        {"Matte Clay", "dry terracotta", 0, {.72f, .55f, .40f}, {0, 0, 0}, .95f, 0, 0, 1, 3, .8f, 0},
        {"Leather", "worn brown hide", 0, {.38f, .22f, .13f}, {0, 0, 0}, .6f, 0, 0, 1, 5, .9f, 0},
        {"Velvet Fabric", "deep red drape sheen", 6, {.45f, .10f, .16f}, {0, 0, 0}, .9f, 0, 0, 1, 6, .5f, 0},
        {"Neon Sign", "bright cyan emission", 5, {.1f, .9f, 1.f}, {.1f, .85f, 1.f}, .5f, 0, 6, 1, 1, 0, 0},
        {"Hologram", "translucent cyan projection", 5, {.3f, .9f, 1.f}, {.2f, .8f, 1.f}, .5f, 0, 2.5f, .55f, 1, 0, 0},
        {"Lava Rock", "glowing cracks in dark basalt", 0, {.12f, .08f, .07f}, {1.f, .32f, .05f}, .8f, 0, 3.5f, 1, 3, 1.4f, 0},
        {"Ghost", "pale translucent figure", 0, {.75f, .85f, .95f}, {0, 0, 0}, .2f, 0, .4f, .35f, 1, .3f, 0},
    };
    for (auto& p : mps) { ImGui::PushID(p.n); if (ImGui::Button(p.n, {170, 0}) && mm) { mm->shading = p.sh; mm->color = p.col; mm->emissive = p.emi; mm->roughness = p.rgh; mm->metallic = p.met; mm->glow = p.glow; mm->opacity = p.opa; mm->tiling = p.til; mm->normalStrength = p.nrm; mm->dissolve = p.dis; commit(); LOGI("shader library: preset '%s' -> %s", p.n, e->name.c_str()); } ImGui::SameLine(); textC(DIM, p.d); ImGui::PopID(); }
    ImGui::Separator(); textC(TXT, "Compiled shader modules (engine library)");
    { std::error_code ec; std::vector<std::string> mods; for (auto& de : fs::directory_iterator(engineRoot() + "/content/shaders", ec)) if (de.path().extension() == ".spv") mods.push_back(de.path().filename().string()); std::sort(mods.begin(), mods.end());
        char b[128]; snprintf(b, sizeof b, "%zu modules in content/shaders/", mods.size()); textC(DIM, b);
        ImGui::BeginChild("shadmods", {0, 130}); for (auto& mname : mods) { ImGui::TextUnformatted(mname.c_str()); ImGui::SameLine(220); textC(DIM, mname.find("mesh") != std::string::npos ? "lit surface + skin/hair/glass/mirror" : mname.find("ocean") != std::string::npos ? "water surface" : mname.find("graph") != std::string::npos ? "procedural material graph" : mname.find("cloth") != std::string::npos ? "cloth simulation compute" : mname.find("fsr") != std::string::npos ? "FSR upscaling" : mname.find("taa") != std::string::npos ? "temporal AA resolve" : mname.find("bloom") != std::string::npos ? "HDR bloom" : ""); } ImGui::EndChild(); }
    ImGui::Separator(); textC(TXT, "User presets (content/shaders/presets.json)");
    static std::vector<json> userPresets; static bool upLoaded = false;
    if (!upLoaded) { upLoaded = true; std::string t = readText("shaders/presets.json"); if (!t.empty()) { json j = json::parse(t, nullptr, false); if (j.is_array()) for (auto& p : j) if (p.is_object()) userPresets.push_back(p); } }
    auto upSave = [&]() { json arr = json::array(); for (auto& p : userPresets) arr.push_back(p); writeText(vfs().projectDir + "/shaders/presets.json", arr.dump(2)); };
    auto jv3 = [&](const json& p, const char* k, vec3& out) { auto it = p.find(k); if (it != p.end() && it->is_array() && it->size() >= 3) out = {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()}; };
    for (int pi = 0; pi < (int)userPresets.size(); pi++) { auto& p = userPresets[pi]; ImGui::PushID(9500 + pi); std::string nm = p.value("name", std::string("preset")); if (ImGui::Button(nm.c_str(), {170, 0}) && mm) { mm->shading = p.value("shading", 0); jv3(p, "color", mm->color); jv3(p, "emissive", mm->emissive); mm->roughness = p.value("roughness", 1.f); mm->metallic = p.value("metallic", 0.f); mm->glow = p.value("glow", 0.f); mm->opacity = p.value("opacity", 1.f); mm->tiling = p.value("tiling", 2.f); mm->normalStrength = p.value("normalStrength", 1.f); mm->dissolve = p.value("dissolve", 0.f); commit(); LOGI("shader library: user preset '%s' applied", nm.c_str()); } ImGui::SameLine(); if (ImGui::SmallButton("x")) { userPresets.erase(userPresets.begin() + pi); upSave(); ImGui::PopID(); break; } ImGui::PopID(); }
    { static char upName[64] = ""; ImGui::SetNextItemWidth(170); ImGui::InputTextWithHint("##upname", "Preset name", upName, sizeof upName); ImGui::SameLine(); if (ImGui::Button("Save current as preset") && mm && upName[0]) { json p; p["name"] = upName; p["shading"] = mm->shading; p["color"] = {mm->color.x, mm->color.y, mm->color.z}; p["emissive"] = {mm->emissive.x, mm->emissive.y, mm->emissive.z}; p["roughness"] = mm->roughness; p["metallic"] = mm->metallic; p["glow"] = mm->glow; p["opacity"] = mm->opacity; p["tiling"] = mm->tiling; p["normalStrength"] = mm->normalStrength; p["dissolve"] = mm->dissolve; userPresets.push_back(p); upSave(); LOGI("shader library: preset '%s' saved", upName); upName[0] = 0; } ImGui::SameLine(); if (ImGui::SmallButton("Reload")) upLoaded = false; }
    ImGui::Separator(); textC(DIM, "Presets tune the Mesh component; texture and shader graph are kept. Applied via the normal Inspector undo stack.");
} ImGui::End(); }
static void lightingWin() { if (!ed.showLighting) return; ImGui::SetNextWindowSize({480, 430}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_LIGHTBULB "  Lighting (Baked Indirect)###lighting", &ed.showLighting)) {
    bool en = giEnabled; if (ImGui::Checkbox("Enable baked indirect lighting", &en)) giEnabled = en;
    bool as = giAutosave; if (ImGui::Checkbox("Autosave probes after each bake (<level>.gi)", &as)) giAutosave = as;
    ImGui::Checkbox("Show probe grid in viewport", &ed.showProbes);
    { float sp = giSpacing(); const char* sps = "Probe spacing (m)"; if (ImGui::SliderFloat(sps, &sp, .4f, 8.f)) { giSetSpacing(sp); LOGI("lighting: probe spacing %.2f m (grid pruned; rebake to refill)", sp); } } // Batch FI: auto-place/prune spacing
    ImGui::Separator();
    textC(TXT, giStats.busy ? "Baking probes..." : giStats.ready ? "Probes ready" : "No baked probes yet");
    char b[320]; snprintf(b, sizeof b, "%d probes · %d tris · %d lights · last bake %.0f ms", giStats.probes, giStats.tris, giStats.lights, giStats.bakeMs); textC(DIM, b);
    { std::vector<vec3> pp, pc; vec3 lo, hi; if (giProbeViz(pp, pc, lo, hi)) { snprintf(b, sizeof b, "Grid %.1f..%.1f x %.1f..%.1f x %.1f..%.1f (48x15x48 m, %.2f m spacing; follows camera)", lo.x, hi.x, lo.y, hi.y, lo.z, hi.z, giSpacing()); textC(DIM, b); } }
    std::string path = world.levelPath + ".gi";
    if (ImGui::Button("Bake now", {-1, 34})) { giBakeNow(); LOGI("lighting: rebake requested"); }
    if (ImGui::Button("Save probes", {-1, 30})) LOGI(giSave(path) ? "lighting: saved %s" : "lighting: nothing baked to save yet", path.c_str());
    bool has = giHasBakedFile(path);
    textC(DIM, has ? "Saved probe file present: auto-loaded on level open, discarded if the scene changed." : "No saved probe file for this level yet.");
    if (ImGui::Button("Load saved probes", {-1, 30})) LOGI(giLoad(path) ? "lighting: loaded %s" : "lighting: load failed", path.c_str());
    if (ImGui::Button("Delete saved probes", {-1, 30})) { std::error_code ec; fs::remove(path, ec); LOGI("lighting: deleted %s", path.c_str()); }
    ImGui::Separator(); textC(DIM, "Probes auto-place around the camera and rebake when the static scene, sun or sky changes. Orange = brighter bounce.");
} ImGui::End(); }

// Batch ES: Avatar / Humanoid-convert dialog. Validates a humanoid bone set
// on the target skeleton, lets the user map source->target bones (auto by
// normalized name, per-bone override), save/load bone-map JSON files
// ({"SrcBone": "DstBone"} under content/retarget/), and applies the result
// to the entity's Animator (Retarget clips from / Retarget bone map), which
// the runtime retargeter consumes. No .bmdl baking: retarget is runtime.
static std::string avatarNorm(const std::string& s) { std::string r; size_t p = s.rfind(':'); std::string b = p == std::string::npos ? s : s.substr(p + 1); for (char c : b) { if (c == '_' || c == '-' || c == ' ') continue; r.push_back((char)std::tolower((unsigned char)c)); } return r; }
struct AvatarSess {
    std::string srcPath, mapName = "humanoid", loadPath = "retarget/humanoid.bonemap.json", status, dstKey, srcKey;
    std::vector<int> mapv; // per dst joint: src joint index or -1
    std::vector<std::string> bmdls; bool scanned = false, unmappedOnly = false, statusErr = false;
    char filter[64] = "";
};
static AvatarSess avS;
static Entity* avatarTarget() {
    if (world.playing) return nullptr;
    Entity* e = cur();
    if (!e || !e->get<CModel>()) e = nullptr;
    if (!e) for (auto& x : world.ents) if (auto cm = x->get<CModel>()) { auto* g = renderer.model(cm->path); if (g && !g->joints.empty()) { e = x.get(); break; } }
    if (!e) return nullptr;
    auto* g = renderer.model(e->get<CModel>()->path);
    return (g && !g->joints.empty()) ? e : nullptr;
}
static void avatarAutoMap(const Model* dst, const Model* src) {
    avS.mapv.assign(dst->joints.size(), -1);
    if (!src) return;
    std::map<std::string, int> byNorm;
    for (int j = 0; j < (int)src->joints.size(); j++) byNorm.emplace(avatarNorm(src->joints[j].name), j);
    for (int d = 0; d < (int)dst->joints.size(); d++) { auto it = byNorm.find(avatarNorm(dst->joints[d].name)); if (it != byNorm.end()) avS.mapv[d] = it->second; }
}
static void avatarWin() {
    if (!ed.showAvatar) return;
    ImGui::SetNextWindowSize({580, 740}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_CUBE "  Avatar / Humanoid Convert###avatar", &ed.showAvatar)) {
        Entity* e = avatarTarget();
        if (!e) { textC(DIM, "Select an entity with a skeletal model (Model Instance with joints)\nto configure its Avatar and bone mapping."); ImGui::End(); return; }
        Model* dst = renderer.model(e->get<CModel>()->path);
        if (!avS.scanned) {
            avS.scanned = true; avS.bmdls.clear();
            std::error_code ec; std::string root = projectRoot() + "/content"; int guard = 0;
            for (auto& de : fs::recursive_directory_iterator(root, ec)) { if (++guard > 4000) break; if (!de.is_regular_file(ec)) continue; std::string fp = de.path().generic_string(); if (fp.rfind(root, 0) != 0) continue; std::string rel = fp.substr(root.size() + 1); if (ends(rel, ".bmdl")) avS.bmdls.push_back(rel); }
            std::sort(avS.bmdls.begin(), avS.bmdls.end());
        }
        Model* src = (ends(avS.srcPath, ".bmdl") && !avS.srcPath.empty() && avS.srcPath[0] != '/' ? renderer.model(avS.srcPath) : nullptr);
        if (src && src->joints.empty()) src = nullptr;
        if (avS.dstKey != dst->path || avS.srcKey != avS.srcPath) { avS.dstKey = dst->path; avS.srcKey = avS.srcPath; avS.status.clear(); avatarAutoMap(dst, src); }
        textC(TXT, (e->name + "  ·  " + dst->path).c_str());
        textC(DIM, (std::to_string(dst->joints.size()) + " joints · " + std::to_string(dst->clips.size()) + " clips").c_str());
        ImGui::Separator();
        // ---- humanoid rig check ----
        static const char* HUM[] = {"Hips", "Spine", "Spine1", "Spine2", "Neck", "Head", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "RightShoulder", "RightArm", "RightForeArm", "RightHand", "LeftUpLeg", "LeftLeg", "LeftFoot", "RightUpLeg", "RightLeg", "RightFoot"};
        static const char* HUMOPT[] = {"LeftToeBase", "RightToeBase"};
        std::set<std::string> have; for (auto& j : dst->joints) have.insert(avatarNorm(j.name));
        int miss = 0; for (auto* b : HUM) if (!have.count(avatarNorm(b))) miss++;
        if (ImGui::CollapsingHeader("Humanoid rig check", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::Columns(2);
            for (int i = 0; i < 20; i++) { bool ok = have.count(avatarNorm(HUM[i])) > 0; textC(ok ? GREEN : YELLOW, (std::string(ok ? "✓ " : "✗ ") + HUM[i]).c_str()); if (i == 9) ImGui::NextColumn(); }
            ImGui::Columns(1);
            std::string opt; for (auto* b : HUMOPT) { if (!opt.empty()) opt += "   ·   "; opt += std::string(b) + (have.count(avatarNorm(b)) ? " ✓" : " ✗"); }
            textC(DIM, ("Optional toes: " + opt).c_str());
            if (miss == 0) textC(GREEN, "Humanoid rig complete (20/20) — ready for retarget.");
            else textC(YELLOW, ("Missing " + std::to_string(miss) + " required bone(s) — unmapped bones inherit parent motion.").c_str());
        }
        // ---- source skeleton ----
        if (ImGui::CollapsingHeader("Source skeleton (clips donor)", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::SetNextItemWidth(300); ImGui::InputTextWithHint("##srcpath", "models/... .bmdl (content-relative)", &avS.srcPath);
            ImGui::SameLine();
            if (ImGui::BeginCombo("##srcpick", avS.srcPath.empty() ? "pick .bmdl…" : avS.srcPath.c_str())) {
                if (ImGui::Selectable("<none>", avS.srcPath.empty())) avS.srcPath.clear();
                for (auto& b : avS.bmdls) if (ImGui::Selectable(b.c_str(), b == avS.srcPath)) avS.srcPath = b;
                ImGui::EndCombo();
            }
            if (src) {
                std::string cl; for (size_t i = 0; i < src->clips.size() && i < 10; i++) { if (i) cl += ", "; cl += src->clips[i].name; }
                if (src->clips.size() > 10) cl += ", …";
                textC(DIM, (std::to_string(src->joints.size()) + " joints · " + std::to_string(src->clips.size()) + " clips: " + cl).c_str());
                if (avS.srcPath == dst->path) textC(YELLOW, "Source == target model — runtime ignores retargeting from the same skeleton.");
            } else if (!avS.srcPath.empty()) textC(YELLOW, "Could not load source model (check the content-relative path).");
            else textC(DIM, "No source set — target clips play as-is.");
        }
        // ---- bone mapping ----
        if (ImGui::CollapsingHeader("Bone mapping (target  ←  source)", ImGuiTreeNodeFlags_DefaultOpen)) {
            int mapped = 0; for (int v : avS.mapv) if (v >= 0) mapped++;
            textC(TXT, (std::to_string(mapped) + "/" + std::to_string(avS.mapv.size()) + " bones mapped").c_str()); ImGui::SameLine(230);
            if (ImGui::Button("Auto-map by name")) { avatarAutoMap(dst, src); avS.status = "Auto-mapped by normalized bone name."; avS.statusErr = false; }
            ImGui::SetNextItemWidth(180); ImGui::InputTextWithHint("##avfilter", "Filter bones...", avS.filter, sizeof(avS.filter)); ImGui::SameLine(); ImGui::Checkbox("Unmapped only", &avS.unmappedOnly);
            if (src) {
                std::vector<const char*> items; items.push_back("<none>");
                for (auto& j : src->joints) items.push_back(j.name);
                std::string fl = avS.filter; for (auto& c : fl) c = (char)std::tolower((unsigned char)c);
                ImGui::BeginChild("avmap", {0, 270}, true);
                for (int d = 0; d < (int)dst->joints.size(); d++) {
                    std::string dn = dst->joints[d].name, dl = dn; for (auto& c : dl) c = (char)std::tolower((unsigned char)c);
                    if (!fl.empty() && dl.find(fl) == std::string::npos) continue;
                    if (avS.unmappedOnly && avS.mapv[d] >= 0) continue;
                    ImGui::PushID(d); ImGui::TextUnformatted(dn.c_str()); ImGui::SameLine(190);
                    ImGui::SetNextItemWidth(240); int sel = avS.mapv[d] + 1;
                    if (ImGui::Combo("##m", &sel, items.data(), (int)items.size())) avS.mapv[d] = sel - 1;
                    ImGui::PopID();
                }
                ImGui::EndChild();
            } else textC(DIM, "Load a source skeleton to map bones.");
        }
        // ---- bone map files ----
        if (ImGui::CollapsingHeader("Bone map files (content/retarget/)")) {
            ImGui::SetNextItemWidth(200); ImGui::InputTextWithHint("##mapname", "map name", &avS.mapName); ImGui::SameLine();
            if (ImGui::Button("Save bone map")) {
                if (!src) { avS.status = "Load a source skeleton before saving a bone map."; avS.statusErr = true; }
                else {
                    std::string nm = avS.mapName.empty() ? "humanoid" : avS.mapName; if (!ends(nm, ".bonemap.json")) nm += ".bonemap.json";
                    std::error_code ec; fs::create_directories(vfs().projectDir + "/retarget", ec);
                    json o = json::object(); for (int d = 0; d < (int)avS.mapv.size(); d++) if (avS.mapv[d] >= 0) o[src->joints[avS.mapv[d]].name] = dst->joints[d].name;
                    if (writeText("retarget/" + nm, o.dump(2))) { avS.status = "Saved retarget/" + nm + " (" + std::to_string(o.size()) + " bones)."; avS.statusErr = false; }
                    else { avS.status = "Could not write retarget/" + nm; avS.statusErr = true; }
                }
            }
            ImGui::SetNextItemWidth(320); ImGui::InputText("##loadpath", &avS.loadPath); ImGui::SameLine();
            if (ImGui::Button("Load bone map")) {
                json j = json::parse(readText(avS.loadPath), nullptr, false);
                if (!j.is_object() || !src) { avS.status = "Could not load bone map (need valid JSON + loaded source)."; avS.statusErr = true; }
                else { int n = 0; for (auto& [sn, dv] : j.items()) { if (!dv.is_string()) continue; int s = src->joint(sn), d = dst->joint(dv.get<std::string>()); if (s >= 0 && d >= 0) { avS.mapv[d] = s; n++; } } avS.status = "Loaded " + std::to_string(n) + " bone mappings."; avS.statusErr = false; }
            }
        }
        // ---- apply ----
        ImGui::Separator();
        auto* anim = e->get<CAnimator>();
        if (anim && !anim->retargetFrom.empty()) {
            json bm = json::parse(anim->retargetMap, nullptr, false);
            textC(DIM, ("Animator retarget: " + anim->retargetFrom + " · " + std::to_string(bm.is_object() ? bm.size() : 0) + " explicit bone(s)").c_str());
        } else textC(DIM, "Animator retarget: <none>");
        if (ImGui::Button("Apply retarget to Animator", {230, 0})) {
            if (!src) { avS.status = "Load a source skeleton first."; avS.statusErr = true; }
            else if (avS.srcPath == dst->path) { avS.status = "Source == target: retarget would be ignored. Pick a different skeleton."; avS.statusErr = true; }
            else {
                if (!anim) { e->c[C_ANIMATOR] = makeComponent(C_ANIMATOR); anim = e->get<CAnimator>(); }
                json o = json::object(); for (int d = 0; d < (int)avS.mapv.size(); d++) if (avS.mapv[d] >= 0) o[src->joints[avS.mapv[d]].name] = dst->joints[d].name;
                anim->retargetFrom = avS.srcPath; anim->retargetMap = o.dump(); commit();
                avS.status = "Applied: clips from " + avS.srcPath + " retargeted (" + std::to_string(o.size()) + " explicit bones). Save the level to persist.";
                avS.statusErr = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear retarget")) {
            if (anim && (!anim->retargetFrom.empty() || !anim->retargetMap.empty())) { anim->retargetFrom.clear(); anim->retargetMap.clear(); commit(); avS.status = "Animator retarget cleared."; avS.statusErr = false; }
        }
        if (!avS.status.empty()) textC(avS.statusErr ? YELLOW : GREEN, avS.status.c_str());
    }
    ImGui::End();
}

// Batch ET: Terrain tools window — sculpt brushes (shared ed.* state with
// the view popup) + foliage painter (see viewport.inl FolSess).
static void terrainWin() {
    if (!ed.showTerrain) return;
    ImGui::SetNextWindowSize({540, 660}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_MOUNTAINS "  Terrain Tools###terrain", &ed.showTerrain)) {
        Entity* te = selTerrainEnt();
        if (!te) { textC(DIM, "No terrain in this level. Add a Terrain component to an entity\n(the mesh is generated from seed/heights at edit time)."); ImGui::End(); return; }
        auto* tc = te->get<CTerrain>();
        if (!folS.scanned) {
            folS.scanned = true; folS.bmdls.clear();
            std::error_code ec; std::string root = projectRoot() + "/content"; int guard = 0;
            for (auto& de : fs::recursive_directory_iterator(root, ec)) { if (++guard > 4000) break; if (!de.is_regular_file(ec)) continue; std::string fp = de.path().generic_string(); if (fp.rfind(root, 0) != 0) continue; std::string rel = fp.substr(root.size() + 1); if (ends(rel, ".bmdl")) folS.bmdls.push_back(rel); }
            std::sort(folS.bmdls.begin(), folS.bmdls.end());
        }
        textC(TXT, (te->name + "  ·  size " + std::to_string((int)tc->size) + " m").c_str());
        Entity* fold = foliageFolder(te, false);
        textC(DIM, (std::to_string(tc->tris) + " triangles · " + std::to_string(fold ? fold->kids.size() : 0) + " foliage instances").c_str());
        ImGui::Separator();
        if (ImGui::CollapsingHeader("Sculpt brushes", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Checkbox("Sculpt mode (drag on terrain)", &ed.sculpt)) if (ed.sculpt) { folS.active = false; ed.grassPaint = false; }
            const char* sm[] = {"Raise", "Lower", "Smooth", "Flatten"};
            ImGui::SetNextItemWidth(170); ImGui::Combo("Brush mode", &ed.sculptMode, sm, 4);
            ImGui::SetNextItemWidth(170); ImGui::SliderFloat("Brush size", &ed.brushSize, 1, 60, "%.1f m");
            ImGui::SetNextItemWidth(170); ImGui::SliderFloat("Brush strength", &ed.brushStrength, .1f, 30, "%.1f");
            textC(DIM, "Drag on the terrain in the Scene view (Shift = invert).\nSeed / Regenerate / Flatten-all: Terrain component in the Inspector.");
        }
        if (ImGui::CollapsingHeader("Foliage painter", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::Checkbox("Paint foliage (drag on terrain)", &folS.active)) if (folS.active) ed.sculpt = false;
            ImGui::RadioButton("Paint", &folS.mode, 0); ImGui::SameLine(); ImGui::RadioButton("Erase", &folS.mode, 1);
            ImGui::SetNextItemWidth(280); ImGui::InputTextWithHint("##folmodel", "models/... .bmdl", &folS.model); ImGui::SameLine();
            if (ImGui::BeginCombo("##folpick", "pick")) { for (auto& b : folS.bmdls) if (ImGui::Selectable(b.c_str(), b == folS.model)) folS.model = b; ImGui::EndCombo(); }
            ImGui::SetNextItemWidth(170); ImGui::SliderFloat("Brush radius", &folS.radius, 1, 40, "%.1f m");
            ImGui::SetNextItemWidth(170); ImGui::DragInt("Density per stamp", &folS.density, 1, 1, 20);
            ImGui::SetNextItemWidth(170); ImGui::SliderFloat("Scale min", &folS.scaleMin, .05f, 3, "%.2f");
            ImGui::SetNextItemWidth(170); ImGui::SliderFloat("Scale max", &folS.scaleMax, .05f, 5, "%.2f");
            if (folS.scaleMax < folS.scaleMin) folS.scaleMax = folS.scaleMin;
            ImGui::Checkbox("Align to slope", &folS.alignSlope);
            if (ImGui::Checkbox("Paint grass density (drag on terrain)", &ed.grassPaint)) if (ed.grassPaint) { ed.sculpt = false; folS.active = false; }
            textC(DIM, "Grass paint writes the terrain density mask (Shift erases). Needs Grass density > 0 on the Terrain component.");
            ImGui::SetNextItemWidth(170); if (ImGui::SliderFloat("Baked AO", &tc->ao, 0, 2, "%.2f")) commit();
            textC(DIM, "Baked AO darkens crevices by horizon occlusion (rebuilds the terrain mesh).");
            if (folS.stroking) textC(TXT, (folS.mode == 0 ? ("Painting... +" + std::to_string(folS.painted) + " this stroke") : ("Erasing... -" + std::to_string(folS.erased) + " this stroke")).c_str());
            textC(DIM, "Painted instances are entities under a \"Foliage\" folder on the terrain entity.");
            if (!folS.status.empty()) textC(folS.statusErr ? YELLOW : GREEN, folS.status.c_str());
            if (fold && !fold->kids.empty() && ImGui::Button("Clear all foliage on this terrain")) { auto kids = fold->kids; for (int id : kids) world.destroy(id); commit(); folS.status = "Cleared " + std::to_string(kids.size()) + " foliage instances."; folS.statusErr = false; }
        }
    }
    ImGui::End();
}

// Batch EU: voxel editor — slice-view grid painting + 3D surface painting
// (viewport drag, see viewport.inl VoxSess). Materials: 1 dirt 2 rock
// 3 grass 4 sand 5 wood, 0 = erase (air).
static ImU32 voxSwatch(int m) {
    switch (m) {
        case 1: return rgba(.55f, .42f, .30f);
        case 2: return rgba(.56f, .56f, .60f);
        case 3: return rgba(.38f, .68f, .32f);
        case 4: return rgba(.86f, .79f, .56f);
        case 5: return rgba(.64f, .47f, .29f);
        default: return C(0x2a2a2e);
    }
}
static void voxelWin() {
    if (!ed.showVoxel) return;
    ImGui::SetNextWindowSize({580, 760}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_CUBE "  Voxel Editor###voxel", &ed.showVoxel)) {
        Entity* ve = selVoxelEnt();
        if (!ve) { textC(DIM, "No voxel volume in this level. Add a Voxel Volume component to an entity\n(with a Mesh component) to sculpt it here."); ImGui::End(); return; }
        auto* v = ve->get<CVoxel>(); voxelData(*v);
        textC(TXT, (ve->name + "  ·  " + std::to_string(v->gx) + "x" + std::to_string(v->gy) + "x" + std::to_string(v->gz) + " cells").c_str());
        textC(DIM, (std::to_string(voxelSolids(*v)) + " solid · " + std::to_string(v->tris) + " triangles").c_str());
        ImGui::Separator();
        if (ImGui::Checkbox("3D paint mode (drag on volume)", &voxS.active)) if (voxS.active) { ed.sculpt = false; folS.active = false; }
        textC(DIM, "Paint places a block on the clicked face; Erase removes the clicked block.");
        static const char* MN[] = {"Erase", "Dirt", "Rock", "Grass", "Sand", "Wood"};
        for (int m = 0; m <= 5; m++) {
            ImGui::PushID(100 + m);
            ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##sw", {56, 22})) voxS.mat = m;
            auto* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p, {p.x + 56, p.y + 22}, voxSwatch(m));
            dl->AddRect(p, {p.x + 56, p.y + 22}, voxS.mat == m ? C(0xffffff) : C(0x55555c), 2.f);
            dl->AddText({p.x + 6, p.y + 5}, voxS.mat == m ? C(0xffffff) : C(0xcccccc), MN[m]);
            ImGui::PopID();
            if (m < 5) ImGui::SameLine();
        }
        ImGui::Separator();
        textC(TXT, "Slice view");
        ImGui::RadioButton("X", &voxS.axis, 0); ImGui::SameLine();
        ImGui::RadioButton("Y (plan)", &voxS.axis, 1); ImGui::SameLine();
        ImGui::RadioButton("Z", &voxS.axis, 2);
        int dim = voxS.axis == 0 ? v->gx : voxS.axis == 1 ? v->gy : v->gz;
        voxS.slice = std::clamp(voxS.slice, 0, std::max(dim - 1, 0));
        ImGui::SetNextItemWidth(300); ImGui::SliderInt("Slice", &voxS.slice, 0, std::max(dim - 1, 0));
        int dc = voxS.axis == 1 ? v->gx : voxS.axis == 0 ? v->gz : v->gx;
        int dr = voxS.axis == 1 ? v->gz : v->gy;
        float px = std::min(500.f / std::max(dc, 1), 380.f / std::max(dr, 1));
        px = std::max(px, 2.f);
        V2 org = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("voxslice", {px * dc, px * dr});
        bool hovS = ImGui::IsItemHovered(), actS = ImGui::IsItemActive();
        auto* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(org, {org.x + px * dc, org.y + px * dr}, C(0x222226));
        auto cellMat = [&](int col, int row) {
            if (voxS.axis == 0) return voxelAt(*v, voxS.slice, row, col);
            if (voxS.axis == 1) return voxelAt(*v, col, voxS.slice, row);
            return voxelAt(*v, col, row, voxS.slice);
        };
        for (int row = 0; row < dr; row++) for (int col = 0; col < dc; col++) {
            int m = cellMat(col, row); if (m <= 0) continue;
            float yy = voxS.axis == 1 ? row * px : (dr - 1 - row) * px;
            dl->AddRectFilled({org.x + col * px, org.y + yy}, {org.x + (col + 1) * px, org.y + yy + px}, voxSwatch(m));
        }
        if (hovS || actS) {
            V2 mp = ImGui::GetIO().MousePos;
            int col = int((mp.x - org.x) / px), rowm = int((mp.y - org.y) / px);
            int row = voxS.axis == 1 ? rowm : dr - 1 - rowm;
            if (col >= 0 && row >= 0 && col < dc && row < dr) {
                dl->AddRect({org.x + col * px, org.y + rowm * px}, {org.x + (col + 1) * px, org.y + (rowm + 1) * px}, C(0xffffff));
                if (actS && ImGui::IsMouseDown(0)) {
                    int cx = col, cy = row, cz = voxS.axis == 1 ? row : col;
                    if (voxS.axis == 0) cx = voxS.slice;
                    if (voxS.axis == 1) cy = voxS.slice;
                    if (voxS.axis == 2) cz = voxS.slice;
                    if (voxelAt(*v, cx, cy, cz) != voxS.mat && voxelSet(*v, cx, cy, cz, voxS.mat)) { voxelEnsure(*ve, true); voxS.sliceDirty = true; }
                }
            }
        }
        if (voxS.sliceDirty && ImGui::IsMouseReleased(0)) { voxS.sliceDirty = false; voxelEncode(*v); voxelEnsure(*ve, true); commit(); }
        textC(DIM, "Click/drag cells to paint with the selected material (Erase = air).");
        if (ImGui::Button(PH_DICE_SIX "  Regenerate from seed")) { voxelRegen(*v); voxelEnsure(*ve, true); commit(); }
    }
    ImGui::End();
}

// Batch EV: Particle / VFX designer. Edits the fx graph JSON module stack
// (emitter/velocity/lifetime/size/gravity/color/burst); fxResolve applies
// enabled modules over component fields at runtime. Save writes the graph;
// Apply copies resolved values into the CVfx component.
static FxParams fxDesignerParams(const CVfx& fx) {
    FxParams P{fx.rate, fx.speed, fx.life, fx.size, fx.spread, fx.gravity, fx.burstEvery, fx.color, 40};
    if (fxS.emitter.on) P.rate = fxS.emitter.a;
    if (fxS.velocity.on) { P.speed = fxS.velocity.a; P.spread = fxS.velocity.b; }
    if (fxS.lifetime.on) P.life = fxS.lifetime.a;
    if (fxS.sizem.on) P.size = fxS.sizem.a;
    if (fxS.gravitym.on) P.gravity = fxS.gravitym.a;
    if (fxS.colorOn) P.color = fxS.color;
    if (fxS.burst.on) { P.burstEvery = fxS.burst.a; P.burstCount = int(fxS.burst.b); }
    return P;
}
static void particleWin() {
    if (!ed.showParticles) return;
    ImGui::SetNextWindowSize({540, 680}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_SPARKLE "  Particle / VFX Designer###particles", &ed.showParticles)) {
        Entity* ve = selVfxEnt();
        if (!ve) { textC(DIM, "No VFX Emitter in this level. Add a VFX Emitter component to an entity,\nthen author its effect graph here."); ImGui::End(); return; }
        auto* fx = ve->get<CVfx>();
        if (fxS.entId != ve->id || fxS.graph != fx->graph) {
            fxS.entId = ve->id; fxS.graph = fx->graph;
            snprintf(fxS.pathBuf, sizeof(fxS.pathBuf), "%s", fx->graph.c_str());
            json fj = json::parse(readText(fx->graph), nullptr, false); if (!fj.is_object()) fj = json::object();
            FxParams P = fxResolve(*fx, fj);
            fxS.emitter = {true, P.rate, 0}; fxS.velocity = {true, P.speed, P.spread}; fxS.lifetime = {true, P.life, 0};
            fxS.sizem = {true, P.size, 0}; fxS.gravitym = {true, P.gravity, 0}; fxS.colorOn = true; fxS.color = P.color;
            fxS.burst = {P.burstEvery > 0, P.burstEvery, float(P.burstCount)};
            if (fj.contains("modules") && fj["modules"].is_array()) for (auto& m : fj["modules"]) {
                if (!m.is_object()) continue; std::string t = m.value("type", ""); bool en = m.value("enabled", true);
                if (t == "emitter") fxS.emitter.on = en; else if (t == "velocity") fxS.velocity.on = en;
                else if (t == "lifetime") fxS.lifetime.on = en; else if (t == "size") fxS.sizem.on = en;
                else if (t == "gravity") fxS.gravitym.on = en; else if (t == "color") fxS.colorOn = en;
                else if (t == "burst") fxS.burst.on = en;
            }
        }
        textC(TXT, (ve->name + "  ·  VFX Emitter").c_str());
        ImGui::SetNextItemWidth(330); ImGui::SameLine(0, 4);
        bool pathEnter = ImGui::InputTextWithHint("##gpath", "fx/graph.json", fxS.pathBuf, sizeof(fxS.pathBuf), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(); textC(DIM, "Graph (content path)");
        if (pathEnter) { fx->graph = fxS.pathBuf; commit(); fxS.entId = -1; }
        ImGui::Separator();
        auto modHead = [](const char* label, bool& on) {
            ImGui::PushID(label); ImGui::Checkbox("##on", &on); ImGui::SameLine(); textC(TXT, label); ImGui::SameLine();
        };
        auto slider = [](const char* label, float& v, float lo, float hi) {
            ImGui::SetNextItemWidth(300); ImGui::SliderFloat(label, &v, lo, hi);
        };
        modHead("Emitter", fxS.emitter.on); ImGui::PopID(); ImGui::BeginDisabled(!fxS.emitter.on); slider("Rate (per s)", fxS.emitter.a, 0, 400); ImGui::EndDisabled();
        modHead("Velocity", fxS.velocity.on); ImGui::PopID(); ImGui::BeginDisabled(!fxS.velocity.on); slider("Speed (m/s)", fxS.velocity.a, 0, 30); slider("Spread", fxS.velocity.b, 0, 2); ImGui::EndDisabled();
        modHead("Lifetime", fxS.lifetime.on); ImGui::PopID(); ImGui::BeginDisabled(!fxS.lifetime.on); slider("Life (s)", fxS.lifetime.a, .05f, 10); ImGui::EndDisabled();
        modHead("Size", fxS.sizem.on); ImGui::PopID(); ImGui::BeginDisabled(!fxS.sizem.on); slider("Size (m)", fxS.sizem.a, .005f, 2); ImGui::EndDisabled();
        modHead("Gravity", fxS.gravitym.on); ImGui::PopID(); ImGui::BeginDisabled(!fxS.gravitym.on); slider("Gravity", fxS.gravitym.a, -20, 20); ImGui::EndDisabled();
        modHead("Color", fxS.colorOn); ImGui::PopID(); ImGui::BeginDisabled(!fxS.colorOn); float cc3[3] = {fxS.color.x, fxS.color.y, fxS.color.z}; if (ImGui::ColorEdit3("Tint", cc3)) fxS.color = {cc3[0], cc3[1], cc3[2]}; ImGui::EndDisabled();
        modHead("Burst", fxS.burst.on); ImGui::PopID(); ImGui::BeginDisabled(!fxS.burst.on); slider("Every (s)", fxS.burst.a, 0, 30); slider("Count", fxS.burst.b, 1, 400); ImGui::EndDisabled();
        ImGui::Separator();
        if (ImGui::Button(PH_FLOPPY_DISK "  Save graph")) {
            if (fx->graph.empty()) { fx->graph = "fx/effect.json"; snprintf(fxS.pathBuf, sizeof(fxS.pathBuf), "%s", fx->graph.c_str()); fxS.graph = fx->graph; }
            FxParams P = fxDesignerParams(*fx);
            json j;
            j["rate"] = P.rate; j["speed"] = P.speed; j["life"] = P.life; j["size"] = P.size;
            j["spread"] = P.spread; j["gravity"] = P.gravity; j["color"] = {P.color.x, P.color.y, P.color.z};
            j["modules"] = json::array({
                {{"type", "emitter"}, {"enabled", fxS.emitter.on}, {"rate", fxS.emitter.a}},
                {{"type", "velocity"}, {"enabled", fxS.velocity.on}, {"speed", fxS.velocity.a}, {"spread", fxS.velocity.b}},
                {{"type", "lifetime"}, {"enabled", fxS.lifetime.on}, {"life", fxS.lifetime.a}},
                {{"type", "size"}, {"enabled", fxS.sizem.on}, {"size", fxS.sizem.a}},
                {{"type", "gravity"}, {"enabled", fxS.gravitym.on}, {"gravity", fxS.gravitym.a}},
                {{"type", "color"}, {"enabled", fxS.colorOn}, {"color", {fxS.color.x, fxS.color.y, fxS.color.z}}},
                {{"type", "burst"}, {"enabled", fxS.burst.on}, {"every", fxS.burst.a}, {"count", int(fxS.burst.b)}},
            });
            writeText(fx->graph, j.dump(2)); LOGI("saved %s", fx->graph.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Apply to emitter")) {
            FxParams P = fxDesignerParams(*fx);
            fx->rate = P.rate; fx->speed = P.speed; fx->life = P.life; fx->size = P.size;
            fx->spread = P.spread; fx->gravity = P.gravity; fx->color = P.color; fx->burstEvery = P.burstEvery;
            commit(); fxS.entId = -1;
        }
        ImGui::Separator();
        ImGui::Checkbox("Live preview in scene view", &fxS.live);
        if (ImGui::Button(PH_SPARKLE "  Preview burst")) { FxParams P = fxDesignerParams(*fx); world.burst(ve->world.pos(), vec3(0, 1, 0), 80, P.color, P.speed, P.life, P.size, P.spread, P.gravity); }
        textC(DIM, "Enabled modules override the component fields at runtime; disabled\nmodules fall back to the component values. Scene-view overlay shows\nthe emitter cone, spread, size ring and gravity direction.");
        ImGui::Separator(); textC(TXT, "Presets (then Save graph)");
        auto preset = [&](const char* n, float rate, float spd, float spr, float lif, float siz, float grv, vec3 col, bool bst, float bevery, float bcount) {
            if (!ImGui::Button(n)) return;
            fxS.emitter = {true, rate, 0}; fxS.velocity = {true, spd, spr}; fxS.lifetime = {true, lif, 0};
            fxS.sizem = {true, siz, 0}; fxS.gravitym = {true, grv, 0}; fxS.colorOn = true; fxS.color = col;
            fxS.burst = {bst, bevery, bcount};
        };
        preset("Sparks", 60, 3.2f, 1.2f, .7f, .05f, 4, {1, .72f, .3f}, false, 0, 40); ImGui::SameLine();
        preset("Ember drift", 14, .9f, .5f, 2.4f, .055f, -.7f, {1, .55f, .2f}, false, 0, 40); ImGui::SameLine();
        preset("Magic burst", 30, 1.4f, .9f, 1.6f, .07f, -.3f, {0.45f, .8f, 1}, true, 2.5f, 60);
        preset("Smoke puff", 10, .6f, .4f, 3, .35f, -.2f, {.55f, .55f, .58f}, true, 4, 25);
    }
    ImGui::End();
}

// Batch EW: skinning weight painter — pick a bone, paint its influence on
// the model in the scene view (bind pose). Strokes persist to
// <model>.weights.json; the runtime applies it at model load.
static void skinWin() {
    if (!ed.showSkinW) return;
    ImGui::SetNextWindowSize({520, 700}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_PERSON "  Skin Weights###skinw", &ed.showSkinW)) {
        Model* md = nullptr; Entity* te = selSkinEnt(&md);
        if (!te || !md) { textC(DIM, "No skinned model in this level. Add a Model Instance (skinned .bmdl)\nto an entity, then paint its bone weights here."); ImGui::End(); return; }
        auto* cm = te->get<CModel>();
        int nWith = 0; for (auto& v : md->mesh.cpuV) if (skinBoneW(v, skinS.bone) > .004f) nWith++;
        textC(TXT, (te->name + "  ·  " + cm->path).c_str());
        textC(DIM, (std::to_string(md->mesh.cpuV.size()) + " verts · " + std::to_string(md->joints.size()) + " joints · bone " + std::to_string(skinS.bone) + " drives " + std::to_string(nWith) + " verts").c_str());
        ImGui::Separator();
        if (ImGui::Checkbox("Paint in scene view (drag on model)", &skinS.active)) if (skinS.active) { ed.sculpt = false; folS.active = false; voxS.active = false; }
        ImGui::Checkbox("Show bone weights (heat: blue=none red=full)", &skinS.showW);
        ImGui::RadioButton("Paint (add)", &skinS.mode, 0); ImGui::SameLine();
        ImGui::RadioButton("Erase", &skinS.mode, 1); ImGui::SameLine();
        ImGui::RadioButton("Set full", &skinS.mode, 2);
        ImGui::SetNextItemWidth(280); ImGui::SliderFloat("Brush radius (m)", &skinS.radius, .02f, .6f);
        ImGui::SetNextItemWidth(280); ImGui::SliderFloat("Strength", &skinS.strength, .05f, 1);
        ImGui::Separator(); textC(TXT, "Bone");
        ImGui::SetNextItemWidth(280); ImGui::InputTextWithHint("##bfilter", "Filter bones...", skinS.boneFilter, sizeof(skinS.boneFilter));
        if (ImGui::BeginChild("bones", {0, 240}, true)) {
            for (size_t j = 0; j < md->joints.size(); j++) {
                const char* nm = md->joints[j].name;
                if (skinS.boneFilter[0] && !std::strstr(nm, skinS.boneFilter)) continue;
                char row[96]; snprintf(row, sizeof(row), "%d  %s", (int)j, nm);
                if (ImGui::Selectable(row, (int)j == skinS.bone)) skinS.bone = (int)j;
            }
            ImGui::EndChild();
        }
        ImGui::Separator();
        if (ImGui::Button(PH_FLOPPY_DISK "  Save weights now")) if (weightsWriteSidecar(cm->path, md->mesh.cpuV)) LOGI("[skinw] saved %s", weightsPathFor(cm->path).c_str());
        ImGui::SameLine();
        if (ImGui::Button(PH_ARROW_COUNTER_CLOCKWISE "  Reset model weights")) {
            std::error_code ec; std::string wp = vfs().projectDir + "/" + weightsPathFor(cm->path);
            if (fs::remove(wp, ec)) LOGI("[skinw] removed %s", weightsPathFor(cm->path).c_str());
            renderer.reloadContent(); LOGI("[skinw] model reloaded from .bmdl");
        }
        ImGui::Separator(); textC(TXT, "Batch ops (all vertices)");
        auto skinNorm = [&](Vertex& v) { int sum = 0; for (int k = 0; k < 4; k++) sum += v.w[k]; if (sum <= 0) { v.j[0] = 0; v.w[0] = 255; for (int k = 1; k < 4; k++) v.w[k] = 0; return; } for (int k = 0; k < 4; k++) v.w[k] = (uint8_t)(v.w[k] * 255 / sum); };
        if (ImGui::Button("Normalize all weights")) { for (auto& v : md->mesh.cpuV) skinNorm(v); if (weightsWriteSidecar(cm->path, md->mesh.cpuV)) LOGI("[skinw] normalized + saved"); }
        ImGui::SameLine();
        if (ImGui::Button("Smooth weights x2")) { auto& V = md->mesh.cpuV; std::vector<std::vector<int>> adj(V.size()); for (size_t t = 0; t + 2 < md->mesh.cpuI.size(); t += 3) { uint32_t a = md->mesh.cpuI[t], b = md->mesh.cpuI[t + 1], c = md->mesh.cpuI[t + 2]; adj[a].push_back(b); adj[a].push_back(c); adj[b].push_back(a); adj[b].push_back(c); adj[c].push_back(a); adj[c].push_back(b); }
            for (int pass = 0; pass < 2; pass++) { std::vector<std::array<float, 4>> nw(V.size()); std::vector<std::array<uint8_t, 4>> nj(V.size()); for (size_t vi = 0; vi < V.size(); vi++) { float acc[256] = {}; for (int nb : adj[vi]) for (int k = 0; k < 4; k++) acc[V[nb].j[k]] += V[nb].w[k]; for (int k = 0; k < 4; k++) acc[V[vi].j[k]] += V[vi].w[k]; int bi[4] = {-1, -1, -1, -1}; float bw[4] = {}; for (int j2 = 0; j2 < 256; j2++) { if (acc[j2] <= 0) continue; int slot = 0; while (slot < 4 && bw[slot] >= acc[j2]) slot++; if (slot >= 4) continue; for (int s2 = 3; s2 > slot; s2--) { bw[s2] = bw[s2 - 1]; bi[s2] = bi[s2 - 1]; } bw[slot] = acc[j2]; bi[slot] = j2; }
                for (int k = 0; k < 4; k++) { nj[vi][k] = (uint8_t)(bi[k] < 0 ? 0 : bi[k]); nw[vi][k] = bw[k]; } }
            for (size_t vi = 0; vi < V.size(); vi++) { float sum = nw[vi][0] + nw[vi][1] + nw[vi][2] + nw[vi][3]; for (int k = 0; k < 4; k++) { V[vi].j[k] = nj[vi][k]; V[vi].w[k] = sum > 0 ? (uint8_t)(nw[vi][k] * 255.f / sum + .5f) : 0; } skinNorm(V[vi]); } }
            if (weightsWriteSidecar(cm->path, V)) LOGI("[skinw] smoothed + saved"); }
        ImGui::SameLine();
        if (ImGui::Button("Zero selected bone")) { for (auto& v : md->mesh.cpuV) { for (int k = 0; k < 4; k++) if (v.j[k] == skinS.bone) v.w[k] = 0; skinNorm(v); } if (weightsWriteSidecar(cm->path, md->mesh.cpuV)) LOGI("[skinw] bone %d zeroed + saved", skinS.bone); }
        textC(DIM, "Painting is in bind pose. Strokes save automatically to\n<model>.weights.json next to the .bmdl and apply at load.");
    }
    ImGui::End();
}

// ---- Batch EX: texture synthesis + noise graph ----
// Pixel ops on RGBA8 images (tileable crossfade, edge-extend upscale,
// diffusion inpaint) + derived height/normal/roughness maps, and a
// stack-based noise graph (value/fbm/ridge/billow nodes with combine
// modes) evaluated to a heightfield. Outputs save as PNGs under textures/.
struct PxImg { int w = 0, h = 0; std::vector<uint8_t> px; };
static PxImg pxLoad(const std::string& rel) {
    PxImg im; std::string bytes = readText(rel); if (bytes.empty()) return im;
    int w = 0, h = 0, c = 0; uint8_t* d = stbi_load_from_memory((const uint8_t*)bytes.data(), (int)bytes.size(), &w, &h, &c, 4);
    if (!d) return im; im.w = w; im.h = h; im.px.assign(d, d + (size_t)w * h * 4); stbi_image_free(d); return im;
}
static bool pxSave(const std::string& rel, const PxImg& im) {
    std::string full = vfs().projectDir + "/" + rel;
    std::error_code ec; fs::create_directories(fs::path(full).parent_path(), ec);
    return stbi_write_png(full.c_str(), im.w, im.h, 4, im.px.data(), im.w * 4) != 0;
}
static PxImg pxTileable(const PxImg& in) {
    PxImg o = in; int w = in.w, h = in.h; if (!w || !h) return o;
    auto at = [&](int x, int y, int ch) { return in.px[((y + h) % h) * w * 4 + ((x + w) % w) * 4 + ch]; };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float ed = std::min(std::min(x, y), std::min(w - 1 - x, h - 1 - y)) / std::max(1.f, .25f * std::min(w, h));
        float t = std::clamp(ed, 0.f, 1.f); t = t * t * (3 - 2 * t);
        for (int ch = 0; ch < 4; ch++) { float a = at(x + w / 2, y + h / 2, ch), b = at(x, y, ch); o.px[(y * w + x) * 4 + ch] = (uint8_t)(a + (b - a) * t + .5f); }
    }
    return o;
}
static PxImg pxExtend(const PxImg& in, int factor) {
    PxImg o; o.w = in.w * factor; o.h = in.h * factor; o.px.resize((size_t)o.w * o.h * 4); if (!in.w) return o;
    auto samp = [&](float fx, float fy, int ch) {
        fx = std::clamp(fx, 0.f, in.w - 1.f); fy = std::clamp(fy, 0.f, in.h - 1.f);
        int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, in.w - 1), y1 = std::min(y0 + 1, in.h - 1);
        float tx = fx - x0, ty = fy - y0;
        auto P = [&](int X, int Y) { return (float)in.px[(Y * in.w + X) * 4 + ch]; };
        return P(x0, y0) + (P(x1, y0) - P(x0, y0)) * tx + (P(x0, y1) - P(x0, y0)) * ty + (P(x0, y0) - P(x1, y0) - P(x0, y1) + P(x1, y1)) * tx * ty;
    };
    for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++) for (int ch = 0; ch < 4; ch++) o.px[(y * o.w + x) * 4 + ch] = (uint8_t)(samp((x + .5f) / factor - .5f, (y + .5f) / factor - .5f, ch) + .5f);
    return o;
}
static PxImg pxInpaint(PxImg in) {
    int w = in.w, h = in.h; if (!w || !h) return in;
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    std::vector<uint8_t> hole((size_t)w * h), filled((size_t)w * h);
    for (size_t i = 0; i < (size_t)w * h; i++) { hole[i] = in.px[i * 4 + 3] < 128 ? 1 : 0; filled[i] = hole[i] ? 0 : 1; }
    // phase A: grow the filled region inward layer by layer (BFS dilation)
    for (int it = 0; it < w + h; it++) {
        bool progress = false;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            size_t i2 = (size_t)y * w + x; if (!hole[i2] || filled[i2]) continue;
            float acc[3] = {0, 0, 0}; int n2 = 0;
            for (int k = 0; k < 4; k++) { int nx = x + dx[k], ny = y + dy[k]; if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue; size_t ni = (size_t)ny * w + nx; if (!filled[ni]) continue; n2++; for (int ch = 0; ch < 3; ch++) acc[ch] += in.px[ni * 4 + ch]; }
            if (n2) { for (int ch = 0; ch < 3; ch++) in.px[i2 * 4 + ch] = (uint8_t)(acc[ch] / n2 + .5f); filled[i2] = 1; progress = true; }
        }
        if (!progress) break;
    }
    // phase B: diffusion smoothing inside the filled hole so seams blend
    for (int it = 0; it < 160; it++) for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t i2 = (size_t)y * w + x; if (!hole[i2]) continue;
        float acc[3] = {0, 0, 0}; int n2 = 0;
        for (int k = 0; k < 4; k++) { int nx = x + dx[k], ny = y + dy[k]; if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue; size_t ni = (size_t)ny * w + nx; n2++; for (int ch = 0; ch < 3; ch++) acc[ch] += in.px[ni * 4 + ch]; }
        if (n2) for (int ch = 0; ch < 3; ch++) in.px[i2 * 4 + ch] = (uint8_t)(acc[ch] / n2 + .5f);
    }
    for (size_t i = 0; i < (size_t)w * h; i++) in.px[i * 4 + 3] = 255;
    return in;
}
static PxImg pxHeight(const PxImg& in) {
    PxImg o; o.w = in.w; o.h = in.h; o.px.resize(in.px.size());
    for (size_t i = 0; i + 3 < in.px.size(); i += 4) { float l = .2126f * in.px[i] + .7152f * in.px[i + 1] + .0722f * in.px[i + 2]; o.px[i] = o.px[i + 1] = o.px[i + 2] = (uint8_t)(l + .5f); o.px[i + 3] = 255; }
    return o;
}
static PxImg pxNormal(const PxImg& hgt, float strength) {
    PxImg o; o.w = hgt.w; o.h = hgt.h; o.px.resize(hgt.px.size()); int w = hgt.w, h = hgt.h; if (!w || !h) return o;
    auto H = [&](int x, int y) { return hgt.px[(((y + h) % h) * w + ((x + w) % w)) * 4] / 255.f; };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        vec3 n = normalize(vec3(-(H(x + 1, y) - H(x - 1, y)) * strength, -(H(x, y + 1) - H(x, y - 1)) * strength, 1));
        size_t i2 = ((size_t)y * w + x) * 4;
        o.px[i2] = (uint8_t)((n.x * .5f + .5f) * 255); o.px[i2 + 1] = (uint8_t)((n.y * .5f + .5f) * 255); o.px[i2 + 2] = (uint8_t)((n.z * .5f + .5f) * 255); o.px[i2 + 3] = 255;
    }
    return o;
}
static PxImg pxRough(const PxImg& hgt) {
    PxImg o; o.w = hgt.w; o.h = hgt.h; o.px.resize(hgt.px.size());
    for (size_t i = 0; i + 3 < hgt.px.size(); i += 4) { o.px[i] = o.px[i + 1] = o.px[i + 2] = 255 - hgt.px[i]; o.px[i + 3] = 255; }
    return o;
}
struct ExPrev { Image img; ImTextureID id = 0; int w = 0, h = 0; bool valid = false; };
static void exSetPreview(ExPrev& pv, const PxImg& im) {
    if (!im.w || !im.h) return;
    int tw = std::min(im.w, 224), th = std::max(1, im.h * tw / im.w);
    std::vector<uint8_t> small((size_t)tw * th * 4);
    for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) { int sx = x * im.w / tw, sy = y * im.h / th; memcpy(&small[((size_t)y * tw + x) * 4], &im.px[((size_t)sy * im.w + sx) * 4], 4); }
    if (pv.valid) { vkDeviceWaitIdle(gpu.dev); gpu.destroy(pv.img); }
    pv.img = gpu.image(tw, th, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    gpu.uploadImage(pv.img, small.data(), small.size(), {0});
    pv.id = (ImTextureID)ImGui_ImplVulkan_AddTexture(pv.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pv.w = tw; pv.h = th; pv.valid = true;
}
static bool exSaveSet(const std::string& base, const PxImg& main2, float nStr) {
    PxImg hg = pxHeight(main2);
    bool ok = pxSave(base + ".png", main2);
    ok = pxSave(base + "_height.png", hg) && ok;
    ok = pxSave(base + "_normal.png", pxNormal(hg, nStr)) && ok;
    ok = pxSave(base + "_roughness.png", pxRough(hg)) && ok;
    if (ok) LOGI("[ex] saved %s (+height/normal/roughness)", base.c_str());
    return ok;
}
// ---- noise graph evaluation ----
struct NoiseNode { int type = 1, combine = 0; float scale = 4, gain = .5f, lac = 2, lo = 0, hi = 1; int oct = 4; bool invert = false, tile = false; uint32_t seed = 1; };
static float exHash(int x, int y, uint32_t s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 974634321u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xFFFFFFu) / 16777215.f; }
static float exValNoise(float x, float y, uint32_t s, bool tile, int period) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    auto H = [&](int ax, int ay) { if (tile && period > 0) { ax %= period; if (ax < 0) ax += period; ay %= period; if (ay < 0) ay += period; } return exHash(ax, ay, s); };
    float a = H(ix, iy), b = H(ix + 1, iy), c = H(ix, iy + 1), d = H(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static PxImg exEvalNoise(const std::vector<NoiseNode>& nodes, uint32_t baseSeed, int size) {
    std::vector<float> field((size_t)size * size, 0);
    for (auto& nd : nodes) {
        float f = std::max(nd.scale, .01f), amp = 1, norm = 0;
        std::vector<float> nf((size_t)size * size);
        for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
            float u = (x + .5f) / size * f, v = (y + .5f) / size * f, acc = 0, a2 = 1, n2 = 0;
            if (nd.type == 0) { acc = exValNoise(u, v, baseSeed + nd.seed, nd.tile, (int)std::lround(f)); n2 = 1; }
            else { float cf = f; for (int o = 0; o < std::max(nd.oct, 1); o++) {
                int per = (int)std::lround(cf);
                float nv = exValNoise(u, v, baseSeed + nd.seed + o * 131u, nd.tile, per);
                float shaped = nd.type == 2 ? 1 - std::fabs(nv * 2 - 1) : nd.type == 3 ? std::fabs(nv * 2 - 1) : nv;
                acc += shaped * a2; n2 += a2; a2 *= std::clamp(nd.gain, 0.f, 1.f); u *= nd.lac; v *= nd.lac; cf *= nd.lac;
            } }
            float val = n2 > 0 ? acc / n2 : 0;
            float lo = nd.lo, hi = nd.hi; val = hi > lo ? std::clamp((val - lo) / (hi - lo), 0.f, 1.f) : val;
            if (nd.invert) val = 1 - val;
            nf[(size_t)y * size + x] = val;
            (void)amp; (void)norm;
        }
        for (size_t i = 0; i < nf.size(); i++) field[i] = nd.combine == 0 ? nf[i] : nd.combine == 1 ? std::clamp(field[i] + nf[i], 0.f, 1.f) : nd.combine == 2 ? field[i] * nf[i] : field[i] + (nf[i] - field[i]) * .5f;
    }
    PxImg o; o.w = o.h = size; o.px.resize((size_t)size * size * 4);
    for (size_t i = 0; i < field.size(); i++) { uint8_t g = (uint8_t)(std::clamp(field[i], 0.f, 1.f) * 255 + .5f); o.px[i * 4] = o.px[i * 4 + 1] = o.px[i * 4 + 2] = g; o.px[i * 4 + 3] = 255; }
    return o;
}
struct ExSess {
    std::vector<NoiseNode> nodes{{1, 0, 6, .5f, 2, 0, 1, 4, false, true, 1}};
    int nSizeIdx = 1; uint32_t nSeed = 7; PxImg noiseImg; ExPrev noisePrev;
    std::vector<std::string> srcFiles; std::string srcPath; PxImg srcImg, synthImg; ExPrev srcPrev, synthPrev;
    int synthOp = 0; float normalStrength = 2; char outName[64] = "ex_out"; bool scanned = false;
};
static ExSess exS;
static void exScanSources() {
    exS.srcFiles.clear(); std::error_code ec;
    std::string root = vfs().projectDir;
    for (auto& de : fs::recursive_directory_iterator(root, ec)) {
        if (!de.is_regular_file(ec)) continue;
        std::string ext = de.path().extension().string();
        for (auto& c : ext) c = std::tolower(c);
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") exS.srcFiles.push_back(fs::relative(de.path(), root, ec).generic_string());
    }
    std::sort(exS.srcFiles.begin(), exS.srcFiles.end());
    exS.scanned = true;
}
static void noiseWin() {
    if (!ed.showNoiseG) return;
    ImGui::SetNextWindowSize({560, 720}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_WIND "  Noise Graph###noiseg", &ed.showNoiseG)) {
        textC(DIM, "Stack of noise nodes evaluated to a heightfield. Tile wraps the\nlattice for seamless textures. Save writes height+normal+roughness.");
        ImGui::SetNextItemWidth(120); static const char* SZ[] = {"128", "256", "512", "1024"};
        ImGui::Combo("Size", &exS.nSizeIdx, SZ, 4); ImGui::SameLine();
        ImGui::SetNextItemWidth(120); ImGui::InputScalar("Seed", ImGuiDataType_U32, &exS.nSeed);
        const char* NT[] = {"Value", "FBM", "Ridge", "Billow"}; const char* CB[] = {"Replace", "Add", "Multiply", "Blend 50%"};
        for (size_t i = 0; i < exS.nodes.size(); i++) {
            auto& nd = exS.nodes[i];
            ImGui::PushID((int)i);
            ImGui::Separator();
            char hd[48]; snprintf(hd, sizeof(hd), "Node %zu", i + 1); textC(TXT, hd);
            ImGui::SameLine(); if (ImGui::Button("Remove")) { exS.nodes.erase(exS.nodes.begin() + i); ImGui::PopID(); break; }
            ImGui::SetNextItemWidth(110); ImGui::Combo("##type", &nd.type, NT, 4); ImGui::SameLine();
            ImGui::SetNextItemWidth(110); ImGui::Combo("##comb", &nd.combine, CB, 4);
            if (nd.type > 0) { ImGui::SetNextItemWidth(200); ImGui::SliderInt("##oct", &nd.oct, 1, 8); ImGui::SameLine(); textC(DIM, "Octaves"); ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##gain", &nd.gain, 0, 1); ImGui::SameLine(); textC(DIM, "Gain"); ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##lac", &nd.lac, 1.2f, 4); ImGui::SameLine(); textC(DIM, "Lacunarity"); }
            ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##scale", &nd.scale, .5f, 32); ImGui::SameLine(); textC(DIM, "Scale (cells)");
            ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##lo", &nd.lo, -1, 1); ImGui::SameLine(); textC(DIM, "Remap min");
            ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##hi", &nd.hi, 0, 2); ImGui::SameLine(); textC(DIM, "Remap max");
            ImGui::Checkbox("Invert", &nd.invert); ImGui::SameLine(); ImGui::Checkbox("Tileable (wrap)", &nd.tile); ImGui::SameLine();
            ImGui::SetNextItemWidth(100); ImGui::InputScalar("Node seed", ImGuiDataType_U32, &nd.seed);
            ImGui::PopID();
        }
        if (ImGui::Button(PH_PLUS "  Add node")) exS.nodes.push_back(NoiseNode{});
        ImGui::Separator();
        if (ImGui::Button(PH_SPARKLE "  Generate")) {
            int sz = 128 << exS.nSizeIdx;
            exS.noiseImg = exEvalNoise(exS.nodes, exS.nSeed, sz);
            exSetPreview(exS.noisePrev, exS.noiseImg);
            LOGI("[ex] noise generated %dx%d (%zu nodes)", sz, sz, exS.nodes.size());
        }
        ImGui::SameLine();
        if (ImGui::Button("Send to synthesis")) if (exS.noiseImg.w) { exS.synthImg = exS.noiseImg; exSetPreview(exS.synthPrev, exS.synthImg); exS.srcPath = "(noise graph)"; }
        if (exS.noisePrev.valid) { ImGui::Image(exS.noisePrev.id, {(float)exS.noisePrev.w, (float)exS.noisePrev.h}); textC(DIM, (std::to_string(exS.noiseImg.w) + "x" + std::to_string(exS.noiseImg.h)).c_str()); }
        ImGui::Separator();
        ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##outn", "Output name", exS.outName, sizeof(exS.outName)); ImGui::SameLine(); textC(DIM, "→ textures/<name>.png");
        ImGui::SetNextItemWidth(200); ImGui::SliderFloat("Normal strength", &exS.normalStrength, .25f, 8);
        if (ImGui::Button(PH_FLOPPY_DISK "  Save height set")) { if (exS.noiseImg.w) exSaveSet(std::string("textures/") + exS.outName, exS.noiseImg, exS.normalStrength); else textC(DIM, "Generate first."); }
    }
    ImGui::End();
}
static void texSynthWin() {
    if (!ed.showTexS) return;
    if (!exS.scanned) exScanSources();
    ImGui::SetNextWindowSize({580, 740}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_MAGIC_WAND "  Texture Synthesis###texsynth", &ed.showTexS)) {
        textC(DIM, "Extend / tileable / inpaint a source texture, then save with matching\nheight, normal and roughness maps (PNGs under textures/).");
        if (ImGui::Button(PH_ARROW_COUNTER_CLOCKWISE "  Rescan content")) exScanSources();
        ImGui::SameLine(); textC(DIM, (std::to_string(exS.srcFiles.size()) + " images").c_str());
        if (ImGui::BeginChild("srcs", {0, 150}, true)) {
            for (auto& f : exS.srcFiles) if (ImGui::Selectable(f.c_str(), f == exS.srcPath)) {
                exS.srcPath = f; exS.srcImg = pxLoad(f); exSetPreview(exS.srcPrev, exS.srcImg);
                exS.synthImg = exS.srcImg; exSetPreview(exS.synthPrev, exS.synthImg);
                textC(TXT, f.c_str());
            }
            ImGui::EndChild();
        }
        if (exS.srcPath.empty()) textC(DIM, "Select a source image above (PNG/JPG anywhere under content/).");
        else {
            textC(TXT, ("Source: " + exS.srcPath + "  " + std::to_string(exS.srcImg.w) + "x" + std::to_string(exS.srcImg.h)).c_str());
            if (exS.srcPrev.valid) ImGui::Image(exS.srcPrev.id, {(float)exS.srcPrev.w, (float)exS.srcPrev.h});
        }
        ImGui::Separator(); textC(TXT, "Operation");
        ImGui::RadioButton("None (derive maps only)", &exS.synthOp, 0); ImGui::SameLine();
        ImGui::RadioButton("Make tileable", &exS.synthOp, 1); ImGui::SameLine();
        ImGui::RadioButton("Extend 2x", &exS.synthOp, 2); ImGui::SameLine();
        ImGui::RadioButton("Inpaint transparent", &exS.synthOp, 3);
        if (ImGui::Button(PH_SPARKLE "  Apply operation")) if (exS.srcImg.w) {
            exS.synthImg = exS.synthOp == 1 ? pxTileable(exS.srcImg) : exS.synthOp == 2 ? pxExtend(exS.srcImg, 2) : exS.synthOp == 3 ? pxInpaint(exS.srcImg) : exS.srcImg;
            exSetPreview(exS.synthPrev, exS.synthImg);
            LOGI("[ex] applied op %d -> %dx%d", exS.synthOp, exS.synthImg.w, exS.synthImg.h);
        }
        if (exS.synthPrev.valid) { ImGui::Image(exS.synthPrev.id, {(float)exS.synthPrev.w, (float)exS.synthPrev.h}); textC(DIM, (std::to_string(exS.synthImg.w) + "x" + std::to_string(exS.synthImg.h)).c_str()); }
        ImGui::Separator();
        ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##outs", "Output name", exS.outName, sizeof(exS.outName)); ImGui::SameLine(); textC(DIM, "→ textures/<name>.png");
        ImGui::SetNextItemWidth(200); ImGui::SliderFloat("Normal strength", &exS.normalStrength, .25f, 8);
        if (ImGui::Button(PH_FLOPPY_DISK "  Save texture set")) { if (exS.synthImg.w) exSaveSet(std::string("textures/") + exS.outName, exS.synthImg, exS.normalStrength); else textC(DIM, "Load a source first."); }
    }
    ImGui::End();
}
static void timelineWin() { if (!ed.showTimeline) return; ImGui::SetNextWindowSize({620, 740}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_FILM_STRIP "  Timeline (Tweens & Tracks)###timeline", &ed.showTimeline)) {
    CTimeline* tl = nullptr; Entity* tle = nullptr;
    if (auto* c0 = cur(); c0 && c0->get<CTimeline>()) { tle = c0; tl = c0->get<CTimeline>(); }
    else for (auto& e : world.ents) if (auto* t2 = e->get<CTimeline>()) { tle = e.get(); tl = t2; break; }
    if (!tl) { textC(DIM, "No Timeline component in this scene. Select an entity, add a Timeline component in the Inspector, then author tracks here."); ImGui::End(); return; }
    static json doc; static Entity* docEnt = nullptr; static std::string docJson; static int selTrack = -1; static float scrubT = 0; static bool preview = false;
    if (docEnt != tle || docJson != tl->tracksJson) { docEnt = tle; docJson = tl->tracksJson; doc = json::parse(tl->tracksJson, nullptr, false); if (!doc.is_array()) doc = json::array(); selTrack = -1; scrubT = tl->scrub >= 0 ? tl->scrub : tl->t; }
    bool edited = false;
    auto dump = [&] { tl->tracksJson = doc.dump(); tl->jhash = 0; docJson = tl->tracksJson; };
    char hb[256]; snprintf(hb, sizeof hb, "Timeline on %s · %zu tracks · %.1f s", tle->name.c_str(), doc.size(), tl->duration); textC(TXT, hb);
    float dur = tl->duration; ImGui::Text("Duration"); ImGui::SameLine(110); ImGui::SetNextItemWidth(180); if (ImGui::SliderFloat("##dur", &dur, .5f, 600, "%.1f s")) { tl->duration = dur; edited = true; }
    if (ImGui::Checkbox("Loop", &tl->loop)) edited = true; ImGui::SameLine(); if (ImGui::Checkbox("Autoplay", &tl->autoplay)) edited = true;
    if (ImGui::Button(preview ? "Pause preview" : "Play preview")) preview = !preview;
    ImGui::SameLine(); if (ImGui::Button("Release scrub (live clock)")) { preview = false; tl->scrub = -1; tl->t = scrubT; }
    if (preview) { scrubT += ImGui::GetIO().DeltaTime; if (scrubT > tl->duration) { if (tl->loop) scrubT = 0; else { scrubT = tl->duration; preview = false; } } }
    ImGui::Text("Playhead"); ImGui::SameLine(110); ImGui::SetNextItemWidth(-1); ImGui::SliderFloat("##scrub", &scrubT, 0, std::max(tl->duration, .1f), "%.2f s");
    tl->scrub = scrubT; world.applyTimelines(0);
    ImGui::Separator(); textC(TXT, "Tracks");
    ImGui::BeginChild("tlk", {0, 120});
    for (int i = 0; i < (int)doc.size(); i++) { auto& tr = doc[i]; ImGui::PushID(i); std::string lab = tr.value("target", "?") + " . " + (tr.value("component", "").empty() ? tr.value("property", "?") : tr.value("component", "") + "." + tr.value("property", "?"));
        if (ImGui::Selectable(lab.c_str(), selTrack == i)) selTrack = i; ImGui::SameLine(320); std::string ez = tr.value("ease", "Linear"); ImGui::SetNextItemWidth(120);
        if (ImGui::BeginCombo("##ez", ez.c_str())) { for (auto* en : {"Linear", "Step", "Smooth", "InQuad", "OutQuad", "InOutQuad", "InOutCubic", "OutCubic", "InOutSine", "OutSine", "OutBack"}) if (ImGui::Selectable(en, ez == en)) { tr["ease"] = en; dump(); commit(); } ImGui::EndCombo(); }
        ImGui::SameLine(); if (ImGui::SmallButton("Delete")) { doc.erase(doc.begin() + i); dump(); commit(); selTrack = -1; ImGui::PopID(); break; } ImGui::PopID(); }
    ImGui::EndChild();
    if (ImGui::Button("+ Add track (targets selection)")) { Entity* te = cur(); std::string tn = te ? te->name : tle->name; vec3 p0 = te ? te->pos : vec3{};
        json k1 = json::array({0.f, json::array({p0.x, p0.y, p0.z})}); json k2 = json::array({tl->duration, json::array({p0.x, p0.y, p0.z})});
        doc.push_back({{"target", tn}, {"property", "Position"}, {"ease", "Linear"}, {"keys", json::array({k1, k2})}}); dump(); commit(); selTrack = (int)doc.size() - 1; }
    { // ---- Dopesheet + Reduce keys (Batch ER) ----
        static bool showDS = false; static int dsKey = -1, dsEaseT = -1, dsEaseK = -1; static bool dsEaseOpen = false;
        static float dsTol = .01f; static std::string dsMsg;
        ImGui::Checkbox("Dopesheet", &showDS); ImGui::SameLine();
        ImGui::SetNextItemWidth(90); ImGui::DragFloat("Reduce tol", &dsTol, .001f, 0, 1, "%.3f"); ImGui::SameLine();
        if (ImGui::SmallButton("Reduce keys (selected track)")) {
            dsMsg.clear();
            if (selTrack >= 0 && selTrack < (int)doc.size()) {
                auto& tr = doc[selTrack];
                if (tr.contains("keys") && tr["keys"].is_array() && tr["keys"].size() > 2) {
                    auto& ka = tr["keys"];
                    std::sort(ka.begin(), ka.end(), [](const json& a, const json& b) { return a[0].get<float>() < b[0].get<float>(); });
                    auto comp = [](const json& v, int c) -> float { return v.is_array() ? (c < (int)v.size() && v[c].is_number() ? v[c].get<float>() : 0.f) : (v.is_number() ? v.get<float>() : 0.f); };
                    bool numVec = ka[0][1].is_number() || ka[0][1].is_array();
                    int removed = 0;
                    if (numVec) {
                        bool again = true;
                        while (again && ka.size() > 2) { again = false;
                            for (int k = 1; k < (int)ka.size() - 1; k++) {
                                float t0 = ka[k-1][0].get<float>(), tk = ka[k][0].get<float>(), t1 = ka[k+1][0].get<float>();
                                if (t1 - t0 < 1e-6f) continue;
                                float u = (tk - t0) / (t1 - t0), err = 0;
                                int nch = ka[k][1].is_array() ? 3 : 1;
                                for (int c = 0; c < nch; c++) err = std::max(err, std::fabs(comp(ka[k][1], c) - (comp(ka[k-1][1], c) + (comp(ka[k+1][1], c) - comp(ka[k-1][1], c)) * u)));
                                if (err < dsTol) { ka.erase(ka.begin() + k); removed++; again = true; break; }
                            }
                        }
                    }
                    dump(); commit();
                    dsMsg = "Removed " + std::to_string(removed) + " keys";
                } else dsMsg = "Selected track has <= 2 keys";
            } else dsMsg = "Select a track first";
        }
        if (!dsMsg.empty()) { ImGui::SameLine(); textC(DIM, dsMsg.c_str()); }
        if (showDS) {
            const float labW = 170.f, rowH = 22.f, rulH = 18.f;
            float gw = std::max(ImGui::GetContentRegionAvail().x - labW, 60.f);
            float gh = rulH + rowH * (float)std::max((int)doc.size(), 1);
            ImVec2 gp = ImGui::GetCursorScreenPos();
            ImGui::Dummy({gw + labW, gh});
            auto* dl = ImGui::GetWindowDrawList();
            auto X = [&](float t) { return gp.x + labW + gw * (dur > 0 ? std::clamp(t / dur, 0.f, 1.f) : 0.f); };
            dl->AddRectFilled(gp, {gp.x + labW + gw, gp.y + gh}, C(0x1a1d24), 4);
            for (int i = 0; i <= 10; i++) { float x = X(dur * i / 10.f); dl->AddLine({x, gp.y}, {x, gp.y + gh}, C(0xffffff, .06f), 1); char tb[32]; snprintf(tb, sizeof tb, "%.1f", dur * i / 10.f); dl->AddText({x - 8, gp.y + 3}, C(0xffffff, .35f), tb); }
            ImGui::SetCursorScreenPos({gp.x + labW, gp.y}); ImGui::PushID("dsruler");
            ImGui::InvisibleButton("##dsr", {gw, rulH});
            if (ImGui::IsItemActive() || (ImGui::IsItemHovered() && ImGui::IsMouseClicked(0))) scrubT = std::clamp((ImGui::GetIO().MousePos.x - gp.x - labW) / gw, 0.f, 1.f) * dur;
            ImGui::PopID();
            float phx = X(scrubT); dl->AddLine({phx, gp.y}, {phx, gp.y + gh}, C(0xe8c84a), 1.4f);
            static int dsDragT = -1;
            bool anyHovK = false;
            for (int i = 0; i < (int)doc.size(); i++) {
                auto& tr = doc[i];
                float ry = gp.y + rulH + i * rowH;
                if (i == selTrack) dl->AddRectFilled({gp.x, ry}, {gp.x + labW + gw, ry + rowH}, C(0xffffff, .05f));
                std::string lab = tr.value("target", "?") + "." + tr.value("property", "?");
                ImGui::SetCursorScreenPos({gp.x + 4, ry + 3}); ImGui::PushID(4000 + i);
                if (ImGui::Selectable(lab.c_str(), selTrack == i, 0, {labW - 8, 16})) { selTrack = i; dsKey = -1; }
                ImGui::PopID();
                if (!tr.contains("keys") || !tr["keys"].is_array()) continue;
                auto& ka = tr["keys"];
                for (int k = 0; k < (int)ka.size(); k++) {
                    float kt = ka[k][0].get<float>();
                    ImVec2 kp{X(kt), ry + rowH * .5f};
                    ImGui::SetCursorScreenPos({kp.x - 7, kp.y - 7}); ImGui::PushID(5000 + i * 100 + k);
                    ImGui::InvisibleButton("##dsk", {14, 14});
                    bool hov = ImGui::IsItemHovered(); anyHovK = anyHovK || hov;
                    if (hov && ImGui::IsMouseClicked(0)) { selTrack = i; dsKey = k; }
                    if (hov && ImGui::IsMouseClicked(1)) { selTrack = i; dsKey = k; dsEaseT = i; dsEaseK = k; dsEaseOpen = true; }
                    if (ImGui::IsItemActive()) { dsDragT = i; dsKey = k; ka[k][0] = std::clamp((ImGui::GetIO().MousePos.x - gp.x - labW) / gw, 0.f, 1.f) * dur; edited = true; }
                    bool sel = (selTrack == i && dsKey == k);
                    ImVec2 dia[4] = {{kp.x, kp.y - 6}, {kp.x + 6, kp.y}, {kp.x, kp.y + 6}, {kp.x - 6, kp.y}};
                    dl->AddConvexPolyFilled(dia, 4, (sel || hov) ? C(0xe8c84a) : C(0xdfe6ee));
                    ImGui::PopID();
                }
            }
            if (dsDragT >= 0 && !ImGui::GetIO().MouseDown[0]) {
                auto& ka = doc[dsDragT]["keys"];
                std::sort(ka.begin(), ka.end(), [](const json& a, const json& b) { return a[0].get<float>() < b[0].get<float>(); });
                dump(); commit(); dsDragT = -1; dsKey = -1;
            }
            auto& mio = ImGui::GetIO();
            if (!anyHovK && ImGui::IsMouseDoubleClicked(0) && mio.MousePos.x >= gp.x + labW && mio.MousePos.x <= gp.x + labW + gw && mio.MousePos.y >= gp.y + rulH && mio.MousePos.y < gp.y + gh) {
                int ti = (int)((mio.MousePos.y - gp.y - rulH) / rowH);
                float tt = std::clamp((mio.MousePos.x - gp.x - labW) / gw, 0.f, 1.f) * dur;
                if (ti >= 0 && ti < (int)doc.size()) {
                    auto& tr = doc[ti];
                    if (tr.contains("keys") && tr["keys"].is_array() && !tr["keys"].empty()) {
                        auto& ka = tr["keys"];
                        auto comp2 = [](const json& v, int c) -> float { return v.is_array() ? (c < (int)v.size() && v[c].is_number() ? v[c].get<float>() : 0.f) : (v.is_number() ? v.get<float>() : 0.f); };
                        if (ka[0][1].is_number() || ka[0][1].is_array()) {
                            int nn = ka.size(), lo = 0, hi = nn - 1;
                            for (int k = 0; k < nn; k++) { if (ka[k][0].get<float>() <= tt) lo = k; if (ka[k][0].get<float>() >= tt) { hi = k; break; } }
                            float t0 = ka[lo][0].get<float>(), t1 = ka[hi][0].get<float>();
                            float u = (t1 - t0 > 1e-6f && hi != lo) ? std::clamp((tt - t0) / (t1 - t0), 0.f, 1.f) : 0.f;
                            json nv;
                            if (ka[0][1].is_array()) { nv = json::array(); for (int c = 0; c < 3; c++) nv.push_back(comp2(ka[lo][1], c) + (comp2(ka[hi][1], c) - comp2(ka[lo][1], c)) * u); }
                            else nv = comp2(ka[lo][1], 0) + (comp2(ka[hi][1], 0) - comp2(ka[lo][1], 0)) * u;
                            ka.push_back(json::array({tt, nv}));
                            std::sort(ka.begin(), ka.end(), [](const json& a, const json& b) { return a[0].get<float>() < b[0].get<float>(); });
                            dump(); commit(); selTrack = ti;
                        }
                    }
                }
            }
            if (selTrack >= 0 && dsKey >= 0 && selTrack < (int)doc.size() && doc[selTrack].contains("keys") && dsKey < (int)doc[selTrack]["keys"].size()) {
                ImGui::Text("Key @ %.2f s", (double)doc[selTrack]["keys"][dsKey][0].get<float>());
                ImGui::SameLine();
                if (ImGui::SmallButton("Delete key##ds")) { doc[selTrack]["keys"].erase(doc[selTrack]["keys"].begin() + dsKey); dump(); commit(); dsKey = -1; }
                ImGui::SameLine(); textC(DIM, "drag = retime - right-click = segment ease - double-click row = add key");
                { auto& kk = doc[selTrack]["keys"][dsKey]; while (kk.size() < 5) kk.push_back(0); if (!kk[3].is_number()) kk[3] = 0; if (!kk[4].is_number()) kk[4] = 0;
                  auto setTan = [&](int slot, float v) { kk[slot] = v; if (kk.size() < 3) kk.push_back(""); kk[2] = "Custom"; dump(); };
                  float tIn = kk[3].get<float>(), tOut = kk[4].get<float>();
                  ImGui::TextDisabled("Tangents (Custom hermite ease)"); ImGui::SameLine(); ImGui::SetNextItemWidth(110); if (ImGui::SliderFloat("In##tan", &tIn, -3, 3, "%.2f")) setTan(3, tIn); if (ImGui::IsItemDeactivatedAfterEdit()) commit();
                  ImGui::SameLine(); ImGui::SetNextItemWidth(110); if (ImGui::SliderFloat("Out##tan", &tOut, -3, 3, "%.2f")) setTan(4, tOut); if (ImGui::IsItemDeactivatedAfterEdit()) commit(); }
            } else textC(DIM, "Dopesheet: click a row to select its track - drag diamonds to retime - right-click a key for its segment ease");
            if (dsEaseOpen) { ImGui::OpenPopup("dsease"); dsEaseOpen = false; }
            if (ImGui::BeginPopup("dsease")) {
                ImGui::TextDisabled("Segment ease (into this key)");
                if (dsEaseT >= 0 && dsEaseT < (int)doc.size() && dsEaseK >= 0 && dsEaseK < (int)doc[dsEaseT]["keys"].size()) {
                    auto& kk = doc[dsEaseT]["keys"][dsEaseK];
                    std::string curEz = kk.size() >= 3 && kk[2].is_string() ? kk[2].get<std::string>() : "";
                    const char* eopts[14] = {"(track default)", "Linear", "Step", "Smooth", "InQuad", "OutQuad", "InOutQuad", "InOutCubic", "OutCubic", "InOutSine", "OutSine", "OutBack", "Custom", ""};
                    for (int ei = 0; eopts[ei][0]; ei++) if (ImGui::Selectable(eopts[ei], (ei == 0 && curEz.empty()) || curEz == eopts[ei])) {
                        if (ei == 0) { if (kk.size() >= 3) kk.erase(kk.begin() + 2); }
                        else { if (kk.size() < 3) kk.push_back(nullptr); kk[2] = eopts[ei]; }
                        dump(); commit(); ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::EndPopup();
            }
        }
    }
    ImGui::Separator();
    if (selTrack >= 0 && selTrack < (int)doc.size()) { auto& tr = doc[selTrack];
        auto textField = [&](const char* label, const char* id, std::string& cur) { char buf[160]; snprintf(buf, sizeof buf, "%s", cur.c_str()); ImGui::Text("%s", label); ImGui::SameLine(110); ImGui::SetNextItemWidth(200); bool ch = ImGui::InputText(id, buf, sizeof buf); if (ch) { cur = buf; dump(); } return ch && ImGui::IsItemDeactivatedAfterEdit(); };
        std::string tg = tr.value("target", ""), cp = tr.value("component", ""), pr = tr.value("property", "");
        if (textField("Target entity", "##ttg", tg)) { tr["target"] = tg; edited = true; }
        if (textField("Component (blank = transform)", "##tcp", cp)) { if (cp.empty()) tr.erase("component"); else tr["component"] = cp; edited = true; }
        if (cp.empty()) { ImGui::Text("Property"); ImGui::SameLine(110); ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo("##tpr", pr.c_str())) { for (auto* pn : {"Position", "Rotation", "Scale"}) if (ImGui::Selectable(pn, pr == pn)) { tr["property"] = pn; dump(); commit(); } ImGui::EndCombo(); } }
        else if (textField("Field", "##tpr2", pr)) { tr["property"] = pr; edited = true; }
        // ---- Curve editor (animation curve UI) ----
        {
            static bool showCurve = true; static int curveCh = 0; static int selKey = -1; static int lastSel = -999; static int dragKey = -1;
            if (lastSel != selTrack) { lastSel = selTrack; selKey = -1; dragKey = -1; }
            ImGui::Checkbox("Curve editor", &showCurve);
            bool hasKeys = tr.contains("keys") && tr["keys"].is_array() && !tr["keys"].empty();
            bool isNum = false, isVec = false;
            if (hasKeys) { const json& v0 = tr["keys"][0][1]; isNum = v0.is_number(); isVec = v0.is_array(); }
            if (showCurve && (isNum || isVec)) {
                if (isVec) { const char* chn[3] = {"X", "Y", "Z"}; for (int c2 = 0; c2 < 3; c2++) { if (c2) ImGui::SameLine(); if (ImGui::RadioButton(chn[c2], curveCh == c2)) curveCh = c2; } ImGui::SameLine(); textC(DIM, "channel"); }
                auto& ka = tr["keys"];
                auto keyVal = [&](int idx, int chn) -> float { const json& v = ka[idx][1]; if (v.is_array()) return chn < (int)v.size() && v[chn].is_number() ? v[chn].get<float>() : 0.f; return v.is_number() ? v.get<float>() : 0.f; };
                if (dragKey >= 0 && !ImGui::GetIO().MouseDown[0]) { float ft = ka[dragKey][0].get<float>(); std::sort(ka.begin(), ka.end(), [](const json& a, const json& b) { return a[0].get<float>() < b[0].get<float>(); }); dump(); commit(); selKey = -1; for (int i2 = 0; i2 < (int)ka.size(); i2++) if (std::fabs(ka[i2][0].get<float>() - ft) < 1e-4f) selKey = i2; dragKey = -1; }
                if (selKey >= (int)ka.size()) selKey = -1;
                std::vector<int> ord2; for (int i2 = 0; i2 < (int)ka.size(); i2++) ord2.push_back(i2);
                std::sort(ord2.begin(), ord2.end(), [&](int a2, int b2) { return ka[a2][0].get<float>() < ka[b2][0].get<float>(); });
                std::string trackEaseS = tr.value("ease", "Linear");
                auto segEase = [&](int docIdx) -> std::string { const json& k = ka[docIdx]; return k.size() >= 3 && k[2].is_string() ? k[2].get<std::string>() : trackEaseS; };
                auto evalCh = [&](float t, int chn) -> float {
                    if (ord2.empty()) return 0;
                    int f0 = ord2.front(), fN = ord2.back();
                    if (t <= ka[f0][0].get<float>()) return keyVal(f0, chn);
                    if (t >= ka[fN][0].get<float>()) return keyVal(fN, chn);
                    for (size_t si = 1; si < ord2.size(); si++) { int a2 = ord2[si - 1], b2 = ord2[si]; float ta = ka[a2][0].get<float>(), tb = ka[b2][0].get<float>(); if (t <= tb) { float u = tb - ta > 1e-6f ? timelineEase(segEase(b2), (t - ta) / (tb - ta)) : 0.f; float va = keyVal(a2, chn), vb = keyVal(b2, chn); return va + (vb - va) * u; } }
                    return keyVal(fN, chn); };
                float mn = 1e30f, mx = -1e30f; for (int id2 : ord2) { float v = keyVal(id2, curveCh); mn = std::min(mn, v); mx = std::max(mx, v); }
                if (mx - mn < 1e-3f) { mx += .5f; mn -= .5f; } float padv = (mx - mn) * .12f; mn -= padv; mx += padv;
                ImVec2 gp = ImGui::GetCursorScreenPos(); float gw = std::max(ImGui::GetContentRegionAvail().x, 50.f), gh = 170.f;
                ImGui::Dummy({gw, gh});
                auto* dl = ImGui::GetWindowDrawList();
                dl->AddRectFilled(gp, {gp.x + gw, gp.y + gh}, C(0x1a1d24), 4);
                for (int gi = 1; gi < 10; gi++) { float fx = gp.x + gw * gi / 10.f; dl->AddLine({fx, gp.y}, {fx, gp.y + gh}, C(0xffffff, .05f), 1); float fy = gp.y + gh * gi / 10.f; dl->AddLine({gp.x, fy}, {gp.x + gw, fy}, C(0xffffff, .05f), 1); }
                auto X = [&](float t) { return gp.x + gw * (dur > 0 ? std::clamp(t / dur, 0.f, 1.f) : 0); };
                auto Y = [&](float v) { return gp.y + gh - gh * (v - mn) / (mx - mn); };
                { ImVec2 prv{X(0), Y(evalCh(0, curveCh))}; for (int si = 1; si <= 120; si++) { float t = dur * si / 120.f; ImVec2 p{X(t), Y(evalCh(t, curveCh))}; dl->AddLine(prv, p, C(0x6ee7c8), 1.8f); prv = p; } }
                float phx = X(scrubT); dl->AddLine({phx, gp.y}, {phx, gp.y + gh}, C(0xe8c84a), 1.4f);
                auto& io2 = ImGui::GetIO();
                bool anyKeyHov = false;
                for (int id2 : ord2) {
                    float kt = ka[id2][0].get<float>(), kv = keyVal(id2, curveCh);
                    ImVec2 kp{X(kt), Y(kv)};
                    ImGui::SetCursorScreenPos({kp.x - 8, kp.y - 8}); ImGui::PushID(7000 + id2);
                    ImGui::InvisibleButton("##ck", {16, 16});
                    bool hov = ImGui::IsItemHovered(); anyKeyHov = anyKeyHov || hov;
                    if (hov && ImGui::IsMouseClicked(0)) { selKey = id2; if (io2.KeyAlt) { ka.erase(ka.begin() + id2); dump(); commit(); selKey = -1; ImGui::PopID(); break; } }
                    if (ImGui::IsItemActive()) { dragKey = id2; selKey = id2;
                        float nt = std::clamp((io2.MousePos.x - gp.x) / gw, 0.f, 1.f) * dur;
                        float nv = mn + (1.f - (io2.MousePos.y - gp.y) / gh) * (mx - mn);
                        ka[id2][0] = nt;
                        if (isVec) { json& vv = ka[id2][1]; while (vv.size() < 3) vv.push_back(0.f); vv[curveCh] = nv; } else ka[id2][1] = nv;
                        edited = true; }
                    dl->AddCircleFilled(kp, (selKey == id2 || hov) ? 6.f : 4.5f, selKey == id2 ? C(0xe8c84a) : C(0xffffff));
                    dl->AddCircle(kp, (selKey == id2 || hov) ? 6.f : 4.5f, C(0x22242a), 1.4f);
                    ImGui::PopID();
                }
                ImGui::SetCursorScreenPos({gp.x, gp.y + gh});
                if (!anyKeyHov && ImGui::IsMouseDoubleClicked(0) && io2.MousePos.x >= gp.x && io2.MousePos.x <= gp.x + gw && io2.MousePos.y >= gp.y && io2.MousePos.y <= gp.y + gh) {
                    float t = std::clamp((io2.MousePos.x - gp.x) / gw, 0.f, 1.f) * dur;
                    float v = mn + (1.f - (io2.MousePos.y - gp.y) / gh) * (mx - mn);
                    json nv;
                    if (isVec) { nv = json::array({evalCh(t, 0), evalCh(t, 1), evalCh(t, 2)}); nv[curveCh] = v; } else nv = v;
                    ka.push_back(json::array({t, nv}));
                    std::sort(ka.begin(), ka.end(), [](const json& a, const json& b) { return a[0].get<float>() < b[0].get<float>(); });
                    dump(); commit();
                    selKey = -1; for (int i2 = 0; i2 < (int)ka.size(); i2++) if (std::fabs(ka[i2][0].get<float>() - t) < 1e-6f) selKey = i2;
                }
                if (selKey >= 0 && selKey < (int)ka.size()) {
                    auto& kk = ka[selKey];
                    char kb[160]; snprintf(kb, sizeof kb, "Key @ %.2f s = %.4g - segment ease to this key:", kk[0].get<float>(), keyVal(selKey, curveCh)); ImGui::Text("%s", kb); ImGui::SameLine();
                    const char* eopts[14] = {"(track default)", "Linear", "Step", "Smooth", "InQuad", "OutQuad", "InOutQuad", "InOutCubic", "OutCubic", "InOutSine", "OutSine", "OutBack", "Custom", ""};
                    std::string curEz = kk.size() >= 3 && kk[2].is_string() ? kk[2].get<std::string>() : "";
                    const char* curlab = "(track default)"; int curIdx = 0; for (int ei = 1; eopts[ei][0]; ei++) if (curEz == eopts[ei]) { curlab = eopts[ei]; curIdx = ei; }
                    ImGui::SetNextItemWidth(150);
                    if (ImGui::BeginCombo("##kease", curlab)) { for (int ei = 0; eopts[ei][0]; ei++) if (ImGui::Selectable(eopts[ei], ei == curIdx)) { if (ei == 0) { if (kk.size() >= 3) kk.erase(kk.begin() + 2); } else { if (kk.size() < 3) kk.push_back(nullptr); kk[2] = eopts[ei]; } dump(); commit(); } ImGui::EndCombo(); }
                    ImGui::SameLine(); if (ImGui::SmallButton("Delete key")) { ka.erase(ka.begin() + selKey); dump(); commit(); selKey = -1; }
                } else textC(DIM, "Click a key to select - drag to move - alt-click deletes - double-click graph adds a key");
            } else if (showCurve) textC(DIM, "Curve view needs numeric or vector keys (bool/string tracks edit in the key list below).");
        }
        textC(TXT, "Keys");
        if (tr.contains("keys") && tr["keys"].is_array()) for (int ki = 0; ki < (int)tr["keys"].size(); ki++) { auto& k = tr["keys"][ki]; ImGui::PushID(1000 + ki); float kt = k[0].get<float>(); ImGui::SetNextItemWidth(70);
            if (ImGui::DragFloat("##kt", &kt, .05f, 0, tl->duration)) { k[0] = kt; dump(); edited = edited || ImGui::IsItemDeactivatedAfterEdit(); }
            ImGui::SameLine(); json& v = k[1];
            if (v.is_array()) { float a[3] = {v.size() > 0 ? v[0].get<float>() : 0, v.size() > 1 ? v[1].get<float>() : 0, v.size() > 2 ? v[2].get<float>() : 0}; ImGui::SetNextItemWidth(180); if (ImGui::DragFloat3("##kv", a, .05f)) { v = {a[0], a[1], a[2]}; dump(); edited = edited || ImGui::IsItemDeactivatedAfterEdit(); } }
            else if (v.is_number()) { float fv = v.get<float>(); ImGui::SetNextItemWidth(140); if (ImGui::DragFloat("##kvf", &fv, .05f)) { v = fv; dump(); edited = edited || ImGui::IsItemDeactivatedAfterEdit(); } }
            else if (v.is_boolean()) { bool bb = v.get<bool>(); if (ImGui::Checkbox("##kvb", &bb)) { v = bb; dump(); commit(); } }
            else if (v.is_string()) { std::string sv = v.get<std::string>(); if (textField("", "##kvs", sv)) { v = sv; edited = true; } }
            ImGui::SameLine(); if (ImGui::SmallButton("X")) { tr["keys"].erase(tr["keys"].begin() + ki); dump(); commit(); ImGui::PopID(); break; } ImGui::PopID(); }
        if (ImGui::Button("+ Key at playhead (current value)")) { json val; if (auto* te = world.find(tg)) { if (cp.empty()) { vec3 cv = pr == "Rotation" ? te->rot : pr == "Scale" ? te->scale : te->pos; val = {cv.x, cv.y, cv.z}; } else { val = getProperty(*te, cp, pr); if (val.is_discarded()) val = 0.f; } }
            if (!val.is_discarded()) { if (!tr.contains("keys") || !tr["keys"].is_array()) tr["keys"] = json::array(); tr["keys"].push_back(json::array({scrubT, val}));
                auto& ka = tr["keys"]; std::sort(ka.begin(), ka.end(), [](const json& a, const json& b) { return a[0].get<float>() < b[0].get<float>(); }); dump(); commit(); } }
    }
    if (edited) commit();
    ImGui::Separator(); textC(DIM, "Drag the playhead to scrub poses in the viewport. Scrub overrides the live clock until released.");
} ImGui::End(); }


// ---- FabricPlay (interactive cloth damage tools) -------------------------------
static const FabPresetInfo& fabricPresetInfo(int preset) {
    static const FabPresetInfo T[11] = {
        {0, 1.9f, .7f, 1, 0},   // Nylon: ladders run, melts in fire
        {1, 1.7f, .8f, 0, 1},   // Denim: white-thread fray, rub fades, chars
        {2, 3.2f, .1f, 1, 0},   // Latex: stretches far then snaps, melts
        {3, 1.6f, .3f, 1, 0},   // Fishnet: opens between threads, melts
        {4, 1.5f, .4f, 1, 0},   // Lace: fine holes, melts back
        {5, 1.8f, .7f, 0, 0},   // Knit: unravels row by row, chars
        {4, 1.6f, .5f, 0, 0},   // Silk: soft tears, chars
        {10, 2.2f, .15f, 0, 2}, // Leather: peels pale, rub scuffs then peels
        {6, 2.4f, .05f, 1, 0},  // Stretch film: long slits, melts
        {7, 1.8f, .2f, 1, 0},   // Puffer: splits, down shows, melts
        {8, 1.7f, 1.f, 0, 1},   // Cotton: drinks every liquid, chars
    };
    return T[std::clamp(preset, 0, 10)];
}
static void fabricPutOn(Entity* src, int preset, int garment) {
    if (!src) return;
    auto* f = src->get<CFabric>(); if (!f) f = &src->add<CFabric>();
    f->fabric = preset; f->garment = garment;
    if (auto* md = src->get<CModel>()) f->source = md->path;
    if (auto* m = src->get<CMesh>()) { if (f->srcShape < 0) f->srcShape = m->shape; if (f->baseTex.empty() && !m->texture.empty()) f->baseTex = m->texture; }
    f->state.clear(); f->dirty = true;
    fabricEnsure(*src);
    bool loaded = fabricLoadSession(src);
    fabS.playing = false;
    commit();
    if (loaded) { fabS.status = "Put on " + std::string(FABRICNAMES[preset]) + " (" + std::string(GARMENTNAMES[garment]) + "). Press Play with fabric, then hold LMB in the viewport."; fabS.statusErr = false; }
    else { fabS.status = "Fabric fitted nothing - give the entity a Model (garments) or a mesh shape / source model."; fabS.statusErr = true; }
    LOGI("FabricPlay put on %s: %s / %s (%d faces)", src->name.c_str(), FABRICNAMES[preset], GARMENTNAMES[garment], (int)fabS.st.faces.size());
}
static void fabricRefreshTexture(Entity* clothEnt) {
    if (!clothEnt) return;
    auto* f = clothEnt->get<CFabric>(); auto* m = clothEnt->get<CMesh>();
    if (!f || !m) return;
    std::string stem = !f->baseTex.empty() ? f->baseTex : m->texture;
    if (stem.size() > 4 && stem.substr(stem.size() - 4) == "_col") stem.resize(stem.size() - 4);
    if (stem.empty()) { fabS.status = "No base texture to bake into (set Base texture or a mesh texture)."; fabS.statusErr = true; return; }
    FabricState s; if (!fabricDecode(f->state, s)) return;
    PxImg img = pxLoad("textures/" + stem + "_col.png");
    if (!img.w || (int)img.px.size() < img.w * img.h * 4) { fabS.status = "Base texture not found: textures/" + stem + "_col.png"; fabS.statusErr = true; return; }
    int W = img.w, H = img.h;
    std::vector<float> chMap((size_t)W * H, 0), fadeMap((size_t)W * H, 0), soakMap((size_t)W * H, 0);
    auto splat = [&](int cx, int cy, float ch, float fk, float so) {
        for (int dy = -3; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++) {
            int x = cx + dx, y = cy + dy; if (x < 0 || y < 0 || x >= W || y >= H) continue;
            float fall = 1.f - (std::abs(dx) + std::abs(dy)) / 7.f; if (fall <= 0) continue;
            size_t pi = (size_t)y * W + x;
            chMap[pi] = std::max(chMap[pi], ch * fall); fadeMap[pi] = std::max(fadeMap[pi], fk * fall); soakMap[pi] = std::max(soakMap[pi], so * fall);
        }
    };
    for (size_t fi = 0; fi < s.faces.size(); fi++) {
        auto& fc = s.faces[fi];
        float u = (s.uv[fc[0]].x + s.uv[fc[1]].x + s.uv[fc[2]].x) / 3.f, vv = (s.uv[fc[0]].y + s.uv[fc[1]].y + s.uv[fc[2]].y) / 3.f;
        int cx = std::clamp((int)(u * W), 0, W - 1), cy = std::clamp((int)(vv * H), 0, H - 1);
        float ch = (s.dmg[fc[0]][0] + s.dmg[fc[1]][0] + s.dmg[fc[2]][0]) / 765.f;
        float so = (s.dmg[fc[0]][1] + s.dmg[fc[1]][1] + s.dmg[fc[2]][1]) / 765.f;
        float fk = (s.dmg[fc[0]][2] + s.dmg[fc[1]][2] + s.dmg[fc[2]][2]) / 765.f;
        if (!s.alive[fi]) ch = std::max(ch, .85f);
        splat(cx, cy, ch, fk, so);
    }
    vec3 L = fabricLiquidColor(f->liquid, f->liquidTint);
    for (int pi = 0; pi < W * H; pi++) {
        float ch = chMap[pi], fk = fadeMap[pi], so = soakMap[pi];
        if (ch < .01f && fk < .01f && so < .01f) continue;
        uint8_t* px4 = &img.px[(size_t)pi * 4];
        vec3 c{px4[0] / 255.f, px4[1] / 255.f, px4[2] / 255.f};
        float grey = (c.x + c.y + c.z) / 3.f;
        c = c * (1.f - ch * .92f) + vec3(.05f) * ch;
        c = c * (1.f - fk * .5f) + vec3(grey * .9f + .08f) * (fk * .5f);
        c = c * (1.f - so * .8f) + L * (so * .8f);
        px4[0] = (uint8_t)(std::clamp(c.x, 0.f, 1.f) * 255.f + .5f);
        px4[1] = (uint8_t)(std::clamp(c.y, 0.f, 1.f) * 255.f + .5f);
        px4[2] = (uint8_t)(std::clamp(c.z, 0.f, 1.f) * 255.f + .5f);
    }
    exSaveSet("textures/" + stem + "_col", img, 1.f);
    renderer.textureBust("tex/" + stem + "_col.btex"); renderer.textureBust("tex/" + stem + "_normal.btex"); renderer.textureBust("tex/" + stem + "_roughness.btex");
    LOGI("FabricPlay baked damage into %s_col (+normal/roughness)", stem.c_str());
}
static int fabPresetSel = 0, fabGarmentSel = 0;
static std::string fabBaseBuf; static int fabBaseEnt = -1;
static void fabricWin() {
    if (!ed.showFabric) { if (fabS.playing) { fabS.playing = false; fabricEndStroke(); } return; }
    ImGui::SetNextWindowSize({480, 700}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_T_SHIRT "  FabricPlay###fabricplay", &ed.showFabric)) { ImGui::End(); return; }
    Entity* e = ed.sel.empty() ? nullptr : world.get(ed.sel[0]);
    CFabric* f = e ? e->get<CFabric>() : nullptr;
    if (!e) { textC(DIM, "Select an entity to dress it in fabric."); ImGui::End(); return; }
    if (!f) {
        textC(DIM, "No Fabric component on the selection.");
        ImGui::TextUnformatted("Fabric"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230); ImGui::Combo("##ff", &fabPresetSel, FABRICNAMES, 11);
        ImGui::TextUnformatted("Garment"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230); ImGui::Combo("##fg", &fabGarmentSel, GARMENTNAMES, 13);
        if (ImGui::Button(PH_T_SHIRT "  Put fabric on")) fabricPutOn(e, fabPresetSel, fabGarmentSel);
        textC(DIM, "Garments wrap the skeleton of a skinned model (source = its Model path).\n'Fit to object' wraps any mesh: the entity model, or its primitive shape.");
        if (!fabS.status.empty()) textC(fabS.statusErr ? CORAL : GREEN, fabS.status.c_str());
        ImGui::End(); return;
    }
    ImGui::Text("%s - fabric", e->name.c_str());
    ImGui::SetNextItemWidth(230); ImGui::TextUnformatted("Fabric"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230);
    if (ImGui::Combo("##ff2", &f->fabric, FABRICNAMES, 11)) f->dirty = true;
    if (ImGui::IsItemDeactivatedAfterEdit()) commit();
    float ca[3] = {f->colorA.x, f->colorA.y, f->colorA.z};
    if (ImGui::ColorEdit3("Color A", ca, ImGuiColorEditFlags_NoInputs)) { f->colorA = {ca[0], ca[1], ca[2]}; f->dirty = true; }
    if (ImGui::IsItemDeactivatedAfterEdit()) commit();
    float cb[3] = {f->colorB.x, f->colorB.y, f->colorB.z};
    if (ImGui::ColorEdit3("Color B", cb, ImGuiColorEditFlags_NoInputs)) { f->colorB = {cb[0], cb[1], cb[2]}; f->dirty = true; }
    if (ImGui::IsItemDeactivatedAfterEdit()) commit();
    auto refit = [&]() {
        if (auto* md = e->get<CModel>()) if (f->source.empty()) f->source = md->path;
        if (fabS.loaded && fabS.entId == e->id) { fabricResetPristine(); fabricStoreSession(true); }
        else { f->state.clear(); f->dirty = true; fabricEnsure(*e); commit(); }
    };
    ImGui::TextUnformatted("Fine mesh"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230);
    if (ImGui::Combo("##fm", &f->fineMesh, FINENAMES, 2)) refit();
    ImGui::TextUnformatted("Garment"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230);
    if (ImGui::Combo("##gm", &f->garment, GARMENTNAMES, 13)) refit();
    if (fabBaseEnt != e->id) { fabBaseBuf = f->baseTex; fabBaseEnt = e->id; }
    ImGui::TextUnformatted("Base texture"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230); ImGui::InputText("##bt", &fabBaseBuf);
    if (ImGui::Button("Bake damage into texture")) { f->baseTex = fabBaseBuf; if (fabS.loaded && fabS.entId == e->id) fabricStoreSession(false); fabricRefreshTexture(e); commit(); }
    auto sld = [&](const char* label, float& v, float lo, float hi) {
        ImGui::TextUnformatted(label); ImGui::SameLine(160); ImGui::SetNextItemWidth(200);
        std::string id = std::string("##") + label; ImGui::SliderFloat(id.c_str(), &v, lo, hi);
        if (ImGui::IsItemDeactivatedAfterEdit()) commit();
    };
    sld("Strength", f->strength, .1f, 3.f);
    sld("Tear size", f->tearSize, .2f, 3.f);
    sld("Ladder length", f->ladderLen, .2f, 3.f);
    sld("Flow", f->flow, 0.f, 3.f);
    sld("Flame size", f->flameSize, .2f, 3.f);
    sld("Drying", f->drying, 0.f, 3.f);
    sld("Run length", f->runLen, 0.f, 3.f);
    sld("Shine", f->shine, 0.f, 1.f);
    ImGui::TextUnformatted("Liquid"); ImGui::SameLine(160); ImGui::SetNextItemWidth(230);
    ImGui::Combo("##lq", &f->liquid, LIQUIDNAMES, 9);
    float lt[3] = {f->liquidTint.x, f->liquidTint.y, f->liquidTint.z};
    if (ImGui::ColorEdit3("Liquid tint", lt, ImGuiColorEditFlags_NoInputs)) f->liquidTint = {lt[0], lt[1], lt[2]};
    if (ImGui::IsItemDeactivatedAfterEdit()) commit();
    ImGui::Checkbox("Liquid on skin in holes", &f->liquidOnSkin);
    if (ImGui::IsItemDeactivatedAfterEdit()) commit();
    ImGui::Separator();
    if (ImGui::Button("Make worn")) {
        if (!fabS.loaded || fabS.entId != e->id) fabricLoadSession(e);
        if (fabS.loaded && !fabS.st.pos.empty()) {
            fabricPushUndo();
            auto& pi2 = fabricPresetInfo(f->fabric);
            std::vector<vec3> puff;
            for (int i = 0; i < 14; i++) {
                size_t vi = (size_t)(((unsigned)i * 2654435761u + (unsigned)fabS.tickN * 40503u) >> 8) % fabS.st.pos.size();
                fabricTearAt(fabS.st, fabS.graph, pi2.tear, f->tearSize, f->ladderLen, fabS.st.pos[vi], vec3(1, 0, 0), &puff);
            }
            fabricStoreSession(true);
            fabS.status = "Made worn - scattered holes (" + std::to_string(fabricAliveCount(fabS.st)) + "/" + std::to_string(fabS.st.faces.size()) + " faces intact).";
            fabS.statusErr = false;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Wash off")) {
        if (!fabS.loaded || fabS.entId != e->id) fabricLoadSession(e);
        if (fabS.loaded) { for (auto& d : fabS.st.dmg) d[1] = 0; fabricStoreSession(true); fabS.status = "Washed off - liquid removed."; fabS.statusErr = false; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Repair")) fabricRepairSession();
    ImGui::SameLine();
    if (ImGui::Button("Undo tear")) fabricUndoTear();
    ImGui::Separator();
    const char* tn[4] = {"Pull (1)", "Rub (2)", "Liquid (3)", "Fire (4)"};
    for (int t = 0; t < 4; t++) {
        if (t) ImGui::SameLine();
        bool on = fabS.tool == t;
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, TEAL);
        if (ImGui::Button(tn[t])) fabS.tool = t;
        if (on) ImGui::PopStyleColor();
    }
    ImGui::TextUnformatted("Brush size (m)"); ImGui::SameLine(160); ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##br", &fabS.brushR, .02f, 1.f);
    ImGui::TextUnformatted("Brush strength"); ImGui::SameLine(160); ImGui::SetNextItemWidth(200); ImGui::SliderFloat("##bs", &fabS.brushStrength, .1f, 3.f);
    bool sessionHere = fabS.loaded && fabS.entId == e->id;
    if (fabS.playing && sessionHere) {
        if (ImGui::Button("Finish playing (Esc)")) { fabS.playing = false; fabricEndStroke(); }
    } else {
        if (ImGui::Button("Play with fabric")) {
            if (!sessionHere) { if (fabS.playing) { fabS.playing = false; fabricEndStroke(); } fabricLoadSession(e); }
            fabS.playing = true;
            if (fabS.loaded) { fabS.status = "Playing: hold LMB in the viewport and drag. Esc finishes."; fabS.statusErr = false; }
            else { fabS.playing = false; fabS.status = "Nothing fitted - check Source model / shape / garment."; fabS.statusErr = true; }
        }
    }
    bool recOn = fabS.recording;
    if (ImGui::Checkbox("Record actions", &recOn)) {
        fabS.recording = recOn;
        if (recOn) { fabS.ops.clear(); fabS.recStart = now(); fabS.status = "Recording - play with the fabric; strokes are captured."; fabS.statusErr = false; }
        else { f->recording = json(fabS.ops).dump(); commit(); fabS.status = "Recording saved (" + std::to_string(fabS.ops.size()) + " steps). Play it back any time."; fabS.statusErr = false; }
    }
    if (!fabS.replaying && ImGui::Button("Play recording")) {
        if (fabS.ops.empty() && !f->recording.empty()) { auto pj = json::parse(f->recording, nullptr, false); if (!pj.is_discarded() && pj.is_array()) fabS.ops = pj; }
        if (!fabS.ops.empty()) {
            if (!sessionHere) fabricLoadSession(e);
            fabricResetPristine();
            fabS.replaying = true; fabS.replayIdx = 0; fabS.replayT = 0;
            fabS.status = "Playing recording (" + std::to_string(fabS.ops.size()) + " steps)..."; fabS.statusErr = false;
        } else { fabS.status = "No recording yet - tick Record actions and play first."; fabS.statusErr = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete recording")) { f->recording.clear(); fabS.ops.clear(); commit(); fabS.status = "Recording deleted."; fabS.statusErr = false; }
    if (!fabS.status.empty()) textC(fabS.statusErr ? CORAL : GREEN, fabS.status.c_str());
    textC(DIM, "Hold LMB in the viewport and drag - damage appears at once (vertex colours).\nKeys: 1-4 tools, Ctrl+LMB water, Z undo tear, R repair, Space play/pause\nrecording, Esc finish. Bake damage writes it into the base texture (+normal/\nroughness) so cooked builds carry the wear. 'Use your own material': point\nBase texture at your mesh texture and pick a fabric that behaves like it.");
    ImGui::End();
}
static void fabricProbeTest(int mode) {
    if (mode == 1) {
        Entity* te = nullptr;
        for (auto& en : world.ents) if (auto* mm = en->get<CModel>()) { te = en.get(); if (auto* md = renderer.model(mm->path)) if (!md->joints.empty()) break; }
        if (!te) { LOGI("FABRICPROBE FAIL no model entity in level"); return; }
        fabricPutOn(te, 7, 5); // Leather trousers on the skinned model
        auto* f = te->get<CFabric>();
        FabricState s; bool ok = fabricDecode(f->state, s);
        LOGI("FABRICPROBE fit ok=%d verts=%d faces=%d", (int)ok, (int)s.pos.size(), (int)s.faces.size());
        if (!ok || s.faces.empty()) { LOGI("FABRICPROBE FAIL fit"); return; }
        auto g = fabricBuildGraph(s);
        vec3 c{0, 0, 0}; for (auto& p : s.pos) c += p; c = c * (1.f / std::max(1, (int)s.pos.size()));
        int a0 = fabricAliveCount(s);
        int k1 = fabricTearAt(s, g, 4, 1.5f, 1.f, c, vec3(1, 0, 0), nullptr);
        for (int i = 0; i < 4; i++) fabricRubStep(s, c, .35f, .8f, true);
        int fadeMax = 0; for (auto& d : s.dmg) fadeMax = std::max(fadeMax, (int)d[2]);
        fabricFireStep(s, c, .3f, 1.f, false, 1.f, 1);
        int charMax = 0; for (auto& d : s.dmg) charMax = std::max(charMax, (int)d[0]);
        fabricSoakPaint(s, c, .3f, 1.f);
        fabricSoakStep(s, g, .8f, .02f, 1.f, .5f);
        int soakMax = 0; for (auto& d : s.dmg) soakMax = std::max(soakMax, (int)d[1]);
        std::string enc = fabricEncode(s); FabricState s2; bool ok2 = fabricDecode(enc, s2);
        int k2 = fabricTearAt(s, g, 0, 1.f, 2.f, c, vec3(0, 1, 0), nullptr);
        LOGI("FABRICPROBE tear=%d ladder=%d alive %d->%d charMax=%d fadeMax=%d soakMax=%d roundtrip=%d verts2=%d", k1, k2, a0, fabricAliveCount(s), charMax, fadeMax, soakMax, (int)ok2, (int)s2.pos.size());
        bool pass = ok2 && s2.pos.size() == s.pos.size() && k1 > 0 && fadeMax > 100 && soakMax > 30;
        LOGI("FABRICPROBE %s", pass ? "PASS" : "FAIL");
        return;
    }
    if (mode == 2) {
        Entity* te = nullptr;
        for (auto& en : world.ents) if (auto* mm = en->get<CModel>()) { te = en.get(); if (auto* md = renderer.model(mm->path)) if (!md->joints.empty()) break; }
        if (!te) { te = world.create("FabCube"); auto& m = te->add<CMesh>(); m.shape = 0; m.color = {0.8f, 0.3f, 0.3f}; }
        fabricPutOn(te, 0, 0); // Nylon, fit to object
        bool loaded = fabricLoadSession(te);
        LOGI("FABRICPROBE2 loaded=%d faces=%d", (int)loaded, (int)fabS.st.faces.size());
        if (!loaded) { LOGI("FABRICPROBE2 FAIL"); return; }
        auto& pi = fabricPresetInfo(te->get<CFabric>()->fabric);
        vec3 c{0, 0, 0}; for (auto& p : fabS.st.pos) c += p; c = c * (1.f / std::max(1, (int)fabS.st.pos.size()));
        int a0 = fabricAliveCount(fabS.st);
        for (int i = 0; i < 40; i++) { vec3 tg = c + vec3(.03f * i, 0, 0); fabricPullStep(fabS.st, fabS.graph, fabS.restLen, pi.tear, pi.tearAt, 1.f, 1.f, c, tg, .18f, .5f, nullptr); }
        fabricSoakPaint(fabS.st, c, .25f, .8f);
        fabricStoreSession(false);
        auto* f = te->get<CFabric>(); FabricState s3; bool ok3 = fabricDecode(f->state, s3);
        LOGI("FABRICPROBE2 alive %d->%d storeRoundtrip=%d", a0, fabricAliveCount(fabS.st), (int)ok3);
        bool pass = ok3 && a0 == (int)fabS.st.faces.size() && fabricAliveCount(fabS.st) < a0;
        LOGI("FABRICPROBE2 %s", pass ? "PASS" : "FAIL");
        return;
    }
    if (mode == 4) {
        Entity* te = nullptr;
        for (auto& en : world.ents) if (auto* mm = en->get<CModel>()) { te = en.get(); if (auto* md = renderer.model(mm->path)) if (!md->joints.empty()) break; }
        if (!te) { te = world.create("FabCube"); auto& m = te->add<CMesh>(); m.shape = 0; }
        fabricPutOn(te, 0, 0); // Nylon fit-to-object
        if (!fabricLoadSession(te)) { LOGI("FABRICPROBE4 FAIL load"); return; }
        auto* f = te->get<CFabric>();
        auto& pi = fabricPresetInfo(f->fabric);
        vec3 c{0, 0, 0}; for (auto& p : fabS.st.pos) c += p; c = c * (1.f / std::max(1, (int)fabS.st.pos.size()));
        fabS.recording = true; fabS.recStart = now(); fabS.ops.clear();
        for (int i = 0; i < 5; i++) {
            json op; op["t"] = 0.0; op["k"] = 0; op["c"] = {c.x, c.y, c.z}; op["g"] = {c.x + .3f * (i + 1), c.y, c.z}; op["r"] = .2f; op["a"] = .8f; op["lq"] = 0;
            fabricApplyOp(op, te, f, pi, i); fabS.ops.push_back(op);
        }
        fabS.recording = false;
        f->recording = json(fabS.ops).dump();
        int aliveLive = fabricAliveCount(fabS.st);
        fabricResetPristine();
        int aliveReset = fabricAliveCount(fabS.st);
        fabS.replaying = true; fabS.replayIdx = 0; fabS.replayT = 0;
        for (int i = 0; i < 6 && fabS.replaying; i++) fabricTickReplay();
        int aliveReplay = fabricAliveCount(fabS.st);
        LOGI("FABRICPROBE4 live=%d reset=%d replay=%d faces=%d replaying=%d", aliveLive, aliveReset, aliveReplay, (int)fabS.st.faces.size(), (int)fabS.replaying);
        bool pass = aliveReset == (int)fabS.st.faces.size() && aliveReplay < aliveReset && aliveReplay <= aliveLive + (int)fabS.st.faces.size() / 5 + 50 && !fabS.replaying;
        LOGI("FABRICPROBE4 %s", pass ? "PASS" : "FAIL");
        return;
    }
    if (mode == 3) {
        Entity* te = nullptr;
        for (auto& en : world.ents) if (auto* mm = en->get<CModel>()) { te = en.get(); if (auto* md = renderer.model(mm->path)) if (!md->joints.empty()) break; }
        if (te) { fabricPutOn(te, 1, 5); ed.sel = {te->id}; fabricLoadSession(te); fabS.playing = true; }
        ed.showFabric = true;
        LOGI("FABRICPROBE3 ui open (model=%s)", te ? te->name.c_str() : "<none>");
        return;
    }
}


// ---- Multi-scene editing window -------------------------------------------------
static void scenesWin() {
    if (!ed.showScenes) return;
    ImGui::SetNextWindowSize({470, 430}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_FOLDER_OPEN "  Scenes###scenes", &ed.showScenes)) { ImGui::End(); return; }
    textC(DIM, "Additive scenes share one world; edits save back to each scene's own .blevel.\nNew entities join the active scene (or their parent's scene). Play runs all scenes.");
    for (int i = 0; i < (int)ed.scenes.size(); i++) {
        auto& sc = ed.scenes[i];
        ImGui::PushID(i);
        bool act = i == ed.activeScene;
        if (act) ImGui::PushStyleColor(ImGuiCol_Button, TEAL);
        if (ImGui::Button(act ? "Active" : "Set active", {92, 0})) { ed.activeScene = i; world.levelPath = sc.path; }
        if (act) ImGui::PopStyleColor();
        ImGui::SameLine(); ImGui::Text("%s%s (%d entities)", fs::path(sc.path).filename().string().c_str(), sc.dirty ? " *" : "", (int)sc.toFile.size());
        ImGui::SameLine(); if (ImGui::Button("Save")) saveSceneGo(i, sc.path, false);
        ImGui::SameLine(); if (ed.scenes.size() > 1 && ImGui::Button("Close")) { sceneClose(i); commit(); ImGui::PopID(); ImGui::End(); return; }
        ImGui::SameLine(); textC(DIM, sc.path.c_str());
        ImGui::PopID();
    }
    ImGui::Separator();
    ImGui::TextUnformatted("Add a level as a scene:");
    std::error_code ec;
    for (auto& f : fs::directory_iterator(fs::path(vfs().projectDir) / "levels", ec)) {
        std::string rel = "levels/" + f.path().filename().string();
        if (!ends(rel, ".blevel")) continue;
        bool open = false; for (auto& sc : ed.scenes) if (sc.path == rel) open = true;
        if (open) continue;
        ImGui::PushID(rel.c_str());
        if (ImGui::Button("+")) { if (sceneAdd(rel, false)) commit(); }
        ImGui::SameLine(); ImGui::TextUnformatted(rel.c_str());
        ImGui::PopID();
    }
    static std::string addPath;
    ImGui::SetNextItemWidth(290); ImGui::InputTextWithHint("##addp", "levels/other.blevel", &addPath);
    ImGui::SameLine(); if (ImGui::Button("Add scene")) { if (!addPath.empty()) { if (sceneAdd(addPath, false)) commit(); addPath.clear(); } }
    if (ImGui::Button("Save all scenes")) saveAllScenes();
    ImGui::End();
}
static void msProbeTest(int mode) {
    if (mode == 1) {
        int base = (int)world.ents.size();
        bool ok = sceneAdd("levels/cloth.blevel", false);
        int afterAdd = (int)world.ents.size();
        int si = ok ? (int)ed.scenes.size() - 1 : -1;
        int clothEnt = -1; float oldX = 0;
        if (ok) for (auto& e : world.ents) if (sceneOfId(e->id) == si) { clothEnt = e->id; oldX = e->pos.x; break; }
        if (clothEnt >= 0) world.get(clothEnt)->pos.x += 1.5f;
        commit();
        bool saved = ok && sceneSaveTo(si, "levels/_mstest_out.blevel");
        bool posOk = false, idsOk = true;
        if (saved) {
            json j = json::parse(readText("levels/_mstest_out.blevel"), nullptr, false);
            json oj = json::parse(readText("levels/cloth.blevel"), nullptr, false);
            std::set<int> origIds; for (auto& e : oj["entities"]) origIds.insert(e.value("id", 0));
            int found = 0, fileId = ed.scenes[si].toFile[clothEnt];
            for (auto& e : j["entities"]) { int id = e.value("id", 0); if (!origIds.count(id)) idsOk = false; if (id == fileId) { found++; posOk = std::fabs(e["pos"][0].get<float>() - (oldX + 1.5f)) < .01f; } }
            idsOk = idsOk && found == 1;
            std::error_code ec; fs::remove(fs::path(vfs().projectDir) / "content" / "levels" / "_mstest_out.blevel", ec);
        }
        LOGI("MSPROBE1 add=%d base=%d after=%d clothEnt=%d saved=%d posOk=%d idsOk=%d scenes=%d", (int)ok, base, afterAdd, clothEnt, (int)saved, (int)posOk, (int)idsOk, (int)ed.scenes.size());
        LOGI("MSPROBE1 %s", (ok && afterAdd > base && saved && posOk && idsOk) ? "PASS" : "FAIL");
        return;
    }
    if (mode == 2) {
        int base = (int)world.ents.size(), baseScenes = (int)ed.scenes.size();
        sceneAdd("levels/cloth.blevel", false); commit();
        int withAdd = (int)world.ents.size(), scAdd = (int)ed.scenes.size();
        undo(-1); int afterUndo = (int)world.ents.size(), scUndo = (int)ed.scenes.size();
        undo(1); int afterRedo = (int)world.ents.size(), scRedo = (int)ed.scenes.size();
        LOGI("MSPROBE2 base=%d/%d added=%d/%d undo=%d/%d redo=%d/%d", base, baseScenes, withAdd, scAdd, afterUndo, scUndo, afterRedo, scRedo);
        bool pass = withAdd > base && scAdd == baseScenes + 1 && afterUndo == base && scUndo == baseScenes && afterRedo == withAdd && scRedo == scAdd;
        LOGI("MSPROBE2 %s", pass ? "PASS" : "FAIL");
        return;
    }
    if (mode == 3) {
        int base = (int)world.ents.size();
        sceneAdd("levels/cloth.blevel", false); commit();
        sceneClose((int)ed.scenes.size() - 1); commit();
        LOGI("MSPROBE3 base=%d afterClose=%d scenes=%d", base, (int)world.ents.size(), (int)ed.scenes.size());
        LOGI("MSPROBE3 %s", ((int)world.ents.size() == base && ed.scenes.size() == 1) ? "PASS" : "FAIL");
        return;
    }
    if (mode == 4) {
        sceneAdd("levels/cloth.blevel", false); commit();
        ed.showScenes = true;
        for (auto& e : world.ents) if (sceneOfId(e->id) == (int)ed.scenes.size() - 1) { ed.sel = {e->id}; break; }
        LOGI("MSPROBE4 ui open scenes=%d", (int)ed.scenes.size());
        return;
    }
}


// ---- Frame Debugger (captured draw list inspection) ------------------------------
static const char* FDPASS[8] = {"Shadow", "Main", "Ocean", "Sprite", "Sky", "Debug", "Post", "Hull"};
static void fdWin() {
    if (ed.fdProbe && !ed.fdLogged && !renderer.fdDraws.empty()) {
        int tris = 0, inst = 0, shadow = 0, main = 0;
        for (auto& d : renderer.fdDraws) { tris += (int)(d.indices / 3) * (int)d.instances; inst += (int)d.instances; if (d.pass == 0) shadow++; else if (d.pass == 1) main++; }
        std::string firstMain = "<none>"; int attributed = 0;
        for (auto& d : renderer.fdDraws) { if (d.ent > 0) attributed++; if (d.pass == 1 && d.ent > 0 && firstMain == "<none>") { if (auto* e = world.get(d.ent)) firstMain = e->name; } }
        LOGI("FDPROBE captured frame %llu: draws=%d shadow=%d main=%d tris=%d inst=%d attributed=%d firstMain='%s'", (unsigned long long)renderer.fdFrame, (int)renderer.fdDraws.size(), shadow, main, tris, inst, attributed, firstMain.c_str());
        ed.fdLogged = true;
    }
    if (!ed.showFrameDbg) return;
    ImGui::SetNextWindowSize({780, 580}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_CHART_LINE "  Frame Debugger###framedbg", &ed.showFrameDbg)) { ImGui::End(); return; }
    if (renderer.fdArmed) ImGui::Button("Capturing next frame...");
    else if (ImGui::Button("Capture frame")) renderer.fdArmed = true;
    ImGui::SameLine();
    int tris = 0, inst = 0;
    for (auto& d : renderer.fdDraws) { tris += (int)(d.indices / 3) * (int)d.instances; inst += (int)d.instances; }
    size_t bud = 0; auto mem = gpu.memUsed(&bud);
    ImGui::Text("Frame %llu · %d draws · %dk tris · %d instances · VRAM %zu/%zu MB", (unsigned long long)renderer.fdFrame, (int)renderer.fdDraws.size(), tris / 1000, inst, mem >> 20, bud >> 20);
    const char* pfn[7] = {"All passes", "Shadow", "Main", "Ocean", "Sprite", "Post", "Hull"};
    ImGui::SetNextItemWidth(140); ImGui::Combo("##fdpf", &ed.fdPassF, pfn, 7);
    ImGui::SameLine(); ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##fdf", "Filter entity / pass...", &ed.fdFilter);
    std::vector<int> rows;
    for (int i = 0; i < (int)renderer.fdDraws.size(); i++) { auto& d = renderer.fdDraws[i];
        if (ed.fdPassF) { int want = ed.fdPassF == 1 ? 0 : ed.fdPassF == 2 ? 1 : ed.fdPassF == 3 ? 2 : ed.fdPassF == 4 ? 3 : ed.fdPassF == 5 ? 6 : 7; if (d.pass != want) continue; }
        if (!ed.fdFilter.empty()) { std::string en = d.ent > 0 && world.get(d.ent) ? world.get(d.ent)->name : ""; if (!match(en.c_str(), ed.fdFilter.c_str()) && !match(FDPASS[d.pass], ed.fdFilter.c_str())) continue; }
        rows.push_back(i);
    }
    ImGui::PushStyleColor(ImGuiCol_ChildBg, cChildBg);
    ImGui::BeginChild("fddraws", {0, 230});
    ImGui::Text("%5s  %-8s  %-26s  %8s  %6s", "#", "Pass", "Entity", "Tris", "Inst");
    ImGuiListClipper cl; cl.Begin((int)rows.size());
    while (cl.Step()) for (int r = cl.DisplayStart; r < cl.DisplayEnd; r++) {
        int di = rows[r]; auto& d = renderer.fdDraws[di];
        Entity* de = d.ent > 0 ? world.get(d.ent) : nullptr;
        char buf[180]; snprintf(buf, sizeof buf, "%5d  %-8s  %-26.26s  %8d  %6u", di, FDPASS[d.pass], de ? de->name.c_str() : (d.ent > 0 ? "(gone)" : "-"), (int)(d.indices / 3 * d.instances), d.instances);
        if (ImGui::Selectable(buf, ed.fdSel == di)) { ed.fdSel = di; if (de) ed.sel = {de->id}; }
    }
    ImGui::EndChild(); ImGui::PopStyleColor();
    ImGui::Separator();
    if (ed.fdSel >= 0 && ed.fdSel < (int)renderer.fdDraws.size()) {
        auto& d = renderer.fdDraws[ed.fdSel];
        Entity* de = d.ent > 0 ? world.get(d.ent) : nullptr;
        ImGui::Text("Draw %d · %s%s · submesh %d · %u indices · %u instances · LOD %d%s", ed.fdSel, FDPASS[d.pass], d.cascade >= 0 ? (" cascade " + std::to_string(d.cascade)).c_str() : "", d.sub, d.indices, d.instances, d.lod, d.vat ? " · VAT" : "");
        if (d.mesh) ImGui::Text("Mesh: %zu verts (cpu), %zu submeshes, radius %.2f", d.mesh->cpuV.size(), d.mesh->subs.size(), d.mesh->radius);
        ImGui::Text("Material id: %llu", (unsigned long long)d.matId);
        if (de) {
            ImGui::Text("Entity: %s (#%d) at (%.2f, %.2f, %.2f)", de->name.c_str(), de->id, de->world.m[12], de->world.m[13], de->world.m[14]);
            if (auto* m = de->get<CMesh>()) {
                ImGui::Text("Mesh comp: shape %d, texture '%s', color (%.2f, %.2f, %.2f), rough %.2f metal %.2f opacity %.2f", m->shape, m->texture.c_str(), m->color.x, m->color.y, m->color.z, m->roughness, m->metallic, m->opacity);
                if (m->gpu.set && m->gpu.id == d.matId) ImGui::Text("Material push: base (%.2f, %.2f, %.2f, %.2f) mr (%.2f, %.2f, %.2f) emissive (%.2f, %.2f, %.2f, %.2f) shading %u flags %u", m->gpu.push.base.x, m->gpu.push.base.y, m->gpu.push.base.z, m->gpu.push.base.w, m->gpu.push.mr.x, m->gpu.push.mr.y, m->gpu.push.mr.z, m->gpu.push.emissive.x, m->gpu.push.emissive.y, m->gpu.push.emissive.z, m->gpu.push.emissive.w, m->gpu.push.shading, m->gpu.push.flags);
            }
            if (auto* mo = de->get<CModel>()) ImGui::Text("Model: %s", mo->path.c_str());
        }
    } else textC(DIM, "Capture a frame, then click a draw to inspect it. Clicking selects its entity in the scene.");
    ImGui::End();
}


// ---- Batch FE: edit-time physics placement ----------------------------------------------
// While on, bodies exist in edit mode and step every frame: dynamic bodies settle and
// kinematic bodies follow their entities. Dragging the gizmo (or a large inspector edit)
// teleports the dragged subtree's bodies to the new pose. Exit restores authored poses;
// Bake keeps the simulated poses (undoable via commit()).
static void feSet(bool on) {
    if (on == ed.physEdit) return;
    if (on) {
        if (world.playing) return;
        world.physCreate();
        world.editPhys = true; world.acc = 0;
        ed.feSnap.clear();
        for (auto& e : world.ents) ed.feSnap[e->id] = {e->pos, e->rot, e->scale};
        world.updateTransforms();
        for (auto& e : world.ents) if (!e->isTemplate) world.addBody(*e);
        ed.physEdit = true;
        LOGI("FE: edit-time physics on (%d bodies)", world.physBodies());
    } else {
        if (!ed.physEdit) return;
        ed.physEdit = false; world.editPhys = false; world.acc = 0;
        for (auto& e : world.ents) world.removeBody(*e);
        world.physTeardown();
        for (auto& e : world.ents) { auto it = ed.feSnap.find(e->id); if (it != ed.feSnap.end()) { e->pos = it->second.pos; e->rot = it->second.rot; e->scale = it->second.scale; } }
        ed.feSnap.clear();
        world.updateTransforms();
        LOGI("FE: edit-time physics off (authored poses restored)");
    }
}
static void feBake() {
    if (!ed.physEdit) return;
    for (auto& kv : ed.feSnap) if (auto* e = world.get(kv.first)) kv.second = {e->pos, e->rot, e->scale};
    commit();
    LOGI("FE: baked simulated transforms into the level (undoable)");
}
static void feTick(float dt) {
    if (!ed.physEdit || world.playing) return;
    world.updateTransforms();
    auto selRoot = [&](Entity& e) { for (auto* p = &e; p; p = world.get(p->parent)) if (isSel(p->id)) return true; return false; };
    for (auto& e : world.ents) {
        if (e->dead || e->isTemplate) continue;
        auto* cc = e->get<CCharacter>();
        auto* b = e->get<CBody>();
        bool hasBody = (b && b->body != 0xffffffff) || (cc && cc->ctl);
        if (!hasBody) { if (b || cc) world.addBody(*e); continue; }
        if (!b || b->type == 2) continue; /* kinematic follows in step() */
        if ((ed.gizmoDrag && selRoot(*e)) || world.physMoved(*e, .05f)) world.physTeleport(*e);
    }
    world.physStepEdit(std::min(dt, .1f));
}
static void physProbeTick() {
    if (!ed.physProbe) return;
    int& f = ed.physProbeFrame;
    if (f == 0) {
        feSet(true);
        auto* slab = world.create("_feprobe_slab"); slab->pos = {0, 20, 0}; slab->scale = {6, 1, 6}; slab->add<CMesh>().shape = 0; slab->add<CBody>().type = 0;
        auto* cube = world.create("_feprobe_cube"); cube->pos = {0, 24, 0}; cube->add<CMesh>().shape = 0; cube->add<CBody>().type = 1;
        ed.physProbeSlab = slab->id; ed.physProbeCube = cube->id; ed.physProbeY0 = 24.f;
        LOGI("FEPROBE init physEdit=%d cubeId=%d", (int)ed.physEdit, cube->id);
    }
    world.updateTransforms(); world.physStepEdit(1 / 30.f); world.physStepEdit(1 / 30.f); /* accelerate past llvmpipe frame rates */
    f++;
    auto* cube = world.get(ed.physProbeCube);
    if (f == 18 && cube) { float y = cube->world.pos().y; ed.physProbeY1 = y; LOGI("FEPROBE settle1 y=%.3f fell=%.3f", y, ed.physProbeY0 - y); cube->pos.y += 3.f; }
    if (f == 36) {
        float y1 = ed.physProbeY1, y2 = cube ? cube->world.pos().y : -999.f;
        bool ok1 = y1 > 20.5f && y1 < 21.5f, ok2 = y2 > 20.5f && y2 < 21.5f;
        LOGI("FEPROBE y1=%.3f y2=%.3f ok1=%d ok2=%d bodies=%d", y1, y2, (int)ok1, (int)ok2, world.physBodies());
        if (cube) world.destroy(cube->id);
        if (auto* sl = world.get(ed.physProbeSlab)) world.destroy(sl->id);
        feSet(false);
        LOGI("FEPROBE done ok=%d", (int)(ok1 && ok2 && ed.physEdit == false));
        ed.physProbe = false; ed.physProbeFrame = 0;
    }
}

// ---- Batch FD: Jobs & Memory -------------------------------------------------------------
static void jobsWin() {
    if (ed.jobsProbe && !ed.jobsLogged) {
        ed.jobsLogged = true;
        size_t bud = 0; auto mem = gpu.memUsed(&bud);
        LOGI("JOBSPROBE hw=%u physThreads=%d pipeThreads=%d giThreads=%d giBusy=%d vramMB=%zu/%zu texMB=%.2f texCount=%d texEvicted=%d audioMB=%.2f sounds=%zu ents=%zu bodies=%d active=%d",
            std::thread::hardware_concurrency(), world.physJobThreads(), gpu.pipeThreads, giStats.threads, (int)giStats.busy,
            mem >> 20, bud >> 20, renderer.texBytesUsed() / 1048576., renderer.texCachedCount(), renderer.texEvictedCount(),
            audioCacheBytes() / 1048576., audioSoundList().size(), world.ents.size(), world.stats.bodies, world.stats.active);
    }
    if (!ed.showJobs) return;
    ImGui::SetNextWindowSize({520, 430}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_CPU "  Jobs & Memory###jobs", &ed.showJobs)) { ImGui::End(); return; }
    auto r = [](const char* k, const char* f, auto... a) { textC(DIM, k); ImGui::SameLine(150); ImGui::Text(f, a...); };
    char gb[96]; snprintf(gb, sizeof gb, "%.0f ms at %ux%u", gpu.gpuMs, renderer.rw, renderer.rh); (void)gb;
    ImGui::TextDisabled("Worker threads");
    r("Main thread", "%d", 1);
    r("Physics (Jolt pool)", "%d threads%s", world.physJobThreads(), world.physJobThreads() ? "" : "  (not playing / FE off)");
    r("Pipeline compile", "%d threads", gpu.pipeThreads);
    r("GI bake", "%d threads%s", giStats.threads, giStats.busy ? "  (baking...)" : "");
    r("Hardware", "%u cores", std::thread::hardware_concurrency());
    ImGui::Separator(); ImGui::TextDisabled("Frame job times (last frame)");
    r("Physics step", "%.2f ms", world.stats.phys);
    r("Scripts", "%.2f ms", world.stats.script);
    r("Animation", "%.2f ms", world.stats.anim);
    r("Render CPU", "%.2f ms", renderer.stats.cpuMs);
    if (clothStats.cloths) r("Cloth", "%.1f ms GPU, %d barriers", clothStats.gpuMs, clothStats.barriers);
    ImGui::Separator(); ImGui::TextDisabled("Memory");
    size_t bud = 0, mem = gpu.memUsed(&bud);
    r("VRAM used", "%zu / %zu MB", mem >> 20, bud >> 20);
    { float tb = renderer.texBudget(); char tbuf[128]; snprintf(tbuf, sizeof tbuf, "%.1f MB, %d cached, %d evicted (budget %s)", renderer.texBytesUsed() / 1048576., renderer.texCachedCount(), renderer.texEvictedCount(), tb > 0 ? (std::string("~") + std::to_string((int)tb) + " MB").c_str() : "unlimited"); textC(DIM, "Texture cache"); ImGui::SameLine(150); ImGui::Text("%s", tbuf); }
    r("Audio cache", "%.2f MB, %zu sounds decoded", audioCacheBytes() / 1048576., audioSoundList().size());
    r("Entities", "%zu", world.ents.size());
    r("Physics bodies", "%d (%d active)", world.stats.bodies, world.stats.active);
    r("Particles / shards", "%d / %d", world.stats.particles, world.stats.shards);
    ImGui::Separator();
    if (ImGui::Button("Log snapshot")) { ed.jobsLogged = false; ed.jobsProbe = true; }
    ImGui::SameLine(); textC(DIM, "Counts are live. Physics threads exist while playing or with edit-time physics on.");
    ImGui::End();
}

// ---- Batch FD: Sound Browser & Audio Captures --------------------------------------------
static void soundWin() {
    static std::vector<std::string> diskSounds; static bool sndScanned = false;
    auto sndScan = [&]() { diskSounds.clear(); std::error_code ec; for (auto& de : fs::directory_iterator(fs::path(vfs().projectDir) / "audio", ec)) { std::string n = de.path().filename().string(); if (ends(n, ".wav")) diskSounds.push_back(de.path().stem().string()); } std::sort(diskSounds.begin(), diskSounds.end()); sndScanned = true; };
    auto nextCapture = [&]() { int mx = 0; for (auto& n : diskSounds) if (n.rfind("capture", 0) == 0) mx = std::max(mx, atoi(n.c_str() + 7)); return "capture" + std::to_string(mx + 1) + ".wav"; };
    if (ed.soundProbe) {
        if (!sndScanned) sndScan();
        if (ed.sndStage == 0) {
            ed.sndStage = 1; ed.sndFrame = 0;
            bool started = audioCaptureStart();
            std::string first = diskSounds.empty() ? "bolt" : diskSounds.front();
            ed.sndHandle = audioPlay(first, .8f, 1.f); ed.sndName = first;
            LOGI("SOUNDPROBE scan disk=%d cache=%d capStart=%d first='%s' handle=%d", (int)diskSounds.size(), (int)audioSoundList().size(), (int)started, first.c_str(), ed.sndHandle);
        } else if (ed.sndStage == 1 && ++ed.sndFrame >= 45) {
            float cs = audioCaptureSeconds();
            int secs = audioCaptureStopSave("audio/_fdprobe_capture.wav");
            LOGI("SOUNDPROBE savedSecs=%d capSecs=%.2f cacheBytes=%zu ok=%d", secs, cs, audioCacheBytes(), (int)(secs >= 0));
            audioStop(ed.sndHandle); ed.sndHandle = -1; ed.sndName.clear();
            std::error_code ec; fs::remove(fs::path(vfs().projectDir) / "audio/_fdprobe_capture.wav", ec);
            ed.sndStage = 0; ed.soundProbe = false;
        }
    }
    if (!ed.showSounds) return;
    if (!sndScanned) sndScan();
    ImGui::SetNextWindowSize({560, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_SPEAKER_HIGH "  Sound Browser###sounds", &ed.showSounds)) { ImGui::End(); return; }
    ImGui::TextDisabled("Master capture (what you hear, post-limiter)");
    if (audioCaptureActive()) {
        ImGui::Text("Capturing... %.1f s", audioCaptureSeconds()); ImGui::SameLine();
        if (ImGui::Button("Stop & save")) { std::string fn = nextCapture(); int secs = audioCaptureStopSave("audio/" + fn); ed.sndStatus = secs >= 0 ? ("saved audio/" + fn + " (" + std::to_string(secs) + " s)") : "capture failed (nothing recorded)"; sndScan(); }
        ImGui::SameLine();
        if (ImGui::Button("Discard")) { audioCaptureDiscard(); ed.sndStatus = "capture discarded"; }
    } else if (ImGui::Button(PH_RECORD "  Record capture")) ed.sndStatus = audioCaptureStart() ? "capturing master output (max 90 s)..." : "audio output not available";
    if (!ed.sndStatus.empty()) textC(DIM, ed.sndStatus.c_str());
    ImGui::Separator();
    ImGui::SetNextItemWidth(160); ImGui::SliderFloat("Preview volume", &ed.sndVol, 0.f, 1.f, "%.2f");
    ImGui::SameLine();
    if (ImGui::Button("Stop all")) { audioStopAll(); ed.sndHandle = -1; ed.sndName.clear(); }
    ImGui::SameLine();
    if (ImGui::Button(PH_ARROW_COUNTER_CLOCKWISE "  Rescan")) sndScan();
    textC(DIM, (std::to_string(diskSounds.size()) + " sounds in audio/, " + std::to_string(audioSoundList().size()) + " decoded (" + std::to_string(audioCacheBytes() >> 10) + " KB)").c_str());
    struct SRow { std::string name; size_t disk = 0, cache = 0; };
    std::map<std::string, SRow> rows;
    for (auto& n : diskSounds) { auto& rw = rows[n]; rw.name = n; std::error_code ec; rw.disk = fs::file_size(fs::path(vfs().projectDir) / "audio" / (n + ".wav"), ec); }
    for (auto& [n, b] : audioSoundList()) { auto& rw = rows[n]; rw.name = n; rw.cache += b; }
    std::vector<SRow> list; for (auto& [k, v] : rows) list.push_back(v);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, cChildBg);
    ImGui::BeginChild("sndlist", {0, 0}, true);
    ImGuiListClipper cl; cl.Begin((int)list.size());
    while (cl.Step()) for (int i = cl.DisplayStart; i < cl.DisplayEnd; i++) {
        auto& rw = list[i];
        ImGui::PushID(i);
        if (ImGui::SmallButton(PH_PLAY "")) { if (ed.sndHandle >= 0) audioStop(ed.sndHandle); ed.sndHandle = audioPlay(rw.name, ed.sndVol, 1.f); ed.sndName = rw.name; }
        ImGui::SameLine();
        if (ed.sndName == rw.name && ed.sndHandle >= 0) { if (ImGui::SmallButton(PH_STOP "")) { audioStop(ed.sndHandle); ed.sndHandle = -1; ed.sndName.clear(); } ImGui::SameLine(); }
        ImGui::Text("%s", rw.name.c_str()); ImGui::SameLine(300);
        textC(DIM, (std::to_string(rw.disk >> 10) + " KB" + (rw.cache ? ", decoded" : "")).c_str());
        ImGui::PopID();
    }
    ImGui::EndChild(); ImGui::PopStyleColor();
    ImGui::End();
}

// ---- Batch FF: input recording / replay (editor face) -------------------------------------
static void ffWin() {
    if (ed.ffProbe) {
        ed.ffProbe = false;
        ffStartRecord();
        Input tin{}; tin.move = {1, 0}; tin.look = {.25f, 0}; tin.down = B_FIRE; ffTick(tin, .1f);
        tin.move = {0, 1}; tin.down = B_FIRE | B_JUMP; tin.touches.push_back({7, 0, {10, 20}, {1, 1}, {.5f, .5f}}); ffTick(tin, .1f);
        tin.move = {}; tin.look = {}; tin.down = 0; tin.touches.clear(); ffTick(tin, .1f);
        int rec = ffStopRecord();
        std::error_code ec; fs::create_directories(fs::path(vfs().projectDir) / "input", ec);
        bool saved = ffSave("_ffprobe_ff.json");
        int loaded = ffLoad("_ffprobe_ff.json");
        bool rep = ffStartReplay(false);
        Input rin{}; ffTick(rin, .05f); float m0 = rin.move.x; uint32_t d0 = rin.down;
        ffTick(rin, .12f); float m1y = rin.move.y; uint32_t d1 = rin.down; int nt = (int)rin.touches.size();
        ffStopReplay();
        bool ok = rec == 3 && saved && loaded == 3 && rep && m0 == 1.f && d0 == (uint32_t)B_FIRE && m1y == 1.f && d1 == (uint32_t)(B_FIRE | B_JUMP) && nt == 1;
        LOGI("FFPROBE rec=%d saved=%d loaded=%d replay=%d m0=%.2f d0=%u m1y=%.2f d1=%u touches=%d ok=%d", rec, (int)saved, loaded, (int)rep, m0, d0, m1y, d1, nt, (int)ok);
        fs::remove(fs::path(vfs().projectDir) / "_ffprobe_ff.json", ec);
    }
    if (!ed.showFF) return;
    ImGui::SetNextWindowSize({520, 300}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_RECORD "  Input Recorder###ffrec", &ed.showFF)) { ImGui::End(); return; }
    if (ffIsRecording()) ImGui::Text("Recording... %d frames (%.1f s)", ffFrames(), ffSeconds());
    else if (ffIsReplaying()) ImGui::Text("Replaying frame %d/%d (%.2f / %.1f s)", ffPlayIndex() + 1, ffFrames(), ffPlayhead(), ffSeconds());
    else if (ffFrames()) ImGui::Text("Loaded: %d frames, %.1f s", ffFrames(), ffSeconds());
    else textC(DIM, "No recording. Press Play, then Record: every frame's game input is captured.");
    if (!world.playing && !ffIsRecording() && !ffIsReplaying()) { ImGui::PushTextWrapPos(0); textC(DIM, "Tip: recording captures the input the game consumes - use Play mode. Replay overrides devices; blackplayer --ffplay <path> replays from the CLI."); ImGui::PopTextWrapPos(); }
    ImGui::SetNextItemWidth(300); ImGui::InputText("##ffp", ed.ffPath, sizeof ed.ffPath);
    ImGui::SameLine();
    if (ffIsRecording()) { if (ImGui::Button("Stop")) { int n = ffStopRecord(); ed.ffStatus = "recorded " + std::to_string(n) + " frames"; } }
    else if (ImGui::Button(PH_RECORD "  Record")) { ffStartRecord(); ed.ffStatus = "recording..."; }
    if (ImGui::Button("Save")) { std::error_code ec; auto dst = fs::path(vfs().projectDir) / fs::path(ed.ffPath); fs::create_directories(dst.parent_path(), ec); ed.ffStatus = ffSave(ed.ffPath) ? "saved " : "save failed: "; if (ed.ffStatus == "saved ") ed.ffStatus += ed.ffPath; }
    ImGui::SameLine();
    if (ImGui::Button("Load")) { int n = ffLoad(ed.ffPath); ed.ffStatus = n ? ("loaded " + std::to_string(n) + " frames") : "load failed (no such recording)"; }
    ImGui::SameLine();
    if (ffIsReplaying()) { if (ImGui::Button("Stop replay")) ffStopReplay(); }
    else if (ImGui::Button(PH_PLAY "  Replay")) ed.ffStatus = ffStartReplay(ed.ffLoop) ? "replaying" : "nothing to replay (load first)";
    ImGui::SameLine(); ImGui::Checkbox("Loop", &ed.ffLoop);
    if (!ed.ffStatus.empty()) textC(DIM, ed.ffStatus.c_str());
    ImGui::End();
}

// ---- Batch FG: SpringFX editor window (groups/presets/colliders/bake/export) ----
static void sprCommit(CSprings& sp) { sp.fxGroups = springsSerialize(sp); if (sp.fxGroups.size() > 200000) sp.fxGroups.resize(200000); }
static void sprApplyPreset(CSprings::Group& g, int pr) { /* 0 Hair, 1 Breast, 2 Tail, 3 Soft, 4 Stiff */
    struct P { float stif, damp, grav, rad, wind, fo, lim, loc; int it, sb; bool sc; } prs[5] = {{.35f, 5, 1, .02f, .6f, .2f, 120, 0, 2, 2, false}, {.25f, 6, 1, .03f, 0, .35f, 140, 0, 2, 2, false}, {.5f, 6, .8f, .03f, .3f, .5f, 160, 0, 2, 2, true}, {.65f, 8, 1, .015f, .2f, 0, 180, 0, 2, 2, false}, {.15f, 3, 1.4f, .02f, 0, .1f, 90, 0, 3, 3, false}};
    auto& q = prs[std::clamp(pr, 0, 4)]; g.stiffness = q.stif; g.damping = q.damp; g.gravity = q.grav; g.radius = q.rad; g.wind = q.wind; g.falloff = q.fo; g.limit = q.lim; g.loc = q.loc; g.iters = q.it; g.subs = q.sb; g.selfCol = q.sc; g.blend = 1; }
static bool sprBakeTick(float dt) {
    if (!ed.sprBakeRec) return false;
    Entity* e = ed.sprBakeEnt >= 0 ? world.get(ed.sprBakeEnt) : nullptr;
    auto* a = e ? e->get<CAnimator>() : nullptr; auto* sp = e ? e->get<CSprings>() : nullptr; auto* mo = e ? e->get<CModel>() : nullptr;
    auto* m = mo ? renderer.model(mo->path) : nullptr;
    if (!e || !a || !sp || !m) { ed.sprBakeRec = false; if (a) a->rootBump = {}; return false; }
    float step = 1.f / std::max(1, ed.sprBakeFps);
    float t = ed.sprBumpT;
    static std::string savedGraph; static bool graphSwapped = false;
    if (ed.sprBakeJoints.empty() && ed.fhSprUseClip && ed.fhSprClip[0] && !graphSwapped) { savedGraph = a->g.dump(); a->g = json{{"start", "S"}, {"states", json::array({json{{"name", "S"}, {"clip", ed.fhSprClip}, {"speed", 1.f}}})}}; a->loaded = ""; a->ctrlCur = ""; a->ctrlT = 0; graphSwapped = true; }
    a->rootBump = graphSwapped ? vec3{} : vec3{std::sin(t * 2.2f) * .06f, std::sin(t * 3.1f) * .025f, std::cos(t * 1.7f) * .06f};
    world.animate(*e, step);
    ed.sprBumpT += step; ed.sprBakeT += dt > 0 ? dt : step;
    if (ed.sprBakeJoints.empty()) { std::vector<char> seen(m->joints.size(), 0); for (auto& r : sp->rt) if (!r.pinned && r.joint >= 0 && r.joint < (int)seen.size() && !seen[r.joint]) { seen[r.joint] = 1; ed.sprBakeJoints.push_back(r.joint); } }
    int pre = ed.sprPreRoll ? ed.sprBakeFps / 2 : 0;
    int tick = (int)std::llround(ed.sprBumpT / step) - 1;
    if (tick >= pre && !ed.sprBakeJoints.empty() && (int)a->local.size() == (int)m->joints.size()) {
        int nj = (int)m->joints.size(); std::vector<quat> G(nj); std::vector<char> done(nj, 0);
        std::function<quat(int)> glob = [&](int j) -> quat { if (done[j]) return G[j]; int par = m->joints[j].parent; quat q = normalize(a->local[j]); G[j] = (par >= 0 && par < nj && par != j) ? normalize(glob(par) * q) : q; done[j] = 1; return G[j]; };
        for (int j : ed.sprBakeJoints) ed.sprBakeOut.push_back(glob(j));
    }
    if (tick >= pre + ed.sprBakeFrames - 1) {
        a->rootBump = {};
        if (graphSwapped) { try { a->g = json::parse(savedGraph); } catch (...) { a->g = json::object(); } a->loaded = ""; a->ctrlCur = ""; graphSwapped = false; }
        json bj; bj["fps"] = ed.sprBakeFps; bj["bones"] = json::array(); bj["frames"] = json::array();
        for (int j : ed.sprBakeJoints) bj["bones"].push_back(m->joints[j].name);
        int nb2 = std::max(1, (int)ed.sprBakeJoints.size());
        for (size_t fi = 0; fi + nb2 <= ed.sprBakeOut.size(); fi += nb2) { json fr = json::array(); for (int bi = 0; bi < nb2; bi++) { quat q = ed.sprBakeOut[fi + bi]; fr.push_back(q.x); fr.push_back(q.y); fr.push_back(q.z); fr.push_back(q.w); } bj["frames"].push_back(fr); }
        sp->fxBaked = bj.dump(); sp->bakeT = 0; ed.dirty = true; ed.sprBakeRec = false;
        ed.sprStatus = "baked " + std::to_string(bj["frames"].size()) + " frames x " + std::to_string(ed.sprBakeJoints.size()) + " bones";
    }
    return ed.sprBakeRec;
}
static void sprProbeTick() {
    if (!ed.sprProbe || ed.sprProbeStage >= 2) return;
    if (ed.sprProbeStage == 0) {
        Entity* best = nullptr;
        for (auto& e2 : world.ents) if (e2 && e2->get<CModel>() && e2->get<CAnimator>()) { auto* mo2 = e2->get<CModel>(); auto* mm2 = renderer.model(mo2->path); if (mm2 && mm2->joints.size() > 8) { best = e2.get(); break; } }
        if (!best) { LOGI("[sprprobe] no skinned entity"); ed.sprProbeStage = 2; return; }
        auto* mo = best->get<CModel>(); auto* mm = renderer.model(mo->path);
        if (!best->get<CSprings>()) best->add<CSprings>(); auto& sp = *best->get<CSprings>(); springsParse(sp);
        int nj = (int)mm->joints.size(); std::vector<int> kids2(nj, 0); for (int j = 0; j < nj; j++) { int par = mm->joints[j].parent; if (par >= 0 && par < nj) kids2[par]++; }
        int rootJ = -1; const char* pref[] = {"Hair", "Breast", "Skirt", "Scarf", "Tie", "Head"};
        for (auto* pfx : pref) { for (int j = 0; j < nj; j++) if (std::string(mm->joints[j].name).find(pfx) != std::string::npos && kids2[j] > 0) { rootJ = j; break; } if (rootJ >= 0) break; }
        if (rootJ < 0) { int mx = -1; for (int j = 0; j < nj; j++) if (kids2[j] > mx) { mx = kids2[j]; rootJ = j; } }
        CSprings::Group g; g.name = "Probe"; g.roots = mm->joints[rootJ].name; sprApplyPreset(g, 0); g.wind = 1.2f; g.gravity = 1.4f; g.stiffness = .3f;
        sp.groups = {g}; sp.colliders.clear(); sprCommit(sp);
        ed.sprSelEnt = best->id; ed.showSprings = true;
        ed.sprBakeEnt = best->id; ed.sprBakeT = 0; ed.sprBumpT = 0; ed.sprBakeFps = 60; ed.sprBakeFrames = 72; ed.sprBakeOut.clear(); ed.sprBakeJoints.clear(); ed.sprPreRoll = true; ed.sprBakeRec = true;
        ed.sprProbeStage = 1; LOGI("[sprprobe] baking ent=%d root=%s", best->id, g.roots.c_str());
        return;
    }
    if (ed.sprProbeStage == 1 && !ed.sprBakeRec) {
        Entity* e = world.get(ed.sprBakeEnt); bool ok = false; int nf = 0, nb2 = 0;
        if (e && e->get<CSprings>()) { auto& sp = *e->get<CSprings>(); try { json bj = json::parse(sp.fxBaked); nf = (int)bj["frames"].size(); nb2 = (int)bj["bones"].size(); ok = nf >= 70 && nb2 > 0; } catch (...) {} }
        LOGI("[sprprobe] frames=%d bones=%d ok=%d", nf, nb2, ok ? 1 : 0);
        ed.sprProbeStage = 2;
    }
}
static Entity* sprTargetEnt() { if (ed.sprSelEnt >= 0) { if (auto* e = world.get(ed.sprSelEnt)) if (e->get<CSprings>()) return e; } if (!ed.sel.empty()) { if (auto* e = world.get(ed.sel[0])) if (e->get<CSprings>()) return e; } for (auto& e2 : world.ents) if (e2 && e2->get<CSprings>()) return e2.get(); return nullptr; }
static void springsWin() {
    if (!ed.showSprings) return;
    ImGui::SetNextWindowSize({460, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("SpringFX (Springs)", &ed.showSprings)) { ImGui::End(); return; }
    Entity* entp = sprTargetEnt();
    if (!entp) { ImGui::TextDisabled("Select an entity with a Spring Bones component."); ImGui::End(); return; }
    auto* sp0 = entp->get<CSprings>();
    if (ed.sprSelEnt != entp->id) { ed.sprSelEnt = entp->id; ed.sprSelGroup = -1; ed.sprPreRoll = true; }
    springsParse(*sp0);
    Entity& ent = *entp; CSprings& sp = *sp0;
    ImGui::Text("%s", ent.name.c_str()); ImGui::SameLine(); ImGui::TextDisabled("Entity #%d", ent.id);
    if (!sp.fxGroups.empty()) { ImGui::SameLine(); if (ImGui::SmallButton("Reset to legacy")) { sp.fxGroups.clear(); sp.fxBaked.clear(); ed.dirty = true; } }
    bool committing = false;
    ImGui::SeparatorText("Groups");
    for (int gi = 0; gi < (int)sp.groups.size(); gi++) {
        auto& g = sp.groups[gi];
        ImGui::PushID(gi);
        if (ImGui::Selectable(g.name.c_str(), ed.sprSelGroup == gi)) { ed.sprSelGroup = gi; }
        ImGui::SameLine(); if (ImGui::SmallButton("X")) { sp.groups.erase(sp.groups.begin() + gi); committing = true; ed.sprSelGroup = -1; ImGui::PopID(); break; }
        if (ed.sprSelGroup == gi) {
            char nb[64]; snprintf(nb, 64, "%s", g.name.c_str()); if (ImGui::InputText("Name", nb, 64)) { g.name = nb; committing = true; }
            ImGui::Checkbox("Enabled", &g.enabled); committing |= ImGui::IsItemActive() || ImGui::IsItemDeactivatedAfterEdit();
            { std::string rb = g.roots; char rb2[256]; snprintf(rb2, 256, "%s", rb.c_str()); if (ImGui::InputText("Roots (comma list)", rb2, 256)) { g.roots = rb2; committing = true; } }
            const char* prn[] = {"Hair", "Breast", "Tail", "Soft body", "Stiff"}; if (ImGui::Combo("Preset", &ed.sprPreset, prn, 5)) { sprApplyPreset(g, ed.sprPreset); committing = true; }
            if (ImGui::Button("Apply preset")) { sprApplyPreset(g, ed.sprPreset); committing = true; }
            ImGui::SameLine(); if (ImGui::SmallButton("Hair roots")) { g.roots = "Head,Hair"; committing = true; }
            ImGui::SameLine(); if (ImGui::SmallButton("Breast roots")) { g.roots = "Breast_L,Breast_R"; committing = true; }
            ImGui::SameLine(); if (ImGui::SmallButton("Skirt roots")) { g.roots = "Skirt_Front,Skirt_Back"; committing = true; }
            auto sl = [&](const char* lb, float& fv, float lo, float hi, const char* fmt) { if (ImGui::SliderFloat(lb, &fv, lo, hi, fmt)) committing = true; };
            sl("Stiffness", g.stiffness, 0, 1, "%.3f"); sl("Damping", g.damping, 0, 40, "%.1f"); sl("Gravity", g.gravity, 0, 3, "%.2f");
            sl("Radius (self-col)", g.radius, 0, .1f, "%.3f"); sl("Wind", g.wind, -3, 3, "%.2f"); sl("Chain falloff", g.falloff, 0, 1, "%.2f");
            sl("Blend weight", g.blend, 0, 1, "%.2f"); sl("Angular limit (deg)", g.limit, 10, 180, "%.0f"); sl("Location spring", g.loc, 0, 1, "%.2f");
            int iv; iv = g.iters; if (ImGui::SliderInt("Solver iterations", &iv, 1, 8)) { g.iters = iv; committing = true; }
            iv = g.subs; if (ImGui::SliderInt("Substeps", &iv, 1, 8)) { g.subs = iv; committing = true; }
            if (ImGui::Checkbox("Self-collision", &g.selfCol)) committing = true;
            ImGui::SeparatorText("Add root bone");
            if (!ent.get<CModel>()) { ImGui::TextDisabled("entity has no model"); }
            else {
                auto* mo = ent.get<CModel>(); auto* mm = renderer.model(mo->path);
                if (mm) { ImGui::InputText("Joint name", ed.sprRootBuf, 128); ImGui::SameLine(); if (ImGui::Button("Add root")) { int j = mm->joint(ed.sprRootBuf); if (j >= 0) { if (!g.roots.empty()) g.roots += ","; g.roots += mm->joints[j].name; committing = true; ed.sprStatus = "added " + std::string(mm->joints[j].name); } else ed.sprStatus = "joint not found"; } }
                ImGui::TextDisabled("chain bones follow the hierarchy below each root");
            }
        }
        ImGui::PopID();
    }
    ImGui::InputText("New group", ed.sprNewBuf, 64); ImGui::SameLine();
    if (ImGui::Button("Add group")) { CSprings::Group g; if (ed.sprNewBuf[0]) g.name = ed.sprNewBuf; springsParse(sp); /* refill caches before append */ sp.groups.push_back(g); committing = true; ed.sprSelGroup = (int)sp.groups.size() - 1; }
    if (ImGui::Button("Auto chains from hair cards")) {
        auto* mo = ent.get<CModel>(); auto* mm = mo ? renderer.model(mo->path) : nullptr;
        if (!mm) ed.sprStatus = "no model";
        else {
            springsParse(sp);
            std::vector<std::string> cardNames;
            int nj2 = (int)mm->joints.size();
            for (auto& sb : mm->mesh.subs) {
                const char* mn = (sb.mat < mm->matDesc.size()) ? mm->matDesc[sb.mat].name : "";
                uint32_t shd = (sb.mat < mm->matDesc.size()) ? mm->matDesc[sb.mat].shading : 0;
                std::string lmn = mn; for (auto& ch : lmn) ch = (char)std::tolower((unsigned char)ch);
                bool isCard = shd == SH_HAIR || lmn.find("hair") != std::string::npos || lmn.find("card") != std::string::npos;
                if (!isCard) continue;
                std::vector<float> wsum(nj2, 0.f);
                uint32_t f0 = sb.first[0], c0 = sb.count[0];
                for (uint32_t ii = f0; ii < f0 + c0 && ii < mm->mesh.cpuI.size(); ii++) {
                    uint32_t vi = mm->mesh.cpuI[ii]; if (vi >= mm->mesh.cpuV.size()) continue;
                    const Vertex& v = mm->mesh.cpuV[vi]; float tw = 0; for (int k = 0; k < 4; k++) tw += v.w[k];
                    if (tw <= 0) continue;
                    for (int k = 0; k < 4; k++) if (v.j[k] < nj2 && v.w[k]) wsum[v.j[k]] += v.w[k] / tw;
                }
                std::vector<std::pair<float, int>> ranked;
                for (int j = 0; j < nj2; j++) if (wsum[j] > .001f) ranked.push_back({wsum[j], j});
                std::sort(ranked.begin(), ranked.end(), [](const std::pair<float, int>& a2, const std::pair<float, int>& b2) { return a2.first > b2.first; });
                for (int ri = 0; ri < (int)std::min(4, (int)ranked.size()); ri++) {
                    std::string jn = mm->joints[ranked[ri].second].name;
                    if (jn == "Hips" || jn == "Spine" || jn == "Root" || jn == "Spine1" || jn == "Spine2") continue;
                    if (std::find(cardNames.begin(), cardNames.end(), jn) == cardNames.end()) cardNames.push_back(jn);
                }
            }
            if (!cardNames.empty()) {
                CSprings::Group g; g.name = "Hair cards"; sprApplyPreset(g, 0); g.roots = "";
                for (size_t i = 0; i < cardNames.size(); i++) { if (i) g.roots += ","; g.roots += cardNames[i]; }
                g.selfCol = true;
                sp.groups.push_back(g); committing = true;
                ed.sprStatus = "hair-card chains -> " + std::to_string(cardNames.size()) + " roots (" + g.roots + ")";
            } else ed.sprStatus = "no hair/card submeshes found";
        }
    }
    ImGui::SeparatorText("Colliders");
    for (int ci = 0; ci < (int)sp.colliders.size(); ci++) {
        auto& c = sp.colliders[ci]; ImGui::PushID(1000 + ci);
        const char* cn[] = {"Sphere", "Capsule", "Plane"}; ImGui::SetNextItemWidth(90); int ty = c.type; if (ImGui::Combo("Type", &ty, cn, 3)) { c.type = ty; committing = true; }
        ImGui::SameLine(); char cb[64]; snprintf(cb, 64, "%s", c.bone.c_str()); ImGui::SetNextItemWidth(120); if (ImGui::InputText("Bone", cb, 64)) { c.bone = cb; committing = true; }
        if (c.type == 1) { ImGui::SameLine(); char cb2[64]; snprintf(cb2, 64, "%s", c.bone2.c_str()); ImGui::SetNextItemWidth(120); if (ImGui::InputText("Bone2", cb2, 64)) { c.bone2 = cb2; committing = true; } }
        ImGui::SameLine(); if (ImGui::SliderFloat("Rad", &c.rad, 0, 1, "%.2f")) committing = true;
        ImGui::SameLine(); if (ImGui::SmallButton("X")) { sp.colliders.erase(sp.colliders.begin() + ci); committing = true; ImGui::PopID(); break; }
        ImGui::PopID();
    }
    if (ImGui::Button("Add sphere collider")) { CSprings::Collider c; c.type = 0; c.bone = "Hips"; c.off = {0, 0, 0}; c.rad = .18f; sp.colliders.push_back(c); committing = true; }
    ImGui::SameLine(); if (ImGui::SmallButton("Capsule")) { CSprings::Collider c; c.type = 1; c.bone = "Hips"; c.bone2 = "Spine"; c.rad = .12f; sp.colliders.push_back(c); committing = true; }
    ImGui::SameLine(); if (ImGui::SmallButton("Plane")) { CSprings::Collider c; c.type = 2; c.bone = "Hips"; c.nrm = {0, 1, 0}; c.rad = 0; sp.colliders.push_back(c); committing = true; }
    ImGui::SeparatorText("Bake springs");
    ImGui::SliderFloat("Seconds", &ed.sprBakeSecs, .5f, 6, "%.2f");
    ImGui::Checkbox("Loop", &ed.sprLoop); ImGui::SameLine(); ImGui::Checkbox("Pre-roll 0.5s settle", &ed.sprPreRoll);
    ImGui::RadioButton("Excitation: root bump", &ed.fhSprExc, 0); ImGui::SameLine(); ImGui::RadioButton("Excitation: clip", &ed.fhSprExc, 1);
    if (ed.fhSprExc == 1) { ed.fhSprUseClip = true; ImGui::InputText("Clip name", ed.fhSprClip, 128); ImGui::TextDisabled("animator graph swaps to this clip during bake, then restores"); } else ed.fhSprUseClip = false;
    if (ImGui::Button("Bake to keyframes")) {
        sprCommit(sp);
        int fps = 60, nf = (int)std::round(ed.sprBakeSecs * fps);
        ed.sprBakeEnt = ent.id; ed.sprBakeT = 0; ed.sprBumpT = 0; ed.sprBakeFps = fps; ed.sprBakeFrames = nf; ed.sprBakeOut.clear(); ed.sprBakeJoints.clear();
        ed.sprBakeRec = true; ed.sprStatus = "baking " + std::to_string(nf) + " frames...";
    }
    if (ImGui::Button("Clear baked")) { sp.fxBaked.clear(); ed.dirty = true; ed.sprStatus = "baked cleared"; }
    if (ImGui::Button("Export PhysBones JSON")) {
        springsParse(sp);
        json j; j["version"] = 1; j["groups"] = json::array(); j["colliders"] = json::array();
        for (auto& g : sp.groups) { json o; o["name"] = g.name; o["enabled"] = g.enabled; o["roots"] = g.roots; o["stiffness"] = g.stiffness; o["damping"] = g.damping; o["gravity"] = g.gravity; o["radius"] = g.radius; o["wind"] = g.wind; o["falloff"] = g.falloff; o["limit"] = g.limit; o["blend"] = g.blend; j["groups"].push_back(o); }
        for (auto& c : sp.colliders) { json o; o["type"] = c.type; o["bone"] = c.bone; o["bone2"] = c.bone2; o["rad"] = c.rad; o["off"] = {c.off.x, c.off.y, c.off.z}; o["off2"] = {c.off2.x, c.off2.y, c.off2.z}; o["nrm"] = {c.nrm.x, c.nrm.y, c.nrm.z}; j["colliders"].push_back(o); }
        std::string path = "springfx/" + ent.name + ".physbones.json";
        std::error_code ec2; fs::create_directories(fs::path(path).parent_path(), ec2);
        std::ofstream out("content/" + path); out << j.dump(2);
        if (out) { ed.sprStatus = "wrote content/" + path; }
        else ed.sprStatus = "export failed";
        commit();
    }
    if (committing) { sprCommit(sp); ed.dirty = true; }
    if (!ed.sprStatus.empty()) ImGui::TextWrapped("%s", ed.sprStatus.c_str());
    ImGui::End();
}

// ---- Batch FH: mega-batch editor windows ---------------------------------------------------
static std::string fhRun(const std::string& cmd) {
    std::string out;
#if defined(_WIN32)
    FILE* f = _popen((cmd + " 2>&1").c_str(), "r");
#else
    FILE* f = popen((cmd + " 2>&1").c_str(), "r");
#endif
    if (!f) return "(failed to run: " + cmd + ")";
    char buf[512]; while (fgets(buf, sizeof buf, f)) out += buf;
#if defined(_WIN32)
    _pclose(f);
#else
    pclose(f);
#endif
    return out.empty() ? "(no output)" : out;
}
static void fhSelectFile(const char* which) { snprintf(ed.fhFilePickTarget, 8, "%s", which); ed.fhFilePick = true; }
static const char* fhTargetBuf() {
    if (!strcmp(ed.fhFilePickTarget, "height")) return ed.fhHeightPath;
    if (!strcmp(ed.fhFilePickTarget, "img")) return ed.fhImgPath;
    if (!strcmp(ed.fhFilePickTarget, "fluid")) return ed.fhFluidGraph;
    return ed.fhHeightPath;
}
static void fhSetPicked(const std::string& rel) {
    if (!strcmp(ed.fhFilePickTarget, "height")) snprintf(ed.fhHeightPath, 192, "%s", rel.c_str());
    else if (!strcmp(ed.fhFilePickTarget, "img")) snprintf(ed.fhImgPath, 192, "%s", rel.c_str());
    else if (!strcmp(ed.fhFilePickTarget, "fluid")) snprintf(ed.fhFluidGraph, 128, "%s", rel.c_str());
}
static void fhFilePickerWin() {
    static bool open = false;
    if (ed.fhFilePick) { ImGui::OpenPopup("fhFilePicker"); ed.fhFilePick = false; open = true; }
    if (!open) return;
    ImGui::SetNextWindowSize({520, 420}, ImGuiCond_FirstUseEver);
    if (ImGui::BeginPopupModal("fhFilePicker", &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::Text("Pick a file under content/  (target: %s)", ed.fhFilePickTarget);
        ImGui::SetNextItemWidth(200); ImGui::InputTextWithHint("##fflt", "Extension filter (.png)", ed.fhFileFilter, 64);
        std::string root = vfs().projectDir + "/content";
        std::string dirFull = ed.fhFileDir.empty() ? root : root + "/" + ed.fhFileDir;
        std::vector<std::pair<std::string, bool>> ents2;
        std::error_code ec;
        if (!ed.fhFileDir.empty() && ImGui::Selectable("..")) ed.fhFileDir = ed.fhFileDir.find('/') != std::string::npos ? ed.fhFileDir.substr(0, ed.fhFileDir.rfind('/')) : "";
        for (auto& de : fs::directory_iterator(dirFull, ec)) {
            std::string nm = de.path().filename().string();
            bool isdir = de.is_directory(ec);
            if (!isdir && ed.fhFileFilter[0] && nm.find(ed.fhFileFilter) == std::string::npos) continue;
            ents2.push_back({nm, isdir});
        }
        std::sort(ents2.begin(), ents2.end(), [](auto& a, auto& b2) { return a.second != b2.second ? a.second > b2.second : a.first < b2.first; });
        for (auto& [nm, isdir] : ents2) {
            ImGui::PushID(nm.c_str());
            if (ImGui::Selectable(isdir ? (nm + "/").c_str() : nm.c_str())) {
                std::string rel = ed.fhFileDir.empty() ? nm : ed.fhFileDir + "/" + nm;
                if (isdir) ed.fhFileDir = rel;
                else { fhSetPicked(rel); ed.fhStatus = "picked " + rel; open = false; ImGui::CloseCurrentPopup(); }
            }
            ImGui::PopID();
        }
        if (ImGui::Button("Cancel")) { open = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}
static PxImg fhRenderTitle() {
    PxImg out;
    ImFont* font = ImGui::GetFont();
    if (!font || !ed.fhTitleText[0]) return out;
    ImFontBaked* baked = font->GetFontBaked(ed.fhTitleSize);
    if (!baked) return out;
    float scale = ed.fhTitleSize / std::max(1.f, baked->Size);
    float tw = 0; for (const char* c = ed.fhTitleText; *c; c++) { ImWchar cp = (ImWchar)(unsigned char)*c; auto* g = baked->FindGlyph(cp); tw += (g ? g->AdvanceX : baked->Size * .5f) * scale; }
    if (tw < 1) return out;
    int W = (int)(tw + ed.fhTitleGlow * 4 + 24), H = (int)(ed.fhTitleSize * 1.7f + ed.fhTitleGlow * 4 + 16);
    out.w = W; out.h = H; out.px.assign((size_t)W * H * 4, 0);
    int aw = 0, ah = 0, abpp = 0; ImFontAtlas* fat = font->OwnerAtlas; if (!fat) return out; unsigned char* atlas = nullptr; fat->GetTexDataAsAlpha8(&atlas, &aw, &ah, &abpp);
    if (!atlas || !aw || !ah) return out;
    std::vector<float> alpha((size_t)W * H, 0.f);
    float x0 = ed.fhTitleGlow * 2 + 12, y0 = ed.fhTitleGlow * 2 + ed.fhTitleSize * .45f;
    float cx = x0;
    for (const char* c = ed.fhTitleText; *c; c++) {
        ImWchar cp = (ImWchar)(unsigned char)*c;
        auto* g = baked->FindGlyph(cp);
        if (!g) { cx += baked->Size * .5f * scale; continue; }
        int gx0 = (int)(g->U0 * aw), gy0 = (int)(g->V0 * ah), gx1 = (int)(g->U1 * aw), gy1 = (int)(g->V1 * ah);
        int dx = (int)(cx + g->X0 * scale), dy = (int)(y0 + g->Y0 * scale);
        for (int y = gy0; y < gy1; y++) for (int x = gx0; x < gx1; x++) {
            int ox = dx + (x - gx0), oy = dy + (y - gy0);
            if (ox < 0 || oy < 0 || ox >= W || oy >= H) continue;
            alpha[(size_t)oy * W + ox] = std::max(alpha[(size_t)oy * W + ox], atlas[(size_t)y * aw + x] / 255.f);
        }
        cx += g->AdvanceX * scale;
    }
    auto at2 = [&](int x, int y) -> float { return (x < 0 || y < 0 || x >= W || y >= H) ? 0.f : alpha[(size_t)y * W + x]; };
    auto put = [&](int x, int y, float r, float g2, float b, float a) {
        if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
        uint8_t* p = &out.px[((size_t)y * W + x) * 4];
        float ia = 1.f - a;
        p[0] = (uint8_t)std::clamp(p[0] * ia + r * 255.f * a, 0.f, 255.f);
        p[1] = (uint8_t)std::clamp(p[1] * ia + g2 * 255.f * a, 0.f, 255.f);
        p[2] = (uint8_t)std::clamp(p[2] * ia + b * 255.f * a, 0.f, 255.f);
        p[3] = (uint8_t)std::clamp(p[3] + a * 255.f * (1.f - p[3] / 255.f), 0.f, 255.f);
    };
    int R = std::clamp((int)ed.fhTitleGlow, 0, 60), BV = std::clamp((int)std::lround(ed.fhTitleBevel), 0, 6);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        float a = at2(x, y);
        if (R > 0) { float gsum = 0; int cnt = 0; for (int oy = -R; oy <= R; oy += std::max(1, R / 3)) for (int ox = -R; ox <= R; ox += std::max(1, R / 3)) { gsum += at2(x + ox, y + oy); cnt++; } put(x, y, ed.fhTitleTop[0], ed.fhTitleTop[1], ed.fhTitleTop[2], (gsum / std::max(1, cnt)) * .55f); }
        if (a <= 0) continue;
        if (BV > 0) { put(x + BV, y + BV, 0, 0, 0, a * .45f); put(x - BV, y - BV, 1, 1, 1, a * .35f); }
        put(x + 3, y + 4, .02f, .02f, .03f, a * .5f);
        float ty = H > 1 ? y / float(H - 1) : 0;
        float cr = ed.fhTitleGrad ? ed.fhTitleTop[0] + (ed.fhTitleBot[0] - ed.fhTitleTop[0]) * ty : ed.fhTitleTop[0];
        float cg = ed.fhTitleGrad ? ed.fhTitleTop[1] + (ed.fhTitleBot[1] - ed.fhTitleTop[1]) * ty : ed.fhTitleTop[1];
        float cb = ed.fhTitleGrad ? ed.fhTitleTop[2] + (ed.fhTitleBot[2] - ed.fhTitleTop[2]) * ty : ed.fhTitleTop[2];
        put(x, y, cr, cg, cb, a);
    }
    if (ed.fhTitleFlare > 0) {
        float fx = W * .72f, fy = H * .3f;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            float dd = std::sqrtf(float((x - fx) * (x - fx) + (y - fy) * (y - fy)));
            float core = std::exp(-dd * dd / (2 * 26.f * 26.f));
            float streak = std::exp(-std::fabs(y - fy) / 2.2f) * std::exp(-std::fabs(x - fx) / (W * .42f));
            float halo = std::exp(-dd / (W * .16f + 1)) * .35f;
            float v = (core + streak * .6f + halo) * ed.fhTitleFlare;
            put(x, y, 1.f, .92f, .7f, std::clamp(v, 0.f, 1.f) * .8f);
        }
    }
    return out;
}
static void titleWin() {
    if (!ed.showTitle) return;
    ImGui::SetNextWindowSize({520, 560}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_SPARKLE "  Title Designer###title", &ed.showTitle)) { ImGui::End(); return; }
    ImGui::InputText("Text", ed.fhTitleText, 128);
    ImGui::SliderFloat("Size (px)", &ed.fhTitleSize, 24, 220, "%.0f");
    ImGui::SliderFloat("Bevel (px)", &ed.fhTitleBevel, 0, 6, "%.1f");
    ImGui::SliderFloat("Glow radius", &ed.fhTitleGlow, 0, 60, "%.0f");
    ImGui::SliderFloat("Lens flare", &ed.fhTitleFlare, 0, 2, "%.2f");
    ImGui::Checkbox("Vertical gradient", &ed.fhTitleGrad);
    ImGui::ColorEdit3("Gradient top", ed.fhTitleTop); ImGui::ColorEdit3("Gradient bottom", ed.fhTitleBot);
    ImGui::InputText("Save as (textures/)", ed.fhTitleFile, 128);
    static ExPrev pv; static bool dirtyPv = true;
    if (ImGui::Button("Render preview")) dirtyPv = true;
    if (dirtyPv) { PxImg im = fhRenderTitle(); if (im.w) exSetPreview(pv, im); dirtyPv = false; }
    if (pv.valid) ImGui::Image(pv.id, {std::min(pv.w * 1.4f, 480.f), std::min(pv.h * 1.4f, 200.f)});
    if (ImGui::Button("Save PNG")) {
        PxImg im = fhRenderTitle();
        std::string rel = std::string("textures/") + ed.fhTitleFile + ".png";
        if (pxSave("content/" + rel, im)) ed.fhStatus = "title saved to content/" + rel;
        else ed.fhStatus = "title save failed";
    }
    ImGui::TextDisabled("Transparent background · text from the UI font atlas");
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void vcWin() {
    if (!ed.showVC) return;
    ImGui::SetNextWindowSize({560, 480}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_GIT_BRANCH "  Version Control###vc", &ed.showVC)) { ImGui::End(); return; }
    const char* tabs[] = {"Git", "SVN"};
    for (int i = 0; i < 2; i++) if (ImGui::Button(tabs[i], ed.fhVcTab == i ? ImVec2(80, 24) : ImVec2(80, 0))) ed.fhVcTab = i;
    std::string root = vfs().projectDir + "/../..";
    std::string tool = ed.fhVcTab == 0 ? "git" : "svn";
    auto run = [&](const std::string& args) { ed.fhVcOut = fhRun("cd \"" + root + "\" && " + tool + " " + args); };
    if (ImGui::Button("Status")) run(ed.fhVcTab == 0 ? "status --porcelain=v1 -b" : "status");
    ImGui::SameLine(); if (ImGui::Button("Log")) run(ed.fhVcTab == 0 ? "log --oneline -15" : "log -l 15");
    ImGui::SameLine(); if (ImGui::Button("Diff (stat)")) run(ed.fhVcTab == 0 ? "diff --stat" : "diff --summarize");
    ImGui::InputTextWithHint("##vcmsg", "Commit message", ed.fhVcMsg, 256);
    if (ImGui::Button("Commit all")) {
        if (ed.fhVcTab == 0) run("add -A && git commit -m \"" + std::string(ed.fhVcMsg[0] ? ed.fhVcMsg : "editor checkpoint") + "\"");
        else run("commit -m \"" + std::string(ed.fhVcMsg[0] ? ed.fhVcMsg : "editor checkpoint") + "\"");
    }
    ImGui::SameLine(); if (ImGui::Button("Pull")) run(ed.fhVcTab == 0 ? "pull" : "update");
    ImGui::SameLine(); if (ImGui::Button("Push / publish")) run(ed.fhVcTab == 0 ? "push" : "commit");
    ImGui::Separator();
    ImGui::TextUnformatted(ed.fhVcOut.empty() ? "(run Status or Log)" : ed.fhVcOut.c_str());
    ImGui::End();
}
static void imgViewWin() {
    if (!ed.showImgView) return;
    ImGui::SetNextWindowSize({640, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_IMAGE "  Image Viewer###imgview", &ed.showImgView)) { ImGui::End(); return; }
    ImGui::InputText("Path (content/)", ed.fhImgPath, 192); ImGui::SameLine(); if (ImGui::Button("Browse")) fhSelectFile("img");
    static ExPrev pv; static std::string loadedFor = "";
    if (ImGui::Button("Load")) loadedFor = ed.fhImgPath;
    if (loadedFor != ed.fhImgPath && !ed.fhImgPath[0]) loadedFor = "";
    if (!loadedFor.empty() && loadedFor != "__done__") { PxImg im = pxLoad(loadedFor); if (im.w) exSetPreview(pv, im); loadedFor = "__done__"; }
    ImGui::SliderFloat("Zoom", &ed.fhImgZoom, .1f, 8, "%.2f");
    if (ImGui::Button("Fit")) ed.fhImgZoom = 1;
    if (pv.valid) {
        float iw = pv.w * ed.fhImgZoom, ih = pv.h * ed.fhImgZoom;
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##imgviewarea", {std::max(iw, 1.f), std::max(ih, 1.f)});
        ImGui::GetWindowDrawList()->AddImage(pv.id, p0, p0 + ImVec2(iw, ih));
        ImGui::TextDisabled("%d x %d px (preview downscaled to 224 wide)", pv.w, pv.h);
    } else ImGui::TextDisabled("Load an image (png/jpg under content/).");
    ImGui::End();
}
static void fontInspWin() {
    if (!ed.showFontInsp) return;
    ImGui::SetNextWindowSize({560, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_TEXT_AA "  Bitmap Font Inspector###fontinsp", &ed.showFontInsp)) { ImGui::End(); return; }
    static std::vector<std::string> fonts; static bool scanned = false;
    static char cellW[32] = "16", cellH[32] = "16", lineH[32] = "18", base[32] = "12"; static std::string curFont, status;
    if (!scanned) { scanned = true; std::error_code ec; std::string root = vfs().projectDir + "/content"; int guard = 0;
        for (auto& de : fs::recursive_directory_iterator(root, ec)) { if (++guard > 6000) break; if (!de.is_regular_file(ec)) continue; std::string p2 = de.path().generic_string(); if (p2.rfind(root, 0) != 0) continue; std::string rel = p2.substr(root.size() + 1); std::string low = rel; for (auto& ch : low) ch = (char)std::tolower((unsigned char)ch); if ((ends(low, ".png") || ends(low, ".json")) && low.find("font") != std::string::npos) fonts.push_back(rel); }
        std::sort(fonts.begin(), fonts.end()); }
    for (auto& f : fonts) { if (ImGui::Selectable(f.c_str(), curFont == f)) { curFont = f; PxImg im = pxLoad(f); static ExPrev pv; if (im.w) exSetPreview(pv, im); } }
    if (fonts.empty()) ImGui::TextDisabled("No font-named png/json under content/.");
    static ExPrev pv2;
    if (!curFont.empty()) {
        PxImg im = pxLoad(curFont);
        if (im.w && ends(curFont, ".png")) exSetPreview(pv2, im);
        if (pv2.valid) ImGui::Image(pv2.id, {(float)pv2.w, (float)pv2.h});
        ImGui::InputText("Cell width", cellW, 32); ImGui::InputText("Cell height", cellH, 32); ImGui::InputText("Line height", lineH, 32); ImGui::InputText("Baseline", base, 32);
        int cw = std::max(1, atoi(cellW)), chh = std::max(1, atoi(cellH));
        if (im.w && ends(curFont, ".png")) ImGui::Text("%d x %d px atlas -> %d x %d cells", im.w, im.h, im.w / cw, im.h / chh);
        if (ImGui::Button("Save metrics")) {
            json j; j["atlas"] = curFont; j["cellW"] = cw; j["cellH"] = chh; j["lineH"] = atoi(lineH); j["baseline"] = atoi(base);
            std::string rel = curFont.substr(0, curFont.rfind('.')) + ".font.json";
            writeText(rel, j.dump(2)); status = "wrote content/" + rel;
        }
        if (!status.empty()) ImGui::Text("%s", status.c_str());
    }
    ImGui::End();
}
static void heightWin() {
    if (!ed.showHeight) return;
    ImGui::SetNextWindowSize({480, 300}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_MOUNTAINS "  Height Import###height", &ed.showHeight)) { ImGui::End(); return; }
    Entity* te = selTerrainEnt();
    if (!te) { ImGui::TextDisabled("Select a terrain entity (or add Terrain component)."); ImGui::End(); return; }
    auto* tc = te->get<CTerrain>();
    ImGui::InputText("Heightmap (content/)", ed.fhHeightPath, 192); ImGui::SameLine(); if (ImGui::Button("Browse")) fhSelectFile("height");
    ImGui::SliderFloat("Height scale (m)", &ed.fhHeightScale, .1f, 100, "%.1f");
    ImGui::SliderFloat("Base height (m)", &ed.fhHeightBase, -50, 50, "%.1f");
    ImGui::Checkbox("Invert", &ed.fhHeightInvert);
    if (ImGui::Button("Import into selected terrain")) {
        PxImg im = pxLoad(ed.fhHeightPath);
        if (!im.w) ed.fhStatus = "could not load " + std::string(ed.fhHeightPath);
        else {
            terrainHeights(*tc);
            int n = (int)std::sqrt((double)tc->h.size());
            if (n * n == (int)tc->h.size() && n > 1) {
                for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
                    float u = x / float(n - 1), v = y / float(n - 1);
                    int sx = std::clamp((int)(u * (im.w - 1)), 0, im.w - 1), sy = std::clamp((int)(v * (im.h - 1)), 0, im.h - 1);
                    float lum = im.px[((size_t)sy * im.w + sx) * 4] / 255.f;
                    if (ed.fhHeightInvert) lum = 1.f - lum;
                    tc->h[(size_t)y * n + x] = ed.fhHeightBase + lum * ed.fhHeightScale;
                }
                terrainEncode(*tc); terrainEnsure(*te, true); ed.dirty = true; commit();
                ed.fhStatus = "imported heightmap into terrain (" + std::to_string(n) + "x" + std::to_string(n) + ")";
            } else ed.fhStatus = "terrain heights not ready";
        }
    }
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void loadingWin() {
    if (!ed.showLoading) return;
    ImGui::SetNextWindowSize({460, 380}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_CIRCLE "  Loading Screen###loading", &ed.showLoading)) { ImGui::End(); return; }
    ImGui::InputText("Title", ed.fhLoadTitle, 128); ImGui::InputText("Subtitle", ed.fhLoadSub, 192);
    ImGui::InputTextMultiline("Tips (one per line)", ed.fhLoadTips, 512, {420, 90});
    ImGui::ColorEdit3("Bar color", ed.fhLoadCol);
    if (ImGui::Button("Save loading.json")) {
        json j; j["title"] = ed.fhLoadTitle; j["subtitle"] = ed.fhLoadSub; j["color"] = {ed.fhLoadCol[0], ed.fhLoadCol[1], ed.fhLoadCol[2]};
        j["tips"] = json::array(); std::string tips = ed.fhLoadTips; size_t at2 = 0;
        while (at2 <= tips.size()) { size_t nl = tips.find('\n', at2); std::string ln = tips.substr(at2, nl == std::string::npos ? std::string::npos : nl - at2); if (!ln.empty()) j["tips"].push_back(ln); if (nl == std::string::npos) break; at2 = nl + 1; }
        writeText("loading.json", j.dump(2)); ed.fhStatus = "wrote content/loading.json";
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        std::string t = readText("loading.json");
        if (!t.empty()) try { json j = json::parse(t); snprintf(ed.fhLoadTitle, 128, "%s", j.value("title", "").c_str()); snprintf(ed.fhLoadSub, 192, "%s", j.value("subtitle", "").c_str()); ed.fhStatus = "loaded content/loading.json"; } catch (...) { ed.fhStatus = "parse failed"; }
    }
    ImGui::Separator(); ImGui::Text("Preview:"); ImGui::Text("%s", ed.fhLoadTitle); ImGui::TextDisabled("%s", ed.fhLoadSub);
    { float pw = 380; ImVec2 p0 = ImGui::GetCursorScreenPos(); auto* dl = ImGui::GetWindowDrawList(); dl->AddRectFilled(p0, {p0.x + pw, p0.y + 14}, IM_COL32(40, 40, 48, 255), 4); dl->AddRectFilled(p0, {p0.x + pw * .62f, p0.y + 14}, IM_COL32(un8(ed.fhLoadCol[0]), un8(ed.fhLoadCol[1]), un8(ed.fhLoadCol[2]), 255), 4); ImGui::Dummy({pw, 18}); }
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void buildRepWin() {
    if (!ed.showBuildRep) return;
    ImGui::SetNextWindowSize({560, 460}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_PACKAGE "  Build Report###buildrep", &ed.showBuildRep)) { ImGui::End(); return; }
    static std::vector<std::tuple<std::string, uint64_t, std::string>> files; static bool scanned = false;
    auto scan = [&]() {
        files.clear(); std::error_code ec;
        std::string binDir = vfs().projectDir + "/../../bin";
        for (auto& de : fs::recursive_directory_iterator(binDir, ec)) { if (!de.is_regular_file(ec)) continue; std::string rel = fs::relative(de.path(), binDir, ec).generic_string(); if (rel.find("plugins") != std::string::npos) continue; files.push_back({rel, de.file_size(ec), ""}); }
        std::sort(files.begin(), files.end());
        scanned = true;
    };
    if (!scanned) scan();
    if (ImGui::Button("Rescan bin/")) scan();
    uint64_t tot = 0;
    ImGui::BeginTable("brep", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg);
    ImGui::TableSetupColumn("Artifact"); ImGui::TableSetupColumn("Size");
    for (auto& [nm, sz, x] : files) { tot += sz; ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(nm.c_str()); ImGui::TableNextColumn(); ImGui::Text("%.2f MB", sz / 1048576.0); }
    ImGui::EndTable();
    ImGui::Text("Total: %.2f MB across %zu artifacts", tot / 1048576.0, files.size());
    ImGui::Separator(); ImGui::Text("Latest CI log tail (build/ci_fg.log if present):");
    { std::ifstream in(vfs().projectDir + "/../../build/ci_fg.log"); std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); if (all.empty()) ImGui::TextDisabled("No CI log found (run tools/ci.sh)."); else { size_t from = all.size() > 2400 ? all.size() - 2400 : 0; ImGui::TextUnformatted(all.substr(from).c_str()); } }
    ImGui::End();
}


// ---- Batch FH part B: animation/render/sim windows + probe -------------------------------
static Model* fhCurModel(Entity*& entOut) { entOut = cur(); if (!entOut) return nullptr; auto* mo = entOut->get<CModel>(); return mo ? renderer.model(mo->path) : nullptr; }
static void animStatsWin() {
    if (!ed.showAnimStats) return;
    ImGui::SetNextWindowSize({560, 420}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_CHART_LINE "  Animation Statistics###animstats", &ed.showAnimStats)) { ImGui::End(); return; }
    Entity* ent = nullptr; auto* m = fhCurModel(ent);
    if (!m) { ImGui::TextDisabled("Select an entity with a Model."); ImGui::End(); return; }
    ImGui::Text("%s — %zu joints, %zu clips", ent->name.c_str(), m->joints.size(), m->clips.size());
    ImGui::Separator();
    ImGui::BeginTable("astats", 5, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg);
    ImGui::TableSetupColumn("Clip"); ImGui::TableSetupColumn("Duration"); ImGui::TableSetupColumn("Frames"); ImGui::TableSetupColumn("Root travel"); ImGui::TableSetupColumn("Max joint speed");
    for (auto& c : m->clips) {
        float travel = 0; float maxSpd = 0;
        int nf = (int)c.root.size();
        for (int f = 1; f < nf; f++) { vec3 d = c.root[f] - c.root[f - 1]; travel += std::sqrt(d.x * d.x + d.z * d.z); }
        float fps = nf > 1 && c.duration > 0 ? (nf - 1) / c.duration : 30.f;
        int nj = (int)m->joints.size();
        for (int f = 1; f < nf; f++) for (int j = 0; j < nj; j++) { quat a2 = c.q[(size_t)(f - 1) * nj + j], b2 = c.q[(size_t)f * nj + j]; float dqw = std::fabs(a2.x * b2.x + a2.y * b2.y + a2.z * b2.z + a2.w * b2.w); float ang = 2.f * std::acos(std::clamp(dqw, -1.f, 1.f)); maxSpd = std::max(maxSpd, ang * fps); }
        ImGui::TableNextRow();
        ImGui::TableNextColumn(); ImGui::TextUnformatted(c.name.c_str());
        ImGui::TableNextColumn(); ImGui::Text("%.2f s", c.duration);
        ImGui::TableNextColumn(); ImGui::Text("%d", nf);
        ImGui::TableNextColumn(); ImGui::Text("%.2f m", travel);
        ImGui::TableNextColumn(); ImGui::Text("%.1f rad/s", maxSpd);
    }
    ImGui::EndTable();
    ImGui::End();
}
static void gameStatsWin() {
    if (!ed.showGameStats) return;
    ImGui::SetNextWindowSize({520, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_CHART_LINE "  GameStats###gamestats", &ed.showGameStats)) { ImGui::End(); return; }
    ImGui::Text("Draws %d · Instances %d · Tris %zu · CPU %.2f ms", renderer.stats.draws, renderer.stats.instances, renderer.stats.tris, renderer.stats.cpuMs);
    ImGui::Text("Entities %zu · Physics bodies %d (%d active) · Shards %d · Particles %d", world.ents.size(), world.stats.bodies, world.stats.active, world.stats.shards, world.stats.particles);
    int active = 0; for (auto& e : world.ents) if (e->get<CAnimator>()) active++;
    ImGui::Text("Animated entities %d · Playing %s", active, world.playing ? "yes" : "no");
    if (!ed.frameHist.empty()) { std::vector<float> graph(ed.frameHist.begin(), ed.frameHist.end()); ImGui::PlotLines("frame ms", graph.data(), (int)graph.size(), 0, nullptr, 0, 40, {480, 90}); }
    ImGui::SeparatorText("Game view extras");
    float ts = cvarGetFloat("game.timeScale", 1.f);
    if (ImGui::SliderFloat("Time scale", &ts, 0, 3, "%.2f")) cvarSet("game.timeScale", std::to_string(ts));
    ImGui::SameLine(); if (ImGui::SmallButton("1x")) cvarSet("game.timeScale", "1");
    if (ImGui::Button(world.playing ? "Stop" : "Play")) { world.playing ? stopPlay() : startPlay(); }
    ImGui::SameLine(); if (ImGui::Button("Pause")) { ed.paused = !ed.paused; audioPause(ed.paused); }
    ImGui::SameLine(); if (ImGui::Button("Step frame")) ed.step = true;
    ImGui::SameLine(); if (ImGui::Button("Input recorder...")) ed.showFF = true;
    ImGui::TextDisabled("Resolution presets follow the editor window / player --size.");
    ImGui::SeparatorText("Component counts");
    for (int i = 0; i < C_COUNT; i++) { int n = 0; for (auto& e : world.ents) if (e->c[i]) n++; if (!n) continue; ImGui::Text("%s: %d", componentName(i), n); }
    ImGui::End();
}
static void shadowBudWin() {
    if (!ed.showShadowBud) return;
    ImGui::SetNextWindowSize({480, 420}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_CIRCLE_DASHED "  Shadow Budgets###shadowbud", &ed.showShadowBud)) { ImGui::End(); return; }
    auto& q = renderer.quality;
    const int sizes[] = {512, 1024, 2048, 4096};
    int si = 0; for (int i = 0; i < 4; i++) if (q.shadowSize == sizes[i]) si = i;
    if (ImGui::Combo("Shadow map size", &si, "512\n1024\n2048\n4096")) { q.shadowSize = sizes[si]; renderer.reloadContent(); }
    ImGui::SliderInt("PCF taps", &q.pcf, 1, 16);
    ImGui::Checkbox("Shadows on", &q.shadows);
    ImGui::SliderFloat("Cascade 2 split", &q.cascade[1], .01f, .5f, "%.3f", ImGuiSliderFlags_Logarithmic);
    ImGui::SliderFloat("Cascade 3 split", &q.cascade[2], .05f, .9f, "%.3f", ImGuiSliderFlags_Logarithmic);
    ImGui::Separator();
    int shDraws = 0, mainDraws = 0; size_t shIdx = 0, mainIdx = 0;
    for (auto& d : renderer.fdDraws) { if (d.pass == 0) { shDraws++; shIdx += (size_t)d.indices * d.instances; } else if (d.pass == 1) { mainDraws++; mainIdx += (size_t)d.indices * d.instances; } }
    ImGui::Text("Last captured frame: %d shadow draws (%zu idx), %d main draws (%zu idx)", shDraws, shIdx, mainDraws, mainIdx);
    ImGui::TextDisabled("Enable the Frame Debugger (Tools) to capture draws. Size changes rebuild pipelines.");
    ImGui::End();
}
static quat fhClipSample(const Clip& c, int nj, int j, float t01) {
    int nf = (int)c.root.size(); if (!nf) return quat();
    float f = std::clamp(t01, 0.f, 1.f) * (nf - 1);
    int f0 = (int)std::floor(f), f1 = std::min(nf - 1, f0 + 1);
    return normalize(nlerp(c.q[(size_t)f0 * nj + j], c.q[(size_t)f1 * nj + j], f - f0));
}
static void dopeWin() {
    if (!ed.showDope) return;
    ImGui::SetNextWindowSize({760, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_FILM_STRIP "  Dopesheet###dopesheet", &ed.showDope)) { ImGui::End(); return; }
    Entity* ent = nullptr; auto* m = fhCurModel(ent);
    static std::string savedPose; static bool previewOn = false;
    auto stopPreview = [&]() { if (auto* a = ent ? ent->get<CAnimator>() : nullptr) { a->pose = savedPose; a->poseW = savedPose.empty() ? 0.f : 1.f; } previewOn = false; };
    if (!m || m->clips.empty()) { ImGui::TextDisabled("Select an animated model entity."); ImGui::End(); return; }
    auto* anim = ent->get<CAnimator>();
    std::vector<const char*> cnames; for (auto& c : m->clips) cnames.push_back(c.name.c_str());
    ed.fhDopeClip = std::clamp(ed.fhDopeClip, 0, (int)m->clips.size() - 1);
    if (ImGui::Combo("Clip", &ed.fhDopeClip, cnames.data(), (int)cnames.size())) stopPreview();
    const Clip& clip = m->clips[ed.fhDopeClip];
    int nj = (int)m->joints.size(), nf = (int)clip.root.size();
    if (ed.fhDopeJoint < 0 || ed.fhDopeJoint >= nj) ed.fhDopeJoint = std::max(0, m->joint("Hips"));
    if (ImGui::Combo("Joint track", &ed.fhDopeJoint, [](void* data, int idx) -> const char* { auto* mm = (Model*)data; return mm->joints[idx].name; }, m, nj)) stopPreview();
    ImGui::SliderFloat("Scrub (s)", &ed.fhDopeT, 0, std::max(.01f, clip.duration), "%.3f");
    ImGui::SameLine(); if (ImGui::Button("0")) ed.fhDopeT = 0;
    // canvas: keyframe diamonds for the selected joint (angle delta > eps)
    ImVec2 p0 = ImGui::GetCursorScreenPos(); float W = 700, H = 120;
    auto* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, {p0.x + W, p0.y + H}, IM_COL32(28, 28, 34, 255), 4);
    float fps = nf > 1 && clip.duration > 0 ? (nf - 1) / clip.duration : 30.f;
    (void)fps;
    int keys = 0;
    for (int f = 0; f < nf; f++) {
        bool isKey = f == 0 || f == nf - 1;
        if (!isKey && f > 0) { quat a2 = clip.q[(size_t)(f - 1) * nj + ed.fhDopeJoint], b2 = clip.q[(size_t)f * nj + ed.fhDopeJoint]; float dqw = std::fabs(a2.x * b2.x + a2.y * b2.y + a2.z * b2.z + a2.w * b2.w); isKey = 2.f * std::acos(std::clamp(dqw, -1.f, 1.f)) > .03f; }
        if (!isKey) continue;
        keys++;
        float x = p0.x + (nf > 1 ? f / float(nf - 1) : 0) * (W - 16) + 8;
        float cy = p0.y + H * .5f, r = 4.5f;
        dl->AddQuadFilled({x, cy - r}, {x + r, cy}, {x, cy + r}, {x - r, cy}, IM_COL32(240, 200, 90, 255));
    }
    float playX = p0.x + (clip.duration > 0 ? std::clamp(ed.fhDopeT / clip.duration, 0.f, 1.f) : 0) * (W - 16) + 8;
    dl->AddLine({playX, p0.y + 4}, {playX, p0.y + H - 4}, IM_COL32(120, 220, 255, 255), 2);
    ImGui::Dummy({W, H});
    ImGui::Text("%d keys (>0.03 rad/frame) · %d frames @ %.1ffps", keys, nf, fps);
    if (anim) {
        if (ImGui::Button(previewOn ? "Stop pose preview" : "Preview pose at scrub time")) {
            if (previewOn) stopPreview();
            else {
                savedPose = anim->pose;
                json j = json::object();
                float t01 = clip.duration > 0 ? ed.fhDopeT / clip.duration : 0;
                for (int j2 = 0; j2 < nj; j2++) { quat q2 = fhClipSample(clip, nj, j2, t01); j[m->joints[j2].name] = {{"q", {q2.x, q2.y, q2.z, q2.w}}}; }
                writeText(ed.fhDopePreview, j.dump());
                anim->pose = ed.fhDopePreview; anim->poseW = 1; previewOn = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Export keys JSON")) {
            json j; j["clip"] = clip.name; j["fps"] = fps; j["joints"] = json::object();
            for (int j2 = 0; j2 < nj; j2++) {
                json arr = json::array();
                for (int f = 0; f < nf; f++) {
                    bool isKey = f == 0 || f == nf - 1;
                    if (!isKey && f > 0) { quat a2 = clip.q[(size_t)(f - 1) * nj + j2], b2 = clip.q[(size_t)f * nj + j2]; float dqw = std::fabs(a2.x * b2.x + a2.y * b2.y + a2.z * b2.z + a2.w * b2.w); isKey = 2.f * std::acos(std::clamp(dqw, -1.f, 1.f)) > .03f; }
                    if (!isKey) continue;
                    quat q2 = clip.q[(size_t)f * nj + j2];
                    arr.push_back({{"frame", f}, {"t", nf > 1 ? f / fps : 0.f}, {"q", {q2.x, q2.y, q2.z, q2.w}}});
                }
                if (!arr.empty()) j["joints"][m->joints[j2].name] = arr;
            }
            std::string rel = "anim/" + clip.name + "_keys.json";
            writeText(rel, j.dump(1)); ed.fhStatus = "exported content/" + rel;
        }
    } else ImGui::TextDisabled("Entity has no Animator (pose preview needs one).");
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void latticeWin() {
    if (!ed.showLattice) return;
    ImGui::SetNextWindowSize({440, 380}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_GRID_FOUR "  Lattice Deformers###lattice", &ed.showLattice)) { ImGui::End(); return; }
    Entity* e = cur();
    if (!e || !e->get<CModel>()) { ImGui::TextDisabled("Select an entity with a Model Instance."); ImGui::End(); return; }
    auto& lt = e->add<CLattice>(); auto& cm = e->add<CMesh>();
    auto* mo = e->get<CModel>();
    if (lt.src != mo->path) { lt.src = mo->path; lt.built = false; }
    bool ch = false;
    ch |= ImGui::SliderInt("Divisions X", &lt.divX, 1, 6); ch |= ImGui::SliderInt("Divisions Y", &lt.divY, 1, 6); ch |= ImGui::SliderInt("Divisions Z", &lt.divZ, 1, 6);
    ch |= ImGui::SliderFloat("Bend (rad)", &lt.bend, -3, 3, "%.2f"); ch |= ImGui::SliderFloat("Twist (rad)", &lt.twist, -6, 6, "%.2f");
    ch |= ImGui::SliderFloat("Squash", &lt.squash, -.9f, 2, "%.2f"); ch |= ImGui::SliderFloat("Pinch", &lt.pinch, -1, 1, "%.2f");
    if (ImGui::Button("Copy model -> lattice mesh")) { lt.built = false; }
    ImGui::TextDisabled("Deforms a cloned mesh into the entity's CMesh (GenMesh);\nthe shared source model and its CModel draw are untouched.\nBoth draws active = ghost. Remove CModel to show only the lattice.");
    if (ch) ed.dirty = true;
    ImGui::End();
}
static void maskWin() {
    if (!ed.showMask) return;
    ImGui::SetNextWindowSize({440, 380}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_PERSON "  Avatar Masks###mask", &ed.showMask)) { ImGui::End(); return; }
    const char* parts[] = {"All", "Head", "Torso", "LeftArm", "RightArm", "LeftLeg", "RightLeg"};
    for (int i = 0; i < 7; i++) ImGui::SliderFloat(parts[i], &ed.fhMaskW[i], 0, 1, "%.2f");
    if (ImGui::Button("Save mask")) {
        json j; for (int i = 0; i < 7; i++) j[parts[i]] = ed.fhMaskW[i];
        std::string rel = std::string("masks/") + ed.fhMaskName + ".mask.json";
        writeText(rel, j.dump(2)); ed.fhStatus = "wrote content/" + rel;
    }
    ImGui::SameLine(); ImGui::InputText("Name", ed.fhMaskName, 64);
    if (ImGui::Button("Assign to selected Animator")) {
        if (auto* e = cur()) if (auto* a = e->get<CAnimator>()) { a->maskPath = std::string("masks/") + ed.fhMaskName + ".mask.json"; ed.dirty = true; ed.fhStatus = "mask assigned to " + e->name; }
        else ed.fhStatus = "selected entity has no Animator";
    }
    ImGui::TextDisabled("Mask weights scale each body part's animated rotation toward rest (checked in animation blend).");
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void morphsWin() {
    if (!ed.showMorphs) return;
    ImGui::SetNextWindowSize({420, 320}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_PERSON "  Morph Targets###morphs", &ed.showMorphs)) { ImGui::End(); return; }
    Entity* e = cur(); if (!e) { ImGui::TextDisabled("Select an entity."); ImGui::End(); return; }
    auto& mo2 = e->add<CMorph>();
    if (auto* cm = e->get<CModel>()) if (auto* mdl = renderer.model(cm->path)) for (int k = 0; k < 4 && k < (int)mdl->morphNames.size(); k++) mo2.names[k] = mdl->morphNames[k];
    bool any = false;
    for (int i = 0; i < 4; i++) { if (mo2.names[i].empty()) continue; any = true; if (ImGui::SliderFloat(mo2.names[i].c_str(), &mo2.w[i], -1, 2, "%.2f")) ed.dirty = true; }
    if (!any) ImGui::TextDisabled("Selected model exposes no morph targets (vertex-shader morphs accept 4).");
    if (ImGui::Button("Zero all")) { for (auto& w : mo2.w) w = 0; ed.dirty = true; }
    ImGui::SameLine(); if (ImGui::Button("All 0.5")) { for (auto& w : mo2.w) w = .5f; ed.dirty = true; }
    ImGui::SameLine(); if (ImGui::Button("All 1")) { for (auto& w : mo2.w) w = 1; ed.dirty = true; }
    ImGui::End();
}
static void ragdollWin() {
    if (!ed.showRagdoll) return;
    ImGui::SetNextWindowSize({440, 360}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_BONE "  Ragdoll###ragdoll", &ed.showRagdoll)) { ImGui::End(); return; }
    Entity* e = cur(); if (!e || !e->get<CModel>()) { ImGui::TextDisabled("Select an animated model entity."); ImGui::End(); return; }
    auto& rg = e->add<CRagdoll>();
    bool ch = false;
    ch |= ImGui::Checkbox("Active (ragdoll in Play)", &rg.active);
    ch |= ImGui::SliderFloat("Radius scale", &rg.radiusScale, .2f, 3, "%.2f");
    ch |= ImGui::SliderFloat("Blend time (s)", &rg.blendTime, .01f, 2, "%.2f");
    ch |= ImGui::SliderFloat("Mass scale", &rg.massScale, .1f, 10, "%.2f");
    ImGui::Text("Blend toward ragdoll: %.2f", rg.blend);
    ImGui::TextDisabled("Bodies + joints are auto-built from the skeleton on activation\n(physics ragdollBuild). Toggle/update in Play.");
    if (ch) ed.dirty = true;
    ImGui::End();
}
static void postAuthWin() {
    if (!ed.showPostAuth) return;
    ImGui::SetNextWindowSize({500, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_APERTURE "  Post Authoring###postauth", &ed.showPostAuth)) { ImGui::End(); return; }
    CSky* sky = nullptr; for (auto& e : world.ents) if (auto* s = e->get<CSky>()) { sky = s; break; }
    if (!sky) { ImGui::TextDisabled("No Sky entity in scene."); ImGui::End(); return; }
    bool ch = false;
    ch |= ImGui::SliderFloat("Bloom", &sky->bloom, 0, 3, "%.2f");
    ch |= ImGui::SliderFloat("Ambient occlusion", &sky->ao, 0, 3, "%.2f");
    ch |= ImGui::SliderFloat("Saturation", &sky->saturation, 0, 2.5f, "%.2f");
    ch |= ImGui::SliderFloat("Contrast", &sky->contrast, .5f, 1.5f, "%.2f");
    ch |= ImGui::SliderFloat("Exposure", &sky->exposure, .1f, 4, "%.2f");
    ch |= ImGui::SliderFloat("Film grain", &sky->grain, 0, 2, "%.2f");
    { float ca2 = sky->ca; if (ImGui::SliderFloat("Chromatic aberration", &ca2, 0, .01f, "%.4f")) { sky->ca = ca2; ch = true; } }
    auto& q = renderer.quality;
    ch |= ImGui::Checkbox("TAA", &q.taa);
    const char* fsrn[] = {"Off", "FSR", "RCAS-ish"};
    ch |= ImGui::Combo("Upscaler", &q.fsr, fsrn, 3);
    ImGui::SliderFloat("Sharpen", &q.sharpen, 0, 1, "%.2f");
    if (ImGui::Button("Recompile shaders (live)")) { renderer.reloadContent(); ed.fhStatus = "shaders recompiled"; }
    ImGui::Separator(); ImGui::Text("Chain presets (content/post/)");
    static char pname[64] = "chain1";
    ImGui::InputText("Preset name", pname, 64);
    if (ImGui::Button("Save chain preset")) {
        json j; j["bloom"] = sky->bloom; j["ao"] = sky->ao; j["saturation"] = sky->saturation; j["contrast"] = sky->contrast; j["exposure"] = sky->exposure; j["grain"] = sky->grain; j["taa"] = q.taa; j["fsr"] = q.fsr; j["sharpen"] = q.sharpen;
        writeText(std::string("post/") + pname + ".post.json", j.dump(2)); ed.fhStatus = std::string("wrote content/post/") + pname + ".post.json";
    }
    ImGui::SameLine();
    if (ImGui::Button("Load preset")) {
        std::string t = readText(std::string("post/") + pname + ".post.json");
        if (!t.empty()) try { json j = json::parse(t); sky->bloom = j.value("bloom", sky->bloom); sky->ao = j.value("ao", sky->ao); sky->saturation = j.value("saturation", sky->saturation); sky->contrast = j.value("contrast", sky->contrast); sky->exposure = j.value("exposure", sky->exposure); sky->grain = j.value("grain", sky->grain); q.taa = j.value("taa", q.taa); q.fsr = j.value("fsr", q.fsr); q.sharpen = j.value("sharpen", q.sharpen); ed.fhStatus = "chain preset applied"; } catch (...) { ed.fhStatus = "parse failed"; }
    }
    ImGui::TextDisabled("Custom pass order is fixed by the pipeline chain; params + recompilation are live.");
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void fluidWin() {
    if (!ed.showFluid) return;
    ImGui::SetNextWindowSize({460, 440}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_WAVES "  Fluid / Dye###fluid", &ed.showFluid)) { ImGui::End(); return; }
    Entity* e = cur(); if (!e) { ImGui::TextDisabled("Select an entity to host the emitter."); ImGui::End(); return; }
    auto& fx2 = e->add<CVfx>();
    ImGui::InputText("Emitter graph", ed.fhFluidGraph, 128); ImGui::SameLine(); if (ImGui::Button("Browse")) fhSelectFile("fluid");
    if (ImGui::Button("Use graph")) { fx2.graph = ed.fhFluidGraph; ed.dirty = true; }
    bool ch = false;
    ch |= ImGui::SliderFloat("Rate", &fx2.rate, 0, 400, "%.0f");
    ch |= ImGui::SliderFloat("Speed", &fx2.speed, 0, 20, "%.2f");
    ch |= ImGui::SliderFloat("Gravity", &fx2.gravity, -10, 30, "%.2f");
    ch |= ImGui::SliderFloat("Size", &fx2.size, .005f, 1, "%.3f");
    ch |= ImGui::SliderFloat("Life", &fx2.life, .05f, 8, "%.2f");
    ch |= ImGui::ColorEdit3("Dye color", ed.fhFluidCol);
    fx2.color = {std::pow(ed.fhFluidCol[0], 2.2f), std::pow(ed.fhFluidCol[1], 2.2f), std::pow(ed.fhFluidCol[2], 2.2f)};
    struct FP { const char* n; float rate, grav, size, life; float col[3]; };
    static const FP fps[] = {{"Splash", 160, 14, .05f, .7f, {.4f, .7f, 1.f}}, {"Mist", 40, -1.5f, .18f, 2.5f, {.8f, .85f, .9f}}, {"Dye stream", 90, 5, .07f, 1.4f, {.2f, .9f, .5f}}, {"Ember drift", 25, -2, .04f, 3, {1.f, .6f, .25f}}};
    for (auto& fp : fps) { if (ImGui::Button(fp.n)) { fx2.rate = fp.rate; fx2.gravity = fp.grav; fx2.size = fp.size; fx2.life = fp.life; for (int i = 0; i < 3; i++) ed.fhFluidCol[i] = fp.col[i]; ed.dirty = true; } ImGui::SameLine(); }
    ImGui::NewLine();
    if (ImGui::Button("Inject dye burst here")) { vec3 p = e->world.pos() + vec3(0, 1, 0); world.burst(p, vec3(0, 1, 0), 120, fx2.color, 3.5f, 1.2f, fx2.size, .8f, fx2.gravity); }
    ImGui::TextDisabled("Particle-fluid emitter (CVfx) with dye tint; bursts use World::burst.");
    if (ch) ed.dirty = true;
    ImGui::End();
}
static void crowdWin() {
    if (!ed.showCrowd) return;
    ImGui::SetNextWindowSize({460, 340}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_USERS "  Crowd###crowd", &ed.showCrowd)) { ImGui::End(); return; }
    ImGui::SliderInt("Agents", &ed.fhCrowdN, 1, 64);
    ImGui::SliderFloat("Ring radius (m)", &ed.fhCrowdRad, 1, 40, "%.1f");
    ImGui::SliderFloat("Speed (m/s)", &ed.fhCrowdSpeed, .1f, 6, "%.2f");
    Entity* anchor = cur();
    vec3 center = anchor ? anchor->world.pos() : vec3(0, 0, 0);
    ImGui::TextDisabled(anchor ? ("Center: " + anchor->name).c_str() : "Center: origin (select an entity to center)");
    if (ImGui::Button("Spawn crowd ring")) {
        commit();
        for (int i = 0; i < ed.fhCrowdN; i++) {
            float a2 = i * 6.2831853f / std::max(1, ed.fhCrowdN);
            auto* ne = world.create("Crowd" + std::to_string(i));
            auto& cm = ne->add<CMesh>(); cm.shape = 1; cm.color = {.75f, .6f, .5f};
            auto& cr = ne->add<CCrowd>(); cr.usePoint = true; cr.point = center; cr.speed = ed.fhCrowdSpeed;
            ne->pos = center + vec3(std::cos(a2) * ed.fhCrowdRad, 0, std::sin(a2) * ed.fhCrowdRad);
            ne->scale = {.35f, .9f, .35f};
        }
        world.updateTransforms(); ed.dirty = true; ed.fhStatus = "spawned " + std::to_string(ed.fhCrowdN) + " crowd agents";
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Crowd to selection")) {
        for (int id : ed.sel) if (auto* se = world.get(id)) { auto& cr = se->add<CCrowd>(); cr.usePoint = true; cr.point = center; cr.speed = ed.fhCrowdSpeed; }
        ed.dirty = true; ed.fhStatus = "crowd agents added";
    }
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void cvarWin() {
    if (!ed.showCvars) return;
    ImGui::SetNextWindowSize({560, 520}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(PH_TERMINAL "  Console Variables###cvars", &ed.showCvars)) { ImGui::End(); return; }
    bool rem = cvarGetBool("dev.remoteConsole", false);
    if (ImGui::Checkbox("Remote console (127.0.0.1:7777)", &rem)) cvarSet("dev.remoteConsole", rem ? "1" : "0");
    ImGui::SameLine(); ImGui::TextDisabled(cvarRemoteActive() ? "listening" : "off");
    bool ov = cvarGetBool("dev.overlay", false);
    if (ImGui::Checkbox("Dev overlay (FPS/stats)", &ov)) cvarSet("dev.overlay", ov ? "1" : "0");
    ImGui::Separator();
    ImGui::BeginTable("cvars", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg);
    ImGui::TableSetupColumn("Variable"); ImGui::TableSetupColumn("Value"); ImGui::TableSetupColumn("Description");
    static std::map<std::string, std::string> edits;
    for (auto& ci : cvarList()) {
        ImGui::TableNextRow(); ImGui::PushID(ci.name.c_str());
        ImGui::TableNextColumn(); ImGui::TextUnformatted(ci.name.c_str());
        ImGui::TableNextColumn();
        std::string& buf = edits[ci.name]; if (buf.empty() && ci.type != 3) buf = ci.value;
        if (ci.type == 2) { bool b = ci.value == "1"; if (ImGui::Checkbox("##b", &b)) cvarSet(ci.name.c_str(), b ? "1" : "0"); }
        else if (ci.type == 0) { int v = atoi(ci.value.c_str()); if (ImGui::InputInt("##i", &v)) cvarSet(ci.name.c_str(), std::to_string(v)); }
        else if (ci.type == 1) { float v = (float)atof(ci.value.c_str()); if (ImGui::InputFloat("##f", &v)) { char b2[64]; snprintf(b2, 64, "%g", v); cvarSet(ci.name.c_str(), b2); } }
        else { char b2[256]; snprintf(b2, 256, "%s", buf.c_str()); ImGui::SetNextItemWidth(170); if (ImGui::InputText("##s", b2, 256, ImGuiInputTextFlags_EnterReturnsTrue)) { buf = b2; cvarSet(ci.name.c_str(), buf); } }
        ImGui::TableNextColumn(); ImGui::TextDisabled("%s", ci.desc.c_str());
        ImGui::PopID();
    }
    ImGui::EndTable();
    if (ImGui::Button("Save cvars")) { cvarSave(); ed.fhStatus = "wrote settings/cvars.json"; }
    ImGui::SameLine(); if (ImGui::Button("Reload file")) { cvarLoad(); ed.fhStatus = "reloaded settings/cvars.json"; }
    ImGui::TextDisabled("Commands remotely: ping | cvar get/set/list NAME [VAL] | lua <expr>");
    if (!ed.fhStatus.empty()) ImGui::TextWrapped("%s", ed.fhStatus.c_str());
    ImGui::End();
}
static void fhWindows() {
    titleWin(); vcWin(); imgViewWin(); fontInspWin(); heightWin(); loadingWin(); buildRepWin();
    animStatsWin(); gameStatsWin(); shadowBudWin(); dopeWin(); latticeWin(); maskWin(); morphsWin(); ragdollWin(); postAuthWin(); fluidWin(); crowdWin(); cvarWin(); fhFilePickerWin();
}
static void fjProbeTick() { // Batch FJ verification: tangents, grass mask, place-physics, sprite normal
    if (!ed.fjProbe || ed.fjStage > 2) return;
    if (++ed.fjStage < 3) return;
    auto* tgt = world.create("FJTgt");
    auto* host = world.create("FJHost");
    auto& tl = host->add<CTimeline>();
    tl.duration = 1; tl.scrub = .5f; tl.loop = false; tl.autoplay = false;
    tl.tracksJson = "[{\"target\":\"FJTgt\",\"property\":\"Position\",\"keys\":[[0,[0,0,0]],[1,[10,0,0],\"Custom\",2,0]]}]";
    world.update(1 / 60.f);
    bool tan = std::fabs(tgt->pos.x - 2.5f) < .05f;
    auto* te = world.create("FJTerrain");
    te->add<CMesh>();
    auto& tc = te->add<CTerrain>();
    tc.size = 40; tc.res = 2; tc.seed = 3; tc.heightScale = 2; tc.grassDensity = 5; tc.collision = false;
    terrainRegen(tc);
    int nn = terrainResN(2);
    tc.gmask.assign((size_t)nn * nn, 0); terrainGrassEncode(tc);
    terrainEnsure(*te, true);
    bool g0 = tc.grassTris == 0;
    tc.gmask.assign((size_t)nn * nn, 255); terrainGrassEncode(tc);
    terrainEnsure(*te, true);
    bool g1 = tc.grassTris > 0;
    auto* pe = world.create("FJPhys");
    pe->add<CMesh>();
    int placed = world.placePhysics(0);
    bool phys = placed >= 1 && pe->get<CBody>() != nullptr;
    auto* se = world.create("FJSpr");
    se->add<CSprite>();
    setProperty(*se, "Sprite", "Normal map", json("tex/x_nrm.btex"));
    json got = getProperty(*se, "Sprite", "Normal map");
    bool spr = got.is_string() && got.get<std::string>() == "tex/x_nrm.btex";
    LOGI("[fjprobe] tangent=%d (x=%.2f) grass0=%d grass255=%d (tris=%d) place=%d spriteN=%d ok=%d", tan ? 1 : 0, tgt->pos.x, g0 ? 1 : 0, g1 ? 1 : 0, tc.grassTris, phys ? 1 : 0, spr ? 1 : 0, (tan && g0 && g1 && phys && spr) ? 1 : 0);
}
static void fhProbeTick() {
    static bool dbgQueued0 = false;
    if (!ed.fhProbe || ed.fhStage >= 3) return;
    ed.fhFrame++;
    if (ed.fhStage == 0) {
        Entity* best = nullptr;
        for (auto& e2 : world.ents) if (e2 && e2->get<CModel>() && e2->get<CAnimator>()) { auto* mm2 = renderer.model(e2->get<CModel>()->path); if (mm2 && mm2->joints.size() > 8) { best = e2.get(); break; } }
        if (!best) { LOGI("[fhprobe] no skinned entity"); ed.fhStage = 3; return; }
        ed.fhEnt = best->id;
        auto* mm = renderer.model(best->get<CModel>()->path);
        // lattice
        auto& lt = best->add<CLattice>(); auto& cm = best->add<CMesh>(); lt.src = best->get<CModel>()->path; lt.bend = .6f; lt.built = false;
        (void)cm;
        // mask
        json mj; mj["Head"] = 0.f; mj["All"] = 1.f;
        { std::error_code ec3; fs::create_directories("content/masks", ec3); } writeText("masks/_fhprobe.mask.json", mj.dump());
        best->get<CAnimator>()->maskPath = "masks/_fhprobe.mask.json";
        // cvar + native + debug
        cvarSet("dev.overlay", "1");
        std::string out; bool lok = fhLuaEval("native.register('fhprobe_ver', function() return 'fh1' end); return native.call('fhprobe_ver')", out); if (!lok) lok = fhLuaEval("return cvar.get('dev.overlay')", out);
        dbgSphere(best->world.pos() + vec3(0, 1, 0), .3f, {1, 0, 0}, 2); dbgQueued0 = !world.dbgPrims.empty();
        // springs mesh collider + clip bake
        if (!best->get<CSprings>()) best->add<CSprings>();
        auto& sp = *best->get<CSprings>(); springsParse(sp);
        int nj = (int)mm->joints.size(); std::vector<int> kids2(nj, 0);
        for (int j = 0; j < nj; j++) { int par = mm->joints[j].parent; if (par >= 0 && par < nj) kids2[par]++; }
        int rootJ = -1; const char* pref[] = {"Hair", "Breast", "Skirt", "Scarf", "Tie", "Head"};
        for (auto* pfx : pref) { for (int j = 0; j < nj; j++) if (std::string(mm->joints[j].name).find(pfx) != std::string::npos && kids2[j] > 0) { rootJ = j; break; } if (rootJ >= 0) break; }
        if (rootJ < 0) { int mx = -1; for (int j = 0; j < nj; j++) if (kids2[j] > mx) { mx = kids2[j]; rootJ = j; } }
        CSprings::Group g; g.name = "FHProbe"; g.roots = mm->joints[rootJ].name; sprApplyPreset(g, 0); g.wind = 1.2f;
        sp.groups = {g};
        CSprings::Collider mc; mc.type = 3; mc.bone = mm->joints[rootJ].name; mc.rad = .04f;
        sp.colliders = {mc};
        sprCommit(sp);
        // crowd agents
        ed.fhCrowdEnts.clear();
        for (int i = 0; i < 3; i++) { auto* ne = world.create("FHProbeCrowd" + std::to_string(i)); auto& cr = ne->add<CCrowd>(); cr.usePoint = true; cr.point = best->world.pos(); cr.speed = 2; ne->pos = best->world.pos() + vec3(3.f + i, 0, 2.f - i); ed.fhCrowdEnts.push_back(ne->id); }
        world.updateTransforms();
        ed.fhStage = 1; ed.fhFrame = 0;
        ed.sprBakeEnt = best->id; ed.sprBakeT = 0; ed.sprBumpT = 0; ed.sprBakeFps = 60; ed.sprBakeFrames = 36; ed.sprBakeOut.clear(); ed.sprBakeJoints.clear();
        ed.sprPreRoll = true;
        std::string clipName;
        if (!mm->clips.empty()) { clipName = mm->clips[0].name; }
        if (!clipName.empty()) { snprintf(ed.fhSprClip, 128, "%s", clipName.c_str()); ed.fhSprUseClip = true; }
        ed.sprBakeRec = true;
        LOGI("[fhprobe] setup ent=%d lattice+mask+meshcol+clipbake(%s) nativeOk=%d out=%s playing=%d", best->id, clipName.c_str(), lok ? 1 : 0, out.c_str(), world.playing ? 1 : 0);
        return;
    }
    if (ed.fhStage == 1) {
        Entity* e = world.get(ed.fhEnt);
        if (!e) { ed.fhStage = 3; return; }
        auto* lt = e->get<CLattice>(); auto* cm = e->get<CMesh>();
        auto* an = e->get<CAnimator>();
        bool latOk = lt && lt->built && cm && cm->gen;
        bool maskOk = an && !an->maskW.empty();
        bool cvarOk = cvarGetBool("dev.overlay", false);
        bool dbgOk = dbgQueued0;
        bool crowdMoved = false;
        for (int id : ed.fhCrowdEnts) if (auto* ce = world.get(id)) { if (auto* cr = ce->get<CCrowd>()) { if (length(cr->vel) > .01f) crowdMoved = true; } }
        if (!ed.sprBakeRec) {
            int nf = 0, nb2 = 0; bool bakeOk = false;
            if (auto* sp = e->get<CSprings>()) { try { json bj = json::parse(sp->fxBaked); nf = (int)bj["frames"].size(); nb2 = (int)bj["bones"].size(); bakeOk = nf >= 34 && nb2 > 0; } catch (...) {} }
            bool ok = latOk && maskOk && cvarOk && dbgOk && crowdMoved && bakeOk;
            LOGI("[fhprobe] lattice=%d mask=%d cvar=%d dbg=%d crowd=%d bakeFrames=%d bakeBones=%d bake=%d ok=%d", latOk ? 1 : 0, maskOk ? 1 : 0, cvarOk ? 1 : 0, dbgOk ? 1 : 0, crowdMoved ? 1 : 0, nf, nb2, bakeOk ? 1 : 0, ok ? 1 : 0);
            ed.fhStage = 3;
        } else if (ed.fhFrame > 60 * 30) { LOGI("[fhprobe] bake timeout"); ed.fhStage = 3; }
        return;
    }
}

static void importWin() {
    if (!ed.showImport) return;
    if (!impS.scanned) { impScan(); if (impS.sel.empty() && !impS.assets.empty()) { impS.sel = impS.assets.front(); impLoadSel(); } }
    ImGui::SetNextWindowSize({920, 660}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(PH_GEAR "  Import Settings (Batch EY)###importset", &ed.showImport)) {
        textC(DIM, "Per-asset cook settings (<asset>.import.json sidecars) + project import defaults.\nReimport rebuilds the cooked asset with blackcook using these settings.");
        if (ImGui::Button(PH_ARROW_COUNTER_CLOCKWISE "  Rescan assets")) impScan();
        ImGui::SameLine(); textC(DIM, (std::to_string(impS.assets.size()) + " cooked assets").c_str());
        ImGui::Separator();
        static int dTris = -1, dTex = -1;
        if (dTris < 0) { dTris = impDefTris(); dTex = impDefTexmax(); }
        ImGui::TextDisabled("Project import defaults (used by the Import dialog + new assets)");
        ImGui::SetNextItemWidth(150); ImGui::InputInt("Default triangle budget", &dTris, 1000);
        ImGui::SetNextItemWidth(150); ImGui::InputInt("Default texture max", &dTex, 256);
        if (ImGui::Button("Save defaults")) { json j; j["tris"] = std::max(100, dTris); j["texmax"] = std::max(64, dTex); impWriteJson(projectRoot() + "/saved/import_defaults.json", j); impS.status = "defaults saved"; }
        ImGui::Separator();
        if (ImGui::BeginChild("impAssets", {250, 0}, true)) {
            for (auto& a : impS.assets) if (ImGui::Selectable(a.c_str(), a == impS.sel)) { impS.sel = a; impLoadSel(); }
            ImGui::EndChild();
        }
        ImGui::SameLine();
        if (ImGui::BeginChild("impFields", {0, 0}, true)) {
            if (impS.sel.empty()) textC(DIM, "Select a cooked asset (.btex / .bmdl) on the left.");
            else {
                textC(TXT, impS.sel.c_str());
                textC(DIM, impS.status.c_str());
                if (!impS.isModel) {
                    ImGui::SetNextItemWidth(520); ImGui::InputTextWithHint("Source image", "path/to/source.png|jpg", &impS.tSource);
                    ImGui::SetNextItemWidth(200); ImGui::Combo("Kind", &impS.tKind, "col\0nrm (normal)\0orm (rough/metal)\0sprnrm (sprite normals)\0");
                    ImGui::SetNextItemWidth(150); ImGui::InputInt("Max size (px)", &impS.tMax, 256);
                    if (impS.tKind == 3) { ImGui::SetNextItemWidth(150); ImGui::InputFloat("Normal strength", &impS.tStrength, 0.1f); }
                } else {
                    ImGui::SetNextItemWidth(410); ImGui::InputTextWithHint("Source model", "path/to/model.glb|.gltf|.fbx", &impS.mSource);
                    ImGui::SetNextItemWidth(410); ImGui::InputTextWithHint("Anim clips GLB (optional)", "path/to/clips.glb", &impS.mAnim);
                    ImGui::SetNextItemWidth(160); ImGui::InputInt("Triangle budget", &impS.mTris, 1000);
                    ImGui::SetNextItemWidth(160); ImGui::InputInt("Texture max (px)", &impS.mTexmax, 256);
                    ImGui::SetNextItemWidth(160); ImGui::InputFloat("Scale", &impS.mScale, 0.05f);
                    ImGui::SetNextItemWidth(420); ImGui::InputTextWithHint("Skip nodes", "NodeA,NodeB", &impS.mSkip);
                    ImGui::SetNextItemWidth(300); ImGui::InputTextWithHint("Only node (optional)", "NodeName", &impS.mNode);
                    ImGui::Separator();
                    ImGui::TextDisabled("Animation clips (uncheck to exclude on reimport)");
                    if (ImGui::SmallButton("All")) for (auto& c2 : impS.clipOn) c2 = 1;
                    ImGui::SameLine(); if (ImGui::SmallButton("None")) for (auto& c2 : impS.clipOn) c2 = 0;
                    if (impS.clips.empty()) textC(DIM, "(no clips found in source/anim GLB)");
                    else if (ImGui::BeginChild("impClips", {0, 130}, true)) {
                        for (size_t i = 0; i < impS.clips.size(); i++) { ImGui::PushID((int)i); bool on = impS.clipOn[i] != 0; if (ImGui::Checkbox(impS.clips[i].c_str(), &on)) impS.clipOn[i] = on ? 1 : 0; ImGui::PopID(); }
                        ImGui::EndChild();
                    }
                }
                ImGui::Separator();
                std::string src = impS.isModel ? impS.mSource : impS.tSource;
                bool srcOk = !src.empty() && fs::exists(src);
                if (ImGui::Button(PH_FLOPPY_DISK "  Save settings")) { if (impWriteJson(impProjPath(impS.sel) + ".import.json", impSidecar())) impS.status = "saved sidecar"; }
                ImGui::SameLine();
                if (ImGui::Button(PH_ARROW_COUNTER_CLOCKWISE "  Reimport")) { impWriteJson(impProjPath(impS.sel) + ".import.json", impSidecar()); runTask("Reimport", impCookCmd()); impS.status = "reimport started"; }
                ImGui::SameLine();
                if (ImGui::Button("Reset")) { std::error_code ec; fs::remove(impProjPath(impS.sel) + ".import.json", ec); impLoadSel(); }
                if (!srcOk) textC(DIM, "Source not found on this machine - Reimport will fail until the path is fixed.");
                textC(DIM, ("command: " + impCookCmd()).c_str());
            }
            ImGui::EndChild();
        }
    }
    ImGui::End();
}

static void platformWin() { if (!ed.showPlatform) return; ImGui::SetNextWindowSize({480, 540}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_GAME_CONTROLLER "  Platform Services###platform", &ed.showPlatform)) {
    ImGui::Text("Backend: %s   User: %s", platformBackendName(), platformUserName()); textC(DIM, platformAvailable() ? "live store backend" : "local backend (saved/platform.json + cloud/)");
    ImGui::Separator(); ImGui::Text("Achievements (%d)", platformAchievementCount());
    for (int i = 0; i < platformAchievementCount(); i++) { std::string id, nm, ds; bool un; float cur, mx; if (!platformAchievementInfo(i, id, nm, ds, un, cur, mx)) continue;
        ImGui::PushID(id.c_str()); bool v = un; if (ImGui::Checkbox("##un", &v)) platformSetAchievementS(id, v); ImGui::SameLine(); ImGui::Text("%s", nm.c_str());
        if (!ds.empty()) { ImGui::SameLine(); textC(DIM, ds.c_str()); }
        if (mx > 0) { ImGui::ProgressBar(std::clamp(cur / mx, 0.f, 1.f), {-1, 0}); ImGui::SameLine(); ImGui::Text("%.0f / %.0f", (double)cur, (double)mx); }
        ImGui::PopID(); }
    ImGui::Separator(); ImGui::Text("Stats");
    for (auto& n : platformStatNames()) { ImGui::PushID(n.c_str()); ImGui::Text("%s", n.c_str()); ImGui::SameLine(200); ImGui::SetNextItemWidth(130); float v = platformGetStat(n); if (ImGui::DragFloat("##v", &v, .1f)) platformSetStat(n, v); ImGui::PopID(); }
    ImGui::Separator(); ImGui::Text("Leaderboards");
    for (auto& b : platformLeaderboardNames()) { int s = 0; int r = platformLeaderboardGet(b, s); ImGui::Text("%s: %d (rank #%d)", b.c_str(), s, r); }
    ImGui::Separator(); uint64_t used = 0, tot = 0; platformCloudQuota(used, tot);
    ImGui::Text("Cloud saves: %llu bytes%s", (unsigned long long)used, tot ? "" : " (no quota)");
    for (auto& n : platformCloudList()) { ImGui::PushID(n.c_str()); ImGui::Text("%s (%llu B)", n.c_str(), (unsigned long long)platformCloudSize(n)); ImGui::SameLine(320); if (ImGui::SmallButton("Delete")) platformCloudDelete(n); ImGui::PopID(); }
    platformFlush();
    } ImGui::End(); }
static void profilerWin() { if (!ed.showProfiler) return; ImGui::SetNextWindowSize({640, 480}, ImGuiCond_FirstUseEver); if (ImGui::Begin(PH_GAUGE "  Profiler###profiler", &ed.showProfiler)) {
    static std::vector<float> hist; static int sortKey = 0; static bool desc = true;
    float fms = ImGui::GetIO().DeltaTime * 1000.f; if (fms > 0 && fms < 5000) { hist.push_back(fms); if (hist.size() > 240) hist.erase(hist.begin()); }
    float favg = 16.7f; if (!hist.empty()) { double sm = 0; for (float v : hist) sm += v; favg = float(sm / hist.size()); }
    { auto dl = ImGui::GetWindowDrawList(); V2 go = ImGui::GetCursorScreenPos(); float gw = ImGui::GetContentRegionAvail().x, gh = 54; ImGui::Dummy({gw, gh}); dl->AddRectFilled(go, {go.x + gw, go.y + gh}, cCardBg, 4);
      float mx = std::max(16.7f, favg * 1.5f); for (float v : hist) mx = std::max(mx, v);
      if (hist.size() > 1) { ImVec2 prev{go.x, go.y + gh - 2}; for (size_t i = 0; i < hist.size(); i++) { float x = go.x + gw * float(i) / float(hist.size() - 1); float y = go.y + gh - 2 - (hist[i] / mx) * (gh - 6); if (i) dl->AddLine(prev, {x, y}, C(0x9fc3e8), 1.4f); prev = {x, y}; } }
      float y167 = go.y + gh - 2 - (16.7f / mx) * (gh - 6); dl->AddLine({go.x, y167}, {go.x + gw, y167}, C(0x3f9d62, .7f), 1); }
    { char fb[96]; snprintf(fb, sizeof fb, "frame avg %.2f ms (editor loop) — full timeline via Tracy server (BK_ZONE scopes)", favg); textC(DIM, fb); }
    ImGui::Separator();
    auto SBtn = [&](const char* t, int k) { bool on = sortKey == k; if (ImGui::Button(on ? (desc ? std::string(t) + " v" : std::string(t) + " ^").c_str() : t)) { if (sortKey == k) desc = !desc; else { sortKey = k; desc = true; } } ImGui::SameLine(); };
    textC(TXT, "Sort:"); ImGui::SameLine(); SBtn("Avg", 0); SBtn("Last", 1); SBtn("Max", 2); SBtn("Name", 3);
    ImGui::SameLine(); if (ImGui::Button("Reset")) { zoneStats().clear(); luaGcReset(); hist.clear(); }
    ImGui::SameLine(); if (ImGui::Button("Export CSV")) { std::string csv = "zone,last_ms,avg_ms,max_ms,calls\n"; for (auto& [zn, zs] : zoneStats()) { char ln[256]; snprintf(ln, sizeof ln, "%s,%.3f,%.3f,%.3f,%d\n", zn.c_str(), zs.last, zs.avg, zs.mx, zs.n); csv += ln; } { char ln[96]; snprintf(ln, sizeof ln, "frame_ms_avg,%.3f\n", favg); csv += ln; } writeText(projectRoot() + "/profiler.csv", csv); LOGI("profiler: exported %s (%zu zones)", (projectRoot() + "/profiler.csv").c_str(), zoneStats().size()); }
    ImGui::Separator();
    textC(DIM, "Zone"); ImGui::SameLine(300); textC(DIM, "Last"); ImGui::SameLine(370); textC(DIM, "Avg"); ImGui::SameLine(440); textC(DIM, "Max"); ImGui::SameLine(510); textC(DIM, "Calls"); ImGui::SameLine(572); textC(DIM, "% frame");
    std::vector<std::pair<std::string, ZoneStat>> rows(zoneStats().begin(), zoneStats().end());
    std::sort(rows.begin(), rows.end(), [&](const std::pair<std::string, ZoneStat>& a, const std::pair<std::string, ZoneStat>& b) { float va = sortKey == 0 ? a.second.avg : sortKey == 1 ? a.second.last : sortKey == 2 ? a.second.mx : 0; float vb = sortKey == 0 ? b.second.avg : sortKey == 1 ? b.second.last : sortKey == 2 ? b.second.mx : 0; if (sortKey == 3) return desc ? a.first > b.first : a.first < b.first; return desc ? va > vb : va < vb; });
    for (auto& [zn, zs] : rows) { std::string nm = zn.size() > 38 ? zn.substr(0, 37) + "~" : zn; ImGui::Text("%s", nm.c_str()); ImGui::SameLine(300); ImGui::Text("%.2f", zs.last); ImGui::SameLine(370); ImGui::Text("%.2f", zs.avg); ImGui::SameLine(440); ImGui::Text("%.2f", zs.mx); ImGui::SameLine(510); ImGui::Text("%d", zs.n); ImGui::SameLine(572); ImGui::Text("%.1f", favg > 0 ? zs.avg / favg * 100 : 0); }
    ImGui::Separator(); textC(TXT, "Lua GC by script (KB allocated inside callbacks)");
    auto& gm = luaGcStatsMap(); std::vector<std::pair<std::string, std::pair<double, int>>> grows(gm.begin(), gm.end()); std::sort(grows.begin(), grows.end(), [](const auto& a, const auto& b) { return a.second.first > b.second.first; });
    if (grows.empty()) textC(DIM, "No script callbacks measured yet (press Play).");
    for (auto& [gp, gv] : grows) { ImGui::Text("%s", gp.c_str()); ImGui::SameLine(340); ImGui::Text("%.1f KB", gv.first); ImGui::SameLine(440); textC(DIM, (std::to_string(gv.second) + " calls").c_str()); }
} ImGui::End(); }

bool editorFrame(int w, int h, float dt) { BK_ZONE("Editor frame");
    { static float acc = 0; static int cnt = 0; acc += dt; if (++cnt; acc > .5f || !ed.fps) { ed.fps = cnt / std::max(.001f, acc); acc = 0; cnt = 0; } } ed.worst = std::max(ed.worst, dt * 1000); ed.worstT += dt; if (ed.worstT > 1) { ed.worstShow = ed.worst; ed.worst = 0; ed.worstT = 0; } ed.frameHist.push_back(dt * 1000.f); if (ed.frameHist.size() > 240) ed.frameHist.erase(ed.frameHist.begin()); static std::string title; std::string t = project.name + " - " + world.levelPath + (ed.dirty ? " *" : "") + (ed.scenes.size() > 1 ? " (+" + std::to_string(ed.scenes.size() - 1) + " more scenes)" : "") + " - Black Editor"; if (t != title) glfwSetWindowTitle(ed.win, (title = t).c_str()); if (!world.playing) ed.paused = false;
    autosaveTick(dt); if (!ed.paused || ed.step) { world.update(ed.step ? 1 / 60.f : dt); world.input.begin(); ed.step = false; }
    ui.begin(); ImGuizmo::BeginFrame(); keys(); auto vp = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(vp->Pos); ImGui::SetNextWindowSize(vp->Size); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V2(0, 0)); ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0); ImGui::Begin("root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollWithMouse); ImGui::PopStyleVar(2); titleBar(vp->Size.x); topBar(vp->Size.x);
    ImGuiID id = ImGui::GetID("dock"); float top = TITLE + 22; V2 ds{vp->Size.x, vp->Size.y - top - 20}; if (!ed.laid) layout(id, ds); ImGui::SetCursorPos({0, top}); ImGui::DockSpace(id, ds, ImGuiDockNodeFlags_NoWindowMenuButton);
    if (ed.laid && ed.layoutBase.empty()) { ed.layoutBase = layoutIniHash(); ed.layoutDirty = false; } static int lc = 0; if (ed.laid && !ed.layoutBase.empty() && ++lc >= 90) { lc = 0; ed.layoutDirty = layoutIniHash() != ed.layoutBase; } int nErr = 0, nWarn = 0; { std::lock_guard<std::mutex> g(logMutex()); for (auto& l : logLines()) { if (l.level == 2) nErr++; else if (l.level == 1) nWarn++; } }
    char st[512]; snprintf(st, 512, "%s  |  %s%s  |  %zu entities  |  %zu selected  |  layout: %s%s  |  %d err  %d warn", project.name.c_str(), world.levelPath.c_str(), ed.dirty ? " *" : "", world.ents.size(), ed.sel.size(), ed.layoutName.c_str(), ed.layoutDirty ? " *" : "", nErr, nWarn); V2 p{vp->Pos.x + 7, vp->Pos.y + vp->Size.y - 18}; auto d = ImGui::GetWindowDrawList(); d->AddText(ui.regular, 12.5f, p, cTitleText, st); float sx = p.x + ui.regular->CalcTextSizeA(12.5f, 1e9f, 0, st).x + 10; d->AddText(ui.regular, 12.5f, {sx, p.y}, DIM, world.playing ? ed.paused ? "(paused)" : "(playing)" : ed.dirty ? "(unsaved)" : ""); if (ed.task) { std::string r = ed.taskName + " running..."; V2 z = ui.regular->CalcTextSizeA(12.5f, 1e9f, 0, r.c_str()); d->AddText(ui.regular, 12.5f, {vp->Pos.x + vp->Size.x - z.x - 10, p.y}, GREEN, r.c_str()); } palette(); ImGui::End();
    if (ed.showHierarchy) hierarchy(); viewport(dt); if (ed.showAssets) assets(); thumbPump(); if (ed.showConsole) console(); if (ed.showInspector) inspector(); if (ed.showStats) statistics(); codeWin(); graphWin(); sgWin(); dlgWin(); vsWin(); bpWin(); tutWin(); faceWin(); aiWin(); ctrlWin(); undoWin(); bkWin(); layoutWin(); sceneCheckWin(); meshAuditWin(); mixerWin(); savedWin(); locWin(); testWin(); deviceWin(); crashWin(); postWin(); systemsWin(); refsWin(); createWin(); profilerWin(); shaderWin(); lightingWin(); timelineWin(); poseWin(); avatarWin(); terrainWin(); voxelWin(); particleWin(); skinWin(); noiseWin(); texSynthWin(); importWin(); fabricWin(); scenesWin(); fdWin(); jobsWin(); soundWin(); ffWin(); springsWin(); fhWindows(); prefabStageWin(); platformWin(); dialogs(); confirmDialog(); quitDialog(); resizeEdges(w, h); static int focusTab = 2; if (focusTab-- == 1) ImGui::SetWindowFocus("Assets"); feTick(dt); physProbeTick(); sprBakeTick(dt); sprProbeTick(); fhProbeTick(); fjProbeTick(); if (!world.playing) world.updateTransforms(); if (world.playing) { uiToolkitDraw(); View dv2; float asp2 = ImGui::GetIO().DisplaySize.x / std::max(1.f, ImGui::GetIO().DisplaySize.y); if (world.camera(dv2, asp2)) debugTextOverlay(dv2.proj * dv2.view, ImGui::GetIO().DisplaySize.x, ImGui::GetIO().DisplaySize.y); } ImGui::Render();
    if (auto c = gpu.beginFrame(w, h)) { bool sceneView = !ed.gameView && !(world.playing && !ed.eject && !ed.sceneTab); renderer.env.debugView = sceneView ? float(ed.drawMode) : 0.f; Entity* poseE = poseTarget(); if (poseE) poseE->visible = false; renderer.begin(); world.submit(true); if (poseE) poseE->visible = true; overlayLines(); if (ed.showProbes) { std::vector<vec3> pp, pc; vec3 lo, hi; if (giProbeViz(pp, pc, lo, hi)) { vec3 c8[8] = {lo, {hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}, {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}}; const int ec[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6}, {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}}; for (auto& e2 : ec) renderer.line(c8[e2[0]], c8[e2[1]], rgba(.9f, .9f, .95f), true); for (size_t i = 0; i < pp.size(); i++) { float s = .14f; uint32_t cc = rgba(pc[i].x, pc[i].y, pc[i].z); renderer.line(pp[i] + vec3(-s, 0, 0), pp[i] + vec3(s, 0, 0), cc, true); renderer.line(pp[i] + vec3(0, -s, 0), pp[i] + vec3(0, s, 0), cc, true); renderer.line(pp[i] + vec3(0, 0, -s), pp[i] + vec3(0, 0, s), cc, true); } } } auto keep = renderer.env; if (ed.shade && !(world.playing && !ed.eject)) { renderer.env.fog = renderer.env.outline = renderer.env.bloom = renderer.env.ssr = 0; } renderer.render(c, ed.view); renderer.env = keep; gpu.beginSwapPass(c); ui.render(c); gpu.endFrame(c); } return !ed.leave;
}
}
