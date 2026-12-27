// Black Engine - Jolt Physics wrapper
#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include "core/math.h"
namespace blk {
struct World;
enum Layer : JPH::ObjectLayer { L_STATIC, L_DYNAMIC, L_DEBRIS, L_CHAR, L_RAGDOLL, L_COUNT };
inline JPH::Vec3 J3(vec3 v) { return {v.x, v.y, v.z}; } inline JPH::Quat JQ(quat q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); } inline vec3 V3(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
struct BPI final : JPH::BroadPhaseLayerInterface { JPH::uint GetNumBroadPhaseLayers() const override { return 3; } JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override { return JPH::BroadPhaseLayer(l == L_STATIC ? 0 : l == L_DEBRIS ? 2 : 1); } };
struct OBP final : JPH::ObjectVsBroadPhaseLayerFilter { bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override { int l = (int)b.GetValue(); return a == L_STATIC ? l != 0 : a == L_DEBRIS ? l == 0 : l != 2; } };
struct OLP final : JPH::ObjectLayerPairFilter { bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override { if (a > b) std::swap(a, b); if (a == L_STATIC) return b != L_STATIC; if (a == L_DEBRIS || b == L_DEBRIS) return false; if (b == L_RAGDOLL) return a != L_RAGDOLL; return true; } };
struct Physics {
    Physics(); ~Physics(); BPI bpi; OBP obp; OLP olp; std::unique_ptr<JPH::TempAllocatorImpl> tmp; std::unique_ptr<JPH::JobSystemThreadPool> jobs; int jobThreads = 0; JPH::PhysicsSystem sys;
    void step(World& w, float dt); void cushion(World& w, float h); void remove(uint32_t id); mat4 xf(uint32_t id);
};
void ragdollUpdate(World& w, float dt); void ragdollSync(World& w); void jointUpdate(World& w); void jointSync(World& w);
}
