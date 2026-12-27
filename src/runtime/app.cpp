#include "runtime/app.h"
#include "core/phosphor.h"
#include "backends/imgui_impl_vulkan.h"
#include "runtime/cloth.h"
#include "runtime/savegame.h"
#include <filesystem>
namespace blk {
Perf perf; Project project; Ui ui; TouchPad touchPad;
bool Project::load() { raw = json::parse(readText("black.project.json"), nullptr, false); if (raw.is_discarded() || !raw.is_object()) { LOGE("black.project.json is missing or invalid"); return false; } name = raw.value("name", name); startLevel = raw.value("startLevel", "");
    scenes.clear(); defines.clear();
    if (raw.contains("scenes") && raw["scenes"].is_array()) for (auto& s : raw["scenes"]) if (s.is_string() && !s.get<std::string>().empty()) scenes.push_back(s.get<std::string>());
    if (scenes.empty() && !startLevel.empty()) scenes.push_back(startLevel);
    if (raw.contains("defines") && raw["defines"].is_array()) for (auto& s : raw["defines"]) if (s.is_string() && !s.get<std::string>().empty()) defines.push_back(s.get<std::string>());
    quality = raw.value("quality", quality); inputmap = raw.value("inputmap", inputmap); mainMenu = raw.value("mainMenu", false);
    company = raw.value("company", company); version = raw.value("version", version); bundleId = raw.value("bundleId", bundleId);
    windowW = raw.value("windowW", 0); windowH = raw.value("windowH", 0); fullscreen = raw.value("fullscreen", false);
    perf.icon = raw.value("performanceReadout", false); return true; }
static ImFont* font(const char* f, float px, const char* icons) { static std::vector<std::unique_ptr<std::vector<uint8_t>>> keep; auto& io = ImGui::GetIO(); auto get = [&](const std::string& p) { keep.push_back(std::make_unique<std::vector<uint8_t>>()); if (!readFile(p, *keep.back())) LOGE("missing font %s", p.c_str()); return keep.back().get(); }; ImFontConfig c; c.FontDataOwnedByAtlas = false; static const ImWchar pua[] = {0xe000, 0xf8ff, 0}; c.GlyphExcludeRanges = pua; /* Inter ships its own private use glyphs */ auto b = get(std::string("engine/fonts/") + f); if (b->empty()) return io.Fonts->AddFontDefault(); auto r = io.Fonts->AddFontFromMemoryTTF(b->data(), (int)b->size(), px, &c); auto i = get(std::string("engine/fonts/") + icons); if (!i->empty()) { ImFontConfig m; m.FontDataOwnedByAtlas = false; m.MergeMode = true; m.GlyphOffset.y = px * .17f; m.GlyphMinAdvanceX = px * 1.1f; static const ImWchar no[] = {0x20, 0xdfff, 0}; m.GlyphExcludeRanges = no; io.Fonts->AddFontFromMemoryTTF(i->data(), (int)i->size(), px * 1.15f, &m); } return r; }
void Ui::init(float px) { regular = font("Inter-Regular.ttf", px, "Phosphor.ttf"); semi = font("Inter-SemiBold.ttf", px, "Phosphor-Fill.ttf"); mono = ImGui::GetIO().Fonts->AddFontDefaultVector(); ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_1, gpu.dev, [](const char* n, void*) { auto p = vkGetDeviceProcAddr(gpu.dev, n); return p ? p : vkGetInstanceProcAddr(gpu.inst, n); }); ImGui_ImplVulkan_InitInfo i{}; i.ApiVersion = VK_API_VERSION_1_1; i.Instance = gpu.inst; i.PhysicalDevice = gpu.phys; i.Device = gpu.dev; i.QueueFamily = gpu.qf; i.Queue = gpu.queue; i.DescriptorPoolSize = 64; i.MinImageCount = 2; i.ImageCount = 3; i.PipelineCache = gpu.cache; i.PipelineInfoMain.RenderPass = gpu.swapPass; i.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT; ImGui_ImplVulkan_Init(&i); }
void Ui::shutdown() { gpu.waitIdle(); gpu.savePipeCache(); ImGui_ImplVulkan_Shutdown(); }
void Ui::begin() { ImGui_ImplVulkan_NewFrame(); ImGui::NewFrame(); } void Ui::render(VkCommandBuffer c) { ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), c); }
// The HUD is authored on a 720 unit tall canvas and scales to any screen.
void drawHud(ImDrawList* d, ImVec2 o, ImVec2 sz) { float k = sz.y / 720; for (auto& h : world.hud) { float x = o.x + sz.x * h.align + h.x * k, y = o.y + sz.y * h.frac + h.y * k; if (h.kind == 0) { auto f = h.w > 0 ? ui.semi : ui.regular; float s = h.size * k; ImVec2 t = f->CalcTextSizeA(s, 1e9f, 0, h.text.c_str()); ImVec2 p{std::floor(x - t.x * h.align), std::floor(y - t.y * h.frac)}; uint32_t a = (h.col >> 24) * 6 / 10; d->AddText(f, s, {p.x, p.y + std::max(1.f, 1.5f * k)}, a << 24, h.text.c_str()); d->AddText(f, s, p, h.col, h.text.c_str()); } else if (h.kind == 1) { ImVec2 p{x - h.w * k * h.align, y - h.h * k * h.frac}; d->AddRectFilled(p, {p.x + h.w * k, p.y + h.h * k}, h.col, h.size * k); } else if (h.kind == 3) { auto P = [&](float px, float py) { return ImVec2(o.x + sz.x * h.align + px * k, o.y + sz.y * h.frac + py * k); }; d->AddTriangleFilled(P(h.x, h.y), P(h.x2, h.y2), P(h.x3, h.y3), h.col); } else { float a0 = -PI / 2; if (h.size >= .999f) d->AddCircle({x, y}, h.w * k, h.col, 0, h.h * k); else if (h.size > .001f) { d->PathArcTo({x, y}, h.w * k, a0, a0 + h.size * 2 * PI, 40); d->PathStroke(h.col, 0, h.h * k); } } } }
struct TBtn { uint32_t bit; float x, y, r; const char* icon; }; static const TBtn TB[] = {{B_FIRE, -120, -150, 54, PH_CROSSHAIR}, {B_JUMP, -62, -280, 38, PH_ARROW_FAT_UP}, {B_AIM, -252, -98, 40, PH_EYE}, {B_OUTFIT, -58, -376, 26, PH_COAT_HANGER}};
void TouchPad::event(int id, int ph, float x, float y) { enabled = true; float k = H / 720; if (ph == 0 && perf.tap(x, y)) return; if (ph == 0) { for (auto& p : pts) if (p.id < 0) { p.id = id; p.at = p.start = p.last = {x, y}; p.phase = 0; p.moved = false; p.role = x < W * .42f ? 1 : 2; for (int i = 0; i < 4; i++) { float dx = x - (W + TB[i].x * k), dy = y - (H + TB[i].y * k); if (dx * dx + dy * dy < TB[i].r * TB[i].r * k * k * 1.35f) p.role = 10 + i; } return; } } for (auto& p : pts) if (p.id == id) { p.at = {x, y}; if (ph == 1 && p.phase != 0) p.moved = true; if (ph == 2) p.phase = 2; } }
void TouchPad::apply(Input& in, float w, float h) { W = w; H = h; if (!enabled) return; float k = h / 720; stick = {}; uint32_t b = 0; in.touches.clear(); for (auto& p : pts) if (p.id >= 0) { int ph = p.phase == 2 ? 2 : p.phase == 0 ? 0 : (p.moved ? 1 : 3); in.touches.push_back({p.id, ph, p.at, {p.at.x - p.last.x, p.at.y - p.last.y}, {W > 0 ? p.at.x / W : 0, H > 0 ? p.at.y / H : 0}}); if (ph != 2) { if (p.role == 1) { float dx = (p.at.x - p.start.x) / (74 * k), dy = (p.at.y - p.start.y) / (74 * k), l = std::sqrt(dx * dx + dy * dy); if (l > 1) { dx /= l; dy /= l; } stick = {dx, -dy}; if (l > 1.35f && -dy > .7f) b |= B_SPRINT; } else { in.look.x += (p.at.x - p.last.x) / k * .0048f; in.look.y += (p.at.y - p.last.y) / k * .0048f; if (p.role >= 10) b |= TB[p.role - 10].bit; } } p.last = p.at; p.moved = false; if (ph == 0) p.phase = 3; else if (ph == 2) { p.id = -1; p.role = 0; p.phase = 3; } } in.touch = true; in.move = stick; in.down = b; in.pressed = b & ~prev; prev = b; }
void TouchPad::draw(ImDrawList* d, float w, float h) { if (!enabled) return; float k = h / 720; ImVec2 c{150 * k, h - 150 * k}, n = c; for (auto& p : pts) if (p.id >= 0 && p.role == 1) { c = {p.start.x, p.start.y}; n = {c.x + stick.x * 74 * k, c.y - stick.y * 74 * k}; } d->AddCircleFilled(c, 78 * k, 0x26000000, 48); d->AddCircle(c, 78 * k, 0x59ffffff, 48, 2 * k); d->AddCircleFilled(n, 32 * k, 0x73ffffff, 32); for (auto& b : TB) { ImVec2 q{w + b.x * k, h + b.y * k}; bool on = prev & b.bit; d->AddCircleFilled(q, b.r * k, on ? 0x80ffffff : 0x40000000, 40); d->AddCircle(q, b.r * k, 0x66ffffff, 40, 2 * k); float s = b.r * k * .95f; ImVec2 t = ui.regular->CalcTextSizeA(s, 1e9f, 0, b.icon); d->AddText(ui.regular, s, {q.x - t.x / 2, q.y - t.y / 2}, 0xf0ffffff, b.icon); } }
// Dynamic resolution: hold the frame budget by trading pixels, in coarse steps so targets are rarely rebuilt.
void adaptResolution(float dt, float target, float mx) { static float t = 0, avg = 0; float ms = gpu.gpuMs > 0 ? gpu.gpuMs : dt * 1000.f * .85f; /* CPU-frame fallback when the device exposes no GPU timestamps */ avg = avg == 0 ? ms : lerp(avg, ms, .08f); t += dt; if (t < .9f) return; float& s = renderer.quality.scale; float w = s; if (avg > target * .95f) { float step = avg > target * 1.6f ? .22f : avg > target * 1.2f ? .15f : .1f; w = std::max(mx * .45f, s - step * mx); } else if (avg < target * .68f) w = std::min(mx, s + .05f * mx); if (std::fabs(w - s) > .01f) { s = w; t = 0; avg = 0; } }
// ---- performance readout ------------------------------------------------------------------------------------
static const int SHEETS[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32}; static const float BUDGET = 5;
void Perf::startTest() { if (testing()) return; rows.clear(); verdict.clear(); open = true; stage = 0; clothUnlimited = true; build(); }
void Perf::build() { // N separate sheets of 121 points in the wind, nothing else but a floor
    int count = SHEETS[stage]; json L; L["version"] = 1; json E = json::array(); int id = 1; auto add = [&](const char* name, vec3 p, vec3 s, json c) { E.push_back({{"id", id++}, {"name", name}, {"pos", {p.x, p.y, p.z}}, {"scale", {s.x, s.y, s.z}}, {"components", c}}); };
    add("Sky", {}, {1, 1, 1}, {{"Sky and sun", {{"Time of day", 15}, {"Wind (m/s)", 3}, {"Outline width", 0}}}}); add("Floor", {0, -.25f, 0}, {40, .5f, 40}, {{"Mesh", {{"Shape", "Box"}, {"Color", {.5, .5, .5}}}}, {"Rigid Body", {{"Type", "Static"}}}}); add("Eye", {0, 2.6f, -9}, {1, 1, 1}, {{"Camera", json::object()}});
    for (int i = 0; i < count; i++) add("Sheet", {(i % 8 - (std::min(count, 8) - 1) * .5f) * 1.25f, 1.6f + (i / 8) * 1.2f, 0}, {1, 1, 1}, {{"Mesh", {{"Color", {.2 + .1 * (i % 7), .45, .8 - .08 * (i % 5)}}}}, {"Cloth", {{"Shape", "Sheet"}, {"Fabric", "Cotton"}, {"Pinned", "Top edge"}, {"Width", 1}, {"Height", 1}, {"Cell size", .1}, {"Collide with other cloth", false}, {"Active distance", 200}}}});
    L["entities"] = E; world.stop(); world.fromJson(L); world.play(); t = sum = cloth = 0; n = cn = 0; }
