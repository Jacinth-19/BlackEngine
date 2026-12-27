// Black Engine - terrain: heightfield component (CTerrain) with procedural
// mesh generation and sculpting. The generated mesh lives in the entity's
// CMesh (GenMesh), so rendering, collision, ray tracing, navmesh baking and
// GI all see the terrain like any other geometry. Heights persist in the
// level file as a base64 string of int16 centimetres.
#pragma once
#include "runtime/world.h"
namespace blk {
int terrainResN(int resIdx);
bool terrainHeights(CTerrain& t);              // ensure t.h matches size/resolution (decode or regenerate)
void terrainRegen(CTerrain& t);                // regenerate heights from the seed (+encode)
void terrainEncode(CTerrain& t);               // heights -> base64 string
void terrainEnsure(Entity& e, bool force = false); // (re)build the CMesh GenMesh when inputs changed
float terrainHeightAt(CTerrain& t, float lx, float lz); // bilinear sample in local space
void terrainBrush(CTerrain& t, float lx, float lz, float radius, int mode, float amt, bool invert, float flatY); // mode: 0 raise, 1 lower, 2 smooth, 3 flatten to flatY
void terrainFlattenAll(CTerrain& t, float y);
void terrainGrassMaskDecode(CTerrain& t);       // ensure t.gmask matches res (all-255 when no mask painted)
void terrainGrassEncode(CTerrain& t);           // gmask -> base64 grassMask string
float terrainGrassAt(CTerrain& t, float lx, float lz); // bilinear mask sample 0..1 (local space)
void terrainGrassPaint(CTerrain& t, float lx, float lz, float radius, float amt); // amt>0 paint, <0 erase (not encoded; caller encodes)
}
