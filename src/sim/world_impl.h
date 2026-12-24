#pragma once
// Private to src/sim: Jolt side of SimWorld.
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyActivationListener.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/GroupFilter.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>
#include <map>
#include <mutex>
#include <unordered_map>
#include "sim/combat.h"
#include "sim/pose.h"
#include "sim/world.h"

inline JPH::Vec3 J(Vector3 v) { return {v.x, v.y, v.z}; }
inline JPH::Quat J(Quaternion q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
inline Vector3 R(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline Quaternion R(JPH::Quat q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

namespace Layer {
// WEAPON = held; loose weapons are DEBRIS. PROP = barrels, cages, hazards: fighters are stopped by them.
enum : JPH::ObjectLayer { STATIC, BODY, DEBRIS, WEAPON, PROP, COUNT };
}

struct SimWorld::Impl {
    struct PieceBody { JPH::BodyID body; Vector3 com; uint32_t group; bool slick = false; };
    struct Joint { uint32_t a, b; PartId child; Vector3 la, lb; JPH::Ref<JPH::Constraint> c; bool limited = true; };  // anchors part-local
    struct Act {
        ActorSim s; JPH::Ref<JPH::CharacterVirtual> ch;
        JPH::RefConst<JPH::Shape> tall, flat; bool lying = false, solid = false;   // capsules; solid = blocks other fighters
        Vector3 hv{};                       // walking velocity (without knockback)
        Xform target[PART_COUNT]; bool hasTarget = false;
        float lastStand = 0, deadT = 0;     // headless stagger; seconds since death
        float punchHit[2]{};
        bool wasDown = false;               // was on the ground last tick
        float downT = 0;                    // seconds bleeding out
    };
    struct Weap {
        JPH::BodyID body; Vector3 com; JPH::Ref<JPH::Constraint> grip; float whoosh = 0;
        uint32_t gripPiece = 0;             // severed hand that still holds it
        float stun = 0, clashCd = 0, lost = 0, age = 0;
        Vector3 ball{}, ballVel{}; bool hasBall = false;
    };
    struct PropBody { JPH::BodyID body; Vector3 com; Xform home; bool kinematic; };
    struct Hit { uint32_t a, b; uint8_t la, lb; Vector3 pos, n; float speed; };   // b = 0: static world
    struct Listener final : JPH::ContactListener {
        std::mutex mx; std::vector<Hit> hits;
        void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override;
    };
    struct Crossing { float side; uint32_t tick; };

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
    std::unordered_map<uint32_t, PropBody> props;
    std::unordered_map<uint64_t, Crossing> crossings;    // which side of each other two blades are on
    std::unordered_map<uint32_t, float> thud;             // sound cooldown per body
    Listener listener;
    Rng rng{99};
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
    void gripWith(WeaponEntity& e, uint32_t handPiece);
    void releaseGrip(WeaponEntity& e);
    void syncProps(float dt, bool before);
    void loadProps();
    void clearProps();
    // control.cpp
    void control(float dt);
    void controlActor(Actor& a, Act& c, float dt);
    void stepFeet(Actor& a, Act& c, float dt);
    void actions(Actor& a, Act& c, float dt, uint16_t pressed);
    void aimAndShoot(Actor& a, Act& c, float dt, uint16_t pressed);
    void interact(Actor& a);
    void kickHits(Actor& a, Act& c);
    void punchHits(Actor& a, Act& c, float dt);
    void setCapsule(Actor& a, Act& c, bool solid, bool lying);
    void drive(float dt);
    void limitJoints();
    void driveWeapon(Actor& a, Act& c, WeaponEntity& e, const Xform& target, int hand, float dt);
    // contact.cpp
    void flails(float dt);
    void clashes(float dt);
    void drainContacts(float dt);
    void sync();
    void cleanup(float dt);
    float weaponStrength(const Actor& a, const ActorSim& s, int hand, const WeaponDef& d) const;
    bool aimRay(uint16_t self, Vector3 from, Vector3 to, Vector3* hit);
};