void Perf::finish() { stage = -1; clothUnlimited = false; int smooth = 0, within = 0; float pp = 0, pc = 0; bool timed = false; for (auto& r : rows) { timed |= r.cloth > 0; if (r.ms <= 17.6f) smooth = std::max(smooth, r.points); if (r.cloth > 0 && r.cloth <= BUDGET) within = r.points; else if (r.cloth > BUDGET && pc < BUDGET && pp > 0) within = int(pp + (r.points - pp) * (BUDGET - pc) / (r.cloth - pc)); pp = (float)r.points; pc = r.cloth; if (r.cloth > BUDGET) break; }
    char b[200]; if (timed && !within) snprintf(b, sizeof b, "Too slow: %d points already pass the %.0f ms cloth budget.", rows.empty() ? 0 : rows[0].points, BUDGET); else if (timed) snprintf(b, sizeof b, "%d points fit a %.0f ms cloth budget. 60 fps held up to %d.", within, BUDGET, smooth); else snprintf(b, sizeof b, "60 fps held up to %d points. This GPU gives no timings.", smooth); verdict = b; LOGI("cloth test on %s: %s", gpu.gpuName.c_str(), b); world.pendingLevel = project.startLevel; }
void Perf::frame(float dt) { acc += dt; n++; peak = std::max(peak, dt); static float win = 0; static int wn = 0; win += dt; wn++; if (win >= .5f) { fps = wn / win; worst = peak * 1000; win = peak = 0; wn = 0; }
    if (!testing()) return; t += dt; if (t < 1.5f) { sum = 0; n = 0; return; } sum += dt; if (clothStats.gpuMs > 0) cloth += clothStats.gpuMs, cn++; if (t < 4.5f || n < 8) return;
    Row r{clothStats.verts, sum / n * 1000, cn ? cloth / cn : 0}; rows.push_back(r); LOGI("cloth test: %d points, frame %.1f ms, cloth %.2f ms", r.points, r.ms, r.cloth); bool over = r.cloth > BUDGET * 1.6f || r.ms > 34; if (over || ++stage >= int(sizeof SHEETS / sizeof *SHEETS)) finish(); else build(); }
