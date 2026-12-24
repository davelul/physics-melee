#include "sim/world_impl.h"
#include <mutex>
using namespace JPH;

namespace {
namespace BP { constexpr BroadPhaseLayer STATIC(0), MOVING(1); }
struct BPLayers final : BroadPhaseLayerInterface {
    uint GetNumBroadPhaseLayers() const override { return 2; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer l) const override { return l == Layer::STATIC ? BP::STATIC : BP::MOVING; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer) const override { return ""; }
#endif
} bpLayers;
struct ObjVsBp final : ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(ObjectLayer a, BroadPhaseLayer b) const override { return a != Layer::STATIC || b == BP::MOVING; }
} objVsBp;
struct ObjPair final : ObjectLayerPairFilter {
    bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override {
        if (a > b) std::swap(a, b);
        if (a == Layer::STATIC) return b != Layer::STATIC;
        // held weapons only touch the scenery here: flesh is handled by combat.cpp, other blades and shields by contact.cpp
        if (a == Layer::WEAPON || b == Layer::WEAPON) return a == Layer::PROP || b == Layer::PROP;
        return true;
    }
} objPair;
struct SameGroupFilter final : GroupFilter {
    bool CanCollide(const CollisionGroup& a, const CollisionGroup& b) const override { return a.GetGroupID() != b.GetGroupID(); }
};
struct StaticOnly final : ObjectLayerFilter { bool ShouldCollide(ObjectLayer l) const override { return l == Layer::STATIC; } } staticOnly;

RefConst<Shape> hullOf(const CpuMesh& m, Vector3 fallbackHalf) {
    Array<Vec3> pts;
    for (auto& v : m.v) pts.push_back(J(v.p));
    ConvexHullShapeSettings s(pts, 0.004f);
    s.mHullTolerance = 0.004f;
    auto r = s.Create();
    if (r.IsValid()) return r.Get();
    Vector3 lo, hi; m.bounds(lo, hi);
    Vector3 h = Vector3Max((hi - lo) * .5f, {.01f, .01f, .01f});
    return RotatedTranslatedShapeSettings(J((lo + hi) * .5f), Quat::sIdentity(), new BoxShape(J(h), 0.004f)).Create().Get();
}
// Anatomical limits. Hinges are a cone that is wide around X only, centred on the middle of the bend.
struct Limit { float bend, spread, twist, centre; };   // half angles; centre = rotation of the child about X
Limit limitOf(PartId p) {
    const float D = DEG2RAD;
    switch (p) {
        case P_BELLY: return {32 * D, 22 * D, 32 * D, 0};
        case P_CHEST: return {30 * D, 20 * D, 34 * D, 0};
        case P_HEAD: return {42 * D, 32 * D, 65 * D, 0};
        case P_UARM_L: case P_UARM_R: return {112 * D, 100 * D, 118 * D, -62 * D};
        case P_LARM_L: case P_LARM_R: return {74 * D, 5 * D, 88 * D, -72 * D};
        case P_HAND_L: case P_HAND_R: return {72 * D, 62 * D, 85 * D, 0};
        case P_THIGH_L: case P_THIGH_R: return {74 * D, 42 * D, 45 * D, -46 * D};
        case P_SHIN_L: case P_SHIN_R: return {72 * D, 4 * D, 12 * D, 70 * D};
        case P_FOOT_L: case P_FOOT_R: return {52 * D, 16 * D, 16 * D, 12 * D};
        default: return {30 * D, 30 * D, 30 * D, 0};
    }
}
}  // namespace

SimWorld::Impl::Impl(SimWorld& w) : w(w) {
    static std::once_flag once;
    std::call_once(once, [] { RegisterDefaultAllocator(); Factory::sInstance = new Factory(); RegisterTypes(); });
    temp = std::make_unique<TempAllocatorImplWithMallocFallback>(16 * 1024 * 1024);
#ifdef __EMSCRIPTEN__      // one thread
    jobs = std::make_unique<JobSystemSingleThreaded>(cMaxPhysicsJobs);
#else
    jobs = std::make_unique<JobSystemThreadPool>(cMaxPhysicsJobs, cMaxPhysicsBarriers, 2);
#endif
    phys = std::make_unique<PhysicsSystem>();
    phys->Init(4096, 0, 8192, 4096, bpLayers, objVsBp, objPair);
    phys->SetGravity(Vec3(0, -11, 0));
    phys->SetContactListener(&listener);
    filter = new SameGroupFilter();
    combat = makeCombat();
}
SimWorld::Impl::~Impl() = default;
SimWorld::SimWorld() : im(std::make_unique<Impl>(*this)) {}
SimWorld::~SimWorld() = default;

