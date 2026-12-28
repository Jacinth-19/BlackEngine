// Black Editor - shared editor state, document operations, theme and small widgets
#pragma once
#include "editor/editor.h"
#include "runtime/app.h"
#include "runtime/plugins.h"
#include "runtime/navmesh.h"
#include "runtime/inputmap.h"
#include "runtime/spline.h"
#include "runtime/vsdbg.h"
#include "runtime/terrain.h"
#include "core/phosphor.h"
#include "imgui_internal.h"
#include "ImGuizmo.h"
#include "misc/cpp/imgui_stdlib.h"
#include <fstream>
#include <sstream>
#define GLFW_INCLUDE_NONE
#include "GLFW/glfw3.h"
#include <filesystem>
#include <thread>
#include <atomic>
#include <unordered_map>
#include "stb_image.h"
#include "stb_image_write.h"
#include "astcenc.h"
#include "core/zones.h"
#include "runtime/ktx2.h"
#include "backends/imgui_impl_vulkan.h"
namespace blk {
namespace fs = std::filesystem;
using V2 = ImVec2; static ImU32 C(uint32_t rgb, float a = 1) { return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, int(a * 255)); }
static ImU32 DIM = C(0x7d7d80), TXT = C(0xdededf), GREEN = C(0x9fd668), TEAL = C(0x3fc7a0), ORANGE = C(0xf0934a), PURPLE = C(0xc07cf0), BLUE = C(0x67b3f5), YELLOW = C(0xf2c25b), CORAL = C(0xf07a5c), INDIGO = C(0x7f86f2), PINK = C(0xec7fb1), GREY = C(0x9a9a9e);
// Theme tokens for hardcoded shell drawing (title/top bars, rows, canvases).
// Values here are the DARK theme; applyThemeColors() rewrites them per theme.
static ImU32 cChildBg = C(0x0c0c0d), cSelRow = C(0x2d2d30), cHoverRow = C(0x1b1b1d), cGuide = C(0x303033),
    cTitleBar = C(0x1a1d1d), cTopBar = C(0x0e0e0f), cTextHi = C(0xffffff), cTitleText = C(0xd2d2d4),
    cHoverBg = C(0x2a2a2d), cSearchBg = C(0x19191b), cCanvasDot = C(0x242428), cCardBg = C(0x1a1a20), cCardBgHover = C(0x26262c);
struct Cam { vec3 p{4, 2.4f, 6}; float yaw = 215 * DEG, pitch = -.18f, speed = 5; vec3 f() const { return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)}; } vec3 r() const { return normalize(cross(f(), {0, 1, 0})); } vec3 u() const { return cross(r(), f()); } void aim(vec3 d) { yaw = std::atan2(d.x, d.z); pitch = std::asin(std::clamp(d.y, -1.f, 1.f)); } };
struct BPProfile { std::string name = "New profile"; int platform = 0; std::vector<std::string> scenes; int quality = 0; std::string defines; std::string inputmap = "inputmap.json"; bool mainMenu = false; };
struct Thumb { Image img; ImTextureID id = 0; bool failed = false; };
struct EdScene { std::string path; std::map<int, int> toFile; bool dirty = false; };
struct FePose { vec3 pos, rot, scale{1, 1, 1}; }; /* Batch FE: authored pose snapshot for edit-time physics */
static struct Ed {
    GLFWwindow* win = nullptr; std::vector<int> sel; Cam cam; ImGuizmo::OPERATION op = ImGuizmo::TRANSLATE; bool local = false, snap = false; float snapT = .25f, snapR = 15, snapS = .1f; bool grid = true, wire = true, icons = true; int shade = 0;
    bool paused = false, step = false, eject = false, dirty = false, laid = false; std::string snapshot; std::vector<std::string> hist; int hi = -1; char hSearch[96] = "", pSearch[96] = "", aSearch[96] = "", cSearch[96] = "", palette[128] = ""; bool palOpen = false; int palSel = 0; float assetSize = 84; bool sgOpen = false; std::string sgPath; json sg; bool dlgOpen = false; std::string dlgPath, dlgSel; json dlg; bool vsOpen = false; std::string vsPath = "scripts/test_vs.vs.json"; json vs; float sgBase[3] = {.95f, .92f, .86f}, sgAmt = 1, sgRough = .3f;
    bool leave = false; bool autoSave = true; float autoEvery = 120, autoT = 0; bool confirmOpen = false; std::string confirmPath, confirmKind; std::string dir = "levels"; int aFilter = 0, logFilter = 0; int newTemplate = 1; bool navShow = false; bool sculpt = false, sculpting = false; int sculptMode = 0; float brushSize = 6, brushStrength = 4, sculptFlatY = 0; bool scrollLog = true; std::string codePath, code, codeSaved; bool codeOpen = false; bool bpOpen = false, bpLoaded = false;
    /* Project Settings dialog buffers (synced from black.project.json on open) + Preferences + tutorial */
    bool projOpen = false, prefsOpen = false, tutOpen = false, hubOpen = false; bool tutOnOpen = false; int drawMode = 0;
    int theme = 0; /* 0 dark, 1 light: Preferences > Appearance; BLACK_EDITOR_THEME overrides */
    float uiScale = 1.0f; bool gizmo = true;
    bool undoOpen = false, bkOpen = false;
    bool showHierarchy = true, showInspector = true, showAssets = true, showConsole = true, showStats = true;
    bool gameView = false, sceneTab = false; /* viewport tabs: Game (player cam) vs Scene (editor cam); neither = legacy auto */
    /* Jasper-ported tool windows (Dec 2026 batch) */
    bool showVoxel = false, showTerrain = false, showAvatar = false, showPose = false, showProfiler = false, showCheck = false, showAudit = false, showMixer = false, showSaved = false, showLoc = false, showTests = false, showDevices = false, showCrashes = false, showPost = false, showSystems = false, showShaders = false, showLighting = false, showProbes = false, showTimeline = false, showPlatform = false, showParticles = false, showSkinW = false, showTexS = false, showNoiseG = false, showImport = false, showFabric = false; int fabricProbe = 0; bool showFrameDbg = false, fdProbe = false, fdLogged = false; int fdSel = -1, fdPassF = 0; std::string fdFilter;
    /* Batch FD: Jobs/Memory + Sound Browser/Captures */ bool showJobs = false, jobsProbe = false, jobsLogged = false; bool showSounds = false, soundProbe = false; int sndStage = 0, sndFrame = 0, sndHandle = -1; float sndVol = .8f; std::string sndStatus, sndName;
    /* Batch FE: edit-time physics placement */ bool physEdit = false, gizmoDrag = false, physProbe = false; int physProbeFrame = 0, physProbeCube = 0, physProbeSlab = 0; float physProbeY0 = 0, physProbeY1 = 0; std::map<int, FePose> feSnap;
    /* Batch FF: input recording/replay */ bool showFF = false, ffProbe = false;
    /* Batch FH: mega-batch windows + probes */
    bool showTitle = false, showVC = false, showImgView = false, showFontInsp = false, showHeight = false, showLoading = false, showBuildRep = false, showAnimStats = false, showGameStats = false, showShadowBud = false, showDope = false, showLattice = false, showMask = false, showMorphs = false, showRagdoll = false, showPostAuth = false, showFluid = false, showCrowd = false, showCvars = false;
    bool fhProbe = false; int fhStage = 0, fhFrame = 0, fhEnt = -1; float fhT0 = 0; bool fjProbe = false; int fjStage = 0; bool safeShow = false; bool grassPaint = false;
    char fhTitleText[128] = "BLACKENGINE", fhTitleFile[128] = "title1"; float fhTitleSize = 90, fhTitleBevel = 2, fhTitleGlow = 14, fhTitleFlare = .7f; bool fhTitleGrad = true; float fhTitleTop[3] = {.95f, .8f, .45f}, fhTitleBot[3] = {.55f, .3f, .12f};
    char fhVcMsg[256] = ""; int fhVcTab = 0; std::string fhVcOut;
    char fhImgPath[192] = "textures/wood.png"; float fhImgZoom = 1;
    char fhHeightPath[192] = "textures/height.png"; float fhHeightScale = 10, fhHeightBase = 0; bool fhHeightInvert = false;
    char fhLoadTitle[128] = "Loading", fhLoadSub[192] = "Please wait..."; char fhLoadTips[512] = "Tip: press Ctrl+P to play"; float fhLoadCol[3] = {.3f, .7f, 1.f};
    int fhDopeClip = 0; float fhDopeT = 0; int fhDopeJoint = -1; char fhDopePreview[128] = "anim/_dope_preview.json";
    char fhMaskName[64] = "hero"; float fhMaskW[7] = {1, 1, 1, 1, 1, 1, 1}; /* All Head Torso LArm RArm LLeg RLeg */
    int fhCrowdN = 8; float fhCrowdRad = 6, fhCrowdSpeed = 1.4f;
    char fhFluidGraph[128] = "fx/sparks.json"; float fhFluidRate = 60, fhFluidGrav = 3, fhFluidSize = .08f; float fhFluidCol[3] = {.3f, .7f, 1.f};
    bool fhFilePick = false; char fhFilePickTarget[8] = ""; char fhFileFilter[64] = ""; std::string fhFileDir = "";
    char fhSprClip[128] = ""; bool fhSprUseClip = false; int fhSprExc = 0; /* 0 bump 1 clip */
    std::string fhStatus; std::vector<int> fhCrowdEnts;
    /* Batch FG: SpringFX window + bake + probe */
    bool showSprings = false, sprProbe = false; int sprProbeStage = 0, sprSelEnt = -1, sprSelGroup = -1, sprPreset = 0; char sprRootBuf[128] = "", sprNewBuf[64] = ""; float sprBakeSecs = 2.5f; bool sprLoop = true; std::string sprStatus; int sprBakeEnt = -1; float sprBakeT = 0, sprBumpT = 0; bool sprPreRoll = true, sprBakeRec = false; int sprBakeFps = 60, sprBakeFrames = 0; std::vector<int> sprBakeJoints; std::vector<quat> sprBakeOut; char ffPath[128] = "input/rec1.json"; bool ffLoop = false; std::string ffStatus;
    std::vector<std::string> dirBack, dirFwd; bool dirHistNav = false; /* Assets folder history */
    int clipId = 0, renaming = 0; char renameBuf[128] = ""; /* hierarchy clipboard + F2 rename */
    /* Batch EZ: prefab instance editing */ bool prefabNewOpen = false, prefabProbeStage = false, prefabProbeTest = false, prefabProbeInst = false; char prefabName[128] = ""; int prefabNewId = 0, prefabPendingId = 0; std::string prefabPending, prefabStage, prefabStashPath; json prefabStash; bool prefabStashDirty = false;
    /* Multi-scene editing */ std::vector<EdScene> scenes; int activeScene = 0; bool showScenes = false; int msProbe = 0;
    std::vector<std::pair<int, std::string>> checkIssues; bool checkRan = false;
    bool refsOpen = false; std::string refsTarget; std::vector<std::string> refs;
    bool createOpen = false, createModal = false; int createKind = 0; char createName[128] = "";
    std::string locFile, locSaved; json locData; char locSearch[64] = ""; bool locDirty = false;
    float mixPrev[5] = {1, 1, 1, 1, 1}; bool mixMute[5] = {};
    std::string crashText, crashName;
    fs::file_time_type codeMtime{};
    int layoutVariant = 0; std::string layoutName = "Default", layoutBase, layoutPendingName, layoutPendingIni;
    json layoutPendingPanels; bool layoutDirty = false, layoutConfirm = false; char layoutNameBuf[64] = "";
    std::vector<float> frameHist; std::vector<std::pair<std::string, Cam>> bk;
    std::unordered_map<std::string, Thumb> thumbs; std::vector<std::string> thumbQueue; /* Assets previews, generated lazily */ int tileBrush = 1; /* Tilemap Inspector grid brush (raw gid) */
    /* Engine AI assistant (provider config persisted WITHOUT the API key) */
    bool aiOpen = false; int aiProvider = 0, aiMode = 0; /* mode: 0 Ask, 1 Plan, 2 Agent */
    char aiBase[160] = "http://127.0.0.1:11434", aiModel[96] = "llama3.1", aiKey[160] = "", aiInput[1024] = "";
    std::vector<std::pair<std::string, std::string>> aiLog; std::string aiTool, aiToolKind, aiToolLevel, aiToolDesc; bool aiToolPending = false;
    /* Face graph editor */
    bool faceOpen = false; std::string facePath = "face/greeting.face.json"; json face; int faceSel = 0;
    /* Animation controller editor (states + parameter transitions) */
    bool ctrlOpen = false; std::string ctrlPath = "anim/controller.json"; json ctrl; int ctrlSel = 0, ctrlTrSel = 0;
    char pjName[128] = "", pjCompany[128] = "", pjVersion[32] = "1.0", pjBundle[128] = "", pjDefines[512] = "", pjInputmap[128] = "inputmap.json";
    int pjWinW = 1476, pjWinH = 826, pjQuality = 0, pjBoot = 0; bool pjFullscreen = false, pjMainMenu = false; std::vector<BPProfile> profiles; int bpSel = 0; char bpName[64] = "", bpDefines[512] = "", bpInputmap[128] = "", bpScene[256] = ""; bool bpSynced = false; std::string graphPath; json graph; bool graphOpen = false, keysOpen = false, aboutOpen = false, inputOpen = false, importOpen = false, saveAsOpen = false, newOpen = false; std::string importPath, saveAs; float worst = 0, worstT = 0, worstShow = 0, fps = 0; View view; V2 vpPos, vpSize; std::atomic<bool> task{false}; std::string taskName; int scrollTo = 0; bool quit = false; std::unordered_map<std::string, std::vector<std::string>> hooks; float navT = 1; vec3 navFrom, navTo;
} ed;
static void applyThemeColors() { bool L = ed.theme == 1;
    TXT = C(L ? 0x1c1c1e : 0xdededf); DIM = C(L ? 0x8e8e93 : 0x7d7d80); GREY = C(L ? 0x9a9aa0 : 0x9a9a9e);
    GREEN = C(L ? 0x4d8f2f : 0x9fd668); TEAL = C(L ? 0x1f8a70 : 0x3fc7a0); ORANGE = C(L ? 0xc05f1e : 0xf0934a);
    PURPLE = C(L ? 0x8a4fd0 : 0xc07cf0); BLUE = C(L ? 0x2f6fb0 : 0x67b3f5); YELLOW = C(L ? 0xa67c1a : 0xf2c25b);
    CORAL = C(L ? 0xc04a38 : 0xf07a5c); INDIGO = C(L ? 0x5560d8 : 0x7f86f2); PINK = C(L ? 0xb84f78 : 0xec7fb1);
    cChildBg = C(L ? 0xe2e2e6 : 0x0c0c0d); cSelRow = C(L ? 0xc9d9ee : 0x2d2d30); cHoverRow = C(L ? 0xdbdbdf : 0x1b1b1d); cGuide = C(L ? 0xc4c4ca : 0x303033);
    cTitleBar = C(L ? 0xd9d9de : 0x1a1d1d); cTopBar = C(L ? 0xe4e4e8 : 0x0e0e0f); cTextHi = C(L ? 0x111113 : 0xffffff); cTitleText = C(L ? 0x2a2a2e : 0xd2d2d4);
    cHoverBg = C(L ? 0xd4d4da : 0x2a2a2d); cSearchBg = C(L ? 0xffffff : 0x19191b); cCanvasDot = C(L ? 0xc9c9cf : 0x242428); cCardBg = C(L ? 0xe2e2e7 : 0x1a1a20); cCardBgHover = C(L ? 0xcfcfd8 : 0x26262c); }