bool Perf::tap(float x, float y) { float k = touchPad.H / 720; if (!icon) return false; x /= k; y /= k; if (x < 60 && y > 200 && y < 256) { open = !open; return true; } if (open && !testing() && x > 60 && x < 380 && y > 340 && y < 392) { startTest(); return true; } return open && x > 60 && x < 380 && y > 200 && y < 400; }
void Perf::draw(ImDrawList* d, float, float h) { float k = h / 720; auto T = [&](float x, float y, float s, uint32_t c, const char* f, auto... a) { char b[256]; snprintf(b, sizeof b, f, a...); d->AddText(ui.regular, s * k, {x * k, y * k}, c, b, nullptr, 296 * k); };
    if (icon) { d->AddCircleFilled({32 * k, 228 * k}, 20 * k, 0x59000000, 32); T(21, 217, 22, 0xe0ffffff, "%s", PH_GAUGE); } if (!open) return; bool res = !rows.empty(); d->AddRectFilled({64 * k, 200 * k}, {380 * k, (400 + (res ? 14 + 17 * rows.size() + (verdict.empty() ? 0 : 48) : 0)) * k}, 0xd9121212, 10 * k); const uint32_t W = 0xfff0f0f0, D = 0xffa8a8a8;
    T(76, 208, 24, W, "%.0f fps", fps); T(170, 214, 16, D, "worst frame %.0f ms", worst); T(76, 240, 16, W, "GPU %.1f ms at %u x %u", gpu.gpuMs, renderer.rw, renderer.rh); T(76, 262, 16, W, "Cloth %.1f ms, %d points, %d moving", clothStats.gpuMs, clothStats.verts, clothStats.active); static const char* LV[] = {"full quality", "fewer steps", "fewer iterations", "nearest two only"}; T(76, 284, 16, W, "Cloth detail: %s", LV[std::clamp(clothStats.level, 0, 3)]); T(76, 306, 14, D, "%.40s", gpu.gpuName.c_str());
    d->AddRectFilled({76 * k, 342 * k}, {368 * k, 388 * k}, testing() ? 0xff303030 : 0xffd07a2d, 8 * k); if (testing()) T(90, 355, 17, W, "Testing %d of %d...", stage + 1, int(sizeof SHEETS / sizeof *SHEETS)); else T(90, 355, 17, W, "%s", touchPad.enabled ? "Test cloth speed (up to 1 minute)" : "F4: test cloth speed"); float y = 400; for (auto& r : rows) { T(76, y, 14, D, "%4d points: cloth %.1f ms, frame %.1f ms", r.points, r.cloth, r.ms); y += 17; } if (!verdict.empty()) T(76, y + 4, 15, W, "%s", verdict.c_str()); }