// ------------------------------------------------------------------------------- arena
void SimWorld::loadArena(uint16_t id, uint32_t seed) {
    while (!st.actors.empty()) removeActor(st.actors.back().id);
    while (!st.pieces.empty()) removePiece(st.pieces.back().id);
    while (!st.weapons.empty()) removeWeapon(st.weapons.back().id);
    st.projectiles.clear(); st.props.clear(); st.pickups.clear();
    im->clearProps(); im->crossings.clear(); im->thud.clear();
    for (auto b : im->statics) { im->bi().RemoveBody(b); im->bi().DestroyBody(b); }
    im->statics.clear();
    im->combat = makeCombat();
    im->arena = buildArena(id, seed);
    st.run.arena = id;
    st.props = im->arena->props;
    for (auto& c : im->arena->colliders) {
        RefConst<Shape> sh;
        if (c.shape == ArenaCollider::BOX) sh = new BoxShape(J(c.half), 0.01f);
        else if (c.shape == ArenaCollider::CYLINDER) sh = new CylinderShape(c.half.y, c.half.x, 0.01f);
        else {
            TriangleList tl;
            for (size_t k = 0; k + 2 < c.mesh->i.size(); k += 3) {
                auto f = [&](int o) { Vector3 p = c.mesh->v[c.mesh->i[k + o]].p; return Float3(p.x, p.y, p.z); };
                tl.push_back(Triangle(f(0), f(1), f(2)));
            }
            sh = MeshShapeSettings(tl).Create().Get();
        }
        BodyCreationSettings bs(sh, J(c.x.pos), J(c.x.rot), EMotionType::Static, Layer::STATIC);
        bs.mFriction = 0.8f;
        im->statics.push_back(im->bi().CreateAndAddBody(bs, EActivation::DontActivate));
    }
    im->loadProps();
    im->phys->OptimizeBroadPhase();
}
const ArenaDef* SimWorld::arena() const { return im->arena.get(); }

