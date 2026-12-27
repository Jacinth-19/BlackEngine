// Black Engine - world: entities, reflected components, simulation
#pragma once
#include "runtime/renderer.h"
#include <functional>
#include "runtime/crash.h"
#include "runtime/platform.h"
#include "runtime/cloth.h"
#include "core/core.h"
#include "json.hpp"
#include <memory>
#include <unordered_map>
#include <array>
struct lua_State;
namespace blk {
using json = nlohmann::json;
// One visitor describes each component once; level IO, the inspector and Lua get/set all run through it.
struct Visitor {
    virtual ~Visitor() = default; virtual void f(const char* key, bool& v) = 0; virtual void f(const char* key, float& v, float lo = 0, float hi = 0, float step = 0.01f) = 0; virtual void f(const char* key, int& v, const char* const* names, int n) = 0; virtual void f(const char* key, int& v) = 0; virtual void f(const char* key, vec3& v, bool color = false) = 0; virtual void f(const char* key, std::string& v, const char* asset = "") = 0; virtual void f(const char* key, std::vector<int>&, const char* = "") {} virtual void note(const char*) {}
};
enum CompId { C_MESH, C_MODEL, C_ANIMATOR, C_FOOTIK, C_ATTACH, C_LIGHT, C_SKY, C_CAMERA, C_BODY, C_CHARACTER, C_GLASS, C_SCRIPT, C_CLOTH, C_PCG, C_VFX, C_VIDEO, C_TERRAIN, C_DECAL, C_SPRINGS, C_HAIR, C_NPC, C_PATH, C_VOLUME, C_OCEAN, C_POSTVOL, C_NAVAGENT, C_RAGDOLL, C_MORPH, C_TIMELINE, C_JOINT, C_SPRITE, C_SPRANIM, C_TILEMAP, C_BODY2D, C_INDICATOR, C_VATCROWD, C_VOXEL, C_PREFAB, C_FABRIC, C_AMBIENCE, C_LATTICE, C_CROWD, C_TRAIL, C_LIGHT2D, C_COUNT };
struct VideoPlayer;
struct Component { virtual ~Component() = default; virtual int id() const = 0; virtual const char* name() const = 0; virtual void visit(Visitor& v) = 0; };
std::unique_ptr<Component> makeComponent(int id); const char* componentName(int id); const char* componentIcon(int id);
#define COMP(T, I, N) static constexpr int ID = I; int id() const override { return I; } const char* name() const override { return N; }
extern const char* SHAPES[7]; extern const char* SHADINGS[8]; extern const char* LIGHTTYPES[3]; extern const char* SPRFILTERS[2]; extern const char* SPRLOOP[3]; extern const char* TILEORIENT[5];
struct CMesh : Component { COMP(CMesh, C_MESH, "Mesh") int shape = 0; std::string texture, graph; float graphFresnel = .45f; vec3 color{.8f, .8f, .8f}; float roughness = 1, metallic = 1, tiling = 2, normalStrength = 1; vec3 emissive; float glow = 0; int shading = 0; float opacity = 1, dissolve = 0; int globalSlot = -1; float globalAmt = 1; bool stochastic = false; bool stochasticHex = false; bool shadows = true; std::shared_ptr<GenMesh> gen; MaterialGpu gpu; std::string sig; void visit(Visitor& v) override; };
struct CModel : Component { COMP(CModel, C_MODEL, "Model Instance") std::string path; vec3 tint{1, 1, 1}; bool shadows = true; void visit(Visitor& v) override { v.f("Path", path, "bmdl"); v.f("Tint", tint, true); v.f("Cast shadows", shadows); } };
struct AnimLayer { std::string clip; float weight = 0, time = 0; };
struct CAnimator : Component { COMP(CAnimator, C_ANIMATOR, "Animator") bool alwaysUpdate = true, rootMotion = false; bool meshSpaceRot = false; float randomVar = 0, varSpeed = 1; std::string varState; vec3 rootBump{}; /* Batch FG: transient hips offset (editor bake/probe excitation), model space */ std::string graph, retargetFrom, retargetMap, pose; float poseW = 1; float recover = .4f, speed = 1; void visit(Visitor& v) override { v.f("Always update", alwaysUpdate); v.f("Apply root motion", rootMotion); v.f("Graph", graph, "json"); v.f("Face graph", faceGraph, "face.json"); v.f("Face clip (Audio2Face)", faceClip, "face.json"); v.f("Retarget clips from", retargetFrom, "bmdl"); v.f("Retarget bone map", retargetMap); v.f("Recover time", recover, 0, 2); v.f("Speed", speed, 0, 4); v.f("Pose (json)", pose, "json"); v.f("Pose weight", poseW, 0, 1); v.f("Avatar mask (json file)", maskPath, "json"); v.f("Mesh-space rotation", meshSpaceRot); v.f("Random variation", randomVar, 0, 1, .01f); }
    // runtime
    vec3 pushF, lean; float pushT = 0; /* force of cloth on the body, N */ json g = json::object(); std::string loaded; float mvF = 0, mvR = 0, sF = 0, sR = 0, aimW = 0, aimT = 0, aimYaw = 0, aimPitch = 0, kick = 0, phase = 0, idleT = 0, blinkT = 2, blink = 0, airW = 0, airT = 0, hold = 0, actT = -1, vy = 0, landK = 0; bool grounded = true; std::string action; vec3 handL{}, handR{}; float handWL = 0, handWR = 0; vec3 footL{}, footR{}; float footWL = 0, footWR = 0; /* ikFoot targets (world) */ std::vector<float> faceEnv; float faceT = 0, faceDur = 0, jaw = 0, jawT = 0, lip = 0, lipT = 0, brow = 0, browT = 0, talk = 0; std::string faceGraph, faceClip, faceLoaded, faceClipLoaded; std::vector<float> faceLipEnv; std::vector<vec3> faceClipData; float faceClipT = 0, faceClipFps = 30; bool faceClipOn = false;
    std::map<std::string, float> params; /* animation-controller parameters (Lua anim.param) */
    std::string ctrlCur, ctrlFrom; float ctrlT = 0, ctrlFromT = 0, ctrlFade = 1, ctrlDur = .2f;
    bool mmOn = false; std::vector<quat> mmPrev; float mmBlend = 1, mmTimer = 0, mmT = 0, mmScale = 1, mmYaw = 0; int mmClip = -1; bool mmInit = false; vec3 mmFootL{}, mmFootR{}, mmFootLv{}, mmFootRv{}, mmHipV{}, mmPrevFootL{}, mmPrevFootR{}, mmPrevHip{}; std::vector<quat> local; std::vector<vec3> pos; std::vector<mat4> global, palette; std::string poseLoaded; const void* poseModel = nullptr; std::vector<std::pair<int, quat>> poseCache; std::vector<AnimLayer> layers; std::string state = "Idle"; std::string maskPath, maskLoaded; std::map<std::string, float> maskW; /* Batch FH avatar masks */ };
struct CFootIK : Component { COMP(CFootIK, C_FOOTIK, "Foot IK") bool align = true; float footHeight = .085f, maxSlope = 35, reach = .45f; std::string lThigh = "LeftUpLeg", lCalf = "LeftLeg", lFoot = "LeftFoot", lToe = "LeftToeBase", rThigh = "RightUpLeg", rCalf = "RightLeg", rFoot = "RightFoot", rToe = "RightToeBase"; float drop = 0, off[2] = {}, load[2] = {}; /* load: planted-foot pressure 0..1 (toe splay/arch settle) */ vec3 nrm[2] = {{0, 1, 0}, {0, 1, 0}};
    void visit(Visitor& v) override { v.f("Align to ground", align); v.f("Foot height", footHeight, 0, .5f, .001f); v.f("Left calf", lCalf); v.f("Left foot", lFoot); v.f("Left thigh", lThigh); v.f("Left toe", lToe); v.f("Max slope", maxSlope, 0, 80, .5f); v.f("Reach", reach, 0, 1); v.f("Right calf", rCalf); v.f("Right foot", rFoot); v.f("Right thigh", rThigh); v.f("Right toe", rToe); } };
struct CAttach : Component { COMP(CAttach, C_ATTACH, "Attach to bone") std::string bone = "RightHand"; vec3 offset, rotation; bool upright = false; void visit(Visitor& v) override { v.f("Bone", bone); v.f("Offset", offset); v.f("Rotation", rotation); v.f("Character axes", upright); } };
extern const char* LFXTYPES[6];
struct CLight : Component { COMP(CLight, C_LIGHT, "Light") vec3 color{1, .85f, .6f}; float intensity = 8, radius = 8; bool nightOnly = false, baked = false; int type = 0; float angle = 38, penumbra = .45f, width = 1.4f, height = .9f; int fxType = 0; float fxRate = 6, fxAmp = 1; /* animated light FX: 0 none 1 candle 2 fire 3 strobe 4 pulse 5 lightning */ void visit(Visitor& v) override { v.f("Color", color, true); v.f("Type", type, LIGHTTYPES, 3); v.f("Intensity", intensity, 0, 200, .1f); v.f("Radius", radius, 0, 60, .1f); v.f("Cone angle (deg)", angle, 2, 120, .5f); v.f("Soft edge", penumbra, 0, 1, .01f); v.f("Area width (m)", width, .05f, 12, .05f); v.f("Area height (m)", height, .05f, 12, .05f); v.f("Only after dark", nightOnly); v.f("Bake into light grid", baked); v.f("Light FX", fxType, LFXTYPES, 6); v.f("FX rate (Hz)", fxRate, .1f, 40, .1f); v.f("FX amount", fxAmp, 0, 2, .05f); } };
struct CSky : Component { COMP(CSky, C_SKY, "Sky and sun") float time = 16.5f, yaw = 35, dayLength = 0, sun = 3.0f, ambient = 1, fog = 1, cloud = 0, ao = 1, reflections = .6f, outline = 1, bloom = .8f, saturation = 1.08f, contrast = 1.04f, exposure = 1, autoExposure = .7f, grain = 1, ca = 0, wind = 1.6f, windYaw = 40, gusts = .6f; vec3 outlineColor{.03f, .03f, .05f}; void visit(Visitor& v) override { v.f("Time of day", time, 0, 24, .02f); v.f("Sun yaw", yaw, -180, 180, .5f); v.f("Day length (s)", dayLength, 0, 3600, 1); v.f("Sun strength", sun, 0, 12); v.f("Ambient", ambient, 0, 4); v.f("Volumetric fog", fog, 0, 6); v.f("Cloud cover", cloud, 0, 1, .01f); v.f("Ambient occlusion", ao, 0, 3); v.f("Reflections", reflections, 0, 2); v.f("Outline width", outline, 0, 4); v.f("Outline color", outlineColor, true); v.f("Bloom", bloom, 0, 3); v.f("Saturation", saturation, 0, 2); v.f("Contrast", contrast, .5f, 1.5f); v.f("Exposure", exposure, .1f, 4); v.f("Auto exposure", autoExposure, 0, 1); v.f("Film grain", grain, 0, 3, .01f); v.f("Chromatic aberration", ca, 0, .05f, .0005f); v.f("Wind (m/s)", wind, 0, 30, .05f); v.f("Wind heading", windYaw, -180, 180, .5f); v.f("Gusts", gusts, 0, 2); } };
struct COcean : Component { COMP(COcean, C_OCEAN, "Ocean") float amplitude = 1, wavelength = 60, speed = 1, steepness = 1, fresnel = 1, foam = 1, opacity = .92f, reflectivity = 1; vec3 deepColor{.004f, .09f, .16f}, shallowColor{.05f, .45f, .55f}; void visit(Visitor& v) override { v.f("Amplitude", amplitude, 0, 5, .01f); v.f("Wavelength (m)", wavelength, 2, 300, .5f); v.f("Wave speed", speed, 0, 4, .01f); v.f("Steepness", steepness, 0, 2, .01f); v.f("Deep color", deepColor, true); v.f("Shallow color", shallowColor, true); v.f("Fresnel", fresnel, 0, 3, .01f); v.f("Foam", foam, 0, 2, .01f); v.f("Opacity", opacity, 0, 1, .01f); v.f("Reflectivity", reflectivity, 0, 2, .01f); } };
struct CCamera : Component { COMP(CCamera, C_CAMERA, "Camera") float fov = 60, nearZ = .08f, farZ = 400; bool pixelPerfect = false; float pixelsPerUnit = 16; void visit(Visitor& v) override { v.f("Field of view", fov, 20, 110, .2f); v.f("Near", nearZ, .01f, 5); v.f("Far", farZ, 10, 5000, 1); v.f("Pixel perfect", pixelPerfect); v.f("Pixels per unit", pixelsPerUnit, 1, 256, 1); } };
extern const char* BODYTYPES[3]; extern const char* BODY2DTYPES[3]; extern const char* BODY2DSHAPES[2]; extern const char* LIGHTTYPES[3]; extern const char* LFXTYPES[6];
extern const char* JOINTTYPES[6]; extern const char* JOINTAXES[3];
struct CBody : Component { COMP(CBody, C_BODY, "Rigid Body") int type = 0; float mass = 10, friction = .7f, bounce = .1f; bool box = false, interpolate = false; vec3 com{}; uint32_t body = 0xffffffff; mat4 prevM{}; bool hasM = false; /* runtime interpolation state */ void visit(Visitor& v) override { v.f("Type", type, BODYTYPES, 3); v.f("Simple box", box); v.f("Mass", mass, .01f, 5000, .1f); v.f("Friction", friction, 0, 2); v.f("Bounce", bounce, 0, 1); v.f("Interpolate", interpolate); v.f("Center of mass", com); } };
struct CSprite : Component { COMP(CSprite, C_SPRITE, "Sprite") std::string path, normal; vec3 color{1, 1, 1}; float opacity = 1, width = 1, height = 1, pivotX = .5f, pivotY = .5f; bool flipX = false, flipY = false; float rectX = 0, rectY = 0, rectW = 1, rectH = 1; int layer = 0, order = 0, filter = 0;
    void visit(Visitor& v) override { v.f("Texture", path, "btex"); v.f("Normal map", normal, "btex"); v.f("Color", color, true); v.f("Opacity", opacity, 0, 1, .01f); v.f("Width (m)", width, 0, 1000, .01f); v.f("Height (m)", height, 0, 1000, .01f); v.f("Pivot X", pivotX, 0, 1, .01f); v.f("Pivot Y", pivotY, 0, 1, .01f); v.f("Flip X", flipX); v.f("Flip Y", flipY); v.f("Filter", filter, SPRFILTERS, 2); v.f("Layer", layer); v.f("Order", order); v.f("Rect X", rectX, 0, 1, .001f); v.f("Rect Y", rectY, 0, 1, .001f); v.f("Rect W", rectW, 0, 1, .001f); v.f("Rect H", rectH, 0, 1, .001f); } };
struct SpriteSheet { std::string tex; int w = 0, h = 0; std::vector<vec4> rects; std::unordered_map<std::string, int> byName; std::map<std::string, std::vector<int>> clips; };
const SpriteSheet* spriteSheet(const std::string& path);
struct CSpriteAnimator : Component { COMP(CSpriteAnimator, C_SPRANIM, "Sprite Animator") std::string sheet, clip; float fps = 12, speed = 1; int loop = 0; bool playOnStart = true;
    void visit(Visitor& v) override { v.f("Sheet", sheet, "bspr"); v.f("Clip", clip); v.f("FPS", fps, 1, 60, .5f); v.f("Speed", speed, 0, 4, .05f); v.f("Loop Mode", loop, SPRLOOP, 3); v.f("Play On Start", playOnStart); v.f("Frame", frame); }
    /* runtime */ int frame = 0; float time = 0; bool playing = false, started = false; int dir = 1; std::string loadedSheet, loadedClip; std::vector<int> frames; };

struct TileSet { std::string tex; int w = 0, h = 0, tileW = 16, tileH = 16, margin = 0, spacing = 0, cols = 0, rows = 0, count = 0, firstgid = 1; std::set<int> solid; };
const TileSet* tileSet(const std::string& path);
struct TileMapFile { std::string tileset; int orientation = 0, gridW = 0, gridH = 0; float cellW = .25f, cellH = .25f; std::vector<int> data; };
const TileMapFile* tileMapFile(const std::string& path);
struct CTilemap : Component { COMP(CTilemap, C_TILEMAP, "Tilemap") std::string tileset, mapFile; int orientation = 0, gridW = 0, gridH = 0; float cellW = .25f, cellH = .25f, opacity = 1; vec3 tint{1, 1, 1}; bool collide = false; int layer = 0, order = 0, filter = 0;
    std::vector<int> tiles; /* raw gids (Tiled flip bits: 31=H 30=V 29=D), row-major, row 0 = top */
    void visit(Visitor& v) override { std::string spec = "tilegrid:" + std::to_string(gridW) + "x" + std::to_string(gridH); v.f("Tileset", tileset, "btset"); v.f("Map", mapFile, "btile"); v.f("Orientation", orientation, TILEORIENT, 5); v.f("Grid W", gridW); v.f("Grid H", gridH); v.f("Cell W (m)", cellW, .01f, 4, .01f); v.f("Cell H (m)", cellH, .01f, 4, .01f); v.f("Tint", tint, true); v.f("Opacity", opacity, 0, 1, .01f); v.f("Collide (solid queries)", collide); v.f("Filter", filter, SPRFILTERS, 2); v.f("Layer", layer); v.f("Order", order); v.f("Tiles", tiles, spec.c_str()); }
    std::string loadedMap; /* runtime: .btile adopted into the fields above */
};
struct CBody2D : Component { COMP(CBody2D, C_BODY2D, "Rigid Body 2D") int type = 1; int shape = 0; float halfW = .5f, halfH = .5f, radius = .5f; float density = 1, friction = .3f, restitution = 0; bool fixedRot = false, sensor = false, bullet = false; float gravityScale = 1, linDamp = 0, angDamp = 0; uintptr_t body = 0; uint32_t sig = 0; /* runtime b2Body* + rebuild hash */
    void visit(Visitor& v) override { v.f("Type", type, BODY2DTYPES, 3); v.f("Shape", shape, BODY2DSHAPES, 2); v.f("Half width", halfW, .01f, 100, .01f); v.f("Half height", halfH, .01f, 100, .01f); v.f("Radius", radius, .01f, 100, .01f); v.f("Density", density, .01f, 100, .05f); v.f("Friction", friction, 0, 2, .01f); v.f("Restitution", restitution, 0, 1, .01f); v.f("Fixed rotation", fixedRot); v.f("Sensor", sensor); v.f("Bullet", bullet); v.f("Gravity scale", gravityScale, -4, 10, .05f); v.f("Linear damping", linDamp, 0, 10, .05f); v.f("Angular damping", angDamp, 0, 10, .05f); } };
struct CIndicator : Component { COMP(CIndicator, C_INDICATOR, "Off-Screen Indicator") bool enabled = true; std::string target, label; vec3 color{1, .75f, .25f}; float alpha = 1, margin = 28, size = 16, textSize = 15, heightOff = 0; bool showDist = true, showOnScreen = false;
    void visit(Visitor& v) override { v.f("Enabled", enabled); v.f("Target entity", target); v.f("Label", label); v.f("Color", color, true); v.f("Alpha", alpha, 0, 1, .01f); v.f("Margin (px)", margin, 4, 200, 1); v.f("Size (px)", size, 6, 64, 1); v.f("Text size", textSize, 8, 40, .5f); v.f("Height offset", heightOff, -10, 10, .05f); v.f("Show distance", showDist); v.f("Show on screen", showOnScreen); } };
struct CVoxel : Component { COMP(CVoxel, C_VOXEL, "Voxel Volume") int gx = 32, gy = 24, gz = 32; float cell = 1, seed = 1, heightScale = 6, caveAmt = .5f; bool collision = true; std::string data;
    void visit(Visitor& v) override { v.f("Grid X", gx); v.f("Grid Y", gy); v.f("Grid Z", gz); v.f("Cell size (m)", cell, .1f, 4, .05f); v.f("Seed", seed, 0, 100000, 1); v.f("Surface relief (cells)", heightScale, 0, 40, .5f); v.f("Cave amount", caveAmt, 0, 1, .01f); v.f("Collision", collision); v.f("Data (base64)", data); }
    std::vector<uint8_t> vox; uint64_t sig = 0; int tris = 0, solids = 0; };
struct CVatCrowd : Component { COMP(CVatCrowd, C_VATCROWD, "VAT Crowd") std::string model, clip; int count = 64, seed = 1, fps = 20; float radius = 6, speed = 1, scaleJitter = .12f; vec3 tint{1, 1, 1}; bool shadows = true; void visit(Visitor& v) override; }; /* Batch AJ: GPU crowd from a baked vertex-animation texture */
void tilemapEnsure(CTilemap& t);
float timelineEase(const std::string& name, float u); /* shared by runtime + editor curve UI */
int tileAutotile(const CTilemap& t, int cx, int cy, int baseGid, int mode); /* mode 0 = cardinal16, 1 = blob47 */
int tileApplyRules(CTilemap& t, const json& rules);
vec2 tileLocalCenter(const CTilemap& t, int cx, int cy);
bool tileFromLocal(const CTilemap& t, float x, float y, int& cx, int& cy);
bool tileGidSolid(const CTilemap& t, int raw);
struct CJoint : Component { COMP(CJoint, C_JOINT, "Joint") int type = 0; std::string connected; vec3 anchor{}, connAnchor{}; vec3 axis{0, 0, 1};
    bool useLimits = false; float limMin = -90, limMax = 90; bool motor = false; float motorSpeed = 90, motorForce = 1000;
    float springRest = -1, springFreq = 0, springDamp = .5f;
    int tm[3] = {2, 2, 2}; float tl[3] = {1, 1, 1}; int rm[3] = {2, 2, 2}; float rl[3] = {45, 45, 45}; /* Configurable (SixDOF) per-axis modes: 0 free, 1 limited, 2 locked; limits m / deg */
    float friction = 0, breakForce = 0, breakTorque = 0; bool broken = false; void* con = nullptr; /* runtime constraint */
    void visit(Visitor& v) override { v.f("Joint Type", type, JOINTTYPES, 6); v.f("Connected Body (blank = world)", connected); v.f("Anchor", anchor); v.f("Connected Anchor", connAnchor);
        if (type == 1 || type == 2) { v.f("Axis", axis); v.f("Use Limits", useLimits);
            if (type == 1) { v.f("Limit Min (deg)", limMin, -180, 0, .5f); v.f("Limit Max (deg)", limMax, 0, 180, .5f); } else { v.f("Limit Min (m)", limMin, -100, 0, .05f); v.f("Limit Max (m)", limMax, 0, 100, .05f); }
            v.f("Spring Freq (0 = hard limits)", springFreq, 0, 20, .1f); v.f("Spring Damp", springDamp, 0, 2, .05f);
            v.f("Motor", motor); v.f("Motor Target Speed", motorSpeed, -720, 720, 1); v.f("Motor Max Force/Torque", motorForce, 1, 1e6, 10); }
        if (type == 3) { v.f("Rest Length (-1 = auto)", springRest, -1, 100, .05f); v.f("Spring Frequency (Hz)", springFreq, .01f, 20, .1f); v.f("Spring Damping", springDamp, 0, 2, .05f); }
        if (type == 5) { v.f("TX Mode", tm[0], JOINTAXES, 3); v.f("TX Limit (m)", tl[0], 0, 100, .05f); v.f("TY Mode", tm[1], JOINTAXES, 3); v.f("TY Limit (m)", tl[1], 0, 100, .05f); v.f("TZ Mode", tm[2], JOINTAXES, 3); v.f("TZ Limit (m)", tl[2], 0, 100, .05f);
            v.f("RX Mode", rm[0], JOINTAXES, 3); v.f("RX Limit (deg)", rl[0], 0, 180, .5f); v.f("RY Mode", rm[1], JOINTAXES, 3); v.f("RY Limit (deg)", rl[1], 0, 180, .5f); v.f("RZ Mode", rm[2], JOINTAXES, 3); v.f("RZ Limit (deg)", rl[2], 0, 180, .5f);
            v.f("Limits Spring Freq (Hz)", springFreq, 0, 20, .1f); v.f("Limits Spring Damp", springDamp, 0, 2, .05f); }
        v.f("Max Friction", friction, 0, 1e6, .5f); v.f("Break Force (0 = never)", breakForce, 0, 1e7, 10); v.f("Break Torque (0 = never)", breakTorque, 0, 1e7, 10); v.f("Broken", broken); } };
struct CCharacter : Component { COMP(CCharacter, C_CHARACTER, "Character") float radius = .26f, height = 1.6f, maxSlope = 48, stepUp = .38f, gravity = 20, mass = 55; vec3 shove; /* speed given by cloth, dies out */ void* ctl = nullptr; vec3 want, vel; bool grounded = false; float jump = 0; ~CCharacter(); void visit(Visitor& v) override { v.f("Radius", radius, .05f, 2); v.f("Height", height, .2f, 4); v.f("Max slope", maxSlope, 0, 89, .5f); v.f("Step up", stepUp, 0, 1); v.f("Gravity", gravity, 0, 60, .1f); v.f("Mass", mass, 1, 1000, .5f); } };
struct CGlass : Component { COMP(CGlass, C_GLASS, "Breakable Glass") float strength = 1, shardLife = 9; int density = 26; bool broken = false; void visit(Visitor& v) override { v.f("Strength", strength, 0, 100, .1f); float d = (float)density; v.f("Shard density", d, 6, 60, 1); density = (int)d; v.f("Shard lifetime", shardLife, 1, 60, .1f); } };
extern const char* CLOTHSHAPES[3]; extern const char* CLOTHPINS[6]; extern const char* FABRICS[8];
bool modelTriangles(const std::string& path, std::vector<vec3>& p, std::vector<uint32_t>& f);   // welded solid triangles of a model, at most 5000
std::vector<float> wavEnvelope(const std::string& path, float& dur);   // 20 ms amplitude envelope of a PCM16 wav (for audio-driven faces)
bool faceLoadGraph(CAnimator& a, const std::string& path);   // node graph (text/audio/emotion -> face) into the solver envelopes
bool faceLoadClip(CAnimator& a, const std::string& path);    // Audio2Face-style blendshape clip (52 ARKit channels) -> jaw/lip/brow frames
struct CCloth : Component { COMP(CCloth, C_CLOTH, "Cloth") int shape = 0, fabric = 1, pins = 1; float width = 1.6f, height = 2, bottom = .55f, depth = .8f, fullness = 1, arc = 0, cell = .07f; bool smooth = true; float density = .2f, stretch = 10, area = 20, bend = 1e-3f, friction = .5f, drag = 1, damping = .9f, thickness = .006f, margin = .006f; bool bodies = true, characters = true, noArms = false, others = true, self = false; float push = 1, tear = 0; float wind = 1; int rate = 180, iterations = 5; float distance = 35; ClothPtr rt; bool preview = false; void visit(Visitor& v) override; };
struct CScript : Component { COMP(CScript, C_SCRIPT, "Script") std::string path; int ref = -2; std::vector<std::string> hooks; bool enabled = true, wasOn = false; /* wasOn: runtime onEnable state */ void visit(Visitor& v) override { v.f("Path", path, "lua"); v.f("Enabled", enabled); } };
// Batch EZ: editor-only link to prefabs/<name>.prefab.json. The instance subtree itself is
// baked into the level file like any other entities, so the player needs no prefab logic.
struct CPrefab : Component { COMP(CPrefab, C_PREFAB, "Prefab Link") std::string source; void visit(Visitor& v) override { v.f("Source", source, "prefab.json"); } };
// Batch FabricPlay-style: interactive fabric worn over a mesh. Cloth state (positions, damage,
// torn faces) lives base64 in `state`; the CMesh sibling renders it as a generated mesh.
extern const char* FABRICNAMES[11]; extern const char* LIQUIDNAMES[9]; extern const char* FINENAMES[2]; extern const char* GARMENTNAMES[13];
struct CFabric : Component { COMP(CFabric, C_FABRIC, "Fabric") int fabric = 0; vec3 colorA{.8f, .8f, .8f}, colorB{.5f, .5f, .5f};
 float shine = .5f;
    int fineMesh = 1, garment = 0; std::string source; int srcShape = -1; float offset = .012f;
    int liquid = 0; vec3 liquidTint{.15f, .15f, .15f};
    float strength = 1, tearSize = 1, ladderLen = 1, flow = 1, flameSize = 1, drying = 1, runLen = 1; bool liquidOnSkin = true;
    std::string state, recording, baseTex; bool dirty = true;
    void visit(Visitor& v) override { v.f("Fabric", fabric, FABRICNAMES, 11); v.f("Color A", colorA, true); v.f("Color B", colorB, true); v.f("Shine", shine, 0, 1); v.f("Fine mesh", fineMesh, FINENAMES, 2); v.f("Garment", garment, GARMENTNAMES, 13); v.f("Source", source, "bmdl"); v.f("Source shape", srcShape); v.f("Offset (m)", offset, 0, .2f, .001f); v.f("Liquid", liquid, LIQUIDNAMES, 9); v.f("Liquid tint", liquidTint, true); v.f("Strength", strength, .1f, 3); v.f("Tear size", tearSize, .2f, 3); v.f("Ladder length", ladderLen, .2f, 3); v.f("Flow", flow, 0, 3); v.f("Flame size", flameSize, .2f, 3); v.f("Drying", drying, 0, 3); v.f("Run length", runLen, .2f, 3); v.f("Liquid on skin in holes", liquidOnSkin); v.f("State (base64)", state); v.f("Recording", recording); v.f("Base texture", baseTex); } };
// Batch FH: script-free positional ambience loop (gain follows the entity).
struct CAmbience : Component { COMP(CAmbience, C_AMBIENCE, "Ambience") std::string sound; float volume = .6f, range = 18, pitch = 1; int bus = 0; bool playOnAwake = true; int handle = -1;
    void visit(Visitor& v) override { v.f("Sound", sound, "wav"); v.f("Volume", volume, 0, 2, .05f); v.f("Range (m)", range, 1, 200, .5f); v.f("Pitch", pitch, .25f, 3, .01f); v.f("Bus", bus); v.f("Play on awake", playOnAwake); } };
// Batch FH: FFD lattice deformer over the entity's own cloned mesh (CMesh GenMesh).
struct CLattice : Component { COMP(CLattice, C_LATTICE, "Lattice Deformer") std::string src; int divX = 2, divY = 2, divZ = 2; float bend = 0, twist = 0, squash = 0, pinch = 0; uint64_t sig = 0; bool built = false;
    void visit(Visitor& v) override { v.f("Divisions X", divX); v.f("Divisions Y", divY); v.f("Divisions Z", divZ); v.f("Bend (rad)", bend, -3, 3, .01f); v.f("Twist (rad)", twist, -6, 6, .01f); v.f("Squash", squash, -.9f, 2, .01f); v.f("Pinch", pinch, -1, 1, .01f); v.f("Source model", src, "bmdl"); } };
// Batch FH: lightweight crowd steering agent (seek + separation + arrive).
struct CCrowd : Component { COMP(CCrowd, C_CROWD, "Crowd Agent") std::string target; vec3 point{}; bool usePoint = false; float speed = 1.4f, sepRadius = .7f, arrive = 1; vec3 vel{};
    void visit(Visitor& v) override { v.f("Target entity", target); v.f("Target point", point); v.f("Use point", usePoint); v.f("Speed (m/s)", speed, .1f, 8, .05f); v.f("Separation radius", sepRadius, .1f, 4, .05f); v.f("Arrive radius", arrive, .1f, 6, .1f); } };
struct CTrail : Component { COMP(CTrail, C_TRAIL, "Trail") float life = 1.2f, width = .12f, rate = 60; vec3 color{1, 1, 1}; float opacity = .8f; bool emit = true; std::string socket; void visit(Visitor& v) override { v.f("Life (s)", life, .05f, 10, .05f); v.f("Width", width, .005f, 2, .005f); v.f("Sample rate", rate, 5, 240, 1); v.f("Color", color, true); v.f("Opacity", opacity, 0, 1, .01f); v.f("Emit", emit); v.f("Socket bone", socket); }
    std::deque<std::pair<float, vec3>> pts; float accum = 0; }; // Batch FI: ribbon trail (runtime points: t, world pos)
struct CLight2D : Component { COMP(CLight2D, C_LIGHT2D, "2D Light") vec3 color{1, .95f, .8f}; float radius = 5, intensity = 1; void visit(Visitor& v) override { v.f("Color", color, true); v.f("Radius", radius, .1f, 100, .1f); v.f("Intensity", intensity, 0, 4, .01f); } }; // Batch FI: sprite light (CPU-tinted into sprite vertex colours)

struct FabricState {
    std::vector<vec3> pos; std::vector<std::array<uint8_t, 3>> dmg; /* char, soak, fade */
    std::vector<std::array<uint32_t, 3>> faces; std::vector<uint8_t> alive; std::vector<vec2> uv;
    bool valid() const { return !pos.empty() && !faces.empty() && dmg.size() == pos.size() && uv.size() == pos.size() && alive.size() == faces.size(); }
};
std::string fabricEncode(const FabricState& s); bool fabricDecode(const std::string& b64, FabricState& s);
bool fabricFitState(const CFabric& f, FabricState& s); void fabricEnsure(Entity& e); vec3 fabricLiquidColor(int liquid, const vec3& tint);
// Procedural building generator. The settings are the level file; the meshes below are rebuilt whenever a setting changes.
enum PcgBucket { PCG_WALL, PCG_ROOF, PCG_FLOOR, PCG_TRIM, PCG_GLASS, PCG_WOOD, PCG_LANDSCAPE, PCG_BUCKETS };
extern const char* PCGROOFS[4];
struct CVfx : Component {
    COMP(CVfx, C_VFX, "VFX Emitter")
    std::string graph = "fx/sparks.json"; float rate = 24, speed = 2.2f, life = .8f, size = .06f, spread = 1, gravity = 3; vec3 color{1, .75f, .35f}; float burstEvery = 0; float acc = 0, burstT = 0;
    void visit(Visitor& v) override { v.f("Graph", graph, "graph"); v.f("Rate (per s)", rate, 0, 400, .5f); v.f("Speed (m/s)", speed, 0, 30, .05f); v.f("Life (s)", life, .05f, 10, .05f); v.f("Size (m)", size, .005f, 2, .005f); v.f("Spread", spread, 0, 2, .05f); v.f("Gravity", gravity, -20, 20, .1f); v.f("Burst every (s)", burstEvery, 0, 30, .5f); v.f("Color", color, true); }
};
struct FxParams { float rate = 24, speed = 2.2f, life = .8f, size = .06f, spread = 1, gravity = 3, burstEvery = 0; vec3 color{1, .75f, .35f}; int burstCount = 40; };
FxParams fxResolve(const CVfx& fx, const json& graph);
struct CTerrain : Component { COMP(CTerrain, C_TERRAIN, "Terrain") float size = 200, seed = 1, heightScale = 10; int res = 3; bool collision = true; float grassDensity = 0, grassHeight = .45f; vec3 grassColorA{.16f, .34f, .1f}, grassColorB{.42f, .58f, .22f}; std::string heights; std::string grassMask; float ao = 0; int grassTris = 0;
    void visit(Visitor& v) override { static const char* RN[] = {"33", "65", "97", "129", "193", "257"}; v.f("Size", size, 10, 2000, 1); v.f("Resolution", res, RN, 6); v.f("Seed", seed, 0, 100000, 1); v.f("Height scale", heightScale, 0, 200, .1f); v.f("Collision", collision); v.f("Grass density (/m2)", grassDensity, 0, 40, .1f); v.f("Grass height", grassHeight, .05f, 3, .01f); v.f("Grass color A", grassColorA, true); v.f("Grass color B", grassColorB, true); v.f("Heights", heights); v.f("Grass mask (b64)", grassMask); v.f("Baked AO", ao, 0, 1, .01f); }
    std::vector<float> h; std::vector<uint8_t> gmask; uint64_t sig = 0; int tris = 0; };
struct CVideo : Component { COMP(CVideo, C_VIDEO, "Video Screen") std::string source; bool loop = true, autoplay = true; float speed = 1, startTime = 0; std::string audio; float audioVolume = 1; std::shared_ptr<VideoPlayer> vp; MaterialGpu gpu; uint64_t boundView = 0;
    int audioHandle = -1; bool wasPlaying = false; float lastTime = 0; /* runtime audio-sync state */
    void visit(Visitor& v) override { v.f("Source", source, "bvid"); v.f("Loop", loop); v.f("Autoplay", autoplay); v.f("Playback Speed", speed, .1f, 4, .05f); v.f("Start Time (s)", startTime, 0, 3600, .1f); v.f("Audio", audio, "wav"); v.f("Audio Volume", audioVolume, 0, 1, .05f); } };
// A flat quad laid just off a surface: signage, posters, graffiti, wear.
// Drawn double-sided with alpha blending; fade over distance is baked into Opacity.
struct CDecal : Component { COMP(CDecal, C_DECAL, "Decal") std::string texture; vec3 color{1, 1, 1}; float opacity = .9f, offset = .012f; bool shadows = false; MaterialGpu gpu; std::string sig;
    void visit(Visitor& v) override { v.f("Texture", texture, "tex"); v.f("Color", color, true); v.f("Opacity", opacity, 0, 1, .01f); v.f("Surface offset", offset, 0, .1f, .001f); v.f("Cast shadows", shadows); } };
// Verlet spring bones (Euphoria-flavoured secondary motion): named bones swing
// under gravity + inertia on top of the animated pose. Blank bone list auto-detects
// Hair/Breast/Skirt/Scarf/Tie/*_End bones. Body sway adds a soft torso/head lag.
struct CSprings : Component { COMP(CSprings, C_SPRINGS, "Spring Bones") std::string bones; float stiffness = .9f, damping = 10, gravity = 1, sway = .5f;
    std::string colBone[4]; vec3 colOff[4]{}; float colRad[4] = {}; /* legacy collision spheres: bone name (blank = body), local offset, radius (0 = off) */
    /* Batch FG (SpringFX model): renamable groups with per-group settings/presets, sphere/capsule/
       plane colliders, and baked rotation keyframes. Serialized as JSON text in fxGroups/fxBaked
       (parsed into the caches below); when fxGroups is empty the legacy fields above form one group. */
    std::string fxGroups, fxBaked;
    struct Group { std::string name = "Group"; bool enabled = true; std::string roots; float stiffness = .4f, damping = 8, gravity = 1, radius = .02f, wind = 0, falloff = 0, blend = 1, limit = 180, loc = 0; int iters = 2, subs = 2; bool selfCol = false; };
    struct Collider { int type = 0; /* 0 sphere, 1 capsule, 2 plane */ std::string bone, bone2; vec3 off{}, off2{}; vec3 nrm{0, 1, 0}; float rad = .1f; };
    std::vector<Group> groups; std::vector<Collider> colliders; /* parsed cache of fxGroups */
    struct RT { int joint = -1, parent = -1, parentRt = -1, group = -1, depth = 0, chainLen = 1; vec3 cur, prev, prevA; float len = 0; bool init = false, pinned = false; };
    std::vector<RT> rt; std::string sig; vec3 swayV{}, swayO{}, swayA{}; bool swayInit = false;
    float simT = 0, bakeT = 0; bool bakeLoop = true;
    std::vector<int> bakeJoints; std::vector<quat> bakeFrames; int bakeFps = 60; std::string bakeSig; std::vector<int> colBoneIdx; std::vector<vec3> colTris; std::vector<int> colTriRange; /* per-collider [startTri,endTri) pairs */ /* Batch FH: mesh-collider (type 3) triangle cache, 3 verts per tri */ /* parsed cache of fxBaked: frames x bakeJoints global quats */
    void visit(Visitor& v) override { v.f("Bones (blank = auto)", bones); v.f("Stiffness", stiffness, 0, 1, .01f); v.f("Damping", damping, 0, 40, .5f); v.f("Gravity", gravity, 0, 3, .05f); v.f("Body sway", sway, 0, 1, .01f);
        for (int i = 0; i < 4; i++) { char nb[40], no[40], nr[40]; snprintf(nb, 40, "Collider bone %d", i + 1); snprintf(no, 40, "Collider offset %d", i + 1); snprintf(nr, 40, "Collider radius %d", i + 1); v.f(nb, colBone[i]); v.f(no, colOff[i]); v.f(nr, colRad[i], 0, 1, .01f); }
        v.f("SpringFX groups (edit in SpringFX window)", fxGroups); v.f("Baked springs (json)", fxBaked); } };
struct DbgPrim { int kind = 0; vec3 a, b; float r = 0; vec3 c{1, 1, 0}; float life = 0, ttl = 0; }; /* 0 line 1 box 2 sphere 3 ray */
struct DbgText { vec3 p; std::string s; vec3 c{1, 1, 1}; float life = 0; };
void dbgLine(vec3 a, vec3 b, vec3 c, float life = 0); void dbgBox(vec3 center, vec3 size, vec3 c, float life = 0);
void dbgSphere(vec3 center, float r, vec3 c, float life = 0); void dbgRay(vec3 origin, vec3 dir, float len, vec3 c, float life = 0);
bool vatBakeFile(const std::string& model, const std::string& clip, int fps, std::string& outPath); // Batch FI: bake VAT cache .bin for a model/clip (player --bake-vat)
void dbgText(vec3 p, const std::string& s, vec3 c, float life = 0); void dbgFlush(); /* emit queued prims into the renderer lines */
void debugTextOverlay(const mat4& vp, float w, float h); void uiToolkitDraw(); void cvarTick(float dt); /* Batch FH */
void nativeRegister(const std::string& name, std::function<std::string(const std::vector<std::string>&)> fn); /* Batch FH native bridge */
void luaBreakSet(const std::string& file, int line, int kind); /* kind: 0 none 1 breakpoint 2 logpoint */
extern std::function<void(const std::string&, int, int)> gLuaBreakCb;
void springsParse(CSprings& sp);                 /* fxGroups -> groups/colliders caches (legacy fallback) */
std::string springsSerialize(const CSprings& sp); /* groups/colliders caches -> fxGroups JSON */
// CPU verlet hair strands anchored to the Head bone, drawn as tapered streaks.
// Identity + personality seed for the Lua NPC brain (scripts/npc.lua):
// traits shape temperament/curiosity-driven behaviour and witness memory.
struct CNpc : Component { COMP(CNpc, C_NPC, "NPC Brain") int role = 0; float wanderRadius = 14, temper = .5f, kindness = .5f, courage = .5f, curiosity = .5f; /* personality (patent-lead traits) */ float sociability = .5f, talkativeness = .5f, perception = 1; std::string dialogue;
    void visit(Visitor& v) override { static const char* RN[] = {"Villager", "Guard", "Merchant"}; v.f("Role", role, RN, 3); v.f("Wander radius", wanderRadius, 2, 60, .5f); v.f("Temper", temper, 0, 1, .01f); v.f("Kindness", kindness, 0, 1, .01f); v.f("Courage", courage, 0, 1, .01f); v.f("Curiosity", curiosity, 0, 1, .01f); v.f("Sociability", sociability, 0, 1, .01f); v.f("Talkativeness", talkativeness, 0, 1, .01f); v.f("Perception", perception, .3f, 2, .05f); v.f("Dialogue file", dialogue, "dlg.json"); } };
// Catmull-Rom spline whose control points are this entity's children
// (see runtime/spline.h). Drive cameras, rails, patrol routes along it.
struct CNavAgent : Component { COMP(CNavAgent, C_NAVAGENT, "Nav Agent") float radius = .38f, height = 1.7f, maxSpeed = 2.5f, maxAccel = 12, separation = 1.2f; std::string targetName; vec3 tgt{0, 0, 0}; bool useTargetEntity = false; int agentId = -1; void visit(Visitor& v) override { v.f("Radius", radius, .05f, 2, .01f); v.f("Height", height, .2f, 3, .05f); v.f("Max speed", maxSpeed, .1f, 20, .1f); v.f("Max acceleration", maxAccel, 1, 100, .5f); v.f("Separation weight", separation, 0, 5, .05f); v.f("Target point (x,y,z)", tgt); v.f("Target entity", useTargetEntity); v.f("Target entity name", targetName); } };
struct CRagdoll : Component { COMP(CRagdoll, C_RAGDOLL, "Ragdoll") bool active = false; float radiusScale = 1, blendTime = .25f, massScale = 1; float blend = 0; /* runtime: 0 = animated, 1 = full ragdoll */ std::vector<vec3> wpos; std::vector<quat> wquat; /* runtime: joint world poses synced from physics bodies */ void visit(Visitor& v) override { v.f("Active", active); v.f("Limb radius scale", radiusScale, .2f, 3, .05f); v.f("Blend time (s)", blendTime, .01f, 3, .01f); v.f("Mass scale", massScale, .1f, 5, .1f); } };
struct CMorph : Component { COMP(CMorph, C_MORPH, "Morph Targets") float w[4] = {0, 0, 0, 0}; std::string names[4]; /* populated from the model at submit time; vertex-shader morphs accept 4 */ void visit(Visitor& v) override { for (int i = 0; i < 4; i++) { if (names[i].empty()) break; v.f(names[i].c_str(), w[i], -1.f, 2.f, .01f); } } };
struct CTimeline : Component { COMP(CTimeline, C_TIMELINE, "Timeline") float duration = 10, scrub = -1; bool loop = true, autoplay = true; std::string tracksJson = "[]"; float t = 0; uint64_t jhash = 0; /* runtime cache below */ struct Track { std::string target, comp, prop, ease = "Linear"; std::vector<std::pair<float, json>> keys; std::vector<std::string> keyEase; /* per-key segment ease ("" = track ease) */ std::vector<std::pair<float, float>> keyTan; /* per-key (in,out) tangent slope multipliers for "Custom" hermite ease */ }; std::vector<Track> tracks; void visit(Visitor& v) override { v.f("Duration (s)", duration, .5f, 600, .5f); v.f("Loop", loop); v.f("Autoplay", autoplay); v.f("Scrub (s, -1 = live clock)", scrub, -1, 600, .05f); v.f("Tracks JSON", tracksJson); } };
struct CPath : Component { COMP(CPath, C_PATH, "Spline Path") bool closed = false; void visit(Visitor& v) override { v.f("Closed loop", closed); } };
// Local fog volume: while the camera is inside the entity's box, fog density
// is raised to at least Density (see World::applySky).
struct CVolume : Component { COMP(CVolume, C_VOLUME, "Fog Volume") float density = .45f; vec3 color{.72f, .8f, .88f}; void visit(Visitor& v) override { v.f("Density", density, 0, 1, .01f); v.f("Color", color, true); } };
struct CPostVol : Component { COMP(CPostVol, C_POSTVOL, "Post Volume") float priority = 0, weight = 1; bool sphere = false; float bloom = .8f, saturation = 1.08f, contrast = 1.04f, exposure = 1, grain = 1, ca = 0, fog = 1; void visit(Visitor& v) override { v.f("Priority", priority, -100, 100, 1); v.f("Weight", weight, 0, 1, .01f); v.f("Sphere", sphere); v.f("Bloom", bloom, 0, 3, .01f); v.f("Saturation", saturation, 0, 2, .01f); v.f("Contrast", contrast, 0, 2, .01f); v.f("Exposure", exposure, .05f, 4, .01f); v.f("Grain", grain, 0, 4, .01f); v.f("Chromatic aberration", ca, 0, .05f, .0005f); v.f("Fog", fog, 0, 4, .01f); } };
struct CHair : Component { COMP(CHair, C_HAIR, "Hair Strands") int strands = 28, segments = 6; float len = .32f, radius = .115f; vec3 color{.16f, .1f, .07f};
    struct Strand { vec3 anchor{}; vec3 p[8], q[8]; };
    std::vector<Strand> rt; bool init = false;
    void visit(Visitor& v) override { float s1 = (float)strands, s2 = (float)segments; v.f("Strands", s1, 4, 64, 1); strands = (int)s1; v.f("Segments", s2, 2, 8, 1); segments = (int)s2; v.f("Length", len, .05f, 1, .01f); v.f("Head radius", radius, .05f, .25f, .002f); v.f("Color", color, true); } };
struct CPCG : Component {
    COMP(CPCG, C_PCG, "PCG Building")
    bool enabled = true;
    float seed = 12345, width = 12, depth = 9, floors = 2, floorHeight = 3, foundation = .45f, wallThickness = .18f;
    int roof = 1; float roofHeight = 2.2f, overhang = .35f;
    float roomsX = 2, roomsZ = 2, variation = .5f;
    std::string wallTexture = "plastered_wall_04", roofTexture = "box_profile_metal_sheet", floorTexture = "concrete_floor_worn_001";
    vec3 wallColor{.78f, .72f, .64f}, roofColor{.34f, .32f, .30f}, floorColor{.56f, .53f, .49f}, trimColor{.92f, .90f, .85f}, doorColor{.38f, .24f, .15f};
    float roughness = .85f, metallic = 0, normalStrength = .7f;
    bool buildFloors = true, interiorWalls = true, stairs = true, buildRoof = true, windows = true, doors = true, scatter = true, collision = true, path = true;
    float doorWidth = .95f, doorHeight = 2.15f, doorAngle = 0, windowWidth = 1.25f, windowHeight = 1.35f, windowSill = .95f;
    float scatterCount = 14, scatterRadius = 18, treeAmount = .55f;
    int layout = 0; // 0 single building, 1 street row, 2 village ring (Unreal-PCG-style placement)
    float layoutCount = 6, layoutSpacing = 4;
    // runtime cache (never saved)
    std::shared_ptr<GenMesh> gen[PCG_BUCKETS]; MaterialGpu mat[PCG_BUCKETS]; uint64_t sig = 0; int tris = 0, parts = 0;
    void visit(Visitor& v) override;
};
void pcgEnsure(Entity& e, bool force = false);
int pcgTriangles(const CPCG& c);
void pcgBounds(const CPCG& c, vec3& lo, vec3& hi);
struct Entity {
    int id = 0, parent = 0; std::string name, notes; bool visible = true, isTemplate = false, open = false; vec3 pos, rot, scale{1, 1, 1}; mat4 world; std::vector<int> kids; std::unique_ptr<Component> c[C_COUNT]; float flash = 0; bool dead = false, started = false, persist = false; std::string streamTag; struct PluginComp { int type = -1; void* inst = nullptr; json fields = json::object(); }; std::vector<PluginComp> pcomps; // plugin components (runtime/plugins.h)
    template <class T> T* get() const { return (T*)c[T::ID].get(); } template <class T> T& add() { if (!c[T::ID]) c[T::ID] = std::make_unique<T>(); return *(T*)c[T::ID].get(); }
};
struct RayHit { bool hit = false; float t = 0; vec3 p, n; int ent = 0; };
struct Input { vec2 move, look; uint32_t down = 0, pressed = 0; bool touch = false; float rumL = 0, rumR = 0; struct TPoint { int id = -1, phase = 3; vec2 pos, delta, norm; }; /* phase: 0 began, 1 moved, 2 ended, 3 stationary */ std::vector<TPoint> touches; void begin() { pressed = 0; look = {}; touches.clear(); } };
enum Btn { B_FIRE = 1, B_JUMP = 2, B_AIM = 4, B_SPRINT = 8, B_RESTART = 16, B_INTERACT = 32, B_OUTFIT = 64, B_PAUSE = 128 };
struct HudCmd { int kind; float x, y, w, h, size, align; uint32_t col, col2; std::string text; float frac; float x2, y2, x3, y3; /* kind 3 triangle */ };
struct Physics; struct Physics2D; struct Script; struct Audio;
struct World {
    std::vector<std::unique_ptr<Entity>> ents; std::unordered_map<int, Entity*> byId; int nextId = 1; bool playing = false; float time = 0, simScale = 1; std::string levelPath; Input input; std::vector<HudCmd> hud; std::string pendingLevel; std::string outfit; std::vector<json> persistStash; std::map<std::string, std::pair<int, std::string>> singletons;
    std::vector<struct DbgPrim> dbgPrims; std::vector<struct DbgText> dbgTexts; /* Batch FH debug draw queue */
    struct { float phys = 0, script = 0, anim = 0; int bodies = 0, active = 0, shards = 0, particles = 0; } stats;
    World(); ~World(); void clear(); bool load(const std::string& path); std::vector<std::string> events; void logEvent(const std::string& m) { events.push_back(m); if (events.size() > 64) events.erase(events.begin()); } bool loadAdd(const std::string& path, const std::string& tag); int placePhysics(int type); /* Batch FJ: add Rigid Body to every Mesh/Model entity lacking one; returns count */ int unloadTag(const std::string& tag); void fromJson(const json& j); json toJson() const; bool save(const std::string& path);
    Entity* get(int id) const { auto i = byId.find(id); return i == byId.end() ? nullptr : i->second; } Entity* find(const std::string& n) const; Entity* create(const std::string& name, int parent = 0); Entity* clone(int id, int parent, bool keepTemplate = false); void destroy(int id); void reparent(int id, int parent); void updateTransforms(); mat4 local(const Entity& e) const { return trs(e.pos, fromEuler(e.rot), e.scale); }
    json entJson(const Entity& e) const; Entity* entFrom(const json& j, int idOverride = 0);
    void play(); void stop(); void update(float dt); void submit(bool editor); bool camera(View& v, float aspect); void applySky(float dt); void applyTimelines(float dt); void indicatorUpdate(); void stashPersistent(); void restorePersistent(); bool registerSingleton(const std::string& name, int entId); int singletonOf(const std::string& name);
    RayHit ray(vec3 o, vec3 d, float maxT, bool dynamics = true, int ignore = 0); RayHit pick(vec3 o, vec3 d); void breakGlass(Entity& e, vec3 p, vec3 dir, float energy); void impulse(int ent, vec3 p, vec3 j); void bounds(const Entity& e, vec3& lo, vec3& hi) const;
    void fxUpdate(float dt); void burst(vec3 p, vec3 dir, int n, vec3 col, float speed, float life, float size, float spread, float grav); void tracer(vec3 a, vec3 b, vec3 col, float life, float w); void flashLight(vec3 p, vec3 col, float r, float life);
    bool boneAxes(const Entity& e, const std::string& bone, mat4& out) const; void shove(int id, vec3 impulse, vec3 angular); int physJobThreads(); void physTeleport(Entity& e); bool physMoved(Entity& e, float eps = .002f); void physCreate(); void physTeardown(); int physBodies(); void physStepEdit(float dt); /* Batch FE helpers */ bool awake(int id); void motion(int id, vec3& v, vec3& w); void addBody(Entity& e); void removeBody(Entity& e); void animate(Entity& e, float dt); mat4 boneFrame(const Entity& e, const std::string& bone) const; bool sockets(const Entity& body, const std::string& bone, mat4& out) const;
    struct Particle { vec3 p, v, c; float life, max, size, g; }; struct Tracer { vec3 a, b, c; float life, max, w; }; struct Flash { vec3 p, c; float r, life, max; }; struct Shard { uint32_t body; mat4 local; float life, area; MaterialGpu* mat; vec4 tint; }; std::vector<Particle> parts; std::vector<Tracer> tracers; std::vector<Flash> flashes; std::vector<Shard> shards; MaterialGpu shardMat; bool shardMatOk = false; std::map<std::string, std::pair<json, int64_t>> fxCache;
    std::unique_ptr<Physics> phys; std::unique_ptr<Physics2D> phys2d; std::unique_ptr<Script> script; float day = 1; vec3 wind, windPush; float gusts = 0; float acc = 0; bool editPhys = false; /* FE: edit-time physics placement (no y<-40 destroy) */ int weather = 0; float wet = 0, cloudNow = 0, windFactor = 1, frameDt = 0; struct RainDrop { vec3 p; float sp, len, sway; }; std::vector<RainDrop> rain; void purge();
};
extern World world;
std::map<std::string, std::pair<double, int>>& luaGcStatsMap(); void luaGcReset();
struct Script {
    lua_State* L = nullptr;
    struct STimer { double t = 0, first = 0, period = 0; int ref = 0, id = 0, owner = 0; bool scaled = true, repeating = false, dead = false, invokeFn = false, fired = false; std::string invokeName; };
    struct STween { double t = 0, delay = 0, dur = 0, from = 0, to = 0; int fnRef = 0, doneRef = 0, handleRef = 0, ease = 0, id = 0, owner = 0; bool scaled = true, dead = false, finished = false, numMode = false; };
    enum CoMode { CO_WAIT, CO_WAITRT, CO_UNTIL, CO_FIXED, CO_EOF, CO_FORTHREAD, CO_FORHANDLE };
    struct SCo { int ref = 0, auxRef = 0, auxId = 0, owner = 0, mode = CO_WAIT; double t = 0; bool dead = false; };
    std::vector<STimer> timers; std::vector<STween> tweens; std::vector<SCo> cos;
    struct HttpReq { int id = 0, owner = 0, fnRef = 0, done = 0; std::shared_ptr<std::string> sink; }; // AD: async http callbacks drained on the script thread
    std::vector<HttpReq> httpReqs; int httpNext = 1;
    double unscaledTime = 0; int frameCount = 0, nextHandle = 1, handleMt = 0;
    Script(); ~Script(); void start(Entity& e); void stop(Entity& e); bool call(Entity& e, const char* fn, const std::vector<float>& args = {}); void update(float dt, float rawDt); void late(float dt); void fixedTick(); void httpPoll(); int httpStart(const std::string& method, const std::string& url, const std::string& body, const std::vector<std::pair<std::string, std::string>>& hdr, int owner, int fnRef, int timeoutSec); bool httpTake(int id, std::string& out, long long& code, std::string& err); void broadcast(const char* fn); std::vector<std::string> inspect(const std::string& path); void reset();
};
void audioInit(); void audioUpdate(float dt); int audioPlay(const std::string& n, float vol, float pitch, bool loop = false); int audioPlayAt(const std::string& n, float vol, float pitch, bool loop, vec3 pos, float range); int audioPlayEx(const std::string& n, float vol, float pitch, bool loop, int bus, float pan, float fadeInSec); int audioPlayAtEx(const std::string& n, float vol, float pitch, bool loop, vec3 pos, float range, int bus, float fadeInSec); void audioSetPos(int i, vec3 pos); int audioHandle(const std::string& n, float vol, float pitch, bool loop, int bus); void audioBusVol(int bus, float v); float audioBusVolGet(int bus); void audioBusVerb(int bus, float wet); float audioBusVerbGet(int bus); void audioBusEq(int bus, float gainDb, float freq); float audioBusEqGet(int bus); const char* audioBusName(int bus); void audioSetVolume(int i, float v); void audioSetPitch(int i, float p); void audioSetPan(int i, float p); void audioFadeIn(int i, float sec); void audioFadeOut(int i, float sec, bool stopAfter); void audioStop(int i); void audioSetListener(vec3 p, vec3 f, vec3 u); void audioStopAll(); void audioPause(bool p); void audioMasterSet(float v); bool audioCaptureStart(); bool audioCaptureActive(); float audioCaptureSeconds(); int audioCaptureStopSave(const std::string& rel); void audioCaptureDiscard(); size_t audioCacheBytes(); std::vector<std::pair<std::string, size_t>> audioSoundList(); extern float audioMaster;
void audioParamSet(const std::string& name, float v); float audioParamGet(const std::string& name); void audioParamBind(const std::string& param, const std::string& kind, int target, float inMin, float inMax, float outMin, float outMax);
void audioDuck(int triggerBus, int targetBus, float db, float attack = .05f, float release = .4f);
void audioSnapshot(const std::string& name); void audioApplySnapshot(const std::string& name, float fadeSec); std::vector<std::string> audioSnapshotNames(); void audioSnapshotDelete(const std::string& name); bool audioSnapshotGet(const std::string& name, float level[4], float verb[4], float eq[4]); float audioBusEqFreqGet(int bus); std::string audioSnapshotsJSON(); int audioSnapshotsLoadJSON(const std::string& s);
void audioMusic(const std::string& n, float fadeSec, float vol); void audioMusicStop(float fadeSec); bool audioMusicPlaying();
void audioDefineEvent(const std::string& name, const std::vector<std::string>& sounds, int bus, float volJit, float pitchJit); int audioPostEvent(const std::string& name, bool spatial, vec3 pos, float range);
bool setProperty(Entity& e, const std::string& comp, const std::string& key, const json& v); json getProperty(Entity& e, const std::string& comp, const std::string& key);
}