static std::string engineRoot(); static std::string projectRoot();
// ---- Assets thumbnails: CPU-rendered previews (image / 3D model / level game view / text / waveform),
// ---- cached on disk under .blackeditor/thumbs, uploaded to ImGui textures on demand ----
struct PxBuf { int w = 0, h = 0; std::vector<uint8_t> px; uint8_t* at(int x, int y) { return &px[(y * w + x) * 4]; } const uint8_t* at(int x, int y) const { return &px[(y * w + x) * 4]; } };
static PxBuf pxCanvas(int w, int h, uint8_t r, uint8_t g, uint8_t b) { PxBuf o; o.w = w; o.h = h; o.px.resize((size_t)w * h * 4); for (int i = 0; i < w * h; i++) { o.px[i * 4 + 0] = r; o.px[i * 4 + 1] = g; o.px[i * 4 + 2] = b; o.px[i * 4 + 3] = 255; } return o; }
static void pxSet(PxBuf& o, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { if (x < 0 || y < 0 || x >= o.w || y >= o.h) return; uint8_t* p = o.at(x, y); if (a == 255) { p[0] = r; p[1] = g; p[2] = b; p[3] = 255; } else { float t = a / 255.f; p[0] = uint8_t(p[0] * (1 - t) + r * t); p[1] = uint8_t(p[1] * (1 - t) + g * t); p[2] = uint8_t(p[2] * (1 - t) + b * t); } }
static void pxRect(PxBuf& o, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) pxSet(o, x, y, r, g, b, a); }
static const int THW = 192, THH = 144;
static std::string thumbFsPath(const std::string& p) { std::error_code ec; if (fs::exists(p, ec)) return p; std::string q = vfs().projectDir + "/" + p; if (fs::exists(q, ec)) return q; return p; }
static bool thumbFromImage(PxBuf& out, const std::string& path) {
    int w = 0, h = 0, ch = 0; uint8_t* d = stbi_load(thumbFsPath(path).c_str(), &w, &h, &ch, 4); if (!d || !w || !h) return false;
    out = pxCanvas(THW, THH, 38, 40, 47);
    float sc = std::min(THW / (float)w, THH / (float)h); int dw = std::max(1, (int)(w * sc)), dh = std::max(1, (int)(h * sc)); int ox = (THW - dw) / 2, oy = (THH - dh) / 2;
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) { float fx = (x + .5f) / sc - .5f, fy = (y + .5f) / sc - .5f; fx = std::clamp(fx, 0.f, w - 1.001f); fy = std::clamp(fy, 0.f, h - 1.001f); int x0 = (int)fx, y0 = (int)fy; float tx = fx - x0, ty = fy - y0; uint8_t* o = out.at(ox + x, oy + y);
        for (int c = 0; c < 4; c++) o[c] = uint8_t(d[(y0 * w + x0) * 4 + c] * (1 - tx) * (1 - ty) + d[(y0 * w + x0 + 1) * 4 + c] * tx * (1 - ty) + d[((y0 + 1) * w + x0) * 4 + c] * (1 - tx) * ty + d[((y0 + 1) * w + x0 + 1) * 4 + c] * tx * ty + .5f); }
    stbi_image_free(d); return true; }
static bool thumbFromModel(PxBuf& out, const std::string& path) {
    Model* m = renderer.model(path); if (!m || m->mesh.cpuP.empty() || m->mesh.cpuI.empty()) return false;
    auto& P = m->mesh.cpuP; auto& I = m->mesh.cpuI;
    vec3 E = normalize(vec3(1, .75f, 1)), R = normalize(cross(E, vec3(0, 1, 0))), U = cross(R, E), L = normalize(vec3(-.4f, .85f, .35f));
    std::vector<vec3> pr(P.size()); float mnx = 1e30f, mxx = -1e30f, mny = 1e30f, mxy = -1e30f;
    for (size_t i = 0; i < P.size(); i++) { float sx = dot(P[i], R), sy = dot(P[i], U); pr[i] = {sx, sy, dot(P[i], E)}; mnx = std::min(mnx, sx); mxx = std::max(mxx, sx); mny = std::min(mny, sy); mxy = std::max(mxy, sy); }
    out = pxCanvas(THW, THH, 30, 33, 41);
    for (int y = 0; y < THH; y++) { uint8_t* row = out.at(0, y); float t = y / (float)THH; uint8_t r = uint8_t(34 - 14 * t), g = uint8_t(37 - 15 * t), b = uint8_t(45 - 17 * t); for (int x = 0; x < THW; x++) { uint8_t* q = row + x * 4; q[0] = r; q[1] = g; q[2] = b; } }
    float rgx = std::max(mxx - mnx, 1e-5f), rgy = std::max(mxy - mny, 1e-5f), fit = std::min((THW - 24) / rgx, (THH - 28) / rgy);
    auto proj = [&](const vec3& p, float& sx, float& sy) { sx = (THW - rgx * fit) / 2 + (p.x - mnx) * fit; sy = THH - 14 - (THH - 28 - rgy * fit) / 2 - (p.y - mny) * fit; };
    float cx = THW / 2.f;
    { float rx = rgx * fit * .38f, ry = 9.f, cyy = THH - 16; for (int y = int(cyy - ry); y < cyy + ry; y++) { float dy = (y - cyy) / ry; if (std::fabs(dy) > 1) continue; float dx = std::sqrt(1 - dy * dy) * rx; for (int x = int(cx - dx); x < cx + dx; x++) pxSet(out, x, y, 0, 0, 0, 80); } }
    struct Tri { float ax, ay, bx, by, cx2, cy2, dep, sh; }; std::vector<Tri> tris; tris.reserve(I.size() / 3);
    for (size_t t = 0; t + 2 < I.size(); t += 3) { vec3 a = P[I[t]], b = P[I[t + 1]], c = P[I[t + 2]]; vec3 n = cross(b - a, c - a); float nl = length(n); if (nl < 1e-12f) continue; n = n / nl; if (dot(n, E) < 0) n = -n; float sh = .34f + .66f * std::max(0.f, dot(n, L)); Tri tr;
        proj(pr[I[t]], tr.ax, tr.ay); proj(pr[I[t + 1]], tr.bx, tr.by); proj(pr[I[t + 2]], tr.cx2, tr.cy2); tr.dep = (pr[I[t]].z + pr[I[t + 1]].z + pr[I[t + 2]].z) / 3; tr.sh = sh; tris.push_back(tr); }
    std::sort(tris.begin(), tris.end(), [](const Tri& a, const Tri& b) { return a.dep < b.dep; });
    for (auto& tr : tris) { int x0 = std::max(0, (int)std::floor(std::min({tr.ax, tr.bx, tr.cx2}))), x1 = std::min(THW - 1, (int)std::ceil(std::max({tr.ax, tr.bx, tr.cx2}))); int y0 = std::max(0, (int)std::floor(std::min({tr.ay, tr.by, tr.cy2}))), y1 = std::min(THH - 1, (int)std::ceil(std::max({tr.ay, tr.by, tr.cy2})));
        float den = (tr.by - tr.cy2) * (tr.ax - tr.cx2) + (tr.cx2 - tr.bx) * (tr.ay - tr.cy2); if (std::fabs(den) < 1e-9f) continue;
        uint8_t cr = uint8_t(168 * tr.sh), cg = uint8_t(176 * tr.sh), cb = uint8_t(192 * tr.sh);
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { float w0 = ((tr.by - tr.cy2) * (x - tr.cx2) + (tr.cx2 - tr.bx) * (y - tr.cy2)) / den; float w1 = ((tr.cy2 - tr.ay) * (x - tr.cx2) + (tr.ax - tr.cx2) * (y - tr.cy2)) / den; float w2 = 1 - w0 - w1; if (w0 >= -0.01f && w1 >= -0.01f && w2 >= -0.01f) pxSet(out, x, y, cr, cg, cb); } }
    return true; }
static bool thumbFromLevel(PxBuf& out, const std::string& path) {
    // Game-viewport thumbnail: software-render the level from its own Camera
    // (the same view the editor Game tab shows) — flat wrapped lambert,
    // material base colours, depth fog, sky gradient from the level's sun.
    json j = json::parse(readText(path), nullptr, false); if (!j.is_object() || !j.contains("entities") || !j["entities"].is_array()) return false;
    auto jv3 = [](const json& e, const char* k, vec3 d) { auto it = e.find(k); if (it == e.end() || !it->is_array() || it->size() < 3) return d; return vec3((*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()); };
    struct LE { const json* e; mat4 w; int st = 0; };
    std::vector<LE> les; std::unordered_map<int, int> byId;
    for (auto& e : j["entities"]) { if (!e.is_object()) continue; byId[e.value("id", 0)] = (int)les.size(); les.push_back({&e, {}, 0}); }
    if (les.empty()) return false;
    std::function<mat4(int)> wmat = [&](int i) -> mat4 { LE& le = les[i]; if (le.st) return le.w; le.st = 1;
        mat4 m = trs(jv3(*le.e, "pos", {}), fromEuler(jv3(*le.e, "rot", {})), jv3(*le.e, "scale", {1, 1, 1}));
        int par = le.e->value("parent", 0); auto it = byId.find(par); if (par && it != byId.end() && it->second != i) m = wmat(it->second) * m;
        le.w = m; le.st = 2; return m; };
    vec3 sunDir = normalize(vec3(.4f, .8f, .3f));
    for (auto& le : les) { const json& e = *le.e; if (e.contains("components") && e["components"].is_object() && e["components"].contains("Sky and sun")) { const json& sk = e["components"]["Sky and sun"]; float el = (sk.value("Time of day", 12.f) - 6) / 12 * PI, yw = sk.value("Sun yaw", 35.f) * DEG; sunDir = normalize(vec3(std::cos(el) * std::cos(yw), std::sin(el), std::cos(el) * std::sin(yw))); break; } }
    float dayF = std::clamp((sunDir.y + .15f) / .4f, 0.f, 1.f);
    vec3 zen = lerp(vec3(.05f, .07f, .14f), vec3(.27f, .5f, .85f), dayF), hor = lerp(vec3(.3f, .22f, .18f), vec3(.8f, .85f, .9f), dayF);
    if (sunDir.y < 0) sunDir = normalize(vec3(-sunDir.x, std::max(-sunDir.y, .3f), -sunDir.z)); // moon direction, like the renderer
    struct LT { vec3 a, b, c, n, col; };
    std::vector<LT> tris; tris.reserve(65536);
    vec3 bmn{1e30f}, bmx{-1e30f};
    auto addRange = [&](const Mesh& g, size_t first, size_t cnt, const mat4& w, vec3 base) {
        for (size_t t = first; t + 2 < first + cnt && t + 2 < g.cpuI.size(); t += 3) {
            vec3 a = xfPoint(w, g.cpuP[g.cpuI[t]]), b = xfPoint(w, g.cpuP[g.cpuI[t + 1]]), c = xfPoint(w, g.cpuP[g.cpuI[t + 2]]);
            vec3 n = cross(b - a, c - a); float nl = length(n); if (nl < 1e-10f) continue;
            for (auto& p : {a, b, c}) { bmn = vmin(bmn, p); bmx = vmax(bmx, p); }
            tris.push_back({a, b, c, n / nl, base}); } };
    bool haveCam = false; mat4 camW{}; float camFov = 60;
    vec3 cen{}; int nCen = 0;
    for (int i = 0; i < (int)les.size(); i++) { const json& e = *les[i].e;
        if (!e.value("visible", true) || e.value("template", false)) continue;
        if (!e.contains("components") || !e["components"].is_object()) continue;
        const json& comps = e["components"];
        mat4 w = wmat(i);
        if (comps.contains("Camera") && !haveCam) { haveCam = true; camW = w; camFov = comps["Camera"].value("Field of view", 60.f); }
        if (comps.contains("Mesh")) { const json& mc = comps["Mesh"]; int si = 0; std::string sn = mc.value("Shape", std::string("Box")); for (int k = 0; k < 7; k++) if (sn == SHAPES[k]) si = k;
            vec3 col = jv3(mc, "Color", {.8f, .8f, .8f}) * jv3(mc, "Color", {.8f, .8f, .8f});
            if (mc.value("Opacity", 1.f) < .99f) col = lerp(col, hor, .5f);
            if (auto* g = renderer.shape(si)) addRange(*g, 0, g->cpuI.size(), w, col); }
        if (comps.contains("Model Instance")) { const json& mc = comps["Model Instance"]; std::string mp = mc.value("Path", std::string()); vec3 tint = jv3(mc, "Tint", {1, 1, 1});
            if (!mp.empty()) if (auto* mo = renderer.model(thumbFsPath(mp))) {
                if (mo->mesh.subs.empty()) addRange(mo->mesh, 0, mo->mesh.cpuI.size(), w, tint);
                else for (auto& sb : mo->mesh.subs) { vec3 bc = tint; if (sb.mat < mo->matDesc.size()) { auto& bd = mo->matDesc[sb.mat].base; bc = {tint.x * bd[0], tint.y * bd[1], tint.z * bd[2]}; } addRange(mo->mesh, sb.first[0], sb.count[0], w, bc); } } }
        if (comps.contains("Ocean")) { const json& oc = comps["Ocean"]; vec3 dc = jv3(oc, "Deep color", {.004f, .09f, .16f}); if (auto* g = renderer.shape(4)) addRange(*g, 0, g->cpuI.size(), w, {dc.x * 3, dc.y * 3, dc.z * 3}); }
        cen += w.pos(); nCen++; }
    if (tris.empty()) return false;
    if (tris.size() > 110000) { int stride = int(std::ceil(tris.size() / 110000.0)); std::vector<LT> keep; keep.reserve(tris.size() / stride); for (size_t i = 0; i < tris.size(); i += stride) keep.push_back(tris[i]); tris.swap(keep); }
    vec3 eye, fwd, upv; float fovD = camFov;
    if (haveCam) { eye = camW.pos(); fwd = normalize(camW.col(2)); upv = normalize(camW.col(1)); }
    else { vec3 c = (bmn + bmx) * .5f; float r = std::max(length(bmx - bmn) * .5f, 1.f); eye = c + normalize(vec3(1, .55f, 1)) * r * 1.9f; fwd = normalize(c - eye); upv = {0, 1, 0}; fovD = 50; }
    if (length(upv) < .5f) upv = {0, 1, 0};
    mat4 V = lookAt(eye, eye + fwd, upv), P = perspective(fovD * DEG, THW / float(THH), .05f, 10000.f);
    float rad = std::max(length(bmx - bmn) * .5f, 1.f);
    out = pxCanvas(THW, THH, 24, 26, 31);
    for (int y = 0; y < THH; y++) { vec3 bg = lerp(zen, hor, std::pow(y / float(THH - 1), 1.5f)); uint8_t* row = out.at(0, y); for (int x = 0; x < THW; x++) { uint8_t* q = row + x * 4; q[0] = uint8_t(std::clamp(bg.x, 0.f, 1.f) * 255); q[1] = uint8_t(std::clamp(bg.y, 0.f, 1.f) * 255); q[2] = uint8_t(std::clamp(bg.z, 0.f, 1.f) * 255); q[3] = 255; } }
    struct PT { float ax, ay, bx, by, cx, cy, dep; vec3 col; };
    std::vector<PT> pts; pts.reserve(tris.size());
    for (auto& t : tris) {
        float dep = (length(t.a - eye) + length(t.b - eye) + length(t.c - eye)) / 3;
        float sh = .38f + .72f * std::clamp(dot(t.n, sunDir) * .5f + .5f, 0.f, 1.f);
        float fogF = std::clamp((dep - rad * .5f) / (rad * 2.5f), 0.f, .8f);
        vec3 col = lerp(t.col * sh, hor, fogF);
        auto g = [](float v) { return std::pow(std::clamp(v, 0.f, 1.6f), .4545f); };
        col = {g(col.x), g(col.y), g(col.z)};
        // clip against the near plane in view space (camera looks down -Z):
        // triangles crossing the camera plane would otherwise smear full-screen
        std::vector<vec3> poly{xfPoint(V, t.a), xfPoint(V, t.b), xfPoint(V, t.c)};
        { std::vector<vec3> o; const float NZ = -.05f;
          for (size_t i = 0; i < poly.size(); i++) { vec3 cur = poly[i], nxt = poly[(i + 1) % poly.size()]; bool ci = cur.z <= NZ, ni = nxt.z <= NZ;
            if (ci) o.push_back(cur);
            if (ci != ni) { float tt = (NZ - cur.z) / (nxt.z - cur.z); o.push_back(cur + (nxt - cur) * tt); } }
          poly.swap(o); }
        if (poly.size() < 3) continue;
        auto scr = [&](const vec3& vp, float& sx, float& sy) { vec4 c = P * vec4(vp, 1); sx = (c.x / c.w * .5f + .5f) * THW; sy = (1 - (c.y / c.w * .5f + .5f)) * THH; };
        float ax, ay, bx, by, cx2, cy2; scr(poly[0], ax, ay);
        for (size_t k = 1; k + 1 < poly.size(); k++) { scr(poly[k], bx, by); scr(poly[k + 1], cx2, cy2); pts.push_back({ax, ay, bx, by, cx2, cy2, dep, col}); } }
    std::sort(pts.begin(), pts.end(), [](const PT& a, const PT& b) { return a.dep > b.dep; }); // far first (painter)
    for (auto& tr : pts) { int x0 = std::max(0, (int)std::floor(std::min({tr.ax, tr.bx, tr.cx}))), x1 = std::min(THW - 1, (int)std::ceil(std::max({tr.ax, tr.bx, tr.cx}))); int y0 = std::max(0, (int)std::floor(std::min({tr.ay, tr.by, tr.cy}))), y1 = std::min(THH - 1, (int)std::ceil(std::max({tr.ay, tr.by, tr.cy})));
        float den = (tr.by - tr.cy) * (tr.ax - tr.cx) + (tr.cx - tr.bx) * (tr.ay - tr.cy); if (std::fabs(den) < 1e-9f) continue;
        uint8_t cr = uint8_t(std::clamp(tr.col.x, 0.f, 1.f) * 255), cg = uint8_t(std::clamp(tr.col.y, 0.f, 1.f) * 255), cb = uint8_t(std::clamp(tr.col.z, 0.f, 1.f) * 255);
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { float w0 = ((tr.by - tr.cy) * (x - tr.cx) + (tr.cx - tr.bx) * (y - tr.cy)) / den; float w1 = ((tr.cy - tr.ay) * (x - tr.cx) + (tr.ax - tr.cx) * (y - tr.cy)) / den; float w2 = 1 - w0 - w1; if (w0 >= -0.01f && w1 >= -0.01f && w2 >= -0.01f) pxSet(out, x, y, cr, cg, cb); } }
    return true; }
bool thumbRenderText(const std::vector<uint8_t>& fontBytes, const std::string& text, int outW, int outH, std::vector<uint8_t>& outPx);
static bool thumbFromText(PxBuf& out, const std::string& path) {
    std::vector<uint8_t> bytes; if (!readFile(path, bytes) || bytes.empty()) return false;
    static std::vector<uint8_t> fontBytes; static bool tried = false;
    if (!tried) { tried = true;
        if (readFile("engine/fonts/Inter-Regular.ttf", fontBytes) && !fontBytes.empty()) {}
        else { std::string bases[2] = {engineRoot() + "/content/fonts/Inter-Regular.ttf", projectRoot() + "/../../content/fonts/Inter-Regular.ttf"};
            for (auto& fp : bases) { std::ifstream f(fp, std::ios::binary); if (f) { fontBytes.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); if (!fontBytes.empty()) break; } } } }
    if (fontBytes.empty()) return false;
    std::string text(bytes.begin(), bytes.end());
    PxBuf tmp; tmp.w = THW; tmp.h = THH;
    if (!thumbRenderText(fontBytes, text, THW, THH, tmp.px)) return false;
    out = tmp; return true; }