// ------------------------------------------------------------------------------- pieces & joints
void SimWorld::Impl::makePieceBody(Piece& p, Vector3 vel, Vector3 ang, uint32_t group) {
    const BodyDef body = w.st.actor(p.actor) ? w.st.actor(p.actor)->body : BodyDef{};
    PartInfo pi = partInfo(body, p.part);
    auto sh = hullOf(*p.flesh, pi.half);
    BodyCreationSettings bs(sh, J(p.x.pos), J(p.x.rot), EMotionType::Dynamic, p.attached ? Layer::BODY : Layer::DEBRIS);
    bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    float frac = saturate(p.flesh->volume() / std::max(1e-6f, buildFlesh(body, p.part)->volume()));
    bs.mMassPropertiesOverride.mMass = std::max(0.05f, pi.mass * frac);
    bs.mCollisionGroup = CollisionGroup(filter, group, 0);
    bs.mFriction = 0.9f; bs.mRestitution = 0.05f; bs.mAngularDamping = 0.6f; bs.mLinearDamping = 0.1f;
    bs.mMaxAngularVelocity = 40; bs.mMaxLinearVelocity = 40; bs.mLinearVelocity = J(vel); bs.mAngularVelocity = J(ang);
    bs.mNumVelocityStepsOverride = 8; bs.mUserData = p.id;
    pb[p.id] = {bi().CreateAndAddBody(bs, EActivation::Activate), R(sh->GetCenterOfMass()), group};
}
void SimWorld::Impl::removePieceBody(uint32_t id) {
    std::erase_if(joints, [&](Joint& j) {
        if (j.a != id && j.b != id) return false;
        phys->RemoveConstraint(j.c); return true;
    });
    for (auto& [wid, x] : wb) if (x.grip && x.gripPiece == id) { phys->RemoveConstraint(x.grip); x.grip = nullptr; x.gripPiece = 0; }
    if (auto it = pb.find(id); it != pb.end()) { bi().RemoveBody(it->second.body); bi().DestroyBody(it->second.body); pb.erase(it); }
}
void SimWorld::Impl::addJoint(uint32_t a, uint32_t b, PartId child, Vector3 la, Vector3 lb) {
    const Limit lim = limitOf(child);
    SwingTwistConstraintSettings s;
    s.mSpace = EConstraintSpace::LocalToBodyCOM;
    s.mPosition1 = J(la - pb[a].com); s.mPosition2 = J(lb - pb[b].com);
    s.mTwistAxis2 = -Vec3::sAxisY(); s.mTwistAxis1 = Quat::sRotation(Vec3::sAxisX(), lim.centre) * -Vec3::sAxisY();
    s.mPlaneAxis1 = s.mPlaneAxis2 = Vec3::sAxisX();
    s.mNormalHalfConeAngle = lim.bend; s.mPlaneHalfConeAngle = lim.spread;     // normal cone = rotation about the plane axis (X)
    s.mTwistMinAngle = -lim.twist; s.mTwistMaxAngle = lim.twist;
    s.mMaxFrictionTorque = child == P_UARM_L || child == P_UARM_R || child == P_THIGH_L || child == P_THIGH_R || child <= P_HEAD ? 4.f : 1.5f;
    BodyID ids[2] = {pb[a].body, pb[b].body};
    BodyLockMultiWrite lock(phys->GetBodyLockInterfaceNoLock(), ids, 2);
    Joint j{a, b, child, la, lb, s.Create(*lock.GetBody(0), *lock.GetBody(1))};
    phys->AddConstraint(j.c);
    joints.push_back(j);
}
// Anatomical limits only bind limp joints. A muscle-driven pose is already anatomical, and a limit would fight it.
void SimWorld::Impl::limitJoints() {
    std::unordered_map<uint32_t, bool> limp;
    for (auto& p : w.st.pieces) {
        const Actor* a = p.attached ? w.st.actor(p.actor) : nullptr;
        auto it = a ? acts.find(a->id) : acts.end();
        bool l = limp[p.id] = it == acts.end() || !it->second.hasTarget || it->second.s.strength[p.part] < .3f;
        // muscles place the feet, not friction: a grippy heel would lock a foot that comes down askew
        if (auto b = pb.find(p.id); b != pb.end() && b->second.slick == l) { b->second.slick = !l; bi().SetFriction(b->second.body, l ? .9f : .12f); }
    }
    for (auto& j : joints) {
        bool want = limp[j.a] || limp[j.b];
        if (want == j.limited) continue;
        j.limited = want;
        auto* c = static_cast<SwingTwistConstraint*>(j.c.GetPtr()); const Limit l = limitOf(j.child);
        c->SetNormalHalfConeAngle(want ? l.bend : JPH_PI); c->SetPlaneHalfConeAngle(want ? l.spread : JPH_PI);
        c->SetTwistMinAngle(want ? -l.twist : -JPH_PI); c->SetTwistMaxAngle(want ? l.twist : JPH_PI);
        c->SetMaxFrictionTorque(want ? (j.child <= P_HEAD || j.child == P_UARM_L || j.child == P_UARM_R || j.child == P_THIGH_L || j.child == P_THIGH_R ? 4.f : 1.5f) : 0.f);
    }
}
// Flood-fill joints from the chest: whatever cannot be reached has come off.
void SimWorld::Impl::refreshAttachment(uint16_t actor) {
    Actor* a = w.st.actor(actor);
    if (!a) return;
    std::unordered_map<uint32_t, uint32_t> comp;  // piece -> root
    auto flood = [&](uint32_t root) {
        std::vector<uint32_t> q{root}; comp[root] = root;
        while (!q.empty()) {
            uint32_t c = q.back(); q.pop_back();
            for (auto& j : joints) {
                uint32_t o = j.a == c ? j.b : j.b == c ? j.a : 0;
                if (o && !comp.count(o)) { comp[o] = root; q.push_back(o); }
            }
        }
    };
    uint32_t core = a->piece[P_CHEST];
    if (core) flood(core);
    uint32_t before[PART_COUNT];
    std::copy(a->piece, a->piece + PART_COUNT, before);
    std::fill(a->piece, a->piece + PART_COUNT, 0u);
    for (auto& p : w.st.pieces) {
        if (p.actor != actor) continue;
        if (comp.count(p.id) && comp[p.id] == core && core) {
            p.attached = true;
            if (!a->piece[p.part] || p.id == before[p.part]) a->piece[p.part] = p.id;
            continue;
        }
        bool was = p.attached;
        if (!comp.count(p.id)) flood(p.id);
        p.attached = false;
        if (!was) continue;
        uint32_t root = comp[p.id];   // loose chunk shares one group so it does not fight itself
        auto& b = pb[p.id];
        b.group = nextGroup + root;
        bi().SetCollisionGroup(b.body, CollisionGroup(filter, b.group, 0));
        bi().SetObjectLayer(b.body, Layer::DEBRIS);
        if (before[p.part] == p.id || root == p.id)
            w.emit({EV_DISMEMBER, M_NONE, (int16_t)p.part, actor, root, p.x.pos, {}, {}, 1});
    }
    for (int h = 0; h < 2; h++) {   // weapon follows its hand down
        PartId hp = h ? P_HAND_L : P_HAND_R;
        uint32_t wid = a->weapon[h];
        if (!wid || a->piece[hp]) continue;
        w.drop(actor, h);
        Piece* hand = w.st.piece(before[hp]); WeaponEntity* e = w.st.weapon(wid);
        if (!hand || !e || length(hand->x.pos - e->x.pos) > .25f) continue;
        gripWith(*e, hand->id);                      // the fingers have not let go yet
    }
    for (int p = 0; p < PART_COUNT; p++) if (!a->piece[p]) a->disabledParts |= 1u << p;
}

