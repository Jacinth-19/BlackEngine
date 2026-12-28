// Black Engine - mobile-first forward PBR renderer
#pragma once
#include "runtime/gpu.h"
#include "core/formats.h"
#include "core/math.h"
#include "runtime/gi.h"
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <memory>
#include <unordered_map>
namespace blk {
struct MaterialPush { vec4 base{1, 1, 1, 1}; vec4 emissive{0, 0, 0, 1}; vec4 mr{1, 1, 0, 0}; uint32_t shading = 0, flags = 0, hasNormal = 0, pad = 0; vec4 fx{0, 0, 0, 0}; /* fx.x dissolve amount, fx.y dissolve edge glow */ };
struct MaterialGpu { VkDescriptorSet set = 0; MaterialPush push; uint32_t id = 0; };
struct Mesh { Buffer vb, ib; std::vector<BmdlSub> subs; vec3 bmin, bmax, center; float radius = 1; std::vector<vec3> cpuP; std::vector<uint32_t> cpuI; std::vector<Vertex> cpuV; }; // cpuP/cpuI: CPU triangles for navmesh bake and ray tracing; cpuV: full verts (weight painting)
struct Clip { std::string name; float duration = 0; uint32_t frames = 0; std::vector<vec3> root; std::vector<quat> q; };  // q[frame*nJoint + j]
struct Model { std::string path; Mesh mesh; std::vector<MaterialGpu> mats; std::vector<BmdlMat> matDesc; std::vector<BmdlJoint> joints; std::vector<Clip> clips; std::vector<std::string> morphNames; std::vector<vec3> morphDeltas; /* flat nMorph*nVerts */ std::unordered_map<std::string, int> jointIndex; int joint(const std::string& n) const { auto i = jointIndex.find(n); if (i != jointIndex.end()) return i->second; for (size_t k = 0; k < joints.size(); k++) { std::string jn = joints[k].name; if (jn.size() > n.size() && jn.compare(jn.size() - n.size(), n.size(), n) == 0 && jn[jn.size() - n.size() - 1] == ':') return (int)k; } return -1; } /* Batch FK: prefixed rigs (Mixamo "mixamorig:Hips") resolve by suffix */ int clip(const std::string& n) const { for (size_t i = 0; i < clips.size(); i++) if (clips[i].name == n) return (int)i; return -1; } };
// Geometry made by the engine at run time (PCG buildings). Owns its buffers.
struct GenMesh { Mesh mesh; GiMesh col; ~GenMesh(); };
struct InstanceData { mat4 model; vec4 tint{1, 1, 1, 1}; vec4 misc{-1, 0, 0, 0}; vec4 morph{0, 0, 0, 0}; vec4 moff{-1, 0, 0, 0}; };
struct SpriteVertex { vec3 p; vec2 uv, nuv; vec4 c; };
struct SpriteQuad { mat4 model; vec2 size{1, 1}, pivot{.5f, .5f}; vec4 rect{0, 0, 1, 1}, color{1, 1, 1, 1}; std::string tex, normalTex; bool nearest = false; bool transpose = false; int layer = 0, order = 0; };
inline uint32_t un8(float f) { return (uint32_t)(clamp01(f) * 255 + .5f); }
struct ColorVertex { vec3 p; vec2 uv; uint32_t c; };
struct Environment { vec3 sunDir{0.4f, 0.7f, 0.5f}, sunColor{1, 1, 1}; float sunIntensity = 3, ambient = 1, time = 0; float fog = 1, ao = 1, ssr = 0.6f, outline = 1; vec3 outlineColor{0.03f, 0.03f, 0.05f}; float bloomThreshold = 1.0f, bloom = 0.8f, saturation = 1.08f, contrast = 1.04f, vignette = 0.12f, exposure = 1.0f, autoExposure = .7f; vec3 tint{1.0f, 0.99f, 0.97f}; float cloud = 0, wet = 0, rain = 0; float grain = 1, ca = 0; float debugView = 0; /* editor Scene-view draw modes (Batch EQ); 0 = shaded */ };
struct View { mat4 view, proj; vec3 cam; vec3 shadowFocus; };
struct Quality { float scale = 1; int shadowSize = 2048; int pcf = 8; bool mobile = false; bool shadows = true; float sharpen = 0.2f; float cascade[3] = {5, 16, 58}; bool taa = true; int fsr = 0; float fsrSharp = 0.2f; };
struct FrameDraw { int pass = 1; int ent = -1; const Mesh* mesh = nullptr; int sub = -1; uint64_t matId = 0; uint32_t indices = 0, instances = 1; int lod = 0; bool vat = false; int cascade = -1; }; /* Frame Debugger capture (pass: 0 shadow, 1 main, 2 ocean, 3 sprite, 6 post, 7 hull) */
struct RenderStats { int draws = 0, instances = 0, lights = 0; size_t tris = 0; float cpuMs = 0, exposure = 1, sceneLight = 0; };
bool weightsWriteSidecar(const std::string& modelPath, const std::vector<Vertex>& verts); std::string weightsPathFor(const std::string& modelPath); /* Batch EW skin-weight sidecars */
struct Renderer {
    Quality quality; Environment env; RenderStats stats; std::vector<FrameDraw> fdDraws; uint64_t fdFrame = 0; bool fdArmed = false, fdCapturing = false; int curEntId = -1; /* Frame Debugger */
    struct GlobalEntry { std::string name; vec4 v{0, 0, 0, 0}; int slot = -1; };
    std::vector<GlobalEntry> globalList; vec4 globalVals[32]{}; bool globalUsed[32] = {};
    int globalSlotFor(const std::string& name, bool create = true);
    void setGlobal(const std::string& name, vec4 v);
    vec4 getGlobal(const std::string& name);
    bool removeGlobal(const std::string& name); float glitch = 0; /* post FX glitch amount 0..1 */ bool wireSelect = false;
    bool init(); void resize(uint32_t w, uint32_t h);                 // output size of the 3D view
    void setMobile(bool m, int pcf);                                     // live desktop/mobile switch (rebuilds spec-baked pipelines)
    void buildMeshPipelines(); void buildOutlinePipeline();
    VkDescriptorSet output() const { return outTex; } uint32_t outW = 0, outH = 0, rw = 0, rh = 0;
    Mesh* shape(int kind); VkImageView textureView(const std::string& rel); void textureBust(const std::string& rel); bool texCached(const std::string& key); bool registerTextureBytes(const std::string& key, const std::string& bytes);
    void prefetchTexture(const std::string& p); int texPoolCount();
    float texBudget() const { return texBudgetMB; } void setTexBudget(float mb) { texBudgetMB = mb; }
    size_t texBytesUsed() const { return texBytesTotal; } int texCachedCount() const { return (int)textures.size(); } int texEvictedCount() const { return (int)texEvicted; } Model* model(const std::string& path); MaterialGpu material(const std::string& alb, const std::string& nrm, const std::string& orm, const MaterialPush& p);
    bool screenshot(const char* path); void begin(); uint32_t joints(const std::vector<mat4>& pal); int morphs(const Model& m); /* per-frame morph delta upload offset, -1 = none */ void draw(const Mesh* m, int sub, const MaterialGpu* mat, const InstanceData& i, bool shadow, vec3 center, float radius);
    /* Batch AJ: VAT crowd draws (LOD0 only, vertex positions fetched from baked textures) */
    void drawVat(const Mesh* m, int sub, const MaterialGpu* mat, VkDescriptorSet vs, const InstanceData& i, bool shadow, vec3 center, float radius);
    VkDescriptorSet vatSetNew(VkImageView pos, VkImageView nt, const Buffer& info); void buildVatPipelines(); void hull(const Mesh* m, int sub, const MaterialGpu* mat, const InstanceData& i);
    void light(vec3 p, float r, vec3 c); void line(vec3 a, vec3 b, uint32_t c, bool overlay = false); void box(const mat4& m, vec3 lo, vec3 hi, uint32_t c); void sprite(vec3 p, float size, vec3 col, float a); void pushSprite(const SpriteQuad& q); void streak(vec3 a, vec3 b, float w, vec3 col, float al); void quad(vec3 a, vec3 b, vec3 c, vec3 d, uint32_t col); void lightSpot(vec3 p, vec3 dir, float r, vec3 c, float cosO, float cosI); void mirror(const mat4& w);
    struct OceanParams { mat4 model; vec3 deep{.004f, .09f, .16f}, shallow{.05f, .45f, .55f}; float amp = 1, len = 60, speed = 1, steep = 1, fresnel = 1, foam = 1, opacity = .92f, reflect = 1; };
    void ocean(const OceanParams& p) { oceans.push_back(p); }
    std::function<void(VkCommandBuffer, const View&)> before; void render(VkCommandBuffer c, const View& v); void reloadContent(); std::shared_ptr<GenMesh> generated(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, GiMesh col); vec3 mean(const std::string& tex);   // average colour of a texture
  private:
    struct Item { const Mesh* m; int sub, lod; const MaterialGpu* mat; uint32_t inst; bool shadow; float dist; uint64_t key; vec3 c; float r; VkDescriptorSet vatSet = 0; /* Batch AJ: VAT crowd set, 0 = regular skinned/static */ int ent = -1; };
    struct Light { vec3 p; float r; vec3 c; float score; vec3 dir{0, 1, 0}; float cosO = -2, cosI = 0; }; std::vector<Item> items, hulls; std::vector<InstanceData> insts; std::vector<Light> lights; std::vector<ColorVertex> tris, lines, linesTop; std::vector<mat4> pal;
    struct Target { Image color, nd, depth, lit, ldr, out, easu, hist[2], down[6], up[6]; VkFramebuffer main = 0, outline = 0, post = 0, fxaa = 0, easuF = 0, histF[2] = {}, downF[6] = {}, upF[6] = {}; Image aoT, aoB, ssrT; VkFramebuffer aoF = 0, aoBF = 0, ssrF = 0; } T; Image meter; Buffer meterB[FRAMES], skyB[FRAMES]; VkFramebuffer meterF = 0; bool meterOk[FRAMES] = {}, skyOk[FRAMES] = {}; VkImageView shadowLayer[3] = {}; mat4 lvps[3], prevVP; vec3 prevCam; bool cut = true; uint32_t frameNo = 0; float exposure = 1; double lastT = 0; std::unordered_map<std::string, vec3> means; Image shadowMap, envSky, envMap, irrMap; VkFramebuffer shadowFb[3] = {}, skyFb[6] = {}, envFb[6][5] = {}, irrFb[6] = {}; VkImageView env2[64] = {}; int nEnv2 = 0; int shadowSz = 0;
    VkRenderPass mainPass = 0, shadowPass = 0, colorPass = 0, ldrPass = 0, outPass = 0, envPass = 0; VkDescriptorSetLayout frameL = 0, matL = 0, texL = 0, spriteNL = 0, outlineL = 0, tripleL = 0, vatL = 0, aoBlurL = 0, postL = 0; VkPipelineLayout vatPL = 0, meshPL = 0, skyPL = 0, texPL = 0, outlinePL = 0, colorPL = 0, triplePL = 0, ssaoPL = 0, aoBlurPL = 0, postPL = 0, ssrPL = 0; VkFormat hdr = VK_FORMAT_R16G16B16A16_SFLOAT;
    VkPipeline pOcean = 0; VkPipelineLayout oceanPL = 0; Buffer oceanVB, oceanIB; uint32_t oceanIdx = 0; std::vector<OceanParams> oceans; void drawOceans(VkCommandBuffer c); void drawSprites(VkCommandBuffer c, const View& v); VkDescriptorSet spriteSet(const std::string& tex, const std::string& nrm, bool nearest);
    std::vector<SpriteQuad> sprs; Buffer sprB[FRAMES]; VkPipeline pSprite = 0; VkPipelineLayout spritePL = 0; std::unordered_map<std::string, std::pair<VkDescriptorSet, uint64_t>> sprSets;
    VkPipeline pOpaque = 0, pOpaque2 = 0, pCut = 0, pBlend = 0, pGraph = 0, pHull = 0, pShadow = 0, pShadowCut = 0, pVat = 0, pVat2 = 0, pVatCut = 0, pVatBlend = 0, pVatShadow = 0, pVatShadowCut = 0, pSky = 0, pSkyEnv = 0, pEnv = 0, pOutline = 0, pPost = 0, pFxaa = 0, pFsr = 0, pRcas = 0, pTaa = 0, pBloom = 0, pMeter = 0, pTri = 0, pLine = 0, pLineTop = 0, pSSAO = 0, pAOBlur = 0, pSSR = 0;
    VkDescriptorSet frameSet[FRAMES] = {}, outlineSet[FRAMES] = {}, postSet[2] = {}, taaSet[2] = {}, downSet[2] = {}, chainSet[6] = {}, upSet[6] = {}, meterSet = 0, fxaaSet = 0, fsrSet = 0, rcasSet = 0, envSet = 0, outTex = 0; VkDescriptorSet ssaoSet = 0, aoBlurSet = 0, ssrSet[2] = {}; Buffer ubo[FRAMES], instB[FRAMES], jointB[FRAMES], outlineU[FRAMES], dynV[FRAMES], morphB[FRAMES]; std::vector<vec4> morphPal; std::unordered_map<const Model*, int> morphCache; Buffer mirUbo[FRAMES]; VkDescriptorSet mirSet[FRAMES] = {}; Image mirColor, mirND, mirDepth; VkFramebuffer mirFb = 0; uint32_t mirW = 0, mirH = 0; vec3 mirP0{}, mirN{0, 0, 1}; bool mirOn = false; vec3 envSun{9, 9, 9}; int fr = 0; bool envInit = false;
    std::unordered_map<std::string, Image> textures;
    // texture streaming: byte-budget accounting (compressed source sizes),
    // over-budget loads fall back without caching, prefetch pool reads files
    // on a worker thread. Bound descriptor sets are never evicted underfoot.
    float texBudgetMB = 0; size_t texBytesTotal = 0; std::unordered_map<std::string, size_t> texBytes; std::set<std::string> texWarned;
    std::mutex texPoolMutex; std::map<std::string, std::vector<uint8_t>> texPool; std::set<std::string> texQueued;
 std::unordered_map<std::string, VkDescriptorSet> matSets; std::unordered_map<std::string, std::unique_ptr<Model>> models; Mesh shapes[8]; bool shapeInit = false; Image white, flat, flatN; uint32_t matIds = 0; std::vector<std::pair<Image, uint32_t>> graveyard;   // retired textures, frame-stamped; destroyed once >4 frames old (see begin())
    std::unordered_map<std::string, uint32_t> texUse; uint32_t texEvicted = 0;   // LRU bookkeeping for budget eviction
    void createTargets(); void destroyTargets(); void createShadow(); VkImageView texture(const std::string& p, const Image& fb); void makeShapes(); void renderEnv(VkCommandBuffer c); void fullscreen(VkCommandBuffer c, VkRenderPass p, VkFramebuffer f, uint32_t w, uint32_t h, VkPipeline pi, VkPipelineLayout l, VkDescriptorSet s, const void* push, uint32_t n); void drawItems(VkCommandBuffer c, const std::vector<uint32_t>& idx, int cascade);
    Mesh meshFrom(const std::vector<Vertex>& v, const std::vector<uint32_t>& i);
};
extern Renderer renderer;
// FSR-style upscaling: 0 off, 1 ultra quality (1.3x), 2 quality (1.5x), 3 balanced (1.7x), 4 performance (2x), 5 ultra performance (3x).
int fsrMode(); const char* fsrModeName(int m); float fsrSharpness(); float glitchAmount(); void glitchSet(float v);
void fsrSetMode(int m); void fsrSetSharpness(float s);
inline uint32_t rgba(float r, float g, float b, float a = 1) { return un8(r) | un8(g) << 8 | un8(b) << 16 | un8(a) << 24; }
}