float debugEye[6]; bool debugEyeOn = false;
bool requestQuit = false, menuActive = false;
UserSettings userSettings;
// ---- user settings (main-menu Settings page; <project>/saved/settings.json) ----
static std::string settingsPath() { std::string d = vfs().writeDir; if (d.empty()) d = (std::filesystem::path(vfs().projectDir).parent_path() / "saved").string(); return d + "/settings.json"; }
static float clamp01f(float v) { return std::clamp(v, 0.f, 1.f); }
void UserSettings::load() { loaded = true; FILE* f = fopen(settingsPath().c_str(), "rb"); if (!f) return; char b[8192]; size_t n = fread(b, 1, sizeof b, f); fclose(f);
    json j = json::parse(b, b + n, nullptr, false); if (!j.is_object()) return;
    scale = std::clamp(j.value("scale", scale), .25f, 1.f); fsr = std::clamp(j.value("fsr", fsr), 0, 5); if (!j.contains("fsrV") && fsr >= 1) fsr = std::min(5, fsr + 1); /* v1 settings predate Ultra Quality mode */ fsrSharp = clamp01f(j.value("fsrSharp", fsrSharp)); gpuPref = std::clamp(j.value("gpuPref", gpuPref), 0, 2);
    shadowSize = j.value("shadowSize", shadowSize); if (shadowSize != 1024 && shadowSize != 2048 && shadowSize != 4096) shadowSize = 2048;
    shadows = j.value("shadows", shadows); taa = j.value("taa", taa); qualityPreset = std::clamp(j.value("qualityPreset", qualityPreset), 0, 2); fsrSet = j.contains("fsr") && (fsr != 0 || qualityPreset == 1); sharpSet = j.contains("fsrSharp") && (std::fabs(fsrSharp - .2f) > 1e-4f || qualityPreset == 1); /* migrated defaults: a saved fsr=0/sharp=.2 under Auto/Mobile means "never chosen", not an explicit Off */
    master = clamp01f(j.value("master", master)); sfx = clamp01f(j.value("sfx", sfx)); ui = clamp01f(j.value("ui", ui)); ambience = clamp01f(j.value("ambience", ambience)); music = clamp01f(j.value("music", music));
    fullscreen = j.value("fullscreen", fullscreen); if (j.contains("keys") && j["keys"].is_object()) for (auto& [k, v] : j["keys"].items()) if (v.is_string()) keys[k] = v.get<std::string>(); }