// Ties a weapon to a hand that no longer steers it: severed, or on a fighter who has been knocked over.
void SimWorld::Impl::gripWith(WeaponEntity& e, uint32_t hand) {
    Weap& wp = wb[e.id]; auto hb = pb.find(hand);
    releaseGrip(e);
    if (hb == pb.end()) return;
    FixedConstraintSettings fs; fs.mAutoDetectPoint = true;
    BodyID ids[2] = {hb->second.body, wp.body};
    BodyLockMultiWrite lock(phys->GetBodyLockInterfaceNoLock(), ids, 2);
    if (!lock.GetBody(0) || !lock.GetBody(1)) return;
    wp.grip = fs.Create(*lock.GetBody(0), *lock.GetBody(1)); wp.gripPiece = hand;
    phys->AddConstraint(wp.grip);
    lock.GetBody(1)->SetCollisionGroup(CollisionGroup(filter, hb->second.group, 0));
    lock.GetBody(1)->GetMotionProperties()->SetGravityFactor(1);
}
void SimWorld::Impl::releaseGrip(WeaponEntity& e) {
    Weap& wp = wb[e.id];
    if (wp.grip) phys->RemoveConstraint(wp.grip);
    wp.grip = nullptr; wp.gripPiece = 0;
    if (e.holder) bi().SetGravityFactor(wp.body, 0);
}

uint16_t SimWorld::spawnActor(const BodyDef& body, Team team, Vector3 pos, float yaw, const uint16_t armor[PART_COUNT]) {
    Actor a;
    a.id = im->nextActor++; a.body = body; a.team = team; a.pos = pos; a.yaw = yaw;
    Xform root{pos, quatYaw(yaw)};
    st.actors.push_back(a);
    for (int k = 0; k < PART_COUNT; k++) {
        Piece p;
        PartInfo pi = partInfo(body, (PartId)k);
        p.id = im->nextId++; p.actor = a.id; p.part = (PartId)k;
        p.x = p.prevX = root.mul({pi.centre, {0, 0, 0, 1}});
        p.armor = armor ? armor[k] : 0;
        p.armorHp = p.armor ? 1.f : 0.f;
        rebuildPieceMeshes(body, p);
        if (!p.armorMesh) p.armor = 0, p.armorHp = 0;
        im->makePieceBody(p, {}, {}, a.id);
        st.actors.back().piece[k] = p.id;
        st.pieces.push_back(std::move(p));
    }
    for (int k = 0; k < PART_COUNT; k++) {
        PartInfo pi = partInfo(body, (PartId)k);
        if (pi.parent == P_NONE) continue;
        PartInfo pp = partInfo(body, pi.parent);
        im->addJoint(st.actors.back().piece[pi.parent], st.actors.back().piece[k], (PartId)k, pi.joint - pp.centre, pi.joint - pi.centre);
    }
    auto& act = im->acts[a.id];
    std::fill(act.s.strength, act.s.strength + PART_COUNT, 1.f);
    act.s.intent.yaw = yaw;
    float r = std::min(.25f * body.bulk, .42f), h = body.height;
    CharacterVirtualSettings cs;
    act.tall = RotatedTranslatedShapeSettings(Vec3(0, h * .5f, 0), Quat::sIdentity(), new CapsuleShape(std::max(.05f, h * .5f - r), r)).Create().Get();
    act.flat = RotatedTranslatedShapeSettings(Vec3(0, r * .8f, 0), Quat::sIdentity(), new SphereShape(r * .8f)).Create().Get();
    cs.mShape = act.tall; cs.mMass = 80; cs.mMaxStrength = 260;
    cs.mMaxSlopeAngle = DegreesToRadians(50);
    cs.mSupportingVolume = Plane(Vec3::sAxisY(), -r);
    act.ch = new CharacterVirtual(&cs, J(pos), Quat::sIdentity(), 0, im->phys.get());
    act.ch->SetCharacterVsCharacterCollision(&im->charCol);
    im->charCol.Add(act.ch); act.solid = true;
    return a.id;
}
void SimWorld::removePiece(uint32_t id) {
    im->removePieceBody(id);
    std::erase_if(st.pieces, [&](Piece& p) { return p.id == id; });
    for (auto& pr : st.projectiles) if (pr.stuckPiece == id) pr.age = 1e9f;
}
void SimWorld::removeActor(uint16_t id) {
    Actor* a = st.actor(id);
    if (!a) return;
    for (auto wid : a->weapon) if (wid) removeWeapon(wid);
    std::vector<uint32_t> ids;
    for (auto& p : st.pieces) if (p.actor == id) ids.push_back(p.id);
    for (auto i : ids) removePiece(i);
    if (auto it = im->acts.find(id); it != im->acts.end()) { if (it->second.solid) im->charCol.Remove(it->second.ch); im->acts.erase(it); }
    std::erase_if(st.actors, [&](Actor& x) { return x.id == id; });
    for (auto& s : st.run.players) if (s.actor == id) s.actor = 0;
}
void SimWorld::setArmor(uint16_t actor, PartId part, uint16_t def) {
    Actor* a = st.actor(actor);
    Piece* p = a ? st.piece(a->piece[part]) : nullptr;
    if (!p) return;
    p->armor = def; p->armorHp = def ? 1.f : 0.f; p->dents.clear();
    rebuildPieceMeshes(a->body, *p);
    if (!p->armorMesh) p->armor = 0, p->armorHp = 0;
}

