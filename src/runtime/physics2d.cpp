// Black Engine - Box2D 2D physics: CBody2D components synced to a b2World.
// Dynamic bodies write back entity pos (x/y) and rot.z; static/kinematic
// bodies follow the entity transform (script-driven kinematic motion).
// Bodies use the entity's local transform, so keep 2D bodies unparented.
#include "runtime/physics2d.h"
#include "runtime/world.h"
#include <box2d/b2_distance.h>
#include <algorithm>
#include <cmath>
namespace blk {
b2Body* Physics2D::bodyOf(CBody2D& c) { return c.body ? (b2Body*)(uintptr_t)c.body : nullptr; }
Physics2D::Physics2D() { world = std::make_unique<b2World>(b2Vec2(0, -9.8f)); listener.self = this; world->SetContactListener(&listener); }
static std::pair<int, int> idPair(Entity* a, Entity* b) { int x = a->id, y = b->id; if (x > y) std::swap(x, y); return {x, y}; }
void Physics2D::Listener::BeginContact(b2Contact* c) { if (!self) return; auto* a = (Entity*)(uintptr_t)c->GetFixtureA()->GetBody()->GetUserData().pointer; auto* b = (Entity*)(uintptr_t)c->GetFixtureB()->GetBody()->GetUserData().pointer; if (a && b && a != b) self->contacts.insert(idPair(a, b)); }
void Physics2D::Listener::EndContact(b2Contact* c) { if (!self) return; auto* a = (Entity*)(uintptr_t)c->GetFixtureA()->GetBody()->GetUserData().pointer; auto* b = (Entity*)(uintptr_t)c->GetFixtureB()->GetBody()->GetUserData().pointer; if (a && b && a != b) self->contacts.erase(idPair(a, b)); }
bool Physics2D::touching(int a, int b) { if (a > b) std::swap(a, b); return contacts.count({a, b}) != 0; }
void Physics2D::setGravity(float x, float y) { if (world) world->SetGravity(b2Vec2(x, y)); }
void Physics2D::gravity(float& x, float& y) { if (!world) { x = 0; y = -9.8f; return; } auto g = world->GetGravity(); x = g.x; y = g.y; }
void Physics2D::removeEntity(Entity& e) {
    if (auto* c = e.get<CBody2D>()) { if (b2Body* b = bodyOf(*c)) { world->DestroyBody(b); c->body = 0; } }
    for (auto it = contacts.begin(); it != contacts.end();) { if (it->first == e.id || it->second == e.id) it = contacts.erase(it); else ++it; }
}
static uint32_t bodySig(const CBody2D& c, const Entity& e) {
    uint32_t h = 2166136261u; auto mix = [&](const void* p, size_t n) { const unsigned char* b = (const unsigned char*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; } };
    mix(&c.type, sizeof c.type); mix(&c.shape, sizeof c.shape); mix(&c.halfW, sizeof c.halfW); mix(&c.halfH, sizeof c.halfH); mix(&c.radius, sizeof c.radius);
    mix(&c.density, sizeof c.density); mix(&c.friction, sizeof c.friction); mix(&c.restitution, sizeof c.restitution);
    mix(&c.fixedRot, sizeof c.fixedRot); mix(&c.sensor, sizeof c.sensor); mix(&c.bullet, sizeof c.bullet);
    mix(&c.gravityScale, sizeof c.gravityScale); mix(&c.linDamp, sizeof c.linDamp); mix(&c.angDamp, sizeof c.angDamp);
    float sx = std::fabs(e.scale.x), sy = std::fabs(e.scale.y); mix(&sx, sizeof sx); mix(&sy, sizeof sy);
    return h;
}
static b2Body* ensureBody(Physics2D& p, Entity& e, CBody2D& c) {
    uint32_t sig = bodySig(c, e);
    if (c.body && c.sig == sig) return (b2Body*)(uintptr_t)c.body;
    if (c.body) { p.world->DestroyBody((b2Body*)(uintptr_t)c.body); c.body = 0; }
    b2BodyDef def;
    def.type = c.type == 0 ? b2_staticBody : c.type == 1 ? b2_dynamicBody : b2_kinematicBody;
    def.position.Set(e.pos.x, e.pos.y); def.angle = e.rot.z;
    def.allowSleep = true; def.fixedRotation = c.fixedRot; def.bullet = c.bullet;
    def.gravityScale = c.gravityScale; def.linearDamping = c.linDamp; def.angularDamping = c.angDamp;
    def.userData.pointer = (uintptr_t)(void*)&e;
    b2Body* b = p.world->CreateBody(&def);
    b2FixtureDef fd; fd.density = c.density; fd.friction = c.friction; fd.restitution = c.restitution; fd.isSensor = c.sensor;
    float sx = std::fabs(e.scale.x), sy = std::fabs(e.scale.y); if (sx < 1e-4f) sx = 1; if (sy < 1e-4f) sy = 1;
    if (c.shape == 1) { b2CircleShape s; s.m_radius = std::max(c.radius, .01f) * (sx + sy) * .5f; fd.shape = &s; b->CreateFixture(&fd); }
    else { b2PolygonShape s; s.SetAsBox(std::max(c.halfW, .01f) * sx, std::max(c.halfH, .01f) * sy); fd.shape = &s; b->CreateFixture(&fd); }
    c.body = (uintptr_t)(void*)b; c.sig = sig; return b;
}
void Physics2D::step(World& w, float dt) {
    if (!world) return;
    for (auto& ep : w.ents) { Entity& e = *ep; if (e.dead || e.isTemplate) continue; auto* c = e.get<CBody2D>(); if (!c) continue;
        b2Body* b = ensureBody(*this, e, *c);
        if (c->type != 1) { b->SetTransform(b2Vec2(e.pos.x, e.pos.y), e.rot.z); if (c->type == 2) b->SetLinearVelocity(b2Vec2_zero); } }
    float h = std::clamp(dt, 0.f, .05f);
    if (h > 0) { int n = std::max(1, (int)std::ceil(h / (1.f / 120.f))); if (n > 10) n = 10; for (int i = 0; i < n; i++) world->Step(h / n, 8, 3); }
    for (auto& ep : w.ents) { Entity& e = *ep; auto* c = e.get<CBody2D>(); if (!c || e.dead || c->type != 1 || !c->body) continue;
        b2Body* b = bodyOf(*c); auto p = b->GetPosition(); e.pos.x = p.x; e.pos.y = p.y; e.rot.z = b->GetAngle(); }
}
struct RayCb : b2RayCastCallback {
    b2Body* body = nullptr; float frac = 1, nx = 0, ny = 0;
    float ReportFixture(b2Fixture* f, const b2Vec2& p, const b2Vec2& n, float fr) override { (void)p; if (f->IsSensor()) return -1; frac = fr; nx = n.x; ny = n.y; body = f->GetBody(); return fr; }
};
bool Physics2D::raycast(float x1, float y1, float x2, float y2, Entity*& hit, float& frac, float& nx, float& ny) {
    hit = nullptr; if (!world) return false;
    RayCb cb; world->RayCast(&cb, b2Vec2(x1, y1), b2Vec2(x2, y2));
    if (!cb.body) return false;
    hit = (Entity*)(uintptr_t)cb.body->GetUserData().pointer; frac = cb.frac; nx = cb.nx; ny = cb.ny;
    return hit != nullptr;
}
struct OvCb : b2QueryCallback {
    float x = 0, y = 0, r = 0; std::vector<Entity*> out;
    bool ReportFixture(b2Fixture* f) override {
        b2CircleShape cs; cs.m_p.Set(x, y); cs.m_radius = r;
        b2DistanceInput in; in.proxyA.Set(&cs, 0); in.proxyB.Set(f->GetShape(), 0);
        in.transformA.p.SetZero(); in.transformA.q.SetIdentity(); in.transformB = f->GetBody()->GetTransform(); in.useRadii = true;
        b2SimplexCache cache; cache.count = 0;
        b2DistanceOutput o; b2Distance(&o, &cache, &in);
        if (o.distance <= 1e-4f) { auto* e = (Entity*)(uintptr_t)f->GetBody()->GetUserData().pointer; if (e && std::find(out.begin(), out.end(), e) == out.end()) out.push_back(e); }
        return true;
    }
};
std::vector<Entity*> Physics2D::overlapCircle(World& w, float x, float y, float r) {
    (void)w; OvCb cb; cb.x = x; cb.y = y; cb.r = r;
    if (world) { b2AABB a; a.lowerBound.Set(x - r, y - r); a.upperBound.Set(x + r, y + r); world->QueryAABB(&cb, a); }
    return cb.out;
}
}
