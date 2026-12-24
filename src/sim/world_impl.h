#pragma once
// Private to src/sim: Jolt side of SimWorld.
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <map>
#include <unordered_map>
#include "sim/combat.h"
#include "sim/pose.h"
#include "sim/world.h"

inline JPH::Vec3 J(Vector3 v) { return {v.x, v.y, v.z}; }
inline JPH::Quat J(Quaternion q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
inline Vector3 R(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline Quaternion R(JPH::Quat q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

namespace Layer {
enum : JPH::ObjectLayer { STATIC, BODY, DEBRIS, WEAPON, COUNT };  // WEAPON = held; loose weapons are DEBRIS
}

struct SimWorld::Impl {
    struct PieceBody { JPH::BodyID body; Vector3 com; uint32_t group; };
    struct Joint { uint32_t a, b; PartId child; Vector3 la, lb; JPH::Ref<JPH::Constraint> c; };  // anchors part-local
    struct Act { ActorSim s; JPH::Ref<JPH::CharacterVirtual> ch; };
    struct Weap { JPH::BodyID body; Vector3 com; JPH::Ref<JPH::Constraint> grip; float whoosh = 0; };

    SimWorld& w;
    std::unique_ptr<JPH::TempAllocator> temp;
    std::unique_ptr<JPH::JobSystem> jobs;
    std::unique_ptr<JPH::PhysicsSystem> phys;
    JPH::Ref<JPH::GroupFilter> filter;
    JPH::CharacterVsCharacterCollisionSimple charCol;
    std::vector<JPH::BodyID> statics;
    std::shared_ptr<const ArenaDef> arena;
    std::unordered_map<uint32_t, PieceBody> pb;
    std::vector<Joint> joints;
    std::map<uint16_t, Act> acts;
    std::unordered_map<uint32_t, Weap> wb;
    CombatPtr combat;
    uint32_t nextId = 1, nextGroup = 1u << 20;
    uint16_t nextActor = 1;

    explicit Impl(SimWorld& w);
    ~Impl();
    JPH::BodyInterface& bi() { return phys->GetBodyInterfaceNoLock(); }
    void makePieceBody(Piece& p, Vector3 vel, Vector3 ang, uint32_t group);
    void removePieceBody(uint32_t id);
    void addJoint(uint32_t a, uint32_t b, PartId child, Vector3 la, Vector3 lb);
    void refreshAttachment(uint16_t actor);
    void makeWeaponBody(WeaponEntity& e, bool held);
    void control(float dt);
    void drive(float dt);
    void sync();
};