uint32_t SimWorld::splitPiece(uint32_t id, Vector3 n, float d) {
    Piece* p = st.piece(id);
    if (!p || !p->flesh) return 0;
    n = normalize(n);
    SplitResult f = splitMesh(*p->flesh, n, d, SURF_CAP);
    if (!f.split) return 0;
    float vb = f.below.volume(), va = f.above.volume();
    if (std::min(vb, va) < 4e-6f) return 0;    // under 4 ml: not worth a body
    const auto old = im->pb.at(id);
    Vector3 vel = R(im->bi().GetLinearVelocity(old.body)), ang = R(im->bi().GetAngularVelocity(old.body));
    Vector3 wn = p->x.dir(n), wp = p->x.apply(f.below.centroid());

    // The side holding the joint toward the chest keeps the old id.
    bool above = va > vb;
    if (p->part != P_CHEST) {
        for (auto& j : im->joints) {
            if (j.a != id && j.b != id) continue;
            PartId other = st.piece(j.a == id ? j.b : j.a)->part;
            bool toward = p->part == P_PELVIS ? other == P_BELLY : p->part == P_BELLY ? other == P_CHEST : j.b == id;
            if (toward) above = dot(j.a == id ? j.la : j.lb, n) > d;
        }
    }
    CpuMesh keep = above ? std::move(f.above) : std::move(f.below), off = above ? std::move(f.below) : std::move(f.above);
    CutPlane cKeep = above ? CutPlane{Vector3Negate(n), -d} : CutPlane{n, d}, cOff = {Vector3Negate(cKeep.n), -cKeep.d};
    std::shared_ptr<const CpuMesh> ak, ao;
    if (p->armorMesh) {
        auto as = splitMesh(*p->armorMesh, cKeep.n, cKeep.d, SURF_METAL_CAP);
        if (!as.below.empty()) ak = std::make_shared<CpuMesh>(std::move(as.below));
        if (!as.above.empty()) ao = std::make_shared<CpuMesh>(std::move(as.above));
    }
    Piece q = *p;
    q.id = im->nextId++;
    auto setup = [&](Piece& x, CpuMesh&& m, std::shared_ptr<const CpuMesh> arm, CutPlane c) {
        x.flesh = std::make_shared<CpuMesh>(std::move(m)); x.armorMesh = std::move(arm);
        if (!x.armorMesh) x.armor = 0, x.armorHp = 0;
        x.cuts.push_back(c); x.meshRev++; x.bloody = std::min(1.f, x.bloody + .3f);
    };
    setup(*p, std::move(keep), ak, cKeep);
    setup(q, std::move(off), ao, cOff);
    // Joints follow the side their anchor is on
    std::vector<Impl::Joint> mine;
    for (auto& j : im->joints) if (j.a == id || j.b == id) mine.push_back(j);
    im->removePieceBody(id);
    Vector3 push = p->x.dir(cKeep.n) * .5f;
    im->makePieceBody(*p, vel, ang, old.group);
    im->makePieceBody(q, vel + push, ang, old.group);
    uint16_t actor = p->actor;
    uint32_t nid = q.id;
    st.pieces.push_back(std::move(q));
    for (auto& j : mine) {
        Vector3 l = j.a == id ? j.la : j.lb;
        uint32_t t = dot(l, cKeep.n) <= cKeep.d ? id : nid;
        im->addJoint(j.a == id ? t : j.a, j.b == id ? t : j.b, j.child, j.la, j.lb);
    }
    for (auto& pr : st.projectiles)
        if (pr.stuckPiece == id && dot(pr.stuckLocal.pos, cKeep.n) > cKeep.d) pr.stuckPiece = nid;
    emit({EV_SPLIT, M_NONE, 0, id, nid, wp, vel, above ? Vector3Negate(wn) : wn, f.capArea});
    im->refreshAttachment(actor);
    // The off side is a chunk of the same part; if it stayed connected nothing else to do, otherwise give it a clean group.
    auto& nb = im->pb[nid];
    if (nb.group == old.group && !st.piece(nid)->attached) {
        nb.group = im->nextGroup + nid;
        im->bi().SetCollisionGroup(nb.body, CollisionGroup(im->filter, nb.group, 0));
    }
    return nid;
}
void SimWorld::addWound(uint32_t id, const Wound& wd) {
    if (Piece* p = st.piece(id)) {
        if (p->wounds.size() >= MAX_WOUNDS) p->wounds.erase(p->wounds.begin());
        p->wounds.push_back(wd); p->woundRev++;
    }
}
void SimWorld::addDent(uint32_t id, const Dent& d) {
    Piece* p = st.piece(id);
    if (!p || !p->armorMesh) return;
    p->dents.push_back(d);
    // From scratch, not on top of the last dent: network clients rebuild from the same list and must get the same mesh.
    auto flesh = p->flesh;
    const Actor* a = st.actor(p->actor);
    rebuildPieceMeshes(a ? a->body : BodyDef{}, *p);
    if (!p->flesh) p->flesh = flesh;
}
void SimWorld::shatterArmor(uint32_t id) {
    Piece* p = st.piece(id);
    if (!p || !p->armor) return;
    emit({EV_ARMOR_BREAK, armorDef(p->armor).mat, (int16_t)p->armor, id, 0, p->x.pos, p->vel, {}, 1});
    p->armor = 0; p->armorHp = 0; p->armorMesh = nullptr; p->meshRev++;   // the dents stay in the flesh
}

