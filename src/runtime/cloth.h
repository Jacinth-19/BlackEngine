// Black Engine - cloth. ClothSolver is a Vulkan port of three-drape's WebGPU solver (Apache-2.0, third_party/three-drape),
// a learned optimizer (NeDO) that minimises membrane, bending and contact energy on the GPU. cloth.cpp connects it to the world.
#pragma once
#include "runtime/gpu.h"
#include "core/math.h"
#include <memory>
#include <string>
#include <vector>
namespace blk {
struct Entity; struct View;
struct ClothMesh { std::vector<vec3> rest; std::vector<uint32_t> faces; std::vector<uint8_t> pinned; };
struct ClothParams { float dt = 1 / 180.f; int iterations = 5; vec3 gravity{0, -9.81f, 0}; float damping = .9f, smoothing = .045f; vec3 wind; float windDrag = 1; float radius = .004f, stiffness = 1000, frictionEps = .01f; bool self = false; float selfRadius = .004f, selfStiffness = 1000; bool adaptive = true /* start along the fall, or free fall lags on uneven meshes */, stick = true, triangles = true; float density = .2f, stretch = 10, area = 20, bend = 1e-3f, friction = .5f; };
// Triangle soup collider: a bounding volume hierarchy built once and refitted while it moves between two poses.
struct ClothBody { std::vector<uint32_t> faces, links, sheets; /* per vertex: 0 solid, else the cloth it belongs to */ float reach = 0; std::vector<vec3> from, to; std::vector<float> margins, nodeMargins, boxes; uint32_t nodes = 0, version = 0; bool chained = false; float maxMargin = 0, travel = 0; void build(const std::vector<vec3>& p, const std::vector<uint32_t>& f, float margin); void refit(bool chain); };
// A cloth's GPU work for one frame. clothFlush runs several in step, sharing their barriers; returns how many it used.
struct ClothCmds { enum K : uint8_t { COPY, FILL, UPDATE, RUN, INDIRECT, BARRIER }; struct Op { K k; VkPipeline p; VkPipelineLayout l; VkDescriptorSet s; uint32_t x, y, at, n; VkBuffer a, b; VkBufferCopy r; }; std::vector<Op> ops; std::vector<uint8_t> blob;
    void copy(VkBuffer a, VkBuffer b, const VkBufferCopy& r); void fill(VkBuffer b, uint32_t v); void update(VkBuffer b, uint32_t n, const void* d); void run(VkPipeline p, VkPipelineLayout l, VkDescriptorSet d, uint32_t x, uint32_t y = 1, const void* push = nullptr, uint32_t n = 0); void indirect(VkPipeline p, VkPipelineLayout l, VkDescriptorSet d, VkBuffer b, uint32_t off); void barrier(); };
int clothFlush(VkCommandBuffer c, const std::vector<ClothCmds*>& lists);
struct ClothFace; struct ClothHinge; struct ClothTouch { vec3 at, force, rest; uint32_t point; };   // force in newtons, on the collider
struct ClothSolver {
    static bool ready();                                          // builds the shared pipelines on first use; false when the GPU cannot run them
    bool init(const ClothMesh& m, const std::vector<vec3>& pos, uint32_t spare = 0); bool retopo(ClothCmds& c, const std::vector<uint32_t>& from); void destroy(); ~ClothSolver() { destroy(); }
    void reset(const std::vector<vec3>& pos) { start = pos; needReset = true; } void sync(ClothCmds& c);   // uploads a pending reset
    void step(ClothCmds& c, const ClothParams& p, const std::vector<vec3>& pins, ClothBody* body, float t0, float t1); // one substep
    void poke(ClothCmds& c, vec3 at, float r, vec3 v); void readback(ClothCmds& c, bool touching); bool fetch();   // fetch: positions of the frame that last used this slot
    ClothMesh mesh; uint32_t n = 0, nf = 0, nh = 0, ne = 0; std::vector<vec3> pos; std::vector<uint32_t> edges, parent; std::vector<ClothTouch> touch; std::vector<vec3> kick; /* velocity to add to each point at the next substep */ bool current = true; uint32_t nCap = 0; int contacts = 0; float meanEdge = 0, meanArea = 0; Buffer& positions() { return buf[1]; }
  private:
    Buffer buf[64]; VkDescriptorSet sets[64] = {}, pokeSet = 0; std::vector<vec3> start; std::vector<float> area, vstat; uint32_t rowsCap = 0, adjCap = 0, hCap = 0; float lastRadius = .004f, lastStiffness = 1000, lastDensity = .2f; bool topology(std::vector<ClothFace>& F, std::vector<ClothHinge>& H, std::vector<uint32_t>& A); uint32_t adj[8] = {}, rows = 0, blocks = 0, table[2] = {}, pairCap = 0, rowCap = 0, wanted = 0, longRow = 0; float longestRest = 0, longestSeen = 0; bool needReset = false, slides = false, selfBuf = false;
    ClothBody* body = nullptr; uint32_t bodyVer = 0xffffffff; int bodyLatest = 1; Buffer back[FRAMES] = {}, backC[FRAMES] = {}; bool backOk[FRAMES] = {}, backTouch[FRAMES] = {}; uint32_t backN[FRAMES] = {};
    void bind(int stage); void grow(uint32_t count, uint32_t perRow, bool self); void uploadBody(ClothCmds& c, ClothBody& b); void make(int id, VkDeviceSize bytes);
};
struct Staging { VkBuffer h; VkDeviceSize off; void* p; }; Staging staging(VkDeviceSize n); void stagingFrame();   // per-frame upload memory
VkPipeline computePipeline(const std::string& spv, VkPipelineLayout l); VkDescriptorSet computeSet(VkDescriptorSetLayout l, const std::vector<VkBuffer>& b, bool uniform); void freeComputeSet(VkDescriptorSet s); void computeBarrier(VkCommandBuffer c);
bool clothSelfTest(const std::string& file);
// world side
struct ClothRt; struct ClothRtDel { void operator()(ClothRt* p) const; }; using ClothPtr = std::unique_ptr<ClothRt, ClothRtDel>;
struct ClothStats { int cloths = 0, active = 0, verts = 0, contacts = 0, substeps = 0; float gpuMs = 0, cpuMs = 0; int barriers = 0, tears = 0, level = 0; }; extern ClothStats clothStats; extern bool clothUnlimited; /* no phone budget, for measuring */
bool clothTouching(int body); float clothPad(int body, vec3 p); void clothSubmit(Entity& e, bool draw); void clothRecord(VkCommandBuffer c, const View& v); void clothTick(float dt); bool clothBounds(const Entity& e, vec3& lo, vec3& hi); void clothDebug(Entity& e);
bool clothRay(vec3 o, vec3 d, float maxT, float push, vec3& hit, int& ent); void clothBlast(vec3 p, float r, float speed); void clothCut(vec3 p, float r); float clothStrain(Entity& e, int& tears); void clothDrop(Entity& e, int type, int count); int clothDrops(Entity& e); int clothFalling(Entity& e); float clothDropY(Entity& e); void clothWipe(Entity& e); float clothNear(Entity& e, vec3 p); bool clothWorldBounds(Entity& e, vec3& lo, vec3& hi); void clothReset(Entity& e); void clothPin(Entity& e, bool on); void clothGrab(Entity& e, vec3 world); void clothDrag(Entity& e, vec3 world); void clothLetGo(Entity& e); void clothInfo(Entity& e, int& verts, int& tris, int& contacts, bool& asleep, float& cap);
}
