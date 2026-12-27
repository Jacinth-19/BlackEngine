#include "runtime/world.h"
#include "runtime/terrain.h"
#include "runtime/voxel.h"
#include "runtime/physics.h"
#include "runtime/cloth.h"
#include <Jolt/Physics/Collision/ManifoldBetweenTwoFaces.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/SixDOFConstraint.h>
#include <thread>
#include <map>
#include <cstdarg>
using namespace JPH;
namespace blk {
static void traceImpl(const char* f, ...) { char b[512]; va_list a; va_start(a, f); vsnprintf(b, 512, f, a); va_end(a); LOGI("jolt: %s", b); }
Physics::Physics() { static bool once = false; if (!once) { once = true; RegisterDefaultAllocator(); Trace = traceImpl; Factory::sInstance = new Factory(); RegisterTypes(); } tmp = std::make_unique<TempAllocatorImpl>(8 << 20); jobThreads = std::clamp((int)std::thread::hardware_concurrency() - 1, 1, 7); jobs = std::make_unique<JobSystemThreadPool>(cMaxPhysicsJobs, cMaxPhysicsBarriers, jobThreads); sys.Init(4096, 0, 4096, 2048, bpi, obp, olp); sys.SetGravity(Vec3(0, -9.81f, 0)); }
Physics::~Physics() {}
void Physics::remove(uint32_t id) { if (id == 0xffffffff) return; auto& b = sys.GetBodyInterface(); BodyID i(id); if (b.IsAdded(i)) b.RemoveBody(i); b.DestroyBody(i); }
mat4 Physics::xf(uint32_t id) { mat4 m; Mat44 t = sys.GetBodyInterface().GetWorldTransform(BodyID(id)); t.StoreFloat4x4((Float4*)m.m); return m; }
CCharacter::~CCharacter() { if (ctl) delete (Ref<CharacterVirtual>*)ctl; }
static ShapeRefC pcgShape(Entity& e, CBody& b, vec3 s) {
    auto c = e.get<CPCG>(); if (!c || !c->enabled || !c->collision || b.box) return nullptr; pcgEnsure(e);
    if (b.type == 0) { VertexList v; IndexedTriangleList t; uint32_t off = 0; for (int k = 0; k < PCG_BUCKETS; k++) if (c->gen[k]) { auto& col = c->gen[k]->col; for (auto& q : col.p) v.push_back(Float3(q.x * s.x, q.y * s.y, q.z * s.z)); for (size_t i = 0; i + 2 < col.f.size(); i += 3) t.push_back(IndexedTriangle(col.f[i] + off, col.f[i + 1] + off, col.f[i + 2] + off, 0)); off += (uint32_t)col.p.size(); } if (t.empty()) return nullptr; auto r = MeshShapeSettings(v, t).Create(); if (r.IsValid()) return r.Get(); LOGW("collision: PCG building keeps its box (%s)", r.GetError().c_str()); return nullptr; }
    Array<Vec3> v; for (int k = 0; k < PCG_BUCKETS; k++) if (c->gen[k]) for (auto& q : c->gen[k]->col.p) v.push_back(J3(q * s)); if (v.empty()) return nullptr; ConvexHullShapeSettings hs(v, .01f); hs.mHullTolerance = .01f; auto r = hs.Create(); if (r.IsValid()) return r.Get(); LOGW("collision: PCG building keeps its box (%s)", r.GetError().c_str()); return nullptr;
}
// Imported models: their own triangles when they stand still, their convex hull when they move. Null: use a box.
static ShapeRefC terrainShape(Entity& e, CBody& b, vec3 s) {
    auto t = e.get<CTerrain>(); auto vx = e.get<CVoxel>();
    if (((!t || !t->collision) && (!vx || !vx->collision)) || b.box) return nullptr;
    terrainEnsure(e); voxelEnsure(e);
    auto m = e.get<CMesh>(); if (!m || !m->gen || m->gen->col.p.empty()) return nullptr;
    auto& col = m->gen->col;
    if (b.type == 0) { VertexList v; IndexedTriangleList tr; for (auto& q : col.p) v.push_back(Float3(q.x * s.x, q.y * s.y, q.z * s.z)); for (size_t i = 0; i + 2 < col.f.size(); i += 3) tr.push_back(IndexedTriangle(col.f[i], col.f[i + 1], col.f[i + 2], 0)); auto r = MeshShapeSettings(v, tr).Create(); if (r.IsValid()) return r.Get(); LOGW("[terrain] collision mesh failed"); return nullptr; }
    Array<Vec3> v; for (auto& q : col.p) v.push_back(J3(q * s)); ConvexHullShapeSettings hs(v, .01f); auto r = hs.Create(); return r.IsValid() ? r.Get() : nullptr;
}
static ShapeRefC modelShape(Entity& e, CBody& b, vec3 s) { if (e.get<CPCG>()) return pcgShape(e, b, s); if (e.get<CTerrain>() || e.get<CVoxel>()) return terrainShape(e, b, s);
    auto m = e.get<CModel>(); if (!m || b.box) return nullptr; static std::map<std::string, ShapeRefC> cache; char k[320]; snprintf(k, sizeof k, "%s %d %.4f %.4f %.4f", m->path.c_str(), b.type == 0, s.x, s.y, s.z); if (auto it = cache.find(k); it != cache.end()) return it->second; auto& out = cache[k]; std::vector<vec3> p; std::vector<uint32_t> f; if (!modelTriangles(m->path, p, f)) return nullptr;
    if (b.type == 0) { VertexList v; IndexedTriangleList t; for (auto& q : p) v.push_back(Float3(q.x * s.x, q.y * s.y, q.z * s.z)); for (size_t i = 0; i < f.size(); i += 3) t.push_back(IndexedTriangle(f[i], f[i + 1], f[i + 2], 0)); auto r = MeshShapeSettings(v, t).Create(); if (r.IsValid()) out = r.Get(); else LOGW("collision: %s keeps its box, %s", m->path.c_str(), r.GetError().c_str()); }
    else { Array<Vec3> v; for (auto& q : p) v.push_back(J3(q * s)); ConvexHullShapeSettings hs(v, .01f); hs.mHullTolerance = .004f; auto r = hs.Create(); if (r.IsValid()) out = r.Get(); else LOGW("collision: %s keeps its box, %s", m->path.c_str(), r.GetError().c_str()); } return out;
}
void World::addBody(Entity& e) { 
    if (auto pc = e.get<CPCG>(); pc && (!pc->enabled || !pc->collision)) return;
    vec3 s{length(e.world.col(0)), length(e.world.col(1)), length(e.world.col(2))}; if (auto c = e.get<CCharacter>()) { if (c->ctl) return; float hh = std::max(.05f, c->height * .5f - c->radius); auto cap = new CapsuleShape(hh, c->radius); auto sh = RotatedTranslatedShapeSettings(Vec3(0, c->height * .5f, 0), Quat::sIdentity(), cap).Create().Get(); CharacterVirtualSettings cs; cs.mShape = sh; cs.mMaxSlopeAngle = c->maxSlope * DEG; cs.mSupportingVolume = Plane(Vec3::sAxisY(), -c->radius); cs.mMaxStrength = 60; cs.mMass = c->mass; cs.mCharacterPadding = .02f; c->ctl = new Ref<CharacterVirtual>(new CharacterVirtual(&cs, J3(e.world.pos()), Quat::sIdentity(), e.id, &phys->sys)); }
    auto b = e.get<CBody>(); if (!b || b->body != 0xffffffff) return; vec3 lo, hi; bounds(e, lo, hi); vec3 c = (lo + hi) * .5f * s, h = (hi - lo) * .5f * s; h = vmax(h, vec3(.01f)); auto m = e.get<CMesh>(); int k = m && !e.get<CModel>() ? m->shape : 0; ShapeRefC sh; float cr = std::min(.03f, std::min({h.x, h.y, h.z}) * .5f); if (k == 1) sh = new SphereShape(h.x); else if (k == 2) sh = new CylinderShape(h.y, h.x, cr); else if (k == 4) { vec3 hh = h; hh.y = .08f; sh = RotatedTranslatedShapeSettings(J3(c + vec3(0, -.08f, 0)), Quat::sIdentity(), new BoxShape(J3(hh), cr)).Create().Get(); } else sh = modelShape(e, *b, s); bool own = sh != nullptr; if (!own) sh = new BoxShape(J3(h), cr); if (!own && length(c) > .001f) sh = RotatedTranslatedShapeSettings(J3(c), Quat::sIdentity(), sh).Create().Get();
    if (length(b->com) > 1e-4f) sh = new OffsetCenterOfMassShape(sh.GetPtr(), J3(b->com)); vec3 comW = e.world.pos() + e.world.col(0) * b->com.x + e.world.col(1) * b->com.y + e.world.col(2) * b->com.z;
    BodyCreationSettings bs(sh, J3(comW), JQ(matQuat(e.world)), b->type == 0 ? EMotionType::Static : b->type == 1 ? EMotionType::Dynamic : EMotionType::Kinematic, b->type == 0 ? L_STATIC : L_DYNAMIC); bs.mFriction = b->friction; bs.mRestitution = b->bounce; bs.mUserData = e.id; if (b->type == 1) { bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia; bs.mMassPropertiesOverride.mMass = b->mass; } auto id = phys->sys.GetBodyInterface().CreateAndAddBody(bs, b->type == 0 ? EActivation::DontActivate : EActivation::Activate); b->body = id.GetIndexAndSequenceNumber();
}
void World::removeBody(Entity& e) { if (auto b = e.get<CBody>(); b && phys) { phys->remove(b->body); b->body = 0xffffffff; } if (auto c = e.get<CCharacter>(); c && c->ctl) { delete (Ref<CharacterVirtual>*)c->ctl; c->ctl = nullptr; } }
// Bodies stop short of the ground (or of each other) by the thickness of the cloth in between. Without this a heavy one leaves the cloth no
// room at all, and it has to come out on one side or the other.
void Physics::cushion(World& w, float h) {
    auto& bi = sys.GetBodyInterface(); for (auto& e : w.ents) { auto cb = e->get<CBody>(); if (!cb || cb->type != 1 || cb->body == 0xffffffff) continue; BodyID id(cb->body); if (!bi.IsActive(id) || !clothTouching(e->id)) continue; auto sh = bi.GetShape(id); auto X = bi.GetCenterOfMassTransform(id); Vec3 v, om; bi.GetLinearAndAngularVelocity(id, v, om); CollideShapeSettings cs; cs.mMaxSeparationDistance = std::min(.4f, .06f + (v.Length() + om.Length() * sh->GetLocalBounds().GetExtent().Length()) * h); cs.mActiveEdgeMode = EActiveEdgeMode::CollideWithAll; cs.mCollectFacesMode = ECollectFacesMode::CollectFaces;
        struct Solid : ObjectLayerFilter { bool ShouldCollide(ObjectLayer l) const override { return l == L_STATIC || l == L_DYNAMIC; } } lf; AllHitCollisionCollector<CollideShapeCollector> hits; sys.GetNarrowPhaseQuery().CollideShape(sh, Vec3::sOne(), X, cs, RVec3::sZero(), hits, {}, lf, IgnoreSingleBodyFilter(id)); struct K { Vec3 p, n; float lim; }; std::vector<K> ks; for (auto& q : hits.mHits) { if (q.mPenetrationAxis.LengthSq() < 1e-12f) continue; Vec3 nn = q.mPenetrationAxis.Normalized(); // the whole patch that touches, not one point of it: a box on a mat has to stay level
            ContactPoints c1, c2; if (q.mShape1Face.size() >= 2 && q.mShape2Face.size() >= 2) ManifoldBetweenTwoFaces(q.mContactPointOn1, q.mContactPointOn2, q.mPenetrationAxis, cs.mMaxSeparationDistance, q.mShape1Face, q.mShape2Face, c1, c2); if (c1.empty()) c1.push_back(q.mContactPointOn1), c2.push_back(q.mContactPointOn2);
            float pad = 0; vec3 mid; for (size_t i = 0; i < c1.size(); i++) { vec3 m = V3((c1[i] + c2[i]) * .5f); mid += m / float(c1.size()); pad = std::max(pad, clothPad(e->id, m)); } if (c1.size() > 2) { pad = std::max(pad, clothPad(e->id, mid)); for (size_t i = 0; i < c1.size(); i++) pad = std::max(pad, clothPad(e->id, (V3((c1[i] + c2[i]) * .5f) + mid) * .5f)); }
            if (pad > 0) for (size_t i = 0; i < c1.size(); i++) { float sep = (c2[i] - c1[i]).Dot(nn); ks.push_back({Vec3(c1[i]), nn, std::clamp((sep - pad) / h, -.5f, 1e3f)}); } } if (ks.empty()) continue;
        Mat44 I; Vec3 com = Vec3(X.GetTranslation()); float im; { BodyLockRead l(sys.GetBodyLockInterface(), id); if (!l.Succeeded()) continue; I = l.GetBody().GetInverseInertia(); im = l.GetBody().GetMotionProperties()->GetInverseMass(); } Vec3 g = sys.GetGravity() * h; bool any = false;
        for (int it = 0; it < 12; it++) for (auto& k : ks) { Vec3 r = k.p - com; float vn = (v + g + om.Cross(r)).Dot(k.n); if (vn <= k.lim) continue; Vec3 rn = r.Cross(k.n); float j = (vn - k.lim) / (im + rn.Dot(I.Multiply3x3(rn))); v -= k.n * (j * im); om -= I.Multiply3x3(rn) * j; any = true; } if (any) bi.SetLinearAndAngularVelocity(id, v, om * .98f); }
}
void Physics::step(World& w, float dt) {
    auto& bi = sys.GetBodyInterface(); for (auto& e : w.ents) if (auto b = e->get<CBody>(); b && b->type == 2 && b->body != 0xffffffff && dt > 0) bi.MoveKinematic(BodyID(b->body), J3(e->world.pos()), JQ(matQuat(e->world)), dt);
    for (auto& e : w.ents) if (auto b = e->get<CBody>(); b && b->type == 1 && b->body != 0xffffffff) { b->prevM = xf(b->body); b->hasM = true; }
    w.acc += dt; int n = 0; while (w.acc >= 1 / 60.f && n < 3) { cushion(w, 1 / 60.f); sys.Update(1 / 60.f, 1, tmp.get(), jobs.get()); w.acc -= 1 / 60.f; n++; } if (n == 3) w.acc = 0;
    for (auto& e : w.ents) { if (auto b = e->get<CBody>(); b && b->type == 1 && b->body != 0xffffffff) { mat4 m = xf(b->body); if (b->interpolate && b->hasM) { float al = std::clamp(w.acc * 60.f, 0.f, 1.f); m = trs(b->prevM.pos() + (m.pos() - b->prevM.pos()) * al, nlerp(matQuat(b->prevM), matQuat(m), al), {1, 1, 1}); } if (auto p = w.get(e->parent)) m = inverse(p->world) * m; e->pos = m.pos(); e->rot = matEuler(m); if (e->pos.y < -40 && !w.editPhys) w.destroy(e->id); }
        if (auto c = e->get<CCharacter>(); c && c->ctl && dt > 0) { auto& ch = **(Ref<CharacterVirtual>*)c->ctl; vec3 v = c->vel; bool g = ch.GetGroundState() == CharacterBase::EGroundState::OnGround; float k = g ? 14.f : 3.f; v.x = damp(v.x, c->want.x + c->shove.x, k, dt); v.z = damp(v.z, c->want.z + c->shove.z, k, dt); c->shove = c->shove * std::exp(-3 * dt); if (g && v.y <= .1f) v.y = 0; if (g && c->jump > 0) v.y = c->jump; c->jump = 0; v.y -= c->gravity * dt; ch.SetLinearVelocity(J3(v)); CharacterVirtual::ExtendedUpdateSettings us; us.mWalkStairsStepUp = Vec3(0, c->stepUp, 0); if (v.y > 0) us.mStickToFloorStepDown = Vec3::sZero(); else us.mStickToFloorStepDown = Vec3(0, -.3f, 0);
            { float rem = dt; while (rem > 0) { float hh = std::min(rem, 1 / 60.f); ch.ExtendedUpdate(hh, Vec3(0, -9.81f, 0), us, sys.GetDefaultBroadPhaseLayerFilter(L_CHAR), sys.GetDefaultLayerFilter(L_CHAR), {}, {}, *tmp); rem -= hh; } } vec3 p = V3(Vec3(ch.GetPosition())), real = V3(ch.GetLinearVelocity()); float vy = v.y; c->vel = real; c->vel.y = std::fabs(real.y) < std::fabs(vy) ? real.y : vy; c->grounded = ch.GetGroundState() == CharacterBase::EGroundState::OnGround; e->pos = p; } }
    w.stats.bodies = (int)sys.GetNumBodies(); w.stats.active = (int)sys.GetNumActiveBodies(EBodyType::RigidBody);
}
struct RayFilter : ObjectLayerFilter { bool dyn; bool ShouldCollide(ObjectLayer l) const override { return l == L_STATIC || (dyn && l == L_DYNAMIC); } }; struct IgnoreFilter : BodyFilter { World* w; int ig; bool ShouldCollideLocked(const Body& b) const override { return !ig || (int)b.GetUserData() != ig; } };
RayHit World::ray(vec3 o, vec3 d, float mx, bool dyn, int ig) { RayHit r; if (!phys) return r; d = normalize(d); RRayCast rc(J3(o), J3(d * mx)); RayCastResult h; RayFilter f; f.dyn = dyn; IgnoreFilter bf; bf.w = this; bf.ig = ig; if (!phys->sys.GetNarrowPhaseQuery().CastRay(rc, h, {}, f, bf)) return r; r.hit = true; r.t = h.mFraction * mx; r.p = o + d * r.t; BodyLockRead l(phys->sys.GetBodyLockInterface(), h.mBodyID); if (l.Succeeded()) { r.ent = (int)l.GetBody().GetUserData(); r.n = V3(l.GetBody().GetWorldSpaceSurfaceNormal(h.mSubShapeID2, J3(r.p))); } return r; }
void World::impulse(int id, vec3 p, vec3 j) { if (auto e = get(id)) if (auto b = e->get<CBody>(); b && b->type == 1 && phys) phys->sys.GetBodyInterface().AddImpulse(BodyID(b->body), J3(j), J3(p)); }
void World::shove(int id, vec3 j, vec3 a) { if (auto e = get(id)) if (auto b = e->get<CBody>(); b && b->type == 1 && phys) { auto& bi = phys->sys.GetBodyInterface(); BodyID id(b->body); vec3 com = V3(Vec3(bi.GetCenterOfMassPosition(id))) - e->world.pos(); bi.AddImpulse(id, J3(j)); bi.AddAngularImpulse(id, J3(a - cross(com, j))); } }
int World::physJobThreads() { return phys ? phys->jobThreads : 0; }
// Batch FE: move a body to its entity's current authored transform (gizmo pose), zeroing velocity.
static vec3 comWorldOf(Entity& e, CBody* b) { return e.world.pos() + e.world.col(0) * b->com.x + e.world.col(1) * b->com.y + e.world.col(2) * b->com.z; }
void World::physTeleport(Entity& e) { auto b = e.get<CBody>(); if (!b || !phys || b->body == 0xffffffff) return; auto& bi = phys->sys.GetBodyInterface(); bi.SetPositionAndRotation(BodyID(b->body), J3(comWorldOf(e, b)), JQ(matQuat(e.world)), EActivation::Activate); bi.SetLinearAndAngularVelocity(BodyID(b->body), Vec3::sZero(), Vec3::sZero()); b->hasM = false; }
void World::physCreate() { if (!phys) phys = std::make_unique<Physics>(); }
void World::physTeardown() { phys.reset(); }
int World::physBodies() { return phys ? (int)phys->sys.GetNumBodies() : 0; }
void World::physStepEdit(float dt) { if (phys) phys->step(*this, dt); }
bool World::physMoved(Entity& e, float eps) { auto b = e.get<CBody>(); if (!b || !phys || b->body == 0xffffffff) return false; mat4 m = phys->xf(b->body); if (length(m.pos() - comWorldOf(e, b)) > eps) return true; quat q1 = matQuat(m), q2 = matQuat(e.world); return std::abs(q1.x * q2.x + q1.y * q2.y + q1.z * q2.z + q1.w * q2.w) < .99995f; }
bool World::awake(int id) { auto e = get(id); auto b = e ? e->get<CBody>() : nullptr; return b && phys && phys->sys.GetBodyInterface().IsActive(BodyID(b->body)); }
void World::motion(int id, vec3& v, vec3& w) { v = w = {}; auto e = get(id); if (auto b = e ? e->get<CBody>() : nullptr; b && phys && b->body != 0xffffffff) { Vec3 x, y; phys->sys.GetBodyInterface().GetLinearAndAngularVelocity(BodyID(b->body), x, y); v = V3(x); w = V3(y); } }
// Delaunay fracture: points cluster around the impact, every triangle becomes a rigid shard (an affine copy of one prism mesh).
void World::breakGlass(Entity& e, vec3 hit, vec3 dir, float energy) {
    auto g = e.get<CGlass>(); auto m = e.get<CMesh>(); if (!g || g->broken || !phys) return; g->broken = true; vec3 S{length(e.world.col(0)), length(e.world.col(1)), length(e.world.col(2))}; int ax = S.x < S.y && S.x < S.z ? 0 : S.y < S.z ? 1 : 2, u = (ax + 1) % 3, v = (ax + 2) % 3; vec3 lh = xfPoint(inverse(e.world), hit); vec2 c{std::clamp(lh[u], -.45f, .45f) * S[u], std::clamp(lh[v], -.45f, .45f) * S[v]}; float hu = S[u] * .5f, hv = S[v] * .5f;
    auto R = [] { return rand() / float(RAND_MAX); }; std::vector<vec2> P{{-hu, -hv}, {hu, -hv}, {hu, hv}, {-hu, hv}}; auto edge = [&](int n, float L) { for (int i = 1; i < n; i++) (void)L; }; (void)edge; int en = 2 + g->density / 14; for (int i = 1; i <= en; i++) { float t = (i - .5f + (R() - .5f) * .5f) / en * 2 - 1; P.push_back({t * hu, -hv}); P.push_back({t * hu, hv}); P.push_back({-hu, t * hv}); P.push_back({hu, t * hv}); }
    for (int i = 0; i < g->density; i++) { float a = R() * 6.283f, r = std::pow(R(), 1.7f) * std::max(hu, hv) * 1.6f + .03f; vec2 p{c.x + std::cos(a) * r, c.y + std::sin(a) * r}; if (std::fabs(p.x) < hu * .97f && std::fabs(p.y) < hv * .97f) P.push_back(p); }
    struct T { int a, b, c; }; std::vector<T> tr; int N = (int)P.size(); float big = 20 * (hu + hv); P.push_back({-big, -big}); P.push_back({big, -big}); P.push_back({0, big}); tr.push_back({N, N + 1, N + 2});
    for (int i = 0; i < N; i++) { std::vector<std::pair<int, int>> E; std::vector<T> keep; for (auto& t : tr) { vec2 A = P[t.a], B = P[t.b], C = P[t.c], D = P[i]; double ax_ = A.x - D.x, ay = A.y - D.y, bx = B.x - D.x, by = B.y - D.y, cx = C.x - D.x, cy = C.y - D.y; double det = (ax_ * ax_ + ay * ay) * (bx * cy - cx * by) - (bx * bx + by * by) * (ax_ * cy - cx * ay) + (cx * cx + cy * cy) * (ax_ * by - bx * ay); if (det > 0) { for (auto p : {std::pair{t.a, t.b}, std::pair{t.b, t.c}, std::pair{t.c, t.a}}) { bool dup = false; for (size_t k = 0; k < E.size(); k++) if (E[k].first == p.second && E[k].second == p.first) { E.erase(E.begin() + k); dup = true; break; } if (!dup) E.push_back(p); } } else keep.push_back(t); } for (auto& x : E) keep.push_back({x.first, x.second, i}); tr = keep; }
    removeBody(e); e.visible = false; auto& bi = phys->sys.GetBodyInterface(); quat q = matQuat(e.world); vec3 o = e.world.pos(), U = normalize(e.world.col(u)), V = normalize(e.world.col(v)), W = cross(U, V); float th = std::max(.006f, S[ax]); dir = normalize(dir); int made = 0; (void)q;
    for (auto& t : tr) { if (t.a >= N || t.b >= N || t.c >= N || shards.size() > 420) continue; vec2 A = P[t.a], B = P[t.b], C = P[t.c]; float area = std::fabs((B.x - A.x) * (C.y - A.y) - (C.x - A.x) * (B.y - A.y)) * .5f; if (area < 2e-4f) continue; vec2 ce{(A.x + B.x + C.x) / 3, (A.y + B.y + C.y) / 3}; auto w3 = [&](vec2 p) { return U * (p.x - ce.x) + V * (p.y - ce.y); }; vec3 a = w3(A), b = w3(B), cc = w3(C); Vec3 pts[6]; for (int i = 0; i < 3; i++) { vec3 x = i == 0 ? a : i == 1 ? b : cc; pts[i * 2] = J3(x + W * (th * .5f)); pts[i * 2 + 1] = J3(x - W * (th * .5f)); }
        ConvexHullShapeSettings hs(pts, 6, .001f); auto res = hs.Create(); if (res.HasError()) continue; vec3 cw = o + U * ce.x + V * ce.y; BodyCreationSettings bs(res.Get(), J3(cw), Quat::sIdentity(), EMotionType::Dynamic, L_DEBRIS); bs.mFriction = .6f; bs.mRestitution = .15f; bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia; bs.mMassPropertiesOverride.mMass = std::max(.02f, area * th * 2500); vec3 rv = cw - hit; float d = length(rv), push = energy * std::exp(-d * 1.6f); vec3 vel = dir * push * (.6f + R() * .6f) + (d > .01f ? rv / d : vec3()) * push * .35f + vec3(R() - .5f, R() * .3f, R() - .5f) * .5f; bs.mLinearVelocity = J3(vel); bs.mAngularVelocity = Vec3(R() - .5f, R() - .5f, R() - .5f) * (3 + push * 2); auto id = bi.CreateAndAddBody(bs, EActivation::Activate); if (id.IsInvalid()) break;
        Shard s; s.body = id.GetIndexAndSequenceNumber(); mat4 l; vec3 X = b - a, Y = cc - a, Z = W * th; if (dot(cross(X, Y), W) < 0) Z = -Z; float mm[16] = {X.x, X.y, X.z, 0, Y.x, Y.y, Y.z, 0, Z.x, Z.y, Z.z, 0, a.x, a.y, a.z, 1}; memcpy(l.m, mm, 64); s.local = l; s.life = g->shardLife * (.7f + .5f * R()); s.area = area; s.mat = nullptr; vec3 col = m ? m->color : vec3(.8f); s.tint = vec4(col * col, 1); shards.push_back(s); made++; }
    burst(hit, dir, 26, {.8f, .92f, 1}, 4.5f, .7f, .018f, .9f, 9); audioPlay("glass" + std::to_string(rand() % 3), .8f, .9f + R() * .25f);
}
// ---------------------------------------------------------------- ragdolls
// One capsule/sphere body per joint + ball-socket (point) constraints at each
// joint. Bodies are built kinematic from the current pose, switched dynamic
// on activation (teleported to the live pose first), and their transforms are
// synced back into CRagdoll joint world poses for the animator to blend with.
struct RagdollRt { std::vector<JPH::BodyID> bodies; std::vector<JPH::Constraint*> cons; std::vector<float> endOff; std::vector<quat> delta; };
static std::map<int, RagdollRt> ragdolls;
static void ragdollDestroy(Physics& P, RagdollRt& r) { auto& bi = P.sys.GetBodyInterface(); for (auto c : r.cons) { P.sys.RemoveConstraint(c); c->Release(); } for (auto id : r.bodies) { bi.RemoveBody(id); bi.DestroyBody(id); } r.cons.clear(); r.bodies.clear(); r.endOff.clear(); r.delta.clear(); }
static void ragdollPose(World& w, Entity& e, const Model& m, std::vector<mat4>& W) { W.assign(m.joints.size(), mat4()); for (size_t j = 0; j < W.size(); j++) { mat4 o; W[j] = w.sockets(e, m.joints[j].name, o) ? o : e.world; } }
static void ragdollXf(const std::vector<mat4>& W, const Model& m, int j, float radScale, JPH::RVec3& pos, JPH::Quat& rot, JPH::ShapeRefC& shape, float& mass, float& endOff) {
    vec3 pj = W[j].pos(); int par = m.joints[j].parent;
    if (par < 0) { shape = JPH::SphereShapeSettings(.18f).Create().Get(); pos = J3(pj); rot = JPH::Quat::sIdentity(); mass = 3.f; endOff = 0; return; }
    vec3 pp = W[par].pos(); vec3 d = pj - pp; float len = length(d);
    if (len < .05f) { shape = JPH::SphereShapeSettings(.02f).Create().Get(); pos = J3(pj); rot = JPH::Quat::sIdentity(); mass = .2f; endOff = 0; return; }
    float rad = std::clamp(len * .30f * radScale, .025f, .3f);
    shape = JPH::CapsuleShapeSettings(rad, std::max(len * .5f - rad, .01f)).Create().Get();
    pos = J3((pj + pp) * .5f); rot = JQ(fromTo(vec3{0, 1, 0}, d / len)); mass = std::clamp(len * 4.f, .4f, 8.f); endOff = len * .5f;
}
static void ragdollBuild(World& w, Entity& e, CRagdoll& rg, const Model& m) { 
    Physics& P = *w.phys; auto& bi = P.sys.GetBodyInterface();
    RagdollRt& rt = ragdolls[e.id]; ragdollDestroy(P, rt);
    std::vector<mat4> W; ragdollPose(w, e, m, W);
    int n = (int)m.joints.size(); std::vector<JPH::Body*> raw(n, nullptr);
    rt.bodies.assign(n, JPH::BodyID()); rt.endOff.assign(n, 0); rt.delta.assign(n, quat());
    for (int j = 0; j < n; j++) { JPH::RVec3 pos; JPH::Quat rot; JPH::ShapeRefC sh; float mass, eo; ragdollXf(W, m, j, rg.radiusScale, pos, rot, sh, mass, eo);
        JPH::BodyCreationSettings bs(sh, pos, rot, JPH::EMotionType::Kinematic, L_RAGDOLL);
        bs.mMassPropertiesOverride.mMass = mass * rg.massScale; bs.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        bs.mLinearDamping = .01f; bs.mAngularDamping = .08f; bs.mUserData = (JPH::uint64)(uint32_t)e.id;
        JPH::Body* b = bi.CreateBody(bs); if (!b) { LOGE("ragdoll: body create failed for joint %d", j); continue; } raw[j] = b; rt.bodies[j] = b->GetID(); rt.endOff[j] = eo; rt.delta[j] = conj(quat{rot.GetX(), rot.GetY(), rot.GetZ(), rot.GetW()}) * matQuat(W[j]); }
    for (int j = 0; j < n; j++) { int par = m.joints[j].parent; if (par < 0) continue;
        JPH::PointConstraintSettings pc; pc.mSpace = JPH::EConstraintSpace::WorldSpace; pc.mPoint1 = J3(W[j].pos()); pc.mPoint2 = J3(W[j].pos());
        JPH::Constraint* c = pc.Create(*raw[par], *raw[j]); P.sys.AddConstraint(c); rt.cons.push_back(c); }
    for (int j = 0; j < n; j++) bi.AddBody(rt.bodies[j], JPH::EActivation::DontActivate); 
    rg.wpos.assign(n, {}); rg.wquat.assign(n, {});
}
static void ragdollTeleport(World& w, Entity& e, CRagdoll& rg, const Model& m, RagdollRt& rt) {
    auto& bi = w.phys->sys.GetBodyInterface(); std::vector<mat4> W; ragdollPose(w, e, m, W);
    for (size_t j = 0; j < rt.bodies.size(); j++) { JPH::RVec3 pos; JPH::Quat rot; JPH::ShapeRefC sh; float mass, eo; ragdollXf(W, m, (int)j, rg.radiusScale, pos, rot, sh, mass, eo);
        bi.SetPositionAndRotation(rt.bodies[j], pos, rot, JPH::EActivation::DontActivate);
        bi.SetLinearVelocity(rt.bodies[j], JPH::Vec3::sZero()); bi.SetAngularVelocity(rt.bodies[j], JPH::Vec3::sZero()); }
}
void ragdollUpdate(World& w, float dt) {
    if (!w.phys) return;
    { std::vector<int> dead; for (auto& kv : ragdolls) { bool alive = false; for (auto& e : w.ents) if (e->id == kv.first && !e->dead) alive = true; if (!alive) dead.push_back(kv.first); } for (int id : dead) { ragdollDestroy(*w.phys, ragdolls[id]); ragdolls.erase(id); } }
    for (auto& ep : w.ents) { Entity& e = *ep; auto* rg = e.get<CRagdoll>(); if (!rg || e.dead) continue;
        auto* mo = e.get<CModel>(); if (!mo) continue; auto* m = renderer.model(mo->path); if (!m) continue;
        auto it = ragdolls.find(e.id);
        if (rg->active) {
            if (it == ragdolls.end()) { ragdollBuild(w, e, *rg, *m); it = ragdolls.find(e.id); }
            if (rg->blend <= 0.f) { ragdollTeleport(w, e, *rg, *m, it->second); auto& bi = w.phys->sys.GetBodyInterface(); for (auto id : it->second.bodies) bi.SetMotionType(id, JPH::EMotionType::Dynamic, JPH::EActivation::Activate); }
        }
        float step = dt / std::max(rg->blendTime, .001f);
        rg->blend = std::clamp(rg->blend + (rg->active ? step : -step), 0.f, 1.f);
        if (!rg->active && rg->blend <= 0.f && it != ragdolls.end()) { auto& bi = w.phys->sys.GetBodyInterface(); for (auto id : it->second.bodies) bi.SetMotionType(id, JPH::EMotionType::Kinematic, JPH::EActivation::DontActivate); }
    }
}
void ragdollSync(World& w) {
    if (!w.phys) return;
    for (auto& ep : w.ents) { Entity& e = *ep; auto* rg = e.get<CRagdoll>(); if (!rg || rg->blend <= .001f) continue;
        auto it = ragdolls.find(e.id); if (it == ragdolls.end()) continue; RagdollRt& rt = it->second;
        if (rg->wpos.size() != rt.bodies.size()) { rg->wpos.assign(rt.bodies.size(), {}); rg->wquat.assign(rt.bodies.size(), {}); }
        for (size_t j = 0; j < rt.bodies.size(); j++) { mat4 m; JPH::Mat44 t = w.phys->sys.GetBodyInterface().GetWorldTransform(rt.bodies[j]); t.StoreFloat4x4((JPH::Float4*)m.m); quat bq = matQuat(m); rg->wpos[j] = m.pos() + rotate(bq, vec3{0, rt.endOff[j], 0}); rg->wquat[j] = normalize(bq * rt.delta[j]); } }
}

// ---------------------------------------------------------------- joints
// Authored joints (CJoint): built lazily once both bodies exist, validated
// every frame (body ids carry sequence numbers, so a destroyed+recreated
// body is detected and the constraint rebuilt), torn down when the owning
// entity dies or loses the component, and force-broken when the accumulated
// constraint impulse for the step exceeds the authored break force/torque.
// Jolt lambdas are impulses: lambda ~= F * dt with our fixed 1/60 step.
struct JointRt { JPH::Constraint* con = nullptr; JPH::BodyID id1, id2; bool has2 = false, warned = false; };
static std::map<int, JointRt> joints;
static void jointDestroy(Physics& P, JointRt& r, CJoint* j) { if (r.con) { P.sys.RemoveConstraint(r.con); r.con->Release(); r.con = nullptr; } if (j) j->con = nullptr; }
static bool jointCom(Physics& P, JPH::BodyID id, vec3& pos, quat& rot) { JPH::BodyLockRead l(P.sys.GetBodyLockInterface(), id); if (!l.Succeeded()) return false; pos = V3(JPH::Vec3(l.GetBody().GetPosition())); auto q = l.GetBody().GetRotation(); rot = {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; return true; }
static bool jointValid(Physics& P, JPH::BodyID id) { if (!P.sys.GetBodyInterface().IsAdded(id)) return false; JPH::BodyLockRead l(P.sys.GetBodyLockInterface(), id); return l.Succeeded() && l.GetBody().GetID() == id; }
static void jointBuild(World& w, Entity& e, CJoint& j, JointRt& rt) {
    Physics& P = *w.phys; auto& bi = P.sys.GetBodyInterface();
    auto* ob = e.get<CBody>(); if (!ob || ob->body == 0xffffffff) return;
    JPH::BodyID id2(ob->body);
    vec3 pos2, wA2 = xfPoint(e.world, j.anchor); quat q2;
    if (!jointCom(P, id2, pos2, q2)) return;
    Entity* ce = nullptr; JPH::BodyID id1; bool has2 = !j.connected.empty();
    vec3 pos1{}, wA1 = xfPoint(e.world, j.connAnchor), mt1{}; quat q1{};
    JPH::EMotionType m2 = JPH::EMotionType::Static;
    { JPH::BodyLockRead l(P.sys.GetBodyLockInterface(), id2); if (l.Succeeded()) m2 = l.GetBody().GetMotionType(); }
    JPH::EMotionType m1 = JPH::EMotionType::Static;
    if (has2) {
        ce = w.find(j.connected);
        if (!ce) { if (!rt.warned) { LOGW("[joint] %s: connected body '%s' not found (joint idle)", e.name.c_str(), j.connected.c_str()); rt.warned = true; } return; }
        auto* cb = ce->get<CBody>(); if (!cb || cb->body == 0xffffffff) return;
        id1 = JPH::BodyID(cb->body);
        if (!jointCom(P, id1, pos1, q1)) return;
        { JPH::BodyLockRead l(P.sys.GetBodyLockInterface(), id1); if (l.Succeeded()) m1 = l.GetBody().GetMotionType(); }
        wA1 = xfPoint(ce->world, j.connAnchor);
    }
    if (m1 != JPH::EMotionType::Dynamic && m2 != JPH::EMotionType::Dynamic) { if (!rt.warned) { LOGW("[joint] %s: needs a dynamic body on at least one side (joint idle)", e.name.c_str()); rt.warned = true; } return; }
    vec3 p1 = rotate(conj(q1), wA1 - pos1), p2 = rotate(conj(q2), wA2 - pos2);
    vec3 axisW = rotate(matQuat(e.world), j.axis); if (length(axisW) < 1e-6f) axisW = {0, 0, 1}; axisW = normalize(axisW);
    vec3 ref = std::fabs(axisW.y) < .9f ? vec3{0, 1, 0} : vec3{1, 0, 0}; vec3 nW = normalize(cross(axisW, ref));
    vec3 a1 = rotate(conj(q1), axisW), a2 = rotate(conj(q2), axisW), n1 = rotate(conj(q1), nW), n2 = rotate(conj(q2), nW);
    JPH::Constraint* con = nullptr;
    auto build = [&](JPH::Body& B1, JPH::Body& B2) {
        auto soft = [&] { return JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping, j.springFreq, j.springDamp); };
        switch (j.type) {
        case 0: { JPH::FixedConstraintSettings s; s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; s.mPoint1 = J3(p1); s.mPoint2 = J3(p2);
            s.mAxisX1 = JPH::Vec3::sAxisX(); s.mAxisY1 = JPH::Vec3::sAxisY(); s.mAxisX2 = JPH::Vec3::sAxisX(); s.mAxisY2 = JPH::Vec3::sAxisY(); con = s.Create(B1, B2); break; }
        case 1: { JPH::HingeConstraintSettings s; s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; s.mPoint1 = J3(p1); s.mPoint2 = J3(p2);
            s.mHingeAxis1 = J3(a1); s.mNormalAxis1 = J3(n1); s.mHingeAxis2 = J3(a2); s.mNormalAxis2 = J3(n2);
            if (j.useLimits) { s.mLimitsMin = std::clamp(j.limMin * DEG, -JPH_PI, 0.f); s.mLimitsMax = std::clamp(j.limMax * DEG, 0.f, JPH_PI); if (j.springFreq > 0) s.mLimitsSpringSettings = soft(); }
            if (j.motor) s.mMotorSettings.SetTorqueLimit(std::max(j.motorForce, 0.f));
            s.mMaxFrictionTorque = j.friction; con = s.Create(B1, B2);
            if (j.motor && con) { auto* hc = (JPH::HingeConstraint*)con; hc->SetMotorState(JPH::EMotorState::Velocity); hc->SetTargetAngularVelocity(j.motorSpeed * DEG); } break; }
        case 2: { JPH::SliderConstraintSettings s; s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; s.mPoint1 = J3(p1); s.mPoint2 = J3(p2);
            s.mSliderAxis1 = J3(a1); s.mNormalAxis1 = J3(n1); s.mSliderAxis2 = J3(a2); s.mNormalAxis2 = J3(n2);
            if (j.useLimits) { s.mLimitsMin = std::min(0.f, j.limMin); s.mLimitsMax = std::max(0.f, j.limMax); if (j.springFreq > 0) s.mLimitsSpringSettings = soft(); }
            if (j.motor) s.mMotorSettings.SetForceLimit(std::max(j.motorForce, 0.f));
            s.mMaxFrictionForce = j.friction; con = s.Create(B1, B2);
            if (j.motor && con) { auto* sc = (JPH::SliderConstraint*)con; sc->SetMotorState(JPH::EMotorState::Velocity); sc->SetTargetVelocity(j.motorSpeed); } break; }
        case 3: { JPH::DistanceConstraintSettings s; s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; s.mPoint1 = J3(p1); s.mPoint2 = J3(p2);
            float rest = j.springRest >= 0 ? j.springRest : length(wA2 - wA1);
            s.mMinDistance = s.mMaxDistance = std::max(rest, 1e-4f);
            s.mLimitsSpringSettings = JPH::SpringSettings(JPH::ESpringMode::FrequencyAndDamping, j.springFreq > 0 ? j.springFreq : 1.5f, j.springDamp); con = s.Create(B1, B2); break; }
        case 4: { JPH::PointConstraintSettings s; s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; s.mPoint1 = J3(p1); s.mPoint2 = J3(p2); con = s.Create(B1, B2); break; }
        default: { JPH::SixDOFConstraintSettings s; s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM; s.mPosition1 = J3(p1); s.mPosition2 = J3(p2);
            s.mAxisX1 = JPH::Vec3::sAxisX(); s.mAxisY1 = JPH::Vec3::sAxisY(); s.mAxisX2 = JPH::Vec3::sAxisX(); s.mAxisY2 = JPH::Vec3::sAxisY();
            s.mSwingType = JPH::ESwingType::Pyramid;
            for (int i = 0; i < 3; i++) {
                auto ta = (JPH::SixDOFConstraintSettings::EAxis)(JPH::SixDOFConstraintSettings::TranslationX + i);
                auto ra = (JPH::SixDOFConstraintSettings::EAxis)(JPH::SixDOFConstraintSettings::RotationX + i);
                if (j.tm[i] == 0) s.MakeFreeAxis(ta); else if (j.tm[i] == 1) s.SetLimitedAxis(ta, -j.tl[i], j.tl[i]); else s.MakeFixedAxis(ta);
                if (j.rm[i] == 0) s.MakeFreeAxis(ra); else if (j.rm[i] == 1) s.SetLimitedAxis(ra, -j.rl[i] * DEG, j.rl[i] * DEG); else s.MakeFixedAxis(ra);
                s.mMaxFriction[ta] = j.friction; s.mMaxFriction[ra] = j.friction;
                if (j.springFreq > 0) s.mLimitsSpringSettings[i] = soft();
            }
            con = s.Create(B1, B2); break; }
        }
    };
    if (has2) { JPH::BodyLockWrite l1(P.sys.GetBodyLockInterface(), id1); JPH::BodyLockWrite l2(P.sys.GetBodyLockInterface(), id2); if (l1.Succeeded() && l2.Succeeded()) build(l1.GetBody(), l2.GetBody()); }
    else { JPH::BodyLockWrite l2(P.sys.GetBodyLockInterface(), id2); if (l2.Succeeded()) build(JPH::Body::sFixedToWorld, l2.GetBody()); }
    if (!con) { if (!rt.warned) { LOGW("[joint] %s: constraint creation failed", e.name.c_str()); rt.warned = true; } return; }
    P.sys.AddConstraint(con); rt.con = con; rt.id1 = id1; rt.id2 = id2; rt.has2 = has2; j.con = con;
    LOGI("[joint] %s: %s joint -> %s", e.name.c_str(), JOINTTYPES[j.type], has2 ? j.connected.c_str() : "world");
}
void jointUpdate(World& w) {
    if (!w.phys) return;
    Physics& P = *w.phys;
    { std::vector<int> dead; for (auto& kv : joints) { Entity* e = w.get(kv.first); if (!e || e->dead || !e->get<CJoint>()) dead.push_back(kv.first); }
      for (int id : dead) { Entity* e = w.get(id); jointDestroy(P, joints[id], e ? e->get<CJoint>() : nullptr); joints.erase(id); } }
    for (auto& ep : w.ents) { Entity& e = *ep; auto* j = e.get<CJoint>(); if (!j || e.dead) continue;
        JointRt& rt = joints[e.id];
        if (j->broken) { jointDestroy(P, rt, j); continue; }
        if (rt.con && !(jointValid(P, rt.id2) && (!rt.has2 || jointValid(P, rt.id1)))) jointDestroy(P, rt, j);
        if (!rt.con) jointBuild(w, e, *j, rt);
    }
}
void jointSync(World& w) {
    if (!w.phys) return;
    Physics& P = *w.phys;
    for (auto& ep : w.ents) { Entity& e = *ep; auto* j = e.get<CJoint>(); if (!j || e.dead || j->broken) continue;
        auto it = joints.find(e.id); if (it == joints.end() || !it->second.con) continue;
        JPH::Constraint* c = it->second.con; float fp = 0, ft = 0;
        switch (j->type) {
        case 0: { auto* x = (JPH::FixedConstraint*)c; fp = x->GetTotalLambdaPosition().Length(); ft = x->GetTotalLambdaRotation().Length(); break; }
        case 1: { auto* x = (JPH::HingeConstraint*)c; fp = x->GetTotalLambdaPosition().Length(); ft = x->GetTotalLambdaRotation().Length(); break; }
        case 2: { auto* x = (JPH::SliderConstraint*)c; fp = x->GetTotalLambdaPosition().Length(); ft = x->GetTotalLambdaRotation().Length(); break; }
        case 3: fp = std::fabs(((JPH::DistanceConstraint*)c)->GetTotalLambdaPosition()); break;
        case 4: fp = ((JPH::PointConstraint*)c)->GetTotalLambdaPosition().Length(); break;
        default: { auto* x = (JPH::SixDOFConstraint*)c; fp = x->GetTotalLambdaPosition().Length(); ft = x->GetTotalLambdaRotation().Length(); break; }
        }
        float F = fp * 60.f, T = ft * 60.f; /* undo lambda ~= F * dt, dt = 1/60 */
        if ((j->breakForce > 0 && F > j->breakForce) || (j->breakTorque > 0 && T > j->breakTorque)) {
            LOGI("[joint] %s broke: %.0f N / %.0f Nm (limits %.0f / %.0f)", e.name.c_str(), F, T, j->breakForce, j->breakTorque);
            j->broken = true; jointDestroy(P, it->second, j);
        }
    }
}

}