// ------------------------------------------------------------------------------- weapons
void SimWorld::Impl::makeWeaponBody(WeaponEntity& e, bool held) {
    auto it = wb.find(e.id);
    if (it != wb.end()) {
        if (it->second.grip) phys->RemoveConstraint(it->second.grip);
        bi().RemoveBody(it->second.body); bi().DestroyBody(it->second.body);
    }
    const WeaponDef& d = weaponDef(e.def);
    CpuMesh m = buildWeaponMesh(e.def);
    auto sh = hullOf(m, {.03f, d.length * .5f, .03f});
    BodyCreationSettings bs(sh, J(e.x.pos), J(e.x.rot), EMotionType::Dynamic, held ? Layer::WEAPON : Layer::DEBRIS);
    bs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    bs.mMassPropertiesOverride.mMass = std::max(.2f, d.mass);
    bs.mCollisionGroup = CollisionGroup(filter, held ? e.holder : nextGroup + e.id, 0);
    bs.mMotionQuality = EMotionQuality::LinearCast;
    bs.mGravityFactor = held ? 0.f : 1.f; bs.mFriction = .5f; bs.mRestitution = .25f; bs.mMaxAngularVelocity = 50;
    bs.mLinearVelocity = J(e.vel); bs.mAngularVelocity = J(e.angVel); bs.mUserData = e.id; bs.mAllowSleeping = !held;
    wb[e.id] = {bi().CreateAndAddBody(bs, EActivation::Activate), R(sh->GetCenterOfMass()), nullptr};
}
uint32_t SimWorld::spawnWeapon(uint16_t def, const Xform& x) {
    WeaponEntity e;
    e.id = im->nextId++; e.def = def; e.x = e.prevX = x;
    im->makeWeaponBody(e, false);
    st.weapons.push_back(e);
    return e.id;
}
void SimWorld::removeWeapon(uint32_t id) {
    if (auto it = im->wb.find(id); it != im->wb.end()) {
        if (it->second.grip) im->phys->RemoveConstraint(it->second.grip);
        im->bi().RemoveBody(it->second.body); im->bi().DestroyBody(it->second.body); im->wb.erase(it);
    }
    for (auto& a : st.actors) for (auto& h : a.weapon) if (h == id) h = 0;
    std::erase_if(st.weapons, [&](WeaponEntity& e) { return e.id == id; });
}
void SimWorld::equip(uint16_t actor, uint32_t weapon, int hand) {
    Actor* a = st.actor(actor); WeaponEntity* e = st.weapon(weapon);
    if (!a || !e || e->holder || a->partDisabled(hand ? P_HAND_L : P_HAND_R)) return;
    if (a->weapon[hand]) drop(actor, hand);
    a->weapon[hand] = weapon; e->holder = actor; e->hand = (uint8_t)hand;
    a->draw = 0;
    PoseInput in{a, &im->acts[actor].s, a->pos, {}, st.weapon(a->weapon[0]), st.weapon(a->weapon[1])};
    e->vel = e->angVel = {};
    e->x = e->prevX = weaponTarget(in, hand);
    im->makeWeaponBody(*e, true);
}
void SimWorld::drop(uint16_t actor, int hand) {
    Actor* a = st.actor(actor);
    if (!a || !a->weapon[hand]) return;
    WeaponEntity* e = st.weapon(a->weapon[hand]);
    a->weapon[hand] = 0;
    if (!e) return;
    e->holder = 0;
    im->makeWeaponBody(*e, false);
    a->draw = 0;
}
uint32_t SimWorld::spawnProjectile(uint16_t def, uint16_t owner, Vector3 pos, Vector3 vel) {
    Projectile p;
    p.id = im->nextId++; p.def = def; p.owner = owner; p.vel = vel;
    p.x = p.prevX = {pos, quatFromUpSide(vel, {0, 1, 0})};
    st.projectiles.push_back(p);
    return p.id;
}

