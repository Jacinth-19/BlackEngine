// Black Engine - software ray tracing over a BVH of level triangles.
//
// One BVH serves the baked light-grid GI (gi.cpp), hemisphere ambient
// occlusion and the Lua `rt` query API. This is a CPU tracer: hardware
// VK_KHR_ray_tracing pipelines are not used (see rtHardwareAvailable()).
#pragma once
#include <vector>
#include <cstdint>
#include "core/math.h"
namespace blk {
struct World;
struct RtTri { vec3 a, e1, e2, n; uint32_t m = 0; }; // m: material slot (GI) or entity slot (Lua scene)
struct RtHit { bool found = false; float t = 0; vec3 point{}, normal{}; uint32_t tri = 0, slot = 0; };
struct RtBvh {
    std::vector<RtTri> t;
    struct Node { vec3 lo, hi; uint32_t first = 0, n = 0; }; // n = 0: children at first, first + 1
    std::vector<Node> n;
    bool empty() const { return n.empty(); }
    void build(std::vector<RtTri>&& in);
    bool closest(vec3 o, vec3 d, float maxT, RtHit& hit) const;
    bool anyHit(vec3 o, vec3 d, float maxT) const;
    float hemisphereAO(vec3 o, vec3 normal, float radius, int samples = 16) const;
private:
    int trace(vec3 o, vec3 d, float& best, bool any) const;
    void split(uint32_t i, uint32_t a, uint32_t b);
};
// Whole-level scene for queries: triangle slot -> entity id.
struct RtScene {
    RtBvh bvh;
    std::vector<int> slotEntity;
    uint64_t key = 0;
    int triCount() const { return (int)bvh.t.size(); }
};
RtScene& rtScene();                          // the shared Lua-query scene
bool rtBuild(World& w, RtScene& s);          // rebuilds when the level changed; true if rebuilt
bool rtRaycast(World& w, vec3 o, vec3 d, float maxT, RtHit& hit, int& entityId);
bool rtShadow(World& w, vec3 o, vec3 d, float maxT);
float rtAO(World& w, vec3 o, vec3 normal, float radius);
bool rtHardwareAvailable();                  // false: software tracer only (no VK_KHR RT pipeline yet)
}