static bool thumbFromWav(PxBuf& out, const std::string& path) {
    std::vector<uint8_t> b; if (!readFile(path, b) || b.size() < 44) return false;
    auto rd16 = [&](size_t o) -> uint16_t { return uint16_t(b[o] | (b[o + 1] << 8)); };
    auto rd32 = [&](size_t o) -> uint32_t { return uint32_t(b[o]) | (uint32_t(b[o + 1]) << 8) | (uint32_t(b[o + 2]) << 16) | (uint32_t(b[o + 3]) << 24); };
    if (memcmp(b.data(), "RIFF", 4)) return false;
    int ch = 0, bits = 0, fmt = 0; size_t dataOff = 0, dataSize = 0;
    for (size_t o = 12; o + 8 <= b.size();) { uint32_t sz = rd32(o + 4); if (!memcmp(b.data() + o, "fmt ", 4) && sz >= 16) { fmt = rd16(o + 8); ch = rd16(o + 10); bits = rd16(o + 22); } else if (!memcmp(b.data() + o, "data", 4)) { dataOff = o + 8; dataSize = std::min<size_t>(sz, b.size() - dataOff); break; } o += 8 + sz + (sz & 1); }
    int bps = bits / 8; if (!ch || !bps || !dataOff) return false;
    if (!((fmt == 1 && (bits == 16 || bits == 8)) || (fmt == 3 && bits == 32))) return false;
    size_t frames = dataSize / (ch * bps); if (!frames) return false;
    auto sample = [&](size_t f) -> float { size_t o = dataOff + f * ch * bps; if (fmt == 3) { float v; memcpy(&v, b.data() + o, 4); return v; } if (bits == 16) { int16_t v; memcpy(&v, b.data() + o, 2); return v / 32768.f; } return (int(b[o]) - 128) / 128.f; };
    out = pxCanvas(THW, THH, 24, 26, 31);
    for (int x = 0; x < THW; x++) { pxSet(out, x, THH / 2, 70, 76, 86); }
    for (int x = 0; x < THW; x++) { size_t f0 = x * frames / THW, f1 = std::max(f0 + 1, (x + 1) * frames / THW); float mn = 1, mx = -1; size_t stride = std::max<size_t>(1, (f1 - f0) / 4096);
        for (size_t f = f0; f < f1; f += stride) { float v = sample(f); mn = std::min(mn, v); mx = std::max(mx, v); }
        int y0 = THH / 2 - int(mx * (THH / 2 - 10)), y1 = THH / 2 - int(mn * (THH / 2 - 10));
        for (int y = y0; y <= y1; y++) pxSet(out, x, y, 110, 215, 170); }
    return true; }
static bool thumbFromBtex(PxBuf& out, const std::string& path) {
    std::vector<uint8_t> f; if (!readFile(path, f) || f.size() < 24) return false;
    uint32_t w = 0, h = 0, bw = 0, bh = 0; const uint8_t* src = nullptr; size_t srcBytes = 0; bool srgb = false, rawRGBA = false;
    if (ktx2IsKtx2(f.data(), f.size())) { Ktx2Info ki; Ktx2Kind kind; uint32_t bytes = 0;
        if (!ktx2Parse(f.data(), f.size(), ki) || !ktx2BlockInfo(ki.vkFormat, kind, bw, bh, bytes, srgb) || ki.levels.empty()) return false;
        w = ki.w; h = ki.h; src = f.data() + ki.levels[0].off; srcBytes = ki.levels[0].len;
        if (kind == KTX2_RGBA8) rawRGBA = true; else if (kind != KTX2_ASTC) return false;
    } else { if (memcmp(f.data(), "BTEX", 4)) return false; BtexHeader bhdr; memcpy(&bhdr, f.data(), sizeof bhdr);
        w = bhdr.w; h = bhdr.h; bw = bhdr.block; bh = bhdr.block; srgb = bhdr.srgb != 0; src = f.data() + sizeof bhdr; srcBytes = f.size() - sizeof bhdr; }
    if (!w || !h || w > 8192 || h > 8192) return false;
    static std::map<uint32_t, astcenc_context*> actx;
    std::vector<uint8_t> px((size_t)w * h * 4);
    if (rawRGBA) { if (srcBytes < px.size()) return false; memcpy(px.data(), src, px.size()); }
    else { if (!bw || !bh || bw > 12 || bh > 12) return false;
        size_t need = (size_t)((w + bw - 1) / bw) * ((h + bh - 1) / bh) * 16; if (srcBytes < need) return false;
        uint32_t key = bw * 256 + bh + (srgb ? 4096 : 0);
        if (!actx[key]) { astcenc_config c; astcenc_config_init(srgb ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, bw, bh, 1, ASTCENC_PRE_FASTEST, ASTCENC_FLG_DECOMPRESS_ONLY, &c); astcenc_context_alloc(&c, 1, &actx[key]); }
        void* sl = px.data(); astcenc_image ai{w, h, 1, ASTCENC_TYPE_U8, &sl}; astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
        astcenc_decompress_image(actx[key], src, need, &ai, &sw, 0); astcenc_decompress_reset(actx[key]); }
    out = pxCanvas(THW, THH, 32, 34, 40);
    float sc = std::min(THW / (float)w, THH / (float)h); int dw = std::max(1, (int)(w * sc)), dh = std::max(1, (int)(h * sc)); int ox = (THW - dw) / 2, oy = (THH - dh) / 2;
    for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++) { float fx = std::clamp((x + .5f) / sc - .5f, 0.f, w - 1.001f), fy = std::clamp((y + .5f) / sc - .5f, 0.f, h - 1.001f); int x0 = (int)fx, y0 = (int)fy; float tx = fx - x0, ty = fy - y0; uint8_t* o = out.at(ox + x, oy + y);
        for (int c = 0; c < 4; c++) o[c] = uint8_t(px[((size_t)y0 * w + x0) * 4 + c] * (1 - tx) * (1 - ty) + px[((size_t)y0 * w + x0 + 1) * 4 + c] * tx * (1 - ty) + px[((size_t)(y0 + 1) * w + x0) * 4 + c] * (1 - tx) * ty + px[((size_t)(y0 + 1) * w + x0 + 1) * 4 + c] * tx * ty + .5f); }
    return true; }
static bool thumbFromBspr(PxBuf& out, const std::string& path) {
    std::string tex;
    std::vector<uint8_t> f;
    if (readFile(path, f)) { std::string txt(f.begin(), f.end());
        auto pos = txt.find("\"texture\"");
        if (pos != std::string::npos) { auto colon = txt.find(':', pos); auto q1 = colon == std::string::npos ? std::string::npos : txt.find('"', colon + 1); auto q2 = q1 == std::string::npos ? std::string::npos : txt.find('"', q1 + 1);
            if (q2 != std::string::npos) tex = txt.substr(q1 + 1, q2 - q1 - 1); } }
    std::vector<std::string> cand;
    fs::path pp(path);
    if (!tex.empty()) { cand.push_back(tex); cand.push_back((pp.parent_path() / tex).string()); cand.push_back((pp.parent_path() / "content" / tex).string()); }
    cand.push_back((pp.parent_path() / (pp.stem().string() + ".btex")).string());
    for (auto& c : cand) { if (thumbFromBtex(out, thumbFsPath(c))) return true; if (thumbFromBtex(out, c)) return true; }
    return false; }
static bool genThumb(const std::string& path, PxBuf& out) {
    std::string ext = fs::path(path).extension().string(); for (auto& c : ext) c = char(std::tolower((unsigned char)c));
    if (ext == ".btex" || ext == ".ktx2") return thumbFromBtex(out, path);
    if (ext == ".bspr") return thumbFromBspr(out, path);
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp" || ext == ".gif" || ext == ".webp") return thumbFromImage(out, path);
    if (ext == ".bmdl") return thumbFromModel(out, path);
    if (ext == ".blevel") return thumbFromLevel(out, path);
    if (ext == ".wav") return thumbFromWav(out, path);
    if (ext == ".lua" || ext == ".json" || ext == ".txt" || ext == ".md" || ext == ".csv" || ext == ".xml" || ext == ".glsl" || ext == ".face" || ext == ".vs") return thumbFromText(out, path);
    return false; }
static std::string thumbCacheDir() { return projectRoot() + "/.blackeditor/thumbs"; }
static std::string thumbKey(const std::string& path) { std::error_code ec; auto sz = fs::file_size(thumbFsPath(path), ec); auto mt = fs::last_write_time(thumbFsPath(path), ec); std::string s2 = fs::absolute(thumbFsPath(path), ec).string() + "|" + std::to_string((unsigned long long)sz) + "|" + std::to_string((unsigned long long)mt.time_since_epoch().count());
    if (fs::path(path).extension() == ".blevel") s2 += "|gameview2"; /* cache bump: level thumbs are now game-view renders, not plans */ if (fs::path(path).extension() == ".bspr") { std::error_code ec2; fs::path sib = thumbFsPath(path); sib.replace_extension(".btex"); auto ssz = fs::file_size(sib, ec2); auto smt = fs::last_write_time(sib, ec2); s2 += "|bspr" + std::to_string((unsigned long long)ssz) + "|" + std::to_string((unsigned long long)smt.time_since_epoch().count()); } unsigned long long h = 1469598103934665603ULL; for (unsigned char c : s2) { h ^= c; h *= 1099511628211ULL; } char b[32]; snprintf(b, sizeof b, "%llx", h); return b; }
static ImTextureID thumbGet(const std::string& path) { auto it = ed.thumbs.find(path); if (it != ed.thumbs.end()) return it->second.id;
    if (std::find(ed.thumbQueue.begin(), ed.thumbQueue.end(), path) == ed.thumbQueue.end() && ed.thumbQueue.size() < 256) ed.thumbQueue.push_back(path); return 0; }
static void thumbPump() { auto tEnd = std::chrono::steady_clock::now() + std::chrono::milliseconds(3); int budget = 4; /* realtime: ~3ms/frame of decode, never hitch the UI */
    while (budget-- > 0 && !ed.thumbQueue.empty() && std::chrono::steady_clock::now() < tEnd) { BK_ZONE("Thumb gen"); std::string path = ed.thumbQueue.front(); ed.thumbQueue.erase(ed.thumbQueue.begin()); if (ed.thumbs.count(path)) continue;
        Thumb t; PxBuf buf; std::string cf = thumbCacheDir() + "/" + thumbKey(path) + ".png"; bool ok = false;
        int cw = 0, ch2 = 0, cch = 0; uint8_t* cd = stbi_load(cf.c_str(), &cw, &ch2, &cch, 4);
        if (cd && cw == THW && ch2 == THH) { buf.w = THW; buf.h = THH; buf.px.assign(cd, cd + (size_t)THW * THH * 4); ok = true; }
        if (cd) stbi_image_free(cd);
        if (!ok && genThumb(path, buf)) { std::error_code ec; fs::create_directories(thumbCacheDir(), ec); stbi_write_png(cf.c_str(), buf.w, buf.h, 4, buf.px.data(), buf.w * 4); ok = true; }
        if (ok) { t.img = gpu.image(buf.w, buf.h, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); gpu.uploadImage(t.img, buf.px.data(), buf.px.size(), {0}); t.id = (ImTextureID)ImGui_ImplVulkan_AddTexture(t.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); }
        else t.failed = true;
        ed.thumbs[path] = t; } }