// ------------------------------------------------------------------------------- services
void SimWorld::setIntent(uint16_t actor, const Intent& in) { if (auto* s = actorSim(actor)) s->intent = in; }
ActorSim* SimWorld::actorSim(uint16_t id) { auto it = im->acts.find(id); return it == im->acts.end() ? nullptr : &it->second.s; }
void SimWorld::impulse(uint32_t id, Vector3 pt, Vector3 imp) {
    auto it = im->pb.find(id);
    if (it == im->pb.end()) return;
    {   // a splinter must not leave like a bullet
        BodyLockRead l(im->phys->GetBodyLockInterfaceNoLock(), it->second.body);
        float dv = length(imp) * l.GetBody().GetMotionProperties()->GetInverseMass();
        im->bi().AddImpulse(it->second.body, J(dv > 14 ? imp * (14 / dv) : imp), J(pt));
    }
    // A living body answers: the struck part gives way for a moment and the whole fighter is moved a little.
    const Piece* p = st.piece(id); Actor* a = p && p->attached ? st.actor(p->actor) : nullptr;
    if (!a || !a->alive) return;
    float J_ = length(imp), m = partInfo(a->body, p->part).mass;
    if (J_ < .8f) return;
    weaken(a->id, p->part, std::max(.12f, 1 - .055f * J_ / sqrtf(m)));
    const bool trunk = p->part <= P_HEAD, leg = p->part >= P_THIGH_L;
    shove(a->id, imp * ((trunk ? .026f : leg ? .018f : .010f) * 74 / std::max(40.f, 74 * a->body.bulk * a->body.bulk * a->body.height / 1.8f)));
}
void SimWorld::shove(uint16_t id, Vector3 v) {
    auto it = im->acts.find(id); Actor* a = st.actor(id);
    if (it == im->acts.end() || !a || !a->alive) return;
    ActorSim& s = it->second.s;
    if (s.knock > 0) return;
    s.push += Vector3{v.x, 0, v.z};
    if (float l = length(s.push); l > 9) s.push = s.push * (9 / l);
    if (float l = length(s.push); l > 1.6f) s.stumble = std::max(s.stumble, std::min(.7f, (l - 1.2f) * .13f));
}
void SimWorld::weaponImpulse(uint32_t id, Vector3 pt, Vector3 imp) {
    auto it = im->wb.find(id);
    if (it == im->wb.end()) return;
    WeaponEntity* e = st.weapon(id);
    if (e && it->second.hasBall && length(pt - it->second.ball) < .18f) {      // the ball of a flail was hit
        it->second.ballVel += imp / std::max(.3f, weaponDef(e->def).mass * .6f); return;
    }
    im->bi().AddImpulse(it->second.body, J(imp), J(pt));
}
void SimWorld::scaleWeaponVelocity(uint32_t id, float lin, float ang) {
    auto it = im->wb.find(id);
    if (it == im->wb.end()) return;
    auto& bi = im->bi();
    bi.SetLinearAndAngularVelocity(it->second.body, bi.GetLinearVelocity(it->second.body) * lin, bi.GetAngularVelocity(it->second.body) * ang);
    it->second.ballVel = it->second.ballVel * lin;
    if (auto* e = st.weapon(id)) { e->vel = e->vel * lin; e->angVel = e->angVel * ang; }
}
void SimWorld::weaken(uint16_t actor, PartId part, float s) { if (auto* a = actorSim(actor)) a->strength[part] = std::min(a->strength[part], s); }
void SimWorld::knockdown(uint16_t actor, float sec) {
    auto it = im->acts.find(actor); Actor* a = st.actor(actor);
    if (it == im->acts.end() || !a) return;
    ActorSim& s = it->second.s;
    if ((a->status & ST_DOWN) && it->second.wasDown == false && s.crawl > .5f) return;   // already crawling with a hand on the wound
    if ((a->status & ST_DOWN) && it->second.downT > 1.1f) return;
    s.knock = std::max(s.knock, sec);
}
void SimWorld::setLimp(uint16_t actor) {
    auto it = im->acts.find(actor); Actor* a = st.actor(actor);
    if (it == im->acts.end() || !a) return;
    Impl::Act& c = it->second;
    const uint16_t legs = 1u << P_THIGH_L | 1u << P_SHIN_L | 1u << P_THIGH_R | 1u << P_SHIN_R | 1u << P_BELLY | 1u << P_PELVIS;
    if (!a->piece[P_HEAD] && c.s.knock <= 0 && c.s.crawl < .3f && c.s.rise > .9f && !(a->disabledParts & legs) && c.lastStand <= 0) {
        c.lastStand = im->rng.range(.6f, 1.5f); return;      // the body staggers on for a moment without its head
    }
    c.lastStand = 0; c.s.knock = 1e9f;
    drop(actor, 0); drop(actor, 1);
}
Vector3 SimWorld::pointVelocity(uint32_t id, Vector3 pt) const {
    auto it = im->pb.find(id);
    return it == im->pb.end() ? Vector3{} : R(im->bi().GetPointVelocity(it->second.body, J(pt)));
}
bool SimWorld::rayStatic(Vector3 a, Vector3 b, Vector3* hit, Vector3* nrm) const {
    RRayCast ray(J(a), J(b - a)); RayCastResult r;
    if (!im->phys->GetNarrowPhaseQueryNoLock().CastRay(ray, r, {}, staticOnly)) return false;
    Vector3 p = a + (b - a) * r.mFraction;
    if (hit) *hit = p;
    if (nrm) { BodyLockRead l(im->phys->GetBodyLockInterfaceNoLock(), r.mBodyID); if (l.Succeeded()) *nrm = R(l.GetBody().GetWorldSpaceSurfaceNormal(r.mSubShapeID2, J(p))); }
    return true;
}