void UserSettings::save() const { json j; j["scale"] = scale; j["fsr"] = fsr; j["fsrSharp"] = fsrSharp; j["shadowSize"] = shadowSize; j["shadows"] = shadows; j["taa"] = taa; j["qualityPreset"] = qualityPreset;
    j["fsrV"] = 2; j["gpuPref"] = gpuPref; j["master"] = master; j["sfx"] = sfx; j["ui"] = ui; j["ambience"] = ambience; j["music"] = music; j["fullscreen"] = fullscreen; j["keys"] = json::object(); for (auto& [k, v] : keys) j["keys"][k] = v;
    saveWriteFileAtomic(settingsPath(), j.dump(2)); }
void UserSettings::reset() { *this = UserSettings(); loaded = true; }
bool UserSettings::effectiveMobile() const {
    if (qualityPreset == 2) return true; if (qualityPreset == 1) return false;   /* explicit menu choice wins */
    if (project.quality == "mobile") return true; if (project.quality == "desktop") return false;
    return gpu.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;       /* Auto: real iGPUs get the mobile path */ }
void UserSettings::apply() const { auto& q = renderer.quality;
    bool wm = effectiveMobile(); bool mob = wm && qualityPreset != 1; /* Auto on a mobile-class GPU (or explicit Mobile preset): perf defaults, unless the user explicitly set a value */
    q.shadows = shadows; q.taa = taa;
    q.shadowSize = mob ? std::min(shadowSize, 1024) : shadowSize;
    if (qualityPreset == 1) q.pcf = 8; else if (mob) q.pcf = 4;
    if (wm != q.mobile) renderer.setMobile(wm, q.pcf);   /* live: rebuilds outline + PCF-baked mesh pipelines */
    int useFsr = fsrSet ? fsr : (mob ? 2 : fsr);
    fsrSetSharpness(sharpSet ? fsrSharp : (mob ? .25f : fsrSharp));
    fsrSetMode(useFsr);
    if (!useFsr) { q.scale = scale; if (mob && renderer.outH) q.scale = std::min(q.scale, std::max(.5f, 720.f / float(renderer.outH))); }
    else if (mob && renderer.outH) { float cap = std::max(.3f, 720.f / float(renderer.outH)); if (q.scale > cap) q.scale = cap; }
    if (renderer.outW) renderer.resize(renderer.outW, renderer.outH);
    LOGI("[quality] preset=%d mobile=%d fsr=%d scale=%.2f shadow=%d pcf=%d", qualityPreset, wm ? 1 : 0, useFsr, q.scale, q.shadowSize, q.pcf);
    audioMasterSet(master); audioBusVol(0, sfx); audioBusVol(1, ui); audioBusVol(2, ambience); audioBusVol(3, music); }