static Entity* cur() { return ed.sel.empty() ? nullptr : world.get(ed.sel.back()); } static bool isSel(int id) { return std::find(ed.sel.begin(), ed.sel.end(), id) != ed.sel.end(); }
static bool match(const std::string& s, const char* q) { if (!*q) return true; return std::search(s.begin(), s.end(), q, q + strlen(q), [](char a, char b) { return tolower(a) == tolower(b); }) != s.end(); }
static bool ends(const std::string& s, const char* e) { size_t n = strlen(e); return s.size() >= n && s.compare(s.size() - n, n, e) == 0; }
// Undo keeps whole-level snapshots: simple, and always correct.

// ---- Multi-scene editing (additive scenes composed in one World) --------------
// Each open .blevel is a scene. Entities keep live ids in the shared World; a
// per-scene live->file id map translates on save. The scene table rides inside
// undo/play snapshots as a top-level "editorScenes" key (runtime ignores it).
static int sceneOfId(int id) { for (int i = 0; i < (int)ed.scenes.size(); i++) if (ed.scenes[i].toFile.count(id)) return i; return -1; }
static const EdScene* scenePtr(int i) { return i >= 0 && i < (int)ed.scenes.size() ? &ed.scenes[i] : nullptr; }
static void sceneEnsureMembership() {
    if (ed.scenes.empty()) return;
    for (auto& e : world.ents) { if (e->dead || sceneOfId(e->id) >= 0) continue;
        int si = e->parent ? sceneOfId(e->parent) : -1;
        if (si < 0) si = std::clamp(ed.activeScene, 0, (int)ed.scenes.size() - 1);
        ed.scenes[si].toFile[e->id] = e->id; }
}
static bool sceneAnyDirty() { for (auto& sc : ed.scenes) if (sc.dirty) return true; return false; }
static json scenesToJson() {
    json a = json::array();
    for (int i = 0; i < (int)ed.scenes.size(); i++) { auto& sc = ed.scenes[i]; json o; o["path"] = sc.path; o["dirty"] = sc.dirty; json ids = json::array(); for (auto& [l, f] : sc.toFile) ids.push_back(json{l, f}); o["ids"] = ids; if (i == ed.activeScene) o["active"] = true; a.push_back(o); }
    return a;
}
static void scenesFromJson(const json& j) {
    ed.scenes.clear(); ed.activeScene = 0;
    if (j.is_array()) for (size_t i = 0; i < j.size(); i++) { auto& o = j[i]; EdScene sc; sc.path = o.value("path", ""); sc.dirty = o.value("dirty", false);
        if (o.contains("ids")) for (auto& pr : o["ids"]) if (pr.is_array() && pr.size() == 2) sc.toFile[pr[0].get<int>()] = pr[1].get<int>();
        if (o.value("active", false)) ed.activeScene = (int)i; ed.scenes.push_back(std::move(sc)); }
}
static json editorSnapJson() { json j = world.toJson(); if (!ed.scenes.empty()) j["editorScenes"] = scenesToJson(); return j; }
static void editorRestoreJson(const json& j) {
    world.fromJson(j);
    if (j.contains("editorScenes")) { scenesFromJson(j["editorScenes"]); sceneEnsureMembership(); if (auto* sc = scenePtr(ed.activeScene)) world.levelPath = sc->path; }
    else ed.scenes.clear();
}
static void scenesResetSingle(const std::string& path) {
    ed.scenes.clear(); EdScene sc; sc.path = path;
    for (auto& e : world.ents) if (!e->dead) sc.toFile[e->id] = e->id;
    ed.scenes.push_back(std::move(sc)); ed.activeScene = 0;
}
static bool sceneAdd(const std::string& path, bool makeActive) {
    std::string t = readText(path); if (t.empty()) { LOGE("[scenes] not found: %s", path.c_str()); return false; }
    json j = json::parse(t, nullptr, false); if (j.is_discarded() || !j.contains("entities")) { LOGE("[scenes] bad level file: %s", path.c_str()); return false; }
    std::set<int> used; for (auto& e : world.ents) if (!e->dead) used.insert(e->id);
    int hint = used.empty() ? 1 : *used.rbegin() + 1;
    auto alloc = [&]() { while (used.count(hint)) hint++; used.insert(hint); return hint++; };
    EdScene sc; sc.path = path;
    std::map<int, int> fileToLive; std::vector<std::pair<int, int>> parents; std::vector<int> fresh;
    for (auto& ej : j["entities"]) {
        int fid = ej.value("id", 0); int live;
        if (fid > 0 && !used.count(fid)) { used.insert(fid); live = fid; } else live = alloc();
        Entity* ne = world.entFrom(ej, live);
        fileToLive[fid] = live; sc.toFile[live] = fid; fresh.push_back(live);
        parents.push_back({live, ej.value("parent", 0)}); ne->parent = 0;
    }
    for (auto& [live, fp] : parents) { auto* ne = world.get(live); if (!ne) continue; auto it = fileToLive.find(fp); if (fp && it != fileToLive.end()) { ne->parent = it->second; if (auto* par = world.get(it->second)) par->kids.push_back(live); } }
    world.updateTransforms();
    for (int id : fresh) if (auto* e = world.get(id)) if (e->get<CFabric>()) fabricEnsure(*e);
    ed.scenes.push_back(std::move(sc));
    if (makeActive) { ed.activeScene = (int)ed.scenes.size() - 1; world.levelPath = path; }
    LOGI("[scenes] added %s (%d entities, %zu scenes open)", path.c_str(), (int)fresh.size(), ed.scenes.size());
    return true;
}
static bool sceneSaveTo(int idx, const std::string& path) {
    auto* sc = scenePtr(idx); if (!sc) return false;
    std::string out = "{\"version\":1,\"entities\":[\n"; bool first = true;
    for (auto& e : world.ents) { if (e->dead) continue; auto it = sc->toFile.find(e->id); if (it == sc->toFile.end()) continue;
        json ej = world.entJson(*e); ej["id"] = it->second;
        if (e->parent) { auto pit = sc->toFile.find(e->parent); if (pit != sc->toFile.end()) ej["parent"] = pit->second; else ej.erase("parent"); }
        if (!first) out += ",\n"; first = false; out += ej.dump(); }
    out += "\n]}\n";
    if (!writeText(path, out)) return false;
    ed.scenes[idx].dirty = false;
    return true;
}
static void sceneClose(int idx) {
    auto* sc = scenePtr(idx); if (!sc || ed.scenes.size() <= 1) return;
    std::vector<int> ids; for (auto& [l, f] : sc->toFile) ids.push_back(l);
    ed.scenes.erase(ed.scenes.begin() + idx);
    for (int id : ids) world.destroy(id);
    world.purge();
    if (ed.activeScene > idx) ed.activeScene--; else if (ed.activeScene >= (int)ed.scenes.size()) ed.activeScene = (int)ed.scenes.size() - 1;
    if (auto* a = scenePtr(ed.activeScene)) world.levelPath = a->path;
    LOGI("[scenes] closed scene %d (%d entities removed)", idx, (int)ids.size());
}
static void saveSceneGo(int idx, const std::string& p, bool repoint) {
    if (world.playing) { LOGW("stop the game before saving"); return; }
    if (sceneSaveTo(idx, p)) { if (repoint) { ed.scenes[idx].path = p; if (idx == ed.activeScene) world.levelPath = p; } ed.dirty = sceneAnyDirty(); ed.autoT = 0; if (!ends(p, ".autosave")) { std::error_code ec; fs::remove(fs::path(p + ".autosave"), ec); } LOGI("saved scene %s", p.c_str()); }
    else LOGE("could not write %s", p.c_str());
}
static void saveAllScenes() {
    if (ed.scenes.empty()) return;
    for (int i = 0; i < (int)ed.scenes.size(); i++) if (ed.scenes[i].dirty) saveSceneGo(i, ed.scenes[i].path, false);
    ed.dirty = sceneAnyDirty();
}

static void commit() { if (world.playing) return; sceneEnsureMembership(); { int si = ed.sel.empty() ? -1 : sceneOfId(ed.sel[0]); if (si < 0 && !ed.scenes.empty()) si = std::clamp(ed.activeScene, 0, (int)ed.scenes.size() - 1); if (si >= 0) ed.scenes[si].dirty = true; } std::string s = editorSnapJson().dump(); if (ed.hi >= 0 && ed.hist[ed.hi] == s) return; ed.hist.resize(ed.hi + 1); ed.hist.push_back(std::move(s)); if (ed.hist.size() > 80) ed.hist.erase(ed.hist.begin()); ed.hi = (int)ed.hist.size() - 1; ed.dirty = true; }
static void fixSel() { ed.sel.erase(std::remove_if(ed.sel.begin(), ed.sel.end(), [](int i) { return !world.get(i); }), ed.sel.end()); }
static void undo(int d) { if (world.playing || ed.hi + d < 0 || ed.hi + d >= (int)ed.hist.size()) return; ed.hi += d; editorRestoreJson(json::parse(ed.hist[ed.hi])); ed.dirty = true; fixSel(); }
static void release() { uiInputCaptured = false; glfwSetInputMode(ed.win, GLFW_CURSOR, GLFW_CURSOR_NORMAL); ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse; }
static void capture() { uiInputCaptured = true; glfwSetInputMode(ed.win, GLFW_CURSOR, GLFW_CURSOR_DISABLED); ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse; }
static void feSet(bool on); static void feBake(); /* Batch FE (defined in editor.cpp) */
static void fhPlayCheck() { /* Batch FH: warn when Play loads assets missing from disk (Check Build Content in Play) */
    int missing = 0, checked = 0;
    auto chk = [&](const std::string& ref, const char* what) { if (ref.empty()) return; checked++; std::string full = ref.rfind("engine/", 0) == 0 ? vfs().engineDir + "/" + ref.substr(7) : vfs().projectDir + "/content/" + ref; std::error_code ec; if (!fs::exists(full, ec)) { missing++; LOGW("[playcheck] missing %s: %s", what, ref.c_str()); } };
    for (auto& e : world.ents) { if (!e || e->dead) continue;
        if (auto* m2 = e->get<CModel>()) chk(m2->path, "model");
        if (auto* m2 = e->get<CMesh>()) chk(m2->texture, "texture");
        if (auto* sc = e->get<CScript>()) chk(sc->path, "script");
        if (auto* an = e->get<CAnimator>()) { chk(an->graph, "anim graph"); chk(an->pose, "pose"); chk(an->maskPath, "avatar mask"); }
        if (auto* vd = e->get<CVideo>()) chk(vd->source, "video");
        if (auto* am = e->get<CAmbience>()) chk(am->sound, "ambience");
        if (auto* lt = e->get<CLattice>()) chk(lt->src, "lattice source");
    }
    LOGI("[playcheck] %d asset refs checked, %d missing", checked, missing);
    if (missing) LOGW("[playcheck] %d assets missing from disk (would fail a stripped build)", missing);
}
static void startPlay() { if (world.playing) return; fhPlayCheck(); feSet(false); ed.snapshot = editorSnapJson().dump(); ed.paused = ed.eject = false; world.play(); audioPause(false); capture(); }
static void stopPlay() { if (!world.playing) return; release(); world.stop(); editorRestoreJson(json::parse(ed.snapshot)); fixSel(); }
static void openLevelNow(const std::string& p) { stopPlay(); feSet(false); if (!ed.prefabStage.empty()) { ed.prefabStage.clear(); ed.prefabStash = json(); ed.prefabStashPath.clear(); } if (!world.load(p)) return; if (ends(world.levelPath, ".autosave")) world.levelPath = world.levelPath.substr(0, world.levelPath.size() - 9); scenesResetSingle(world.levelPath); ed.hist.clear(); ed.hi = -1; commit(); ed.dirty = false; for (auto& sc : ed.scenes) sc.dirty = false; ed.autoT = 0; ed.sel.clear(); View v; if (world.camera(v, 1.6f)) { ed.cam.p = v.cam; ed.cam.aim(-inverse(v.view).col(2)); } { std::error_code ec; auto ap = fs::path(world.levelPath + ".autosave"); auto lp = fs::path(world.levelPath); if (fs::exists(ap, ec) && fs::exists(lp, ec) && fs::last_write_time(ap, ec) > fs::last_write_time(lp, ec)) { ed.confirmKind = "recover"; ed.confirmPath = ap.string(); ed.confirmOpen = true; } } }
static void save(const std::string& p) { if (ed.scenes.empty()) { if (world.playing) { LOGW("stop the game before saving"); return; } if (world.save(p)) { ed.dirty = false; ed.autoT = 0; if (!ends(p, ".autosave")) { std::error_code ec; fs::remove(fs::path(p + ".autosave"), ec); } LOGI("saved %s", p.c_str()); } else LOGE("could not write %s", p.c_str()); return; } std::string base = ends(p, ".autosave") ? p.substr(0, p.size() - 9) : p; for (int i = 0; i < (int)ed.scenes.size(); i++) if (ed.scenes[i].path == base) { saveSceneGo(i, p, false); return; } saveSceneGo(ed.activeScene, p, true); }
static void newLevelNow(const std::string& p, int kind = 1);
static void openLevel(const std::string& p) { if (ed.dirty && p != world.levelPath) { ed.confirmKind = "open"; ed.confirmPath = p; ed.confirmOpen = true; return; } openLevelNow(p); }
static void requestNewLevel(const std::string& p) { if (ed.dirty) { ed.confirmKind = "new"; ed.confirmPath = p; ed.confirmOpen = true; return; } newLevelNow(p, ed.newTemplate); }
static void confirmScene(bool saveIt) { ed.confirmOpen = false; if (ed.confirmKind == "recover") { if (saveIt) { if (world.load(ed.confirmPath)) { world.levelPath = ed.confirmPath.substr(0, ed.confirmPath.size() - 9); ed.dirty = true; scenesResetSingle(world.levelPath); ed.hist.clear(); ed.hi = -1; commit(); ed.sel.clear(); LOGI("restored autosave backup into %s (not saved yet)", world.levelPath.c_str()); } } else { std::error_code ec; fs::remove(ed.confirmPath, ec); LOGI("discarded autosave backup"); } ed.confirmKind.clear(); ed.confirmPath.clear(); return; } if (saveIt) { if (world.playing) stopPlay(); if (ed.scenes.empty()) save(world.levelPath); else saveAllScenes(); } if (ed.confirmKind == "open") openLevelNow(ed.confirmPath); else if (ed.confirmKind == "new") newLevelNow(ed.confirmPath, ed.newTemplate); ed.confirmKind.clear(); ed.confirmPath.clear(); }
static void autosaveTick(float dt) { if (!ed.dirty) { ed.autoT = 0; return; } if (!ed.autoSave || world.playing || world.levelPath.empty()) return; ed.autoT += dt; if (ed.autoT >= std::max(10.f, ed.autoEvery)) { ed.autoT = 0; if (ed.scenes.empty()) { if (world.save(world.levelPath + ".autosave")) LOGI("autosaved backup %s.autosave (scene still unsaved)", world.levelPath.c_str()); } else { bool any = false; for (int i = 0; i < (int)ed.scenes.size(); i++) if (ed.scenes[i].dirty) { if (sceneSaveTo(i, ed.scenes[i].path + ".autosave")) { ed.scenes[i].dirty = true; any = true; } } if (any) LOGI("autosaved scene backups (scenes still unsaved)"); } } }
static void runTask(const std::string& name, const std::string& cmd) { if (ed.task) { LOGW("%s is still running", ed.taskName.c_str()); return; } ed.task = true; ed.taskName = name; LOGI("%s started", name.c_str()); std::thread([name, cmd] {
#if defined(_WIN32)
    FILE* f = _popen((cmd + " 2>&1").c_str(), "r");
#else
    FILE* f = popen((cmd + " 2>&1").c_str(), "r");
#endif
    char b[1024]; if (f) { while (fgets(b, sizeof b, f)) { std::string s = b; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); if (auto r = s.rfind('\r'); r != std::string::npos) s = s.substr(r + 1); if (!s.empty()) LOGI("%s", s.c_str()); }
#if defined(_WIN32)
            int rc = _pclose(f);
#else
            int rc = pclose(f);
#endif
            if (rc) LOGE("%s failed (%d)", name.c_str(), rc); else LOGI("%s finished", name.c_str()); } ed.task = false; }).detach(); }
