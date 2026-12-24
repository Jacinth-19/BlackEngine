// Black Engine - navigation mesh (Recast/Detour): bake from static world geometry,
// path queries + crowd steering for Lua gameplay code. See docs in README "Navigation".
#pragma once
#include "core/math.h"
#include <vector>
namespace blk {
bool navBake();              // bake from current world geometry and save next to the level (.navmesh)
bool navLoadSaved();         // load <level>.navmesh if it exists
bool navReady();
void navClear();
std::vector<vec3> navPath(vec3 from, vec3 to); // smoothed waypoints incl. both ends; empty if unreachable
bool navNearest(vec3& p);    // snap p onto the mesh in place
int navPolyCount();
int navAgentAdd(vec3 pos, float radius, float height, float maxSpeed); // crowd agent, returns id >= 0
void navAgentTarget(int id, vec3 pos);
vec3 navAgentPos(int id);
void navAgentRemove(int id);
struct NavAgentState { int state; bool partial; float speed; float desiredSpeed; int nneis; bool hasTarget; float tx, ty, tz; float vx, vy, vz; };
bool navAgentState(int id, NavAgentState& out);       // false if no such agent
void navAgentParams(int id, float radius, float height, float maxSpeed, float maxAccel, float separation); // live-tune a crowd agent
void navUpdate(float dt);    // crowd step; called by World::update while playing
void navSetDebug(bool on);
bool navDebugOn();
void navDrawDebug();         // called from World::submit when debug is on
}