// Main-menu shell: shown at boot when the project enables it (black.project.json "mainMenu").
// Play loads the boot scene (scenes[0]); every profile scene is listed; Esc in game returns here.
static void menuLaunch(const std::string& sc) { if (sc.empty()) return; world.clear(); world.load(sc); world.play(); menuActive = false; LOGI("[menu] loading %s", sc.c_str()); }
static int menuPage = 0;   // 0 = main, 1 = settings
static void drawMainMenu(ImDrawList* d, ImVec2 S) {
    (void)d;
    auto& st = userSettings;
    ImGui::SetNextWindowPos({S.x * .5f, S.y * .42f}, ImGuiCond_Always, {.5f, .5f});
    ImGui::SetNextWindowSize({menuPage ? 540.f : 440.f, 0.f}, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {28, 22});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.045f, .05f, .07f, .84f));
    if (ImGui::Begin("##mainmenu", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar)) {
        float w = ImGui::GetContentRegionAvail().x;
        if (menuPage == 1) { /* ---------------- settings page ---------------- */
            ImGui::PushFont(ui.semi, 26); ImGui::TextUnformatted(PH_GEAR "  Settings"); ImGui::PopFont();
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.62f, .63f, .66f, 1));
            ImGui::TextUnformatted("Saved automatically to saved/settings.json");
            ImGui::PopStyleColor(); ImGui::Dummy({0, 6});
            auto changed = [&] { st.apply(); st.save(); };
            auto sliderDone = [&] { if (ImGui::IsItemDeactivatedAfterEdit()) changed(); };
            bool dirty = false;
            ImGui::TextDisabled("Graphics");
            const char* presets[] = {"Auto", "Desktop", "Mobile"};
            ImGui::SetNextItemWidth(220); if (ImGui::BeginCombo("Quality preset", presets[st.qualityPreset])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(presets[i], i == st.qualityPreset)) { st.qualityPreset = i; dirty = true; } ImGui::EndCombo(); }
            const char* gpuNames[] = {"Auto (best available)", "Integrated GPU (power boost / battery)", "Discrete GPU (maximum performance)"};
            ImGui::SetNextItemWidth(220); if (ImGui::BeginCombo("Graphics processor", gpuNames[st.gpuPref])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(gpuNames[i], i == st.gpuPref)) { st.gpuPref = i; gpu.pref = i; dirty = true; } ImGui::EndCombo(); }
            ImGui::TextDisabled("GPU choice applies on next launch (device is picked at startup)");
            if (st.fsr) ImGui::BeginDisabled();
            { float pct = st.scale * 100; ImGui::SetNextItemWidth(300); if (ImGui::SliderFloat("Render scale", &pct, 50.f, 100.f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) { st.scale = pct / 100; st.apply(); } }
            sliderDone();
            if (st.fsr) ImGui::EndDisabled();
            const char* fsrNames[] = {"Off", "Ultra quality (1.3x)", "Quality (1.5x)", "Balanced (1.7x)", "Performance (2x)", "Ultra performance (3x)"};
            ImGui::SetNextItemWidth(300); if (ImGui::BeginCombo("Upscaling (FSR-style)", fsrNames[st.fsr])) { for (int i = 0; i < 6; i++) if (ImGui::Selectable(fsrNames[i], i == st.fsr)) { st.fsr = i; st.fsrSet = true; dirty = true; } ImGui::EndCombo(); }
            ImGui::SetNextItemWidth(300); if (ImGui::SliderFloat("Upscaler sharpness", &st.fsrSharp, 0.f, 1.f, "%.2f")) { st.sharpSet = true; st.apply(); }
            sliderDone();
            if (ImGui::Checkbox("Shadows", &st.shadows)) dirty = true;
            const char* shSizes[] = {"1024", "2048", "4096"}; int shi = st.shadowSize == 1024 ? 0 : st.shadowSize == 4096 ? 2 : 1;
            ImGui::SetNextItemWidth(220); if (ImGui::BeginCombo("Shadow map size", shSizes[shi])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(shSizes[i], i == shi)) { st.shadowSize = i == 0 ? 1024 : i == 2 ? 4096 : 2048; dirty = true; } ImGui::EndCombo(); }
            if (ImGui::Checkbox("Temporal anti-aliasing (TAA)", &st.taa)) dirty = true;
            if (ImGui::Checkbox("Fullscreen (desktop)", &st.fullscreen)) dirty = true;
            ImGui::Dummy({0, 4}); ImGui::TextDisabled("Audio");
            auto vol = [&](const char* n, float& v) { float pct = v * 100; ImGui::SetNextItemWidth(300); if (ImGui::SliderFloat(n, &pct, 0.f, 100.f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp)) { v = pct / 100; st.apply(); } sliderDone(); };
            vol("Master volume", st.master); vol("Effects (SFX)", st.sfx); vol("Interface (UI)", st.ui); vol("Ambience", st.ambience); vol("Music", st.music);
            if (dirty) changed();
            ImGui::Dummy({0, 8});
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Button("Restore defaults", {w * .48f, 36})) { st.reset(); changed(); }
            ImGui::SameLine();
            if (ImGui::Button("Back", {w * .48f, 36})) menuPage = 0;
            ImGui::End();
            ImGui::PopStyleVar();
            return;
        }
        /* ---------------- main page ---------------- */
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.55f, .68f, .92f, 1));
        const char* over = "B L A C K   E N G I N E";
        float ow = ImGui::CalcTextSize(over).x; ImGui::SetCursorPosX((ImGui::GetWindowSize().x - ow) * .5f); ImGui::TextUnformatted(over);
        ImGui::PopStyleColor(); ImGui::Dummy({0, 2});
        ImGui::PushFont(ui.semi, 38); float tw = ImGui::CalcTextSize(project.name.c_str()).x; ImGui::SetCursorPosX((ImGui::GetWindowSize().x - tw) * .5f); ImGui::TextUnformatted(project.name.c_str()); ImGui::PopFont();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.62f, .63f, .66f, 1));
        std::string sub = "Black Engine"; if (!project.scenes.empty()) sub += "  ·  boot: " + project.scenes[0];
        float sw = ImGui::CalcTextSize(sub.c_str()).x; ImGui::SetCursorPosX((ImGui::GetWindowSize().x - sw) * .5f); ImGui::TextUnformatted(sub.c_str());
        ImGui::PopStyleColor();
        { auto dl = ImGui::GetWindowDrawList(); auto cp = ImGui::GetCursorScreenPos(); float cx = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x * .5f; dl->AddRectFilled({cx - 90, cp.y + 2}, {cx + 90, cp.y + 4}, ImGui::ColorConvertFloat4ToU32({.25f, .55f, .95f, .9f})); }
        ImGui::Dummy({0, 16});
        auto sceneLabel = [](const std::string& sc) { std::string s = sc; if (s.rfind("levels/", 0) == 0) s = s.substr(7); if (s.size() > 7 && s.compare(s.size() - 7, 7, ".blevel") == 0) s = s.substr(0, s.size() - 7); return s; };
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.13f, .38f, .68f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.19f, .49f, .86f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.09f, .29f, .54f, 1));
        ImGui::SetNextItemWidth(-1);
        if (!project.scenes.empty() && ImGui::Button((PH_PLAY "  Play"), {w, 54})) menuLaunch(project.scenes[0]);
        ImGui::PopStyleColor(3);
        ImGui::Dummy({0, 12}); ImGui::TextDisabled("SCENES"); ImGui::Dummy({0, 4});
        for (auto& sc : project.scenes) { ImGui::SetNextItemWidth(-1); if (ImGui::Button((PH_MAP_TRIFOLD "  " + sceneLabel(sc)).c_str(), {w, 38})) menuLaunch(sc); ImGui::Dummy({0, 3}); }
        ImGui::Dummy({0, 6});
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Button((PH_GEAR "  Settings"), {w, 42})) menuPage = 1;
        ImGui::Dummy({0, 6});
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Button((PH_SIGN_OUT "  Quit"), {w, 42})) requestQuit = true;
        ImGui::Dummy({0, 12});
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.45f, .46f, .5f, 1));
        { std::string ver = "Vulkan renderer · " + std::to_string(project.scenes.size()) + (project.scenes.size() == 1 ? " scene" : " scenes"); float vw = ImGui::CalcTextSize(ver.c_str()).x; ImGui::SetCursorPosX(std::max(0.f, (ImGui::GetWindowSize().x - vw) * .5f)); ImGui::TextUnformatted(ver.c_str()); ImGui::Dummy({0, 3}); }
        const char* controls = "WASD move · mouse look · Space jump · E interact · Esc menu";
        float cw = ImGui::CalcTextSize(controls).x; ImGui::SetCursorPosX(std::max(0.f, (ImGui::GetWindowSize().x - cw) * .5f)); ImGui::TextUnformatted(controls);
        if (!project.defines.empty()) { std::string ds; for (auto& x : project.defines) { if (!ds.empty()) ds += " "; ds += x; } float dw = ImGui::CalcTextSize(ds.c_str()).x; ImGui::SetCursorPosX((ImGui::GetWindowSize().x - dw) * .5f); ImGui::TextUnformatted(ds.c_str()); }
        ImGui::PopStyleColor();
    }
    ImGui::End(); ImGui::PopStyleVar(2); ImGui::PopStyleColor();
}
void playerFrame(uint32_t w, uint32_t h, float dt) {
    static bool menuInit = false;
    if (!menuInit) { menuInit = true; menuActive = project.mainMenu && world.ents.empty(); if (!userSettings.loaded) userSettings.load(); userSettings.apply();
        if (const char* mp = getenv("BLACK_MENU_PAGE"); mp && !strcmp(mp, "settings")) { menuActive = true; menuPage = 1; } }   /* headless captures of the settings page */
    
    renderer.resize(w, h); perf.frame(dt); touchPad.apply(world.input, (float)w, (float)h); world.update(dt);  world.input.begin(); View v; if (!world.camera(v, w / float(h))) { v.cam = {0, 2, -5}; v.view = lookAt(v.cam, {0, 1, 0}, {0, 1, 0}); v.proj = perspective(1, w / float(h), .1f, 200); } if (debugEyeOn) { v.cam = {debugEye[0], debugEye[1], debugEye[2]}; v.view = lookAt(v.cam, {debugEye[3], debugEye[4], debugEye[5]}, {0, 1, 0}); }
    ui.begin(); auto d = ImGui::GetBackgroundDrawList(); auto S = ImGui::GetIO().DisplaySize; d->AddImage((ImTextureID)renderer.output(), {0, 0}, S); drawHud(d, {0, 0}, S); uiToolkitDraw(); { View dv3; float asp3 = S.x / std::max(1.f, S.y); if (world.camera(dv3, asp3)) debugTextOverlay(dv3.proj * dv3.view, S.x, S.y); }
    if (!menuActive && project.mainMenu && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { menuActive = true; world.stop(); world.clear(); LOGI("[menu] back to main menu"); }
    if (menuActive) drawMainMenu(d, S); touchPad.draw(d, S.x, S.y); if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) perf.open = !perf.open; if (ImGui::IsKeyPressed(ImGuiKey_F4, false)) perf.startTest(); perf.draw(d, S.x, S.y); ImGui::Render();
    auto c = gpu.beginFrame(w, h); if (!c) return; renderer.begin(); world.submit(false); renderer.render(c, v); gpu.beginSwapPass(c); ui.render(c); gpu.endFrame(c);
}
}
