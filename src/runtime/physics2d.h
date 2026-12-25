// Black Engine - Box2D 2D physics wrapper (separate from the 3D Jolt world)
#pragma once
#include <box2d/box2d.h>
#include <memory>
#include <set>
#include <utility>
#include <vector>
namespace blk {
struct World; struct Entity; struct CBody2D;
struct Physics2D {
    std::unique_ptr<b2World> world;
    std::set<std::pair<int, int>> contacts; /* live contact pairs by entity id (a < b) */
    struct Listener : b2ContactListener {
        Physics2D* self = nullptr;
        void BeginContact(b2Contact* c) override;
        void EndContact(b2Contact* c) override;
    } listener;
    Physics2D();
    void step(World& w, float dt);
    void removeEntity(Entity& e);
    static b2Body* bodyOf(CBody2D& c);
    bool touching(int a, int b);
    bool raycast(float x1, float y1, float x2, float y2, Entity*& hit, float& frac, float& nx, float& ny);
    std::vector<Entity*> overlapCircle(World& w, float x, float y, float r);
    void setGravity(float x, float y);
    void gravity(float& x, float& y);
};
}