static std::string engineRoot() { return fs::path(vfs().engineDir).parent_path().string(); } static std::string projectRoot() { return fs::path(vfs().projectDir).parent_path().string(); } static std::string quote(const std::string& s) { return "\"" + s + "\""; }
static const char* exeSuffix() {
#if defined(_WIN32)
    return ".exe";
#else
    return "";
#endif
}
static std::string binPath(const char* n) { return engineRoot() + "/bin/" + n + exeSuffix(); }
static const char* pythonExe() {
#if defined(_WIN32)
    return "python";
#else
    return "python3";
#endif
}
static void playWindow() { if (ed.dirty) save(world.levelPath); runTask("Player", quote(binPath("blackplayer")) + " " + quote(projectRoot()) + " --level " + quote(world.levelPath)); }
static void android(const char* cmd) { if (ed.dirty) save(world.levelPath); runTask("Android build", pythonExe() + std::string(" ") + quote(engineRoot() + "/tools/blackdroid.py") + " " + cmd + " " + quote(projectRoot())); }
// ---- Build profiles (Tools > Build profiles) -------------------------------------------------
// (BPProfile defined above Ed)
static const char* BP_PLATFORMS[4] = {"Desktop (Linux)", "Windows", "macOS", "Android"};
static const char* BP_QUALITIES[3] = {"Auto", "Desktop", "Mobile"};
static std::string bpFile() { return projectRoot() + "/build_profiles.json"; }
static std::string bpReadAbs(const std::string& path) { std::ifstream f(path); std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
static bool bpWriteAbs(const std::string& path, const std::string& text) { std::ofstream f(path); f << text; return f.good(); }
static std::vector<std::string> bpSplitDefines(const std::string& s) { std::vector<std::string> out; std::string cur; for (char c : s) { if (c == ';' || c == ',' || c == '\n' || c == '\r') { if (!cur.empty()) out.push_back(cur); cur.clear(); } else if (c != ' ') cur += c; } if (!cur.empty()) out.push_back(cur); return out; }
static std::string bpJoinDefines(const std::vector<std::string>& v) { std::string s; for (auto& d : v) { if (!s.empty()) s += ";"; s += d; } return s; }
static void bpLoadProfiles() {
    ed.profiles.clear();
    json j = json::parse(bpReadAbs(bpFile()), nullptr, false);
    if (!j.is_discarded() && j.is_array()) for (auto& p : j) { if (!p.is_object()) continue; BPProfile pr; pr.name = p.value("name", std::string("Profile")); pr.platform = std::clamp(p.value("platform", 0), 0, 3);
        if (p.contains("scenes") && p["scenes"].is_array()) for (auto& s : p["scenes"]) if (s.is_string()) pr.scenes.push_back(s.get<std::string>());
        std::string q = p.value("quality", std::string("auto")); pr.quality = q == "desktop" ? 1 : q == "mobile" ? 2 : 0;
        if (p.contains("defines") && p["defines"].is_array()) pr.defines = bpJoinDefines([&] { std::vector<std::string> v; for (auto& s : p["defines"]) if (s.is_string()) v.push_back(s.get<std::string>()); return v; }());
        pr.inputmap = p.value("inputmap", std::string("inputmap.json")); pr.mainMenu = p.value("mainMenu", false); ed.profiles.push_back(pr); }
    if (ed.profiles.empty()) { BPProfile pr; pr.name = "Desktop (dev)"; pr.scenes = project.scenes.empty() ? std::vector<std::string>{project.startLevel.empty() ? std::string("levels/glasshouse.blevel") : project.startLevel} : project.scenes;
        pr.quality = project.quality == "desktop" ? 1 : project.quality == "mobile" ? 2 : 0; pr.defines = bpJoinDefines(project.defines); pr.inputmap = project.inputmap; pr.mainMenu = project.mainMenu; ed.profiles.push_back(pr); }
    ed.bpSel = std::clamp(ed.bpSel, 0, (int)ed.profiles.size() - 1); ed.bpLoaded = true;
}
static void bpSaveProfiles() { json j = json::array(); for (auto& p : ed.profiles) { json o; o["name"] = p.name; o["platform"] = p.platform; o["scenes"] = p.scenes; o["quality"] = BP_QUALITIES[p.quality] == std::string("Desktop") ? "desktop" : BP_QUALITIES[p.quality] == std::string("Mobile") ? "mobile" : "auto"; o["defines"] = bpSplitDefines(p.defines); o["inputmap"] = p.inputmap; o["mainMenu"] = p.mainMenu; j.push_back(o); }
    bpWriteAbs(bpFile(), j.dump(2)); }
// ---- Project Settings (identity + boot defaults; mirrors bpApplyProfile's file handling) ----
static void pjSync() { project.load();
    snprintf(ed.pjName, sizeof ed.pjName, "%s", project.name.c_str()); snprintf(ed.pjCompany, sizeof ed.pjCompany, "%s", project.company.c_str());
    snprintf(ed.pjVersion, sizeof ed.pjVersion, "%s", project.version.c_str()); snprintf(ed.pjBundle, sizeof ed.pjBundle, "%s", project.bundleId.c_str());
    snprintf(ed.pjDefines, sizeof ed.pjDefines, "%s", bpJoinDefines(project.defines).c_str()); snprintf(ed.pjInputmap, sizeof ed.pjInputmap, "%s", project.inputmap.c_str());
    ed.pjQuality = project.quality == "desktop" ? 1 : project.quality == "mobile" ? 2 : 0;
    ed.pjWinW = project.windowW >= 320 ? project.windowW : 1476; ed.pjWinH = project.windowH >= 240 ? project.windowH : 826;
    ed.pjFullscreen = project.fullscreen; ed.pjMainMenu = project.mainMenu;
    ed.pjBoot = 0; for (int i = 0; i < (int)project.scenes.size(); i++) if (project.scenes[i] == project.startLevel) ed.pjBoot = i; }
static void pjApply() {
    json pj = json::parse(bpReadAbs(projectRoot() + "/black.project.json"), nullptr, false); if (pj.is_discarded() || !pj.is_object()) pj = json::object();
    pj["name"] = ed.pjName; pj["company"] = ed.pjCompany; pj["version"] = ed.pjVersion[0] ? ed.pjVersion : "1.0"; pj["bundleId"] = ed.pjBundle;
    std::vector<std::string> scenes = project.scenes;
    if (ed.pjBoot >= 0 && ed.pjBoot < (int)scenes.size()) { std::string b = scenes[ed.pjBoot]; scenes.erase(scenes.begin() + ed.pjBoot); scenes.insert(scenes.begin(), b); }
    pj["scenes"] = scenes; pj["startLevel"] = scenes.empty() ? "" : scenes[0];
    pj["quality"] = ed.pjQuality == 1 ? "desktop" : ed.pjQuality == 2 ? "mobile" : "auto";
    pj["defines"] = bpSplitDefines(ed.pjDefines); pj["inputmap"] = ed.pjInputmap[0] ? ed.pjInputmap : "inputmap.json";
    pj["mainMenu"] = ed.pjMainMenu; pj["windowW"] = ed.pjWinW; pj["windowH"] = ed.pjWinH; pj["fullscreen"] = ed.pjFullscreen;
    bpWriteAbs(projectRoot() + "/black.project.json", pj.dump(2)); project.load(); inputMapSetFile(project.inputmap);
    LOGI("project settings applied (boot: %s, quality: %s, window %dx%d, menu: %s)", project.startLevel.c_str(), project.quality.c_str(), ed.pjWinW, ed.pjWinH, project.mainMenu ? "on" : "off"); }
// ---- editor preferences (persisted per project: <project>/saved/editor_prefs.json) ----
static std::string prefsFile() { return projectRoot() + "/saved/editor_prefs.json"; }
static void prefsLoad() { json j = json::parse(bpReadAbs(prefsFile()), nullptr, false); if (!j.is_object()) return;
    ed.autoSave = j.value("autoSave", ed.autoSave); ed.autoEvery = std::clamp(j.value("autoEvery", ed.autoEvery), 10.f, 1800.f);
    ed.snapT = j.value("snapT", ed.snapT); ed.snapR = j.value("snapR", ed.snapR); ed.snapS = j.value("snapS", ed.snapS);
    ed.grid = j.value("grid", ed.grid); ed.icons = j.value("icons", ed.icons); ed.tutOnOpen = j.value("tutOnOpen", ed.tutOnOpen);
    ed.theme = std::clamp(j.value("theme", ed.theme), 0, 1); ed.drawMode = std::clamp(j.value("drawMode", ed.drawMode), 0, 8); ed.uiScale = std::clamp(j.value("uiScale", ed.uiScale), 0.8f, 1.5f);
    if (j.contains("bookmarks") && j["bookmarks"].is_array()) { ed.bk.clear(); for (auto& b : j["bookmarks"]) { Cam c; c.p = {b.value("x", 0.f), b.value("y", 0.f), b.value("z", 0.f)}; c.yaw = b.value("yaw", 0.f); c.pitch = b.value("pitch", 0.f); c.speed = b.value("speed", 5.f); ed.bk.push_back({b.value("name", std::string("Bookmark")), c}); } } }
static void prefsSave() { json j; j["autoSave"] = ed.autoSave; j["autoEvery"] = ed.autoEvery; j["drawMode"] = ed.drawMode; j["snapT"] = ed.snapT; j["snapR"] = ed.snapR; j["snapS"] = ed.snapS; j["grid"] = ed.grid; j["icons"] = ed.icons; j["tutOnOpen"] = ed.tutOnOpen; j["theme"] = ed.theme; j["uiScale"] = ed.uiScale; j["bookmarks"] = json::array();
    for (auto& b : ed.bk) { json o; o["name"] = b.first; o["x"] = b.second.p.x; o["y"] = b.second.p.y; o["z"] = b.second.p.z; o["yaw"] = b.second.yaw; o["pitch"] = b.second.pitch; o["speed"] = b.second.speed; j["bookmarks"].push_back(o); }
    bpWriteAbs(prefsFile(), j.dump(2)); }
// ---- Engine AI provider config: saved/ai_config.json (the key is NEVER written; use the field or BLACK_AI_API_KEY) ----
static std::string aiCfgFile() { return projectRoot() + "/saved/ai_config.json"; }
static void aiCfgLoad() { json j = json::parse(bpReadAbs(aiCfgFile()), nullptr, false); if (!j.is_object()) return;
    ed.aiProvider = std::clamp(j.value("provider", 0), 0, 2); ed.aiMode = std::clamp(j.value("mode", 0), 0, 2);
    snprintf(ed.aiBase, sizeof ed.aiBase, "%s", j.value("base", std::string(ed.aiBase)).c_str());
    snprintf(ed.aiModel, sizeof ed.aiModel, "%s", j.value("model", std::string(ed.aiModel)).c_str()); }
static void aiCfgSave() { json j; j["provider"] = ed.aiProvider; j["mode"] = ed.aiMode; j["base"] = ed.aiBase; j["model"] = ed.aiModel; bpWriteAbs(aiCfgFile(), j.dump(2)); }
// ---- face graph documents (content/face/*.face.json) ----
static void openFace(const std::string& p) { ed.facePath = p; ed.face = json::parse(readText(p), nullptr, false); if (!ed.face.is_object()) ed.face = json::object();
    if (!ed.face.contains("nodes") || !ed.face["nodes"].is_array()) ed.face["nodes"] = json::array();
    ed.faceSel = 0; ed.faceOpen = true; }
// Apply a profile to black.project.json (what the player reads at boot) and refresh the live project.
static void bpApplyProfile(const BPProfile& p) {
    json pj = json::parse(bpReadAbs(projectRoot() + "/black.project.json"), nullptr, false); if (pj.is_discarded() || !pj.is_object()) pj = json::object();
    pj["scenes"] = p.scenes; pj["startLevel"] = p.scenes.empty() ? "" : p.scenes[0];
    pj["quality"] = p.quality == 1 ? "desktop" : p.quality == 2 ? "mobile" : "auto";
    pj["defines"] = bpSplitDefines(p.defines); pj["inputmap"] = p.inputmap.empty() ? "inputmap.json" : p.inputmap; pj["mainMenu"] = p.mainMenu;
    bpWriteAbs(projectRoot() + "/black.project.json", pj.dump(2)); project.load(); inputMapSetFile(project.inputmap);
    LOGI("profile '%s' applied to black.project.json (boot: %s, quality: %s, mainMenu: %s)", p.name.c_str(), project.startLevel.c_str(), project.quality.c_str(), project.mainMenu ? "on" : "off"); }
// Write the reproducible build script for a profile; returns its path.
static std::string bpWriteScript(const BPProfile& p) {
    std::string safe; for (char c : p.name) safe += (std::isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '_'; if (safe.empty()) safe = "profile";
    std::string path = projectRoot() + "/build_" + safe + ".sh";
    std::string plat = p.platform == 1 ? "winzig" : p.platform == 2 ? "maczig" : p.platform == 3 ? "android" : "desktop";
    std::string script = "#!/bin/sh\n# Generated by Black Editor Build Profiles for '" + p.name + "' (" + BP_PLATFORMS[p.platform] + "). Rewritten on every Build press.\nset -e\n";
    script += "ROOT=" + quote(engineRoot()) + "\nPROJ=" + quote(projectRoot()) + "\nexport BLACK_DEFINES=" + quote(bpJoinDefines(bpSplitDefines(p.defines))) + "\nexport BLACK_PROFILE=" + quote(p.name) + "\n";
    if (p.platform == 3) {
        script += std::string("cd \"$ROOT\"\n") + pythonExe() + " tools/blackdroid.py build \"$PROJ\"\n" + pythonExe() + " tools/blackdroid.py package \"$PROJ\"\n";
        script += "echo \"Android APK: $PROJ/dist_android/\"\n";
    } else {
        script += "DIR=\"\"\nfor d in \"$ROOT/build/" + plat + "\" \"$HOME/build/" + plat + "\"; do [ -d \"$d\" ] && DIR=\"$d\"; done\n";
        script += "if [ -z \"$DIR\" ]; then\n  echo \"No configured build dir for " + std::string(BP_PLATFORMS[p.platform]) + " (looked in $ROOT/build/" + plat + " and $HOME/build/" + plat + ")\" >&2\n";
        if (p.platform == 1 || p.platform == 2) script += "  echo \"Configure once: cmake -S \"$ROOT\" -B \"$ROOT/build/" + plat + "\" -DCMAKE_TOOLCHAIN_FILE=\"$ROOT/tools/zig-toolchain.cmake\"  (needs BLACK_ZIG set)\" >&2\n";
        else script += "  echo \"Configure once: cmake -S \"$ROOT\" -B \"$ROOT/build/desktop\"\" >&2\n";
        script += "  exit 2\nfi\n";
        if (p.platform == 1 || p.platform == 2) script += "if [ -z \"$BLACK_ZIG\" ]; then for z in \"$HOME\"/build/dl/tc/*/zig; do [ -x \"$z\" ] && export BLACK_ZIG=\"$z\"; done; fi\n";
        script += "cmake --build \"$DIR\" -j2\n";
        script += "echo \"Build OK: $DIR\"\n";
    }
    bpWriteAbs(path, script); return path;
}
static void bpBuild(const BPProfile& p) { bpApplyProfile(p); bpSaveProfiles(); if (p.platform == 3) { android("all"); return; } std::string sp = bpWriteScript(p); runTask("Build " + p.name, "sh " + quote(sp)); }
static vec3 dropPoint() { vec3 f = ed.cam.f(); if (f.y < -.05f) { float t = -ed.cam.p.y / f.y; if (t > 0 && t < 30) return ed.cam.p + f * t; } vec3 p = ed.cam.p + f * 6; p.y = std::max(0.f, p.y); return p; }
static Entity* spawn(const char* name, std::initializer_list<int> comps, vec3 at, int parent = 0) { auto sn = [](float v) { return std::round(v * 4) / 4; }; auto e = world.create(name, parent); if (!parent) e->pos = {sn(at.x), at.y, sn(at.z)}; for (int c : comps) e->c[c] = makeComponent(c); ed.sel = {e->id}; return e; }
static void spawnModel(const std::string& path, vec3 at) { auto e = spawn(fs::path(path).stem().string().c_str(), {C_MODEL}, at); e->get<CModel>()->path = path; if (auto m = renderer.model(path); m && !m->clips.empty()) e->add<CAnimator>().graph = "anim/player.json"; commit(); }
static const char* CREATE[20] = {"Box", "Sphere", "Cylinder", "Torus", "Plane", "Point light", "Camera", "Breakable glass", "Physics crate", "Character", "Sky and sun", "Empty", "Cloth sheet", "Flag", "Curtain", "Skirt", "PCG building", "VFX emitter", "Spline path", "Fog volume"};
static void create(int k) { vec3 at = dropPoint(); if (k < 5) { auto e = spawn(CREATE[k], {C_MESH, C_BODY}, at + vec3(0, k == 4 ? 0 : .5f, 0)); e->get<CMesh>()->shape = k; } else if (k == 5) spawn("Point light", {C_LIGHT}, at + vec3(0, 2, 0)); else if (k == 6) spawn("Camera", {C_CAMERA}, ed.cam.p); else if (k == 7) { auto e = spawn("Glass", {C_MESH, C_BODY, C_GLASS}, at + vec3(0, 1, 0)); auto m = e->get<CMesh>(); m->shading = SH_GLASS; m->opacity = .22f; m->roughness = .05f; m->metallic = 0; m->color = {.8f, .92f, .95f}; m->shadows = false; e->scale = {1.5f, 2, .02f}; } else if (k == 8) spawn("Crate", {C_MESH, C_BODY}, at + vec3(0, .5f, 0))->get<CBody>()->type = 1; else if (k == 9) spawn("Character", {C_CHARACTER}, at); else if (k == 10) spawn("Sky", {C_SKY}, {}); else if (k == 16) { auto e = spawn("PCG building", {C_PCG, C_BODY}, at); e->get<CBody>()->type = 0; } else if (k == 17) spawn("VFX emitter", {C_VFX}, at + vec3(0, 1.5f, 0));
    else if (k == 18) { auto e = spawn("SplinePath", {C_PATH}, at + vec3(0, 1, 0)); int pid = e->id; const float offs[4][3] = {{-3, 0, 0}, {-1, .6f, 0}, {1, .6f, 0}, {3, 0, 0}}; for (auto& o : offs) { auto c = spawn("Point", {}, {}, pid); c->pos = {o[0], o[1], o[2]}; } commit(); }
    else if (k == 19) { auto e = spawn("FogVolume", {C_VOLUME}, at + vec3(0, 2, 0)); e->scale = {8, 4, 8}; commit(); } else if (k >= 12) { auto host = ed.sel.empty() ? nullptr : cur(); if (k != 15 || (host && !host->get<CAnimator>())) host = nullptr; vec3 p = k == 12 ? at + vec3(0, 1.6f, 1) : k == 13 ? at + vec3(0, 3, 0) : at + vec3(0, 2.4f, 0); auto e = spawn(k == 12 ? "Cloth sheet" : k == 13 ? "Flag" : k == 14 ? "Curtain" : "Skirt", {C_MESH, C_CLOTH}, p, host ? host->id : 0); auto m = e->get<CMesh>(); auto& c = *e->get<CCloth>(); m->metallic = 0; m->roughness = .8f; m->color = k == 13 ? vec3(.8f, .25f, .2f) : vec3(.85f, .83f, .78f);
        if (k == 12) { e->rot = {90, 0, 0}; c.pins = 0; c.width = c.height = 2; } if (k == 13) { c.pins = 4; c.width = 1.7f; c.height = 1.05f; c.fabric = 5; c.density = .12f; c.stretch = 9; c.area = 18; c.bend = 5e-4f; c.friction = .35f; c.drag = 1.2f; c.damping = .6f; } if (k == 14) { c.width = 1.5f; c.height = 2.2f; c.fullness = 1.5f; c.cell = .085f; } if (k == 15) { c.shape = 1; c.width = .176f; c.bottom = .36f; c.depth = .76f; c.height = .5f; c.fullness = 1.15f; c.cell = .05f; c.noArms = true; if (host) { auto& a = e->add<CAttach>(); a.bone = "Hips"; a.offset = {0, .07f, 0}; a.upright = true; e->pos = {}; } else e->pos.y = 1; } } else spawn("Empty", {}, at); commit(); }
static void newLevelNow(const std::string& p, int kind) { stopPlay(); std::string path = p; if (!ends(path, ".blevel")) path += ".blevel"; world.clear(); world.levelPath = path; ed.scenes.clear(); ed.activeScene = 0; { EdScene sc; sc.path = path; ed.scenes.push_back(sc); } if (kind == 1) { spawn("Sky", {C_SKY}, {}); spawn("Floor", {C_MESH, C_BODY}, {0, -.25f, 0})->scale = {30, .5f, 30}; spawn("Camera", {C_CAMERA}, {0, 2, -6}); } else if (kind == 2) { spawn("Sky", {C_SKY}, {}); { auto te = spawn("Terrain", {C_MESH, C_TERRAIN, C_BODY}, {0, 0, 0}); auto tc = te->get<CTerrain>(); tc->size = 240; tc->seed = 7; tc->heightScale = 9; te->get<CMesh>()->color = {.45f, .52f, .3f}; terrainEnsure(*te, true); } spawn("Sun", {C_LIGHT}, {14, 20, 8}); spawn("Camera", {C_CAMERA}, {0, 3, -10}); } ed.sel.clear(); ed.hist.clear(); ed.hi = -1; commit(); ed.autoT = 0; }
static void duplicate() { std::vector<int> n; for (int i : ed.sel) if (auto e = world.get(i)) if (auto c = world.clone(i, e->parent, true)) n.push_back(c->id); ed.sel = n; commit(); } static void removeSel() { auto s = ed.sel; for (int i : s) world.destroy(i); ed.sel.clear(); commit(); }
static void selectAll() { ed.sel.clear(); for (auto& e : world.ents) if (!e->parent) ed.sel.push_back(e->id); }
static void focus() { auto e = cur(); if (!e) return; vec3 lo, hi; world.bounds(*e, lo, hi); float r = std::max(.4f, length(xfDir(e->world, hi - lo)) * .5f); ed.navFrom = ed.cam.p; ed.navTo = xfPoint(e->world, (lo + hi) * .5f) - ed.cam.f() * (r * 2.2f + .3f); ed.navT = 0; }
static std::vector<std::string>& hooks(const std::string& p) { auto it = ed.hooks.find(p); if (it == ed.hooks.end()) { static Script insp; it = ed.hooks.emplace(p, insp.inspect(p)).first; } return it->second; }
static void openCode(const std::string& p) { ed.codePath = p; ed.code = ed.codeSaved = readText(p); ed.codeOpen = true; std::error_code ec; ed.codeMtime = fs::last_write_time(thumbFsPath(p), ec); } static void openSg(const std::string& p) { ed.sgPath = p; ed.sg = json::parse(readText(p), nullptr, false); if (!ed.sg.is_object()) ed.sg = json::object(); if (ed.sg.contains("base") && ed.sg["base"].is_array()) for (int k = 0; k < 3; k++) if (ed.sg["base"][k].is_number()) ed.sgBase[k] = ed.sg["base"][k].get<float>(); ed.sgAmt = ed.sg.value("amt", 1.f); ed.sgRough = ed.sg.value("rough", .3f); ed.sgOpen = true; }
static void openGraph(const std::string& p) { ed.graphPath = p; ed.graph = json::parse(readText(p), nullptr, false); if (!ed.graph.is_object()) ed.graph = json::object(); ed.graphOpen = true; }
static void openCtrl(const std::string& p) { ed.ctrlPath = p; ed.ctrl = json::parse(readText(p), nullptr, false); if (!ed.ctrl.is_object()) ed.ctrl = json::object(); if (!ed.ctrl.contains("states") || !ed.ctrl["states"].is_array()) ed.ctrl["states"] = json::array(); if (!ed.ctrl.contains("transitions") || !ed.ctrl["transitions"].is_array()) ed.ctrl["transitions"] = json::array(); ed.ctrlSel = 0; ed.ctrlTrSel = 0; ed.ctrlOpen = true; }
static void openDlg(const std::string& p) { ed.dlgPath = p; ed.dlg = json::parse(readText(p), nullptr, false); if (!ed.dlg.is_object()) ed.dlg = json::object(); if (!ed.dlg.contains("nodes") || !ed.dlg["nodes"].is_object()) ed.dlg["nodes"] = json::object(); if (!ed.dlg.contains("start")) ed.dlg["start"] = "n1"; if (ed.dlg["nodes"].empty()) ed.dlg["nodes"]["n1"] = {{"speaker", ""}, {"text", ""}, {"voice", ""}, {"emotion", "neutral"}, {"next", ""}}; ed.dlgSel = ed.dlg.value("start", std::string("n1")); ed.dlgOpen = true; }
// ---- widgets
static void tip(const char* t) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", t); }
static void textC(ImU32 c, const char* t) { ImGui::PushStyleColor(ImGuiCol_Text, c); ImGui::TextUnformatted(t); ImGui::PopStyleColor(); }
static bool iconBtn(const char* id, const char* icon, V2 sz, bool on, ImU32 col = TXT, ImU32 onBg = C(0x3a3a3e)) { V2 p = ImGui::GetCursorScreenPos(); bool r = ImGui::InvisibleButton(id, sz), h = ImGui::IsItemHovered(); auto d = ImGui::GetWindowDrawList(); if (on || h) d->AddRectFilled(p, {p.x + sz.x, p.y + sz.y}, on ? onBg : C(0x2a2a2d), 5); V2 t = ImGui::CalcTextSize(icon); d->AddText({p.x + (sz.x - t.x) / 2, p.y + (sz.y - t.y) / 2}, col, icon); return r; }
struct Look { const char* icon; ImU32 col; std::string note; };
static Look lookOf(const Entity& e) { if (auto c = e.get<CCloth>()) return {PH_T_SHIRT, GREEN, c->fabric ? FABRICS[c->fabric] : "Cloth"}; if (auto m = e.get<CModel>()) { auto g = m->path.empty() ? nullptr : renderer.model(m->path); return {PH_CUBE, ORANGE, g && !g->joints.empty() ? std::to_string(g->joints.size()) + " nodes" + (e.get<CAnimator>() ? ", animated" : "") : "Model"}; } if (e.get<CVfx>()) return {PH_SPARKLE, CORAL, "VFX emitter"}; if (e.get<CGlass>()) return {PH_CIRCLE_DASHED, C(0x8f8f94), "Glass"}; if (auto pc = e.get<CPCG>()) return {PH_BUILDINGS, GREEN, pc->enabled ? std::to_string(std::max(1, int(std::round(pc->floors)))) + " floors, PCG" : "PCG off"}; if (auto m = e.get<CMesh>()) return {PH_SHAPES, TEAL, SHAPES[m->shape]}; if (e.get<COcean>()) return {PH_WAVES, TEAL, "Ocean"}; if (e.get<CSky>()) return {PH_SUN, YELLOW, "Sky and sun"}; if (e.get<CLight>()) return {PH_LIGHTBULB, YELLOW, "Point light"}; if (e.get<CCamera>()) return {PH_VIDEO_CAMERA, PURPLE, "camera"}; if (e.get<CCharacter>()) return {PH_PERSON, CORAL, "character"}; if (e.get<CScript>()) return {PH_CODE, BLUE, "script"}; return {PH_CIRCLE_DASHED, INDIGO, e.kids.empty() ? "" : std::to_string(e.kids.size()) + " inside"}; }
struct AType { const char* ext; const char* icon; ImU32 col; const char* name; }; static const AType AT[] = {{".blevel", PH_MAP_TRIFOLD, GREEN, "Levels"}, {".bmdl", PH_CUBE, ORANGE, "Models"}, {".btex", PH_IMAGE, PINK, "Textures"}, {".ktx2", PH_IMAGE, PINK, "Textures"}, {".bspr", PH_IMAGE, PINK, "Textures"}, {".btile", PH_GRID_FOUR, PINK, "Tilemaps"}, {".btset", PH_GRID_FOUR, PINK, "Tilemaps"}, {".png", PH_IMAGE, PINK, "Textures"}, {".jpg", PH_IMAGE, PINK, "Textures"}, {".jpeg", PH_IMAGE, PINK, "Textures"}, {".tga", PH_IMAGE, PINK, "Textures"}, {".bmp", PH_IMAGE, PINK, "Textures"}, {".gif", PH_IMAGE, PINK, "Textures"}, {".webp", PH_IMAGE, PINK, "Textures"}, {".lua", PH_FILE_CODE, BLUE, "Scripts"}, {".sg.json", PH_MAGIC_WAND, YELLOW, "Shader graphs"}, {".json", PH_GRAPH, PURPLE, "Animation"}, {".wav", PH_SPEAKER_HIGH, YELLOW, "Sounds"}};
static const AType* atype(const std::string& p) { for (auto& a : AT) if (ends(p, a.ext)) return &a; return nullptr; }
static void openVs(const std::string& p) { ed.vsPath = p; ed.vs = json::parse(readText(p), nullptr, false); if (!ed.vs.is_object()) ed.vs = json::object(); ed.vsOpen = true; }

// ---- Batch EZ: prefabs (link + overrides + stage) ----------------------------
static Entity* prefabRootOf(Entity* e) { for (auto* p = e; p; p = world.get(p->parent)) if (p->get<CPrefab>()) return p; return nullptr; }
static void prefabQueue(const std::string& act, int rootId) { ed.prefabPending = act; ed.prefabPendingId = rootId; }
static bool prefabReadDoc(const std::string& rel, json& doc) { std::string t = readText(rel); if (t.empty()) return false; doc = json::parse(t, nullptr, false); return doc.is_object() && doc.contains("entities") && doc["entities"].is_array() && !doc["entities"].empty(); }
static bool prefabWriteDoc(const std::string& rel, const json& doc) { std::string p = vfs().projectDir + "/" + rel; std::error_code ec; fs::create_directories(fs::path(p).parent_path(), ec); return writeText(rel, doc.dump(2) + "\n"); }
static json prefabSubtreeJson(Entity* root, bool stripLink) {
    json doc; doc["version"] = 1; doc["entities"] = json::array();
    std::function<void(Entity*)> rec = [&](Entity* e) { json j = world.entJson(*e); if (e == root) { j.erase("parent"); if (stripLink && j.contains("components")) j["components"].erase("Prefab Link"); } doc["entities"].push_back(j); for (int k : e->kids) if (auto* c = world.get(k)) rec(c); };
    rec(root); return doc;
}
static Entity* prefabSpawnEnt(const json& doc, const std::string& sourceRel, int parent, const vec3* at) {
    std::set<int> fileIds; for (auto& ej : doc["entities"]) fileIds.insert(ej.value("id", 0));
    std::map<int, int> remap; struct Pend { Entity* e; int oldParent; }; std::vector<Pend> pend; Entity* rootEnt = nullptr;
    int fileRoot = -1; for (auto& ej : doc["entities"]) { int pid = ej.value("parent", 0); if (!pid || !fileIds.count(pid)) { fileRoot = ej.value("id", 0); break; } }
    for (auto& ej : doc["entities"]) {
        json cj = ej; int oldId = ej.value("id", 0); int nw = world.nextId; remap[oldId] = nw;
        if (oldId == fileRoot && at) cj["pos"] = json{at->x, at->y, at->z};
        cj.erase("parent");
        Entity* e = world.entFrom(cj, nw); pend.push_back({e, ej.value("parent", 0)});
        if (oldId == fileRoot) rootEnt = e;
    }
    for (auto& pd : pend) {
        int np = (pd.oldParent && remap.count(pd.oldParent)) ? remap[pd.oldParent] : parent;
        pd.e->parent = np; if (np) if (auto* p = world.get(np)) p->kids.push_back(pd.e->id);
    }
    if (rootEnt) rootEnt->add<CPrefab>().source = sourceRel;
    world.updateTransforms();
    return rootEnt;
}
static void prefabInstantiate(const std::string& rel, vec3 at) {
    json doc; if (!prefabReadDoc(rel, doc)) { LOGE("EZ prefab not readable: %s", rel.c_str()); return; }
    auto* e = prefabSpawnEnt(doc, rel, 0, &at); if (!e) return;
    ed.sel = {e->id}; for (auto* p = world.get(e->parent); p; p = world.get(p->parent)) p->open = true;
    commit(); LOGI("EZ instantiated %s", rel.c_str());
}
static std::string prefabValStr(const json& j) { std::string s = j.dump(); if (s.size() > 44) s = s.substr(0, 44) + "..."; return s; }
static bool prefabJsonEq(const json& a, const json& b) {
    if (a.is_number() && b.is_number()) { double x = a.get<double>(), y = b.get<double>(); return std::fabs(x - y) <= 1e-4 + 1e-4 * std::fabs(x); }
    if (a.is_array() && b.is_array()) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) if (!prefabJsonEq(a[i], b[i])) return false; return true; }
    if (a.is_object() && b.is_object()) { if (a.size() != b.size()) return false; for (auto& [k, v] : a.items()) { if (!b.contains(k) || !prefabJsonEq(v, b[k])) return false; } return true; }
    return a == b;
}
struct PrefabCapV : Visitor {
    json j = json::object(); std::map<std::string, std::vector<std::string>> enums;
    void f(const char* k, bool& v) override { j[k] = v; }
    void f(const char* k, float& v, float, float, float) override { j[k] = v; }
    void f(const char* k, int& v, const char* const* ns, int n) override { std::vector<std::string> all; for (int i = 0; i < n; i++) all.push_back(ns[i]); enums[k] = all; int idx = std::max(0, std::min(n - 1, v)); j[k] = n ? json(ns[idx]) : json(v); }
    void f(const char* k, int& v) override { j[k] = v; }
    void f(const char* k, vec3& v, bool) override { j[k] = json{v.x, v.y, v.z}; }
    void f(const char* k, std::string& v, const char*) override { j[k] = v; }
    void f(const char* k, std::vector<int>&, const char*) override {}
    void note(const char*) override {}
};
struct PrefabDefaults { json values = json::object(); std::map<std::string, std::vector<std::string>> enums; };
static const PrefabDefaults& prefabDefaultsFor(const std::string& compName) {
    static std::map<std::string, PrefabDefaults> cache;
    auto it = cache.find(compName); if (it != cache.end()) return it->second;
    PrefabDefaults d;
    for (int i = 0; i < C_COUNT; i++) if (compName == componentName(i)) { auto c = makeComponent(i); if (c) { PrefabCapV v; c->visit(v); d.values = v.j; d.enums = v.enums; } break; }
    return cache.emplace(compName, std::move(d)).first->second;
}
static void prefabCmpObj(const std::string& prefix, const json& a, const json& b, std::vector<std::string>& out) {
    std::set<std::string> keys; if (a.is_object()) for (auto& [k, v] : a.items()) keys.insert(k); if (b.is_object()) for (auto& [k, v] : b.items()) keys.insert(k);
    for (auto& k : keys) {
        bool ha = a.is_object() && a.contains(k), hb = b.is_object() && b.contains(k);
        if (ha && hb && prefabJsonEq(a[k], b[k])) continue;
        out.push_back(prefix + k + ": " + (ha ? prefabValStr(a[k]) : std::string("(none)")) + " -> " + (hb ? prefabValStr(b[k]) : std::string("(none)")));
    }
}
static std::vector<std::string> prefabDiffLines(Entity* root) {
    std::vector<std::string> out; auto* pf = root ? root->get<CPrefab>() : nullptr; if (!pf || pf->source.empty()) return out;
    json doc; if (!prefabReadDoc(pf->source, doc)) { out.push_back("(prefab file missing or unreadable)"); return out; }
    std::map<std::string, json> fm, lm;
    {
        std::map<int, std::vector<json>> kids; std::vector<json> roots; std::set<int> ids;
        for (auto& ej : doc["entities"]) ids.insert(ej.value("id", 0));
        for (auto& ej : doc["entities"]) { int pid = ej.value("parent", 0); if (pid && ids.count(pid)) kids[pid].push_back(ej); else roots.push_back(ej); }
        std::function<void(const json&, const std::string&)> rec = [&](const json& ej, const std::string& pth) {
            fm[pth] = ej; std::map<std::string, int> seen;
            auto it = kids.find(ej.value("id", 0)); if (it == kids.end()) return;
            for (auto& cj : it->second) { std::string nm = cj.value("name", std::string("Entity")); if (nm.empty()) nm = "Entity"; int n2 = ++seen[nm]; std::string seg = n2 > 1 ? nm + "#" + std::to_string(n2) : nm; rec(cj, pth.empty() ? seg : pth + "/" + seg); }
        };
        for (auto& rj : roots) rec(rj, "");
    }
    {
        std::function<void(Entity*, const std::string&)> rec = [&](Entity* e, const std::string& pth) {
            lm[pth] = world.entJson(*e); std::map<std::string, int> seen;
            for (int k : e->kids) { auto* c = world.get(k); if (!c) continue; std::string nm = c->name.empty() ? "Entity" : c->name; int n2 = ++seen[nm]; std::string seg = n2 > 1 ? nm + "#" + std::to_string(n2) : nm; rec(c, pth.empty() ? seg : pth + "/" + seg); }
        };
        rec(root, "");
    }
    for (auto& [p, lj] : lm) if (!fm.count(p) && !p.empty()) out.push_back("+ added: " + p);
    for (auto& [p, fj] : fm) if (!lm.count(p) && !p.empty()) out.push_back("- removed: " + p);
    for (auto& [p, fj] : fm) {
        auto li = lm.find(p); if (li == lm.end()) continue; json lj = li->second;
        json fa = fj, lb = lj;
        /* sparse-authored files omit default fields: normalize the prefab side with component defaults */ 
        if (fa.contains("components") && fa["components"].is_object()) for (auto& [cn3, cv] : fa["components"].items()) { const auto& defs = prefabDefaultsFor(cn3); json merged = defs.values; if (cv.is_object()) for (auto& [k2, v2] : cv.items()) { auto ei = defs.enums.find(k2); if (ei != defs.enums.end() && v2.is_number() && !ei->second.empty()) { int idx = std::max(0, std::min((int)ei->second.size() - 1, (int)v2.get<double>())); merged[k2] = ei->second[idx]; } else merged[k2] = v2; } fa["components"][cn3] = merged; }
        if (!fa.contains("pos")) fa["pos"] = json{0, 0, 0}; if (!fa.contains("scale")) fa["scale"] = json{1, 1, 1};
        if (!lb.contains("pos")) lb["pos"] = json{0, 0, 0}; if (!lb.contains("scale")) lb["scale"] = json{1, 1, 1};
        for (const char* k : {"id", "parent", "open"}) { fa.erase(k); lb.erase(k); }
        if (p.empty()) { for (const char* k : {"pos", "rot", "scale", "name", "visible", "template"}) { fa.erase(k); lb.erase(k); } }
        if (fa.contains("components") && fa["components"].contains("Prefab Link")) fa["components"].erase("Prefab Link");
        if (lb.contains("components") && lb["components"].contains("Prefab Link")) lb["components"].erase("Prefab Link");
        json fc = fa.value("components", json::object()), lc = lb.value("components", json::object());
        fa.erase("components"); lb.erase("components");
        std::string disp = p.empty() ? std::string("(root)") : p;
        prefabCmpObj(disp + " . ", fa, lb, out);
        std::set<std::string> cn; for (auto& [k, v] : fc.items()) cn.insert(k); for (auto& [k, v] : lc.items()) cn.insert(k);
        for (auto& cn2 : cn) {
            bool ha = fc.contains(cn2), hb = lc.contains(cn2);
            if (ha && hb) prefabCmpObj(disp + " . " + cn2 + ".", fc[cn2], lc[cn2], out);
            else out.push_back(disp + " . " + cn2 + (hb ? " (added)" : " (removed)"));
        }
    }
    return out;
}
static void prefabCreate(Entity* root, const std::string& nameIn) {
    std::string nm; for (char c : nameIn) { if (std::isalnum((unsigned char)c) || c == '-' || c == '_') nm += c; else if (c == ' ') nm += '_'; }
    if (nm.empty()) nm = "Prefab";
    std::string rel = "prefabs/" + nm + ".prefab.json"; std::error_code ec; int n2 = 2;
    while (fs::exists(vfs().projectDir + "/" + rel, ec)) rel = "prefabs/" + nm + "_" + std::to_string(n2++) + ".prefab.json";
    if (!prefabWriteDoc(rel, prefabSubtreeJson(root, true))) { LOGE("EZ could not write %s", rel.c_str()); return; }
    root->add<CPrefab>().source = rel; commit(); LOGI("EZ created prefab %s (instance linked)", rel.c_str());
}
static void prefabApply(Entity* root) {
    auto* pf = root->get<CPrefab>(); if (!pf || pf->source.empty()) return;
    json doc = prefabSubtreeJson(root, true);
    json old; if (prefabReadDoc(pf->source, old)) {
        std::set<int> ids; for (auto& ej : old["entities"]) ids.insert(ej.value("id", 0));
        for (auto& ej : old["entities"]) { int pid = ej.value("parent", 0); if (!pid || !ids.count(pid)) { json& nr = doc["entities"][0]; for (const char* k : {"pos", "rot", "scale"}) { if (ej.contains(k)) nr[k] = ej[k]; else nr.erase(k); } break; } }
    }
    if (!prefabWriteDoc(pf->source, doc)) { LOGE("EZ could not write %s", pf->source.c_str()); return; }
    commit(); LOGI("EZ applied instance to %s", pf->source.c_str());
}
static void prefabUnpack(Entity* root) { if (!root->get<CPrefab>()) return; root->c[C_PREFAB].reset(); commit(); LOGI("EZ unpacked %s", root->name.c_str()); }
static void prefabRevert(Entity* root) {
    auto* pf = root->get<CPrefab>(); if (!pf || pf->source.empty() || world.playing) return;
    json doc; if (!prefabReadDoc(pf->source, doc)) { LOGE("EZ prefab missing: %s", pf->source.c_str()); return; }
    std::string src = pf->source;
    int parent = root->parent, kidIdx = -1, oldIdx = -1;
    for (int i = 0; i < (int)world.ents.size(); i++) if (world.ents[i].get() == root) oldIdx = i;
    if (parent) if (auto* p = world.get(parent)) for (int i = 0; i < (int)p->kids.size(); i++) if (p->kids[i] == root->id) kidIdx = i;
    vec3 p0 = root->pos, r0 = root->rot, s0 = root->scale; std::string nm = root->name; bool vis = root->visible;
    world.destroy(root->id);
    size_t preCount = world.ents.size();
    Entity* nr = prefabSpawnEnt(doc, src, parent, nullptr); if (!nr) return;
    nr->pos = p0; nr->rot = r0; nr->scale = s0; nr->name = nm; nr->visible = vis;
    world.updateTransforms();
    if (oldIdx >= 0 && preCount < world.ents.size()) {
        std::vector<std::unique_ptr<Entity>> block; for (size_t i = preCount; i < world.ents.size(); i++) block.push_back(std::move(world.ents[i]));
        world.ents.erase(world.ents.begin() + preCount, world.ents.end());
        int at = std::min(oldIdx, (int)world.ents.size());
        world.ents.insert(world.ents.begin() + at, std::make_move_iterator(block.begin()), std::make_move_iterator(block.end()));
    }
    if (parent && kidIdx >= 0) if (auto* p = world.get(parent)) { auto& ks = p->kids; ks.erase(std::remove(ks.begin(), ks.end(), nr->id), ks.end()); ks.insert(ks.begin() + std::min(kidIdx, (int)ks.size()), nr->id); }
    ed.sel = {nr->id}; commit(); LOGI("EZ reverted instance %s", nm.c_str());
}
static void prefabOpenStage(const std::string& rel) {
    if (!ed.prefabStage.empty() || rel.empty()) return;
    if (!fs::exists(vfs().projectDir + "/" + rel)) { LOGE("EZ prefab not found: %s", rel.c_str()); return; }
    if (world.playing) stopPlay();
    if (ed.dirty) save(world.levelPath);
    ed.prefabStash = editorSnapJson(); ed.prefabStashPath = world.levelPath; ed.prefabStashDirty = false;
    openLevelNow(rel); ed.prefabStage = rel;
    LOGI("EZ prefab stage: editing %s (Done returns to %s)", rel.c_str(), ed.prefabStashPath.c_str());
}
static void prefabCloseStage(bool saveIt) {
    if (ed.prefabStage.empty()) return;
    std::string tgt = ed.prefabStage; bool wasDirty = ed.dirty; ed.prefabStage.clear();
    if (saveIt && wasDirty) save(tgt);
    std::string back = ed.prefabStashPath;
    editorRestoreJson(ed.prefabStash); world.levelPath = back; ed.prefabStash = json(); ed.prefabStashPath.clear(); ed.prefabStashDirty = false;
    ed.hist.clear(); ed.hi = -1; commit(); ed.dirty = false; ed.sel.clear();
    View v; if (world.camera(v, 1.6f)) { ed.cam.p = v.cam; ed.cam.aim(-inverse(v.view).col(2)); }
    LOGI("EZ back to scene %s", back.c_str());
}
static void prefabPendingExec() {
    if (ed.prefabPending.empty()) return;
    std::string act = ed.prefabPending; int id = ed.prefabPendingId; ed.prefabPending.clear();
    auto* r = world.get(id); if (!r) return;
    if (act == "revert") prefabRevert(r); else if (act == "apply") prefabApply(r); else if (act == "unpack") prefabUnpack(r);
    else if (act == "open") { auto* pf = r->get<CPrefab>(); if (pf) prefabOpenStage(pf->source); }
}
static std::string prefabFirstFile() {
    std::error_code ec; std::vector<std::string> v;
    for (auto& de : fs::directory_iterator(fs::path(vfs().projectDir) / "prefabs", ec)) { std::string n = de.path().filename().string(); if (ends(n, ".prefab.json")) v.push_back("prefabs/" + n); }
    std::sort(v.begin(), v.end()); return v.empty() ? std::string() : v.front();
}
static void prefabProbeStageOpen() { std::string rel = prefabFirstFile(); if (rel.empty()) { LOGW("[ez] no prefabs/*.prefab.json to stage"); return; } prefabOpenStage(rel); }
static void prefabSelfTest(bool full) {
    std::string rel = prefabFirstFile(); if (rel.empty()) { LOGE("[eztest] no prefabs/*.prefab.json"); return; }
    json doc; if (!prefabReadDoc(rel, doc)) { LOGE("[eztest] unreadable %s", rel.c_str()); return; }
    vec3 at{3, 0, 6}; Entity* r = prefabSpawnEnt(doc, rel, 0, &at); if (!r) { LOGE("[eztest] spawn failed"); return; }
    ed.sel = {r->id};
    auto cnt = [&](const char* tag, Entity* rr) { auto L = prefabDiffLines(rr); LOGI("[eztest] %s overrides=%zu", tag, L.size()); for (auto& s : L) LOGI("  ov: %s", s.c_str()); };
    LOGI("[eztest] spawned %s root=%d kids=%zu", rel.c_str(), r->id, r->kids.size());
    cnt("fresh (expect 0)", r);
    if (!full) return;
    if (Entity* c1 = r->kids.empty() ? nullptr : world.get(r->kids[0])) { c1->pos.x += 1.25f; if (auto* m = c1->get<CMesh>()) m->color.x = .31f; LOGI("[eztest] tweaked %s", c1->name.c_str()); }
    world.create("EzAdded", r->id);
    cnt("tweaked (expect >=2)", r);
    prefabRevert(r); r = cur(); if (!r) { LOGE("[eztest] revert lost root"); return; }
    cnt("after revert (expect 0)", r);
    if (Entity* c2 = r->kids.empty() ? nullptr : world.get(r->kids[0])) c2->pos.y += .5f;
    prefabApply(r);
    cnt("after apply (expect 0)", r);
    prefabUnpack(r);
    LOGI("[eztest] unpacked hasPrefab=%d (expect 0)", r->get<CPrefab>() ? 1 : 0);
    world.destroy(r->id); ed.sel.clear();
    LOGI("[eztest] done");
}


