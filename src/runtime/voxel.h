// Black Engine - voxel volumes (Batch AK): a CVoxel component holds a
// material-per-cell grid (0 air, 1 dirt, 2 rock, 3 grass, 4 sand, 5 wood).
// The visible mesh is naive face-culled quad meshing into the entity's CMesh
// GenMesh (same path as terrain, so rendering/collision/raycast/GI all see
// it). Cells persist in the level file as a base64 string. Generation is
// deterministic from the seed: fbm surface heightmap + 3D-noise caves.
// The voxel editor (Batch EU) builds on voxelAt/voxelSet/voxelCellAt.
#pragma once
#include "runtime/world.h"
namespace blk {
bool voxelData(CVoxel& v);                        // ensure v.vox matches grid dims (decode or regenerate)
void voxelRegen(CVoxel& v);                       // regenerate cells from seed (+encode)
void voxelEncode(CVoxel& v);                      // cells -> base64 string
void voxelEnsure(Entity& e, bool force = false);  // (re)build the CMesh GenMesh when inputs changed
void voxelRebuild(Entity& e);                     // encode + force-rebuild mesh (after edits)
int voxelAt(const CVoxel& v, int x, int y, int z);        // material id, -1 out of bounds
bool voxelSet(CVoxel& v, int x, int y, int z, int mat);   // false out of bounds
int voxelSolids(const CVoxel& v);                         // count of non-air cells
bool voxelCellAt(const CVoxel& v, vec3 local, int out[3]); // world-local point -> cell coords
vec3 voxelCellCenter(const CVoxel& v, int x, int y, int z); // cell coords -> local-space center
float voxelTopAt(const CVoxel& v, float lx, float lz);     // local y of topmost solid in column, -1 if none
}
