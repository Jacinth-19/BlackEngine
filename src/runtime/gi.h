// Black Engine - light grid: one bounce of light per bake (more build up over repeats) and how much sky each place sees, traced on the CPU
#pragma once
#include "runtime/gpu.h"
#include "core/math.h"
#include <vector>
#include <string>
namespace blk {
struct World;
struct GiStats { int probes = 0, tris = 0, lights = 0; float bakeMs = 0; bool ready = false, busy = false; int threads = 0; }; extern GiStats giStats;
extern bool giEnabled;
struct GiMesh { std::vector<vec3> p; std::vector<uint32_t> f; };   // triangles used for light and collision
struct SkyLight { vec3 up{.5f, .6f, .8f}, side{.4f, .45f, .5f}; }; extern SkyLight skyLight;   // read back from the sky picture
void giScene(World& w);                                            // looks for changes in the still parts of the level
VkImageView giView(int i);                                         // 0-2 bounced red, green, blue; 3 visible sky
bool giFrame(VkCommandBuffer c, int frame, vec3 cam, vec4& lo, vec4& inv);   // starts bakes, uploads results
void giReset();
bool giSave(const std::string& path);                    // persist the current probe grid (+ scene/bake keys)
bool giLoad(const std::string& path);                    // adopt a saved grid; discarded automatically if the scene changed
bool giHasBakedFile(const std::string& path);
void giBakeNow();
void giSetSpacing(float s); float giSpacing(); // Batch FI: probe grid spacing (auto-place/prune UI)                                        // force a rebake of the current cell
bool giProbeViz(std::vector<vec3>& pos, std::vector<vec3>& col, vec3& lo, vec3& hi); // editor overlay snapshot
extern bool giAutosave;                                  // save <level>.gi after every completed bake
}
