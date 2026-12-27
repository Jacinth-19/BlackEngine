// Black Engine - navigation mesh implementation (Recast bake + Detour query/crowd)
#include "runtime/navmesh.h"
#include "runtime/terrain.h"
#include "runtime/world.h"
#include "runtime/renderer.h"
#include "runtime/app.h"
#include "runtime/cvar.h" // Batch FI crowd debug
#include <Recast.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <DetourCrowd.h>
#include <DetourAlloc.h>
#include <cstdio>
#include <cstring>
namespace blk {
namespace {
dtNavMesh* gMesh = nullptr;
dtNavMeshQuery* gQuery = nullptr;
dtCrowd* gCrowd = nullptr;
bool gDebug = false;
dtQueryFilter gFilter;
rcContext gRcCtx(false); // Recast asserts a non-null context (timers/log)
constexpr float AGENT_H = 1.7f, AGENT_R = .38f, AGENT_CLIMB = .5f;
constexpr float CELL = .3f, CELL_H = .2f;
vec3 xf(const mat4& m, vec3 p) { vec4 r = m * vec4(p.x, p.y, p.z, 1); float w = r.w != 0 ? r.w : 1; return {r.x / w, r.y / w, r.z / w}; }
void soupAdd(std::vector<float>& verts, std::vector<int>& tris, vec3 mn, vec3 mx, const std::vector<vec3>& P, const std::vector<uint32_t>& I, const mat4& m, vec3& bmin, vec3& bmax) {
    (void)mn; (void)mx;
    int base = (int)(verts.size() / 3);
    for (auto& p : P) { vec3 q = xf(m, p); verts.push_back(q.x); verts.push_back(q.y); verts.push_back(q.z); bmin = vmin(bmin, q); bmax = vmax(bmax, q); }
    int bad = 0;
    for (size_t ti = 0; ti + 2 < I.size(); ti += 3) {
        bool okTri = I[ti] < P.size() && I[ti + 1] < P.size() && I[ti + 2] < P.size();
        if (!okTri) { bad++; continue; }
        tris.push_back(base + (int)I[ti]); tris.push_back(base + (int)I[ti + 1]); tris.push_back(base + (int)I[ti + 2]);
    }
    if (bad) LOGW("[nav] skipped %d bad triangles (indices %zu verts, %zu indices)", bad, P.size(), I.size());
}
bool gatherSoup(std::vector<float>& verts, std::vector<int>& tris, vec3& bmin, vec3& bmax) {
    
    bmin = {1e9f, 1e9f, 1e9f}; bmax = {-1e9f, -1e9f, -1e9f};
    size_t before = tris.size();
    for (auto& e : world.ents) {
        
        if (e->dead || !e->visible || e->isTemplate) continue;
        if (e->get<CAnimator>() || e->get<CCharacter>() || e->get<CCloth>()) continue;
        const mat4& m = e->world;
        if (auto* cm = e->get<CModel>()) {
             if (auto* mo = renderer.model(cm->path)) {  soupAdd(verts, tris, {}, {}, mo->mesh.cpuP, mo->mesh.cpuI, m, bmin, bmax); }
        } else if (auto* pc = e->get<CPCG>()) {
            pcgEnsure(*e, true);
            for (int k = 0; k < PCG_BUCKETS; k++) {
                if (!pc->gen[k]) continue;
                auto& gm = pc->gen[k];
                if (!gm->col.p.empty()) soupAdd(verts, tris, {}, {}, gm->col.p, gm->col.f, m, bmin, bmax);
                else soupAdd(verts, tris, {}, {}, gm->mesh.cpuP, gm->mesh.cpuI, m, bmin, bmax);
            }
        } else if (auto* cm = e->get<CMesh>()) {
            if (e->get<CTerrain>()) terrainEnsure(*e, true);
             if (cm->gen && !cm->gen->col.p.empty()) soupAdd(verts, tris, {}, {}, cm->gen->col.p, cm->gen->col.f, m, bmin, bmax);
            else if (cm->gen) soupAdd(verts, tris, {}, {}, cm->gen->mesh.cpuP, cm->gen->mesh.cpuI, m, bmin, bmax);
            else {  auto* sh = renderer.shape(cm->shape);  if (sh) soupAdd(verts, tris, {}, {}, sh->cpuP, sh->cpuI, m, bmin, bmax); }
        }
    }
    return tris.size() > before;
}
void destroyMesh() {
    if (gCrowd) { delete gCrowd; gCrowd = nullptr; }
    if (gQuery) { delete gQuery; gQuery = nullptr; }
    if (gMesh) { delete gMesh; gMesh = nullptr; }
}
bool initQueryCrowd() {
    if (!gMesh) return false;
    if (!gQuery) { gQuery = new dtNavMeshQuery(); if (gQuery->init(gMesh, 4096) != DT_SUCCESS) { delete gQuery; gQuery = nullptr; return false; } }
    if (!gCrowd) {
        gCrowd = new dtCrowd();
        if (!gCrowd->init(128, 2.5f, gMesh)) { delete gCrowd; gCrowd = nullptr; return false; }
        // keep dtCrowd's default obstacle avoidance params (all types pre-initialised in init())
    }
    return true;
}
std::string bakePath() { return world.levelPath.empty() ? std::string("saved/navmesh.bin") : world.levelPath + ".navmesh"; }
bool saveFile() {
    if (!gMesh) return false;
    FILE* f = fopen(bakePath().c_str(), "wb"); if (!f) return false;
    const dtNavMeshParams* prm = gMesh->getParams();
    const char magic[8] = {'B', 'N', 'A', 'V', '1', 0, 0, 0};
    fwrite(magic, 8, 1, f); fwrite(prm, sizeof(*prm), 1, f);
    if (const dtMeshTile* t = gMesh->getTileByRef(gMesh->getTileRefAt(0, 0, 0))) { int sz = t->dataSize; fwrite(&sz, 4, 1, f); fwrite(t->data, sz, 1, f); }
    fclose(f);
    return true;
}
bool loadFile(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return false;
    char magic[8]; if (fread(magic, 8, 1, f) != 1 || memcmp(magic, "BNAV1", 5) != 0) { fclose(f); return false; }
    dtNavMeshParams prm{}; if (fread(&prm, sizeof(prm), 1, f) != 1) { fclose(f); return false; }
    destroyMesh();
    gMesh = new dtNavMesh();
    if (gMesh->init(&prm) != DT_SUCCESS) { fclose(f); destroyMesh(); return false; }
    while (true) {
        int sz = 0; if (fread(&sz, 4, 1, f) != 1 || sz <= 0) break;
        unsigned char* buf = new unsigned char[sz];
        if (fread(buf, sz, 1, f) != 1) { delete[] buf; break; }
        dtTileRef tref = 0; if (gMesh->addTile(buf, sz, DT_TILE_FREE_DATA, 0, &tref) != DT_SUCCESS) { delete[] buf; break; }
    }
    fclose(f);
    return initQueryCrowd();
}
dtPolyRef nearestPoly(vec3 p) {
    if (!gQuery || !gMesh) return 0;
    float ext[3] = {3, 5, 3}; float pos[3] = {p.x, p.y, p.z}; dtPolyRef ref = 0;
    if (gQuery->findNearestPoly(pos, ext, &gFilter, &ref, nullptr) != DT_SUCCESS || !ref) {
        ext[1] = 30; // retry with a tall search column (common for points above ground)
        if (gQuery->findNearestPoly(pos, ext, &gFilter, &ref, nullptr) != DT_SUCCESS) return 0;
    }
    return ref;
}
} // namespace
bool navReady() { return gMesh != nullptr; }
int navPolyCount() { if (!gMesh) return 0; const dtMeshTile* t = gMesh->getTileByRef(gMesh->getTileRefAt(0, 0, 0)); return t && t->header ? (int)t->header->polyCount : 0; }
void navClear() { destroyMesh(); }
void navSetDebug(bool on) { gDebug = on; }
bool navDebugOn() { return gDebug; }
bool navLoadSaved() { if (gMesh) return true; return loadFile(bakePath()); }
bool navBake() {
    
    double t0 = now();
    std::vector<float> verts; std::vector<int> tris; vec3 bmin, bmax;
     if (!gatherSoup(verts, tris, bmin, bmax)) { LOGW("[nav] no static geometry found to bake"); return false; } 
    int nverts = (int)(verts.size() / 3), ntris = (int)(tris.size() / 3);
    vec3 pad{2, 2, 2}; bmin = bmin - pad; bmax = bmax + pad;
    rcConfig cfg{};
    cfg.cs = CELL; cfg.ch = CELL_H;
    cfg.bmin[0] = bmin.x; cfg.bmin[1] = bmin.y; cfg.bmin[2] = bmin.z;
    cfg.bmax[0] = bmax.x; cfg.bmax[1] = bmax.y; cfg.bmax[2] = bmax.z;
    cfg.walkableSlopeAngle = 50.f;
    cfg.walkableHeight = (int)std::ceil(AGENT_H / cfg.ch);
    cfg.walkableClimb = (int)std::floor(AGENT_CLIMB / cfg.ch);
    cfg.walkableRadius = (int)std::ceil(AGENT_R / cfg.cs);
    cfg.maxEdgeLen = 12; cfg.maxSimplificationError = 1.3f;
    cfg.minRegionArea = 8; cfg.mergeRegionArea = 20;
    cfg.maxVertsPerPoly = DT_VERTS_PER_POLYGON;
    cfg.detailSampleDist = 1.f; cfg.detailSampleMaxError = 1.f;
    rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);
    rcHeightfield* hf = rcAllocHeightfield();
    rcCompactHeightfield* chf = rcAllocCompactHeightfield();
    rcContourSet* cs = rcAllocContourSet();
    rcPolyMesh* pm = rcAllocPolyMesh();
    rcPolyMeshDetail* dm = rcAllocPolyMeshDetail();
    std::vector<unsigned char> areas(ntris);
    unsigned char* tileData = nullptr; int tileSize = 0;
    bool ok = false;
    if (hf && rcCreateHeightfield(&gRcCtx, *hf, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) {
        rcMarkWalkableTriangles(&gRcCtx, cfg.walkableSlopeAngle, verts.data(), nverts, tris.data(), ntris, areas.data());
        if (rcRasterizeTriangles(&gRcCtx, verts.data(), nverts, tris.data(), areas.data(), ntris, *hf, cfg.walkableClimb)) {
            rcFilterLowHangingWalkableObstacles(&gRcCtx, cfg.walkableClimb, *hf);
            rcFilterLedgeSpans(&gRcCtx, cfg.walkableHeight, cfg.walkableClimb, *hf);
            rcFilterWalkableLowHeightSpans(&gRcCtx, cfg.walkableHeight, *hf);
            if (rcBuildCompactHeightfield(&gRcCtx, cfg.walkableHeight, cfg.walkableClimb, *hf, *chf)) {
                rcErodeWalkableArea(&gRcCtx, cfg.walkableRadius, *chf);
                rcBuildDistanceField(&gRcCtx, *chf);
                rcBuildRegions(&gRcCtx, *chf, 0, cfg.minRegionArea, cfg.mergeRegionArea);
                if (rcBuildContours(&gRcCtx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cs) && rcBuildPolyMesh(&gRcCtx, *cs, cfg.maxVertsPerPoly, *pm)) {
                    for (int i = 0; i < pm->npolys; i++) pm->flags[i] = pm->areas[i] == RC_WALKABLE_AREA ? 0x01 : 0; // rcBuildPolyMesh leaves flags zeroed
                    rcBuildPolyMeshDetail(&gRcCtx, *pm, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dm);
                    dtNavMeshCreateParams np{};
                    np.verts = pm->verts; np.vertCount = pm->nverts;
                    np.polys = pm->polys; np.polyAreas = pm->areas; np.polyFlags = pm->flags;
                    np.polyCount = pm->npolys; np.nvp = pm->nvp;
                    np.detailMeshes = dm->meshes; np.detailVerts = dm->verts; np.detailVertsCount = dm->nverts;
                    np.detailTris = dm->tris; np.detailTriCount = dm->ntris;
                    np.offMeshConCount = 0;
                    np.tileX = 0; np.tileY = 0; np.tileLayer = 0;
                    np.bmin[0] = pm->bmin[0]; np.bmin[1] = pm->bmin[1]; np.bmin[2] = pm->bmin[2];
                    np.bmax[0] = pm->bmax[0]; np.bmax[1] = pm->bmax[1]; np.bmax[2] = pm->bmax[2];
                    np.walkableHeight = AGENT_H; np.walkableRadius = AGENT_R; np.walkableClimb = AGENT_CLIMB;
                    np.cs = cfg.cs; np.ch = cfg.ch; np.buildBvTree = true;
                    if (dtCreateNavMeshData(&np, &tileData, &tileSize) && tileData) {
                        destroyMesh();
                        dtNavMeshParams mp{};
                        mp.orig[0] = pm->bmin[0]; mp.orig[1] = pm->bmin[1]; mp.orig[2] = pm->bmin[2];
                        mp.tileWidth = pm->bmax[0] - pm->bmin[0]; mp.tileHeight = pm->bmax[2] - pm->bmin[2];
                        mp.maxTiles = 1; mp.maxPolys = pm->npolys + 1;
                        gMesh = new dtNavMesh();
                        dtTileRef tref = 0; bool added = gMesh->init(&mp) == DT_SUCCESS && gMesh->addTile(tileData, tileSize, DT_TILE_FREE_DATA, 0, &tref) == DT_SUCCESS;
                        if (added && initQueryCrowd()) ok = true;
                        tileData = nullptr;
                    }
                }
            }
        }
    }
    if (tileData) dtFree(tileData);
    if (hf) rcFreeHeightField(hf);
    if (chf) rcFreeCompactHeightfield(chf);
    if (cs) rcFreeContourSet(cs);
    if (pm) rcFreePolyMesh(pm);
    if (dm) rcFreePolyMeshDetail(dm);
    if (ok) {
        saveFile();
        LOGI("[nav] baked %d tris -> %d polys in %.2f s (saved %s)", ntris, navPolyCount(), now() - t0, bakePath().c_str());
        return true;
    }
    LOGE("[nav] bake failed (tris %d)", ntris);
    return false;
}
bool navNearest(vec3& p) {
    dtPolyRef ref = nearestPoly(p); if (!ref || !gQuery) return false;
    float start[3] = {p.x, p.y, p.z}, out[3];
    dtPolyRef visited[16]; int nv = 0;
    gQuery->moveAlongSurface(ref, start, start, &gFilter, out, visited, &nv, 16);
    float closest[3]; bool over = false;
    gQuery->closestPointOnPoly(ref, out, closest, &over);
    p = {closest[0], closest[1], closest[2]};
    return true;
}
std::vector<vec3> navPath(vec3 from, vec3 to) {
    std::vector<vec3> out;
    if (!gQuery || !navReady()) return out;
    dtPolyRef sref = nearestPoly(from), eref = nearestPoly(to);
    if (!sref || !eref || sref == eref) { if (sref) { out.push_back(from); out.push_back(to); } return out; }
    float sp[3] = {from.x, from.y, from.z}, ep[3] = {to.x, to.y, to.z};
    std::vector<dtPolyRef> path(1024);
    int nPath = 0;
    if (gQuery->findPath(sref, eref, sp, ep, &gFilter, path.data(), &nPath, (int)path.size()) != DT_SUCCESS || nPath <= 0) return out;
    float closest[3];
    std::vector<float> straight(3 * 256);
    int nStraight = 0;
    std::vector<unsigned char> sflags(256); std::vector<dtPolyRef> srefs(256);
    gQuery->findStraightPath(sp, ep, path.data(), nPath, straight.data(), sflags.data(), srefs.data(), &nStraight, 256, DT_STRAIGHTPATH_ALL_CROSSINGS);
    (void)closest;
    for (int i = 0; i < nStraight; i++) {
        float* q = &straight[i * 3];
        out.push_back({q[0], q[1], q[2]});
    }
    if (out.size() >= 2) return out;
    out.clear();
    // fallback: raw corridor poly centers
    { const dtMeshTile* t = gMesh->getTileByRef(gMesh->getTileRefAt(0, 0, 0)); for (int i = 0; i < nPath && t; i++) { const dtPoly* poly = nullptr; gMesh->getTileAndPolyByRef(path[i], &t, &poly); if (!t || !poly) break; vec3 c{}; for (int vi = 0; vi < poly->vertCount; vi++) { const float* v = &t->verts[poly->verts[vi] * 3]; c += vec3(v[0], v[1], v[2]); } if (poly->vertCount) out.push_back(c * (1.f / poly->vertCount)); } }
    return out;
}
int navAgentAdd(vec3 pos, float radius, float height, float maxSpeed) {
    if (!gCrowd || !initQueryCrowd()) return -1;
    dtCrowdAgentParams ap{};
    ap.radius = radius > .01f ? radius : AGENT_R;
    ap.height = height > .1f ? height : AGENT_H;
    ap.maxAcceleration = 12.f;
    ap.maxSpeed = maxSpeed > .01f ? maxSpeed : 2.5f;
    ap.collisionQueryRange = ap.radius * 3.f;
    ap.pathOptimizationRange = ap.radius * 30.f;
    ap.separationWeight = 1.2f;
    ap.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO;
    ap.obstacleAvoidanceType = 0; ap.queryFilterType = 0;
    float p[3] = {pos.x, pos.y, pos.z};
    int id = gCrowd->addAgent(p, &ap);
    if (id >= 0) { // snap to mesh
        dtPolyRef ref = nearestPoly(pos);
        float out[3]; if (ref && gQuery->closestPointOnPoly(ref, p, out, nullptr) == DT_SUCCESS) { auto* a = gCrowd->getEditableAgent(id); if (a) { a->npos[0] = out[0]; a->npos[1] = out[1]; a->npos[2] = out[2]; } }
    }
    return id;
}
void navAgentTarget(int id, vec3 pos) {
    if (!gCrowd || id < 0) return;
    dtPolyRef ref = nearestPoly(pos); if (!ref) return;
    float p[3] = {pos.x, pos.y, pos.z};
    gCrowd->requestMoveTarget(id, ref, p);
}
vec3 navAgentPos(int id) {
    if (!gCrowd || id < 0) return {};
    auto* a = gCrowd->getAgent(id);
    return a ? vec3(a->npos[0], a->npos[1], a->npos[2]) : vec3();
}
void navAgentRemove(int id) { if (gCrowd && id >= 0) gCrowd->removeAgent(id); }
bool navAgentState(int id, NavAgentState& out) {
    if (!gCrowd || id < 0) return false;
    auto* a = gCrowd->getAgent(id);
    if (!a || !a->active) return false;
    out.state = a->state; out.partial = a->partial;
    out.speed = std::sqrt(a->vel[0] * a->vel[0] + a->vel[1] * a->vel[1] + a->vel[2] * a->vel[2]);
    out.desiredSpeed = a->desiredSpeed; out.nneis = a->nneis;
    out.hasTarget = a->targetState == DT_CROWDAGENT_TARGET_VALID || a->targetState == DT_CROWDAGENT_TARGET_REQUESTING;
    out.tx = a->targetPos[0]; out.ty = a->targetPos[1]; out.tz = a->targetPos[2];
    out.vx = a->vel[0]; out.vy = a->vel[1]; out.vz = a->vel[2];
    return true;
}
void navAgentParams(int id, float radius, float height, float maxSpeed, float maxAccel, float separation) {
    if (!gCrowd || id < 0) return;
    auto* a = gCrowd->getEditableAgent(id);
    if (!a) return;
    dtCrowdAgentParams ap = a->params;
    if (radius > .01f) ap.radius = radius;
    if (height > .1f) ap.height = height;
    if (maxSpeed > .01f) ap.maxSpeed = maxSpeed;
    if (maxAccel > .01f) ap.maxAcceleration = maxAccel;
    if (separation >= 0) ap.separationWeight = separation;
    ap.collisionQueryRange = ap.radius * 3.f;
    ap.pathOptimizationRange = ap.radius * 30.f;
    gCrowd->updateAgentParameters(id, &ap);
}
void navUpdate(float dt) { if (gCrowd && dt > 0) gCrowd->update(dt, nullptr);
    if (gCrowd && cvarGetBool("dev.debugDraw", true)) { // Batch FI: crowd agent->target debug lines
        for (auto& e : world.ents) { auto* na = e->get<CNavAgent>(); if (!na || na->agentId < 0 || e->dead) continue; const dtCrowdAgent* ag = gCrowd->getAgent(na->agentId); if (!ag) continue; vec3 ap = e->world.pos() + vec3(0, 1.4f, 0); dbgLine(ap, {ag->targetPos[0], ag->targetPos[1] + 1.4f, ag->targetPos[2]}, {0.2f, 0.9f, 0.4f}, .1f); dbgSphere(ap, .09f, {0.2f, 0.9f, 0.4f}, .1f); } } }

void navDrawDebug() {
    if (!gMesh) return;
    const dtMeshTile* tile = gMesh->getTileByRef(gMesh->getTileRefAt(0, 0, 0));
    if (!tile || !tile->header) return;
    uint32_t col = rgba(.25f, .85f, 1.f, .55f);
    int limit = std::min<int>(tile->header->polyCount, 6000);
    for (int pi = 0; pi < limit; pi++) {
        const dtPoly* poly = &tile->polys[pi];
        if (poly->getType() != DT_POLYTYPE_GROUND) continue;
        for (int i = 0; i < poly->vertCount; i++) {
            const float* a = &tile->verts[poly->verts[i] * 3];
            const float* b = &tile->verts[poly->verts[(i + 1) % poly->vertCount] * 3];
            renderer.line({a[0], a[1] + .06f, a[2]}, {b[0], b[1] + .06f, b[2]}, col, true);
        }
    }
}
} // namespace blk