// ------------------------------------------------------------------------------- tick
void SimWorld::Impl::sync() {
    for (auto& p : w.st.pieces) {
        auto& b = pb[p.id];
        p.prevX = p.x;
        p.x = {R(bi().GetPosition(b.body)), R(bi().GetRotation(b.body))};
        p.vel = R(bi().GetLinearVelocity(b.body)); p.angVel = R(bi().GetAngularVelocity(b.body));
        if (!p.attached) p.age += SIM_DT;
    }
    for (auto& e : w.st.weapons) {
        auto& b = wb[e.id];
        e.prevX = e.x;
        e.x = {R(bi().GetPosition(b.body)), R(bi().GetRotation(b.body))};
        e.vel = R(bi().GetLinearVelocity(b.body)); e.angVel = R(bi().GetAngularVelocity(b.body));
        const WeaponDef& d = weaponDef(e.def);
        float tip = e.holder ? length(e.vel + cross(e.angVel, e.x.dir({0, d.length - b.com.y, 0}))) : 0;
        if (tip > 9 && b.whoosh <= 0) { w.emit({EV_SWING, d.mat, 0, e.id, 0, e.x.apply({0, d.length, 0}), {}, {}, tip}); b.whoosh = .25f; }
        b.whoosh -= SIM_DT; b.age = e.holder ? 0 : b.age + SIM_DT;
    }
    for (auto& p : w.st.projectiles) {
        const Xform* on = nullptr;
        if (auto* q = w.st.piece(p.stuckPiece)) on = &q->x; else if (auto* e = w.st.weapon(p.stuckPiece)) on = &e->x;
        if (on) { p.prevX = p.x; p.x = on->mul(p.stuckLocal); }
    }
}
// Keeps the arena playable after a massacre: small, old and distant remains go first, whole corpses last.
void SimWorld::Impl::cleanup(float) {
    if (w.st.tick % 30) return;
    const size_t BUDGET = 250;
    auto away = [&](Vector3 p) { float d = 40; for (auto& a : w.st.actors) if (a.player >= 0) d = std::min(d, length(a.pos - p)); return d; };
    std::vector<uint32_t> fallen;
    for (auto& p : w.st.pieces) if (p.x.pos.y < -25 && !p.attached) fallen.push_back(p.id);
    for (auto id : fallen) w.removePiece(id);
    if (w.st.pieces.size() > BUDGET) {
        std::vector<std::pair<float, uint32_t>> v;
        for (auto& p : w.st.pieces) if (!p.attached && p.age > 3)
            v.push_back({p.age * .25f + away(p.x.pos) * 1.2f - 1500 * std::min(.02f, p.flesh ? p.flesh->volume() : 0.f), p.id});
        std::sort(v.rbegin(), v.rend());
        size_t over = std::min({w.st.pieces.size() - BUDGET, v.size(), (size_t)12});
        for (size_t k = 0; k < over; k++) w.removePiece(v[k].second);
        if (over == 0 || w.st.pieces.size() > BUDGET + 24) {
            // whole corpses go last, and only once nobody has use for them
            uint16_t worst = 0; float best = 14;
            for (auto& a : w.st.actors) if (!a.alive && a.player < 0 && acts[a.id].deadT > 8) { float q = acts[a.id].deadT + away(a.pos); if (q > best) { best = q; worst = a.id; } }
            if (worst) w.removeActor(worst);
        }
    }
    int loose = 0; for (auto& e : w.st.weapons) loose += !e.holder;
    while (loose-- > 26) {
        uint32_t id = 0; float best = 20;
        for (auto& e : w.st.weapons) if (!e.holder) { float q = wb[e.id].age + away(e.x.pos) * 2; if (q > best) { best = q; id = e.id; } }
        if (!id) break;
        w.removeWeapon(id);
    }
}
void SimWorld::step() {
    st.tick++; st.time += SIM_DT;
    im->control(SIM_DT);
    im->drive(SIM_DT);
    im->limitJoints();
    im->syncProps(SIM_DT, true);
    im->phys->Update(SIM_DT, 1, im->temp.get(), im->jobs.get());
    im->sync();
    im->syncProps(SIM_DT, false);
    im->flails(SIM_DT);
    im->clashes(SIM_DT);
    im->drainContacts(SIM_DT);
    combatStep(*im->combat, *this, SIM_DT);
    vitalsStep(*this, SIM_DT);
    im->cleanup(SIM_DT);
}