// ---- FabricPlay (editor core cloth ops) ---------------------------------------
struct FabricGraph {
    std::vector<std::pair<int, int>> edges;
    std::map<std::pair<int, int>, int> edgeIdx;
    std::vector<std::vector<int>> vertFaces, vertNbrs;
};
static FabricGraph fabricBuildGraph(const FabricState& s) {
    FabricGraph g; g.vertFaces.assign(s.pos.size(), {}); std::set<std::pair<int, int>> seen;
    for (int fi = 0; fi < (int)s.faces.size(); fi++) {
        auto& f = s.faces[fi];
        for (int k = 0; k < 3; k++) if (f[k] < (uint32_t)g.vertFaces.size()) g.vertFaces[f[k]].push_back(fi);
        const int E[3][2] = {{(int)f[0], (int)f[1]}, {(int)f[1], (int)f[2]}, {(int)f[2], (int)f[0]}};
        for (auto& e : E) { auto key = std::minmax(e[0], e[1]); if (seen.insert(key).second) { g.edgeIdx[key] = (int)g.edges.size(); g.edges.push_back(key); } }
    }
    g.vertNbrs.assign(s.pos.size(), {});
    for (auto& e : g.edges) { g.vertNbrs[e.first].push_back(e.second); g.vertNbrs[e.second].push_back(e.first); }
    return g;
}
static vec3 fabricFaceC(const FabricState& s, int fi) { auto& f = s.faces[fi]; return (s.pos[f[0]] + s.pos[f[1]] + s.pos[f[2]]) * .333f; }
static int fabricNearestFace(const FabricState& s, const vec3& c) { int best = -1; float bd = 1e30f; for (int i = 0; i < (int)s.faces.size(); i++) { if (!s.alive[i]) continue; float d = length(fabricFaceC(s, i) - c); if (d < bd) { bd = d; best = i; } } return best; }
static int fabricAliveCount(const FabricState& s) { int n = 0; for (uint8_t a : s.alive) n += a ? 1 : 0; return n; }
static int fabricTearAt(FabricState& s, const FabricGraph& g, int style, float tearSize, float ladderLen, vec3 center, vec3 dragDir, std::vector<vec3>* puffOut) {
    (void)g;
    int seed = fabricNearestFace(s, center); if (seed < 0) return 0;
    int killed = 0; auto kill = [&](int fi) { if (fi >= 0 && fi < (int)s.alive.size() && s.alive[fi]) { s.alive[fi] = 0; killed++; } };
    float holeR = .045f * tearSize;
    auto faceUv = [&](int fi) { auto& f = s.faces[fi]; return vec2{(s.uv[f[0]].x + s.uv[f[1]].x + s.uv[f[2]].x) * .333f, (s.uv[f[0]].y + s.uv[f[1]].y + s.uv[f[2]].y) * .333f}; };
    if (style == 0) { /* ladder: run along dominant uv axis */
        vec2 sc = faceUv(seed);
        vec2 e1{s.uv[s.faces[seed][1]].x - s.uv[s.faces[seed][0]].x, s.uv[s.faces[seed][1]].y - s.uv[s.faces[seed][0]].y};
        vec2 e2{s.uv[s.faces[seed][2]].x - s.uv[s.faces[seed][0]].x, s.uv[s.faces[seed][2]].y - s.uv[s.faces[seed][0]].y};
        bool vert = std::fabs(e1.y) + std::fabs(e2.y) >= std::fabs(e1.x) + std::fabs(e2.x);
        float len = .10f * ladderLen, wid = .016f * tearSize;
        for (int fi = 0; fi < (int)s.faces.size(); fi++) { if (!s.alive[fi]) continue; vec2 fc = faceUv(fi); float along = vert ? fc.y - sc.y : fc.x - sc.x, across = vert ? fc.x - sc.x : fc.y - sc.y; if (std::fabs(along) <= len && std::fabs(across) <= wid) kill(fi); }
        kill(seed);
    } else if (style == 3) { /* fishnet: perforated */
        for (int fi = 0; fi < (int)s.faces.size(); fi++) { if (!s.alive[fi]) continue; if (length(fabricFaceC(s, fi) - center) <= holeR * 1.7f && (int)(((unsigned)fi * 2654435761u) >> 8) % 3 != 1) kill(fi); }
    } else if (style == 5) { /* knit row: band in uv.y */
        vec2 sc = faceUv(seed);
        for (int fi = 0; fi < (int)s.faces.size(); fi++) { if (!s.alive[fi]) continue; vec2 fc = faceUv(fi); if (std::fabs(fc.y - sc.y) <= .014f * tearSize && length(fabricFaceC(s, fi) - center) <= .22f * tearSize) kill(fi); }
        kill(seed);
    } else if (style == 6) { /* slit: capsule along drag direction */
        vec3 dir = dragDir; float dl = length(dir); dir = dl > 1e-6f ? dir / dl : vec3(1, 0, 0);
        float len = .16f * ladderLen, wid = .010f * tearSize;
        for (int fi = 0; fi < (int)s.faces.size(); fi++) { if (!s.alive[fi]) continue; vec3 rel = fabricFaceC(s, fi) - center; float along = dot(rel, dir); if (std::fabs(along) <= len && length(rel - dir * along) <= wid) kill(fi); }
        kill(seed);
    } else { /* hole / snap / fray / puff / peel */
        float r = holeR * (style == 7 ? 1.5f : 1.f);
        for (int fi = 0; fi < (int)s.faces.size(); fi++) { if (!s.alive[fi]) continue; if (length(fabricFaceC(s, fi) - center) <= r) kill(fi); }
        if (style == 1) for (size_t vi = 0; vi < s.pos.size(); vi++) if (length(s.pos[vi] - center) <= r * 2.4f) s.dmg[vi][2] = 255;
        if (style == 7 && puffOut) puffOut->push_back(center);
    }
    return killed;
}
static void fabricPullStep(FabricState& s, const FabricGraph& g, const std::vector<float>& restLen, int tearStyle, float tearAt, float tearSize, float ladderLen, vec3 center, vec3 target, float radius, float k, std::vector<vec3>* puffOut) {
    float R = radius * 1.5f; vec3 delta = target - center; std::vector<vec3> tears;
    if (length(delta) > 1e-9f) for (size_t i = 0; i < s.pos.size(); i++) { float d = length(s.pos[i] - center); if (d > R) continue; float w = std::pow(clamp01(1 - d / R), 2.f); s.pos[i] += delta * (w * k); }
    std::vector<int> vAlive(s.pos.size(), 0);
    for (size_t fi = 0; fi < s.faces.size(); fi++) if (s.alive[fi]) { auto& fc = s.faces[fi]; if (fc[0] < vAlive.size()) vAlive[fc[0]]++; if (fc[1] < vAlive.size()) vAlive[fc[1]]++; if (fc[2] < vAlive.size()) vAlive[fc[2]]++; }
    for (int iter = 0; iter < 2; iter++) {
        for (size_t ei = 0; ei < g.edges.size() && ei < restLen.size(); ei++) {
            auto [a, b] = g.edges[ei]; float rest = restLen[ei]; if (rest < 1e-9f) continue;
            if ((a >= (int)vAlive.size() || vAlive[a] == 0) && (b >= (int)vAlive.size() || vAlive[b] == 0)) continue; // torn-off region: no force transmission
            vec3 d = s.pos[b] - s.pos[a]; float len = length(d); if (len < 1e-9f) continue;
            float stretch = len / rest;
            if (stretch > tearAt) { if (iter == 0) tears.push_back((s.pos[a] + s.pos[b]) * .5f); continue; }
            if (stretch <= 1.f) continue;
            vec3 corr = d * ((len - rest) / len) * .45f; s.pos[a] += corr; s.pos[b] -= corr;
        }
    }
    for (auto& tc : tears) fabricTearAt(s, g, tearStyle, tearSize, ladderLen, tc, delta, puffOut);
}
static int fabricRubStep(FabricState& s, vec3 center, float radius, float amt, bool peel) {
    for (size_t i = 0; i < s.pos.size(); i++) { float d = length(s.pos[i] - center); if (d > radius) continue; float w = std::pow(clamp01(1 - d / radius), 1.5f); int v = (int)s.dmg[i][2] + (int)(amt * w * 255.f); s.dmg[i][2] = (uint8_t)std::min(255, v); }
    if (!peel) return 0;
    int killed = 0;
    for (size_t fi = 0; fi < s.faces.size(); fi++) { if (!s.alive[fi]) continue; auto& f = s.faces[fi]; if (length(fabricFaceC(s, (int)fi) - center) > radius) continue;
        if (s.dmg[f[0]][2] > 235 && s.dmg[f[1]][2] > 235 && s.dmg[f[2]][2] > 235) { s.alive[fi] = 0; killed++; } }
    return killed;
}
static int fabricFireStep(FabricState& s, vec3 center, float radius, float amt, bool melt, float flameSize, int tick) {
    for (size_t i = 0; i < s.pos.size(); i++) { float d = length(s.pos[i] - center); if (d > radius) continue; float w = std::pow(clamp01(1 - d / radius), 1.5f); int v = (int)s.dmg[i][0] + (int)(amt * w * (melt ? .45f : 1.f) * 255.f); s.dmg[i][0] = (uint8_t)std::min(255, v); }
    if (!melt) return 0;
    int killed = 0; float rr = radius * flameSize;
    for (size_t fi = 0; fi < s.faces.size(); fi++) { if (!s.alive[fi]) continue; if (length(fabricFaceC(s, (int)fi) - center) > rr) continue;
        unsigned h = (unsigned)(fi * 2654435761u + (unsigned)tick * 40503u); if ((int)(h % 100) < (int)(amt * 60)) { s.alive[fi] = 0; killed++; } }
    return killed;
}
static void fabricSoakPaint(FabricState& s, vec3 center, float radius, float amt) {
    for (size_t i = 0; i < s.pos.size(); i++) { float d = length(s.pos[i] - center); if (d > radius) continue; float w = std::pow(clamp01(1 - d / radius), 1.5f); int v = (int)s.dmg[i][1] + (int)(amt * w * 255.f); s.dmg[i][1] = (uint8_t)std::min(255, v); }
}
static void fabricSoakStep(FabricState& s, const FabricGraph& g, float absorb, float drying, float runLen, float dt) {
    std::vector<float> cur(s.pos.size()), nxt(s.pos.size());
    for (size_t i = 0; i < s.pos.size(); i++) cur[i] = s.dmg[i][1] / 255.f;
    float diff = std::clamp(absorb * runLen, 0.f, 3.f) * dt * 2.2f;
    for (size_t i = 0; i < s.pos.size(); i++) {
        float avg = cur[i]; int n = 0; for (int nb : g.vertNbrs[i]) { avg += cur[nb]; n++; }
        avg /= (n + 1);
        float v = cur[i] + (avg - cur[i]) * std::min(1.f, diff) - cur[i] * drying * dt * .05f;
        nxt[i] = std::clamp(v, 0.f, 1.f);
    }
    for (size_t i = 0; i < s.pos.size(); i++) s.dmg[i][1] = (uint8_t)std::lround(nxt[i] * 255.f);
}
struct FabPresetInfo { int tear = 4; float tearAt = 1.8f; float absorb = .5f; int burn = 0; int rub = 0; };
static const FabPresetInfo& fabricPresetInfo(int preset);
static void fabricPutOn(Entity* src, int preset, int garment);
static void fabricRefreshTexture(Entity* clothEnt);
static void fabricProbeTest(int mode);
static void msProbeTest(int mode);

static void openAsset(const std::string& p) { if (ends(p, ".blevel")) openLevel(p); else if (ends(p, ".lua")) openCode(p); else if (ends(p, ".sg.json")) openSg(p); else if (ends(p, ".dlg.json")) openDlg(p); else if (ends(p, ".vs.json")) openVs(p); else if (ends(p, ".prefab.json")) prefabInstantiate(p, dropPoint()); else if (ends(p, ".json")) openGraph(p); else if (ends(p, ".wav")) audioPlay(fs::path(p).stem().string(), 1, 1); else if (ends(p, ".bmdl")) spawnModel(p, dropPoint()); }
void viewport(float dt); void overlayLines();
}
