#include "sim/pose.h"

namespace {
// Rotation that points local -Y along `down` with local +Z near `front`.
Quaternion limbRot(Vector3 down, Vector3 front) {
    Vector3 y = Vector3Negate(normalize(down));
    return quatFromUpSide(y, cross(y, front));
}
// Two-bone IK; returns the middle joint. `bend` is the direction the joint should point.
Vector3 ikMid(Vector3 a, Vector3& c, float l1, float l2, Vector3 bend) {
    Vector3 ac = c - a;
    float d = std::clamp(length(ac), fabsf(l1 - l2) + 0.01f, l1 + l2 - 0.002f);
    Vector3 u = normalize(ac, {0, -1, 0});
    c = a + u * d;
    float x = (l1 * l1 - l2 * l2 + d * d) / (2 * d), h = sqrtf(std::max(0.0f, l1 * l1 - x * x));
    Vector3 b = normalize(bend - u * dot(bend, u), {0, 0, 1});
    return a + u * x + b * h;
}
}  // namespace

Xform weaponTarget(const PoseInput& in, int hand) {
    const Actor& a = *in.a;
    const WeaponEntity* we = hand ? in.left : in.right;
    const WeaponDef& def = weaponDef(we ? we->def : 0);
    float s = a.body.height / 1.8f;
    Vector3 f = yawForward(a.yaw), r = yawRight(a.yaw), up{0, 1, 0};
    Vector3 chest = in.feet + up * (1.32f * s);
    float mx = a.blade.x, my = a.blade.y;
    if (def.cls == WC_SHIELD) {
        bool block = in.s->intent.buttons & B_BLOCK;
        Vector3 p = chest + f * (block ? .42f : .28f) * s + r * (block ? -.08f : -.34f) * s + up * (block ? .05f : -.12f) * s;
        return {p, quatFromUpSide(up, r)};
    }
    if (def.cls == WC_BOW || def.cls == WC_CROSSBOW) {
        Vector3 aim = normalize(f * cosf(a.pitch) + up * sinf(a.pitch));
        Vector3 side = cross(aim, up);
        return {chest + aim * .5f * s + up * .12f * s, quatFromUpSide(cross(side, aim), aim)};
    }
    bool thrust = in.s->intent.buttons & B_THRUST;
    float side = hand ? -.12f : def.twoHanded ? .02f : .12f;
    Vector3 grip = chest + r * (side + mx * .42f) * s + up * (my * .38f - .08f) * s + f * (.34f + .12f * (1 - fabsf(mx))) * s;
    Vector3 dir = f * .55f + r * mx * 1.35f + up * (my * 1.25f + .35f);
    if (thrust) { grip = chest + f * .62f * s + r * (side + mx * .1f) * s; dir = f + up * a.pitch + r * mx * .25f; }
    dir = normalize(dir);
    // Edge follows the way the tip travels
    Vector3 tipVel = we ? we->vel + cross(we->angVel, dir * def.length) : Vector3{};
    Vector3 edge = tipVel - dir * dot(tipVel, dir);
    Vector3 cur = we ? we->x.dir({1, 0, 0}) : r;
    if (length(edge) < 1.5f) edge = cur;
    else if (dot(edge, cur) < 0) edge = Vector3Negate(edge);  // both edges are fine
    return {grip, quatFromUpSide(dir, edge)};
}

void computePose(const PoseInput& in, Xform out[PART_COUNT]) {
    const Actor& a = *in.a; const ActorSim& s = *in.s;
    const float k = a.body.height / 1.8f, w = k * a.body.bulk;
    const Vector3 f = yawForward(a.yaw), r = yawRight(a.yaw), up{0, 1, 0};
    PartInfo I[PART_COUNT];
    for (int p = 0; p < PART_COUNT; p++) I[p] = partInfo(a.body, (PartId)p);

    float speed = length(Vector3{in.moveVel.x, 0, in.moveVel.z}), run = saturate(speed / 5);
    float crouch = (.05f + .03f * run + fabsf(sinf(s.gait)) * .02f * run) * k;
    float twist = -a.blade.x * .45f;                        // +yaw turns toward +X which is the character's left
    Quaternion qy = quatYaw(a.yaw), qp = quatYaw(a.yaw + twist * .3f), qb = quatYaw(a.yaw + twist * .7f), qc = quatYaw(a.yaw + twist);
    Vector3 lean = in.moveVel * .015f;
    // torso chain
    Vector3 hip = in.feet + up * (I[P_PELVIS].centre.y - crouch) ;
    out[P_PELVIS] = {hip, qp};
    auto chain = [&](PartId p, Quaternion q) {
        PartId pa = I[p].parent;
        Vector3 j = out[pa].apply(I[p].joint - I[pa].centre);
        out[p] = {j + Vector3RotateByQuaternion(I[p].centre - I[p].joint, q), q};
    };
    Quaternion tilt = QuaternionFromAxisAngle(normalize(cross(up, lean), r), std::min(length(lean) * 1.6f + .06f * run, .3f));
    chain(P_BELLY, QuaternionMultiply(tilt, qb));
    chain(P_CHEST, QuaternionMultiply(tilt, qc));
    chain(P_HEAD, QuaternionMultiply(qy, QuaternionFromAxisAngle({1, 0, 0}, -a.pitch * .6f)));

    // legs
    Vector3 md = normalize(Vector3{in.moveVel.x, 0, in.moveVel.z}, f);
    for (int side = 0; side < 2; side++) {
        PartId th = side ? P_THIGH_R : P_THIGH_L, sh = side ? P_SHIN_R : P_SHIN_L, ft = side ? P_FOOT_R : P_FOOT_L;
        float ph = s.gait + (side ? PI : 0);
        Vector3 ankle = in.feet + r * (side ? 1.f : -1.f) * .12f * w + up * I[ft].joint.y;
        ankle += f * ((side ? -.10f : .12f) * (1 - run)) * k;       // fighting stance when still
        ankle += md * (sinf(ph) * .38f * run * k) + up * (std::max(0.f, cosf(ph)) * .16f * run * k);
        Vector3 hj = out[P_PELVIS].apply(I[th].joint - I[P_PELVIS].centre);
        float l1 = I[th].joint.y - I[sh].joint.y, l2 = I[sh].joint.y - I[ft].joint.y;
        Vector3 knee = ikMid(hj, ankle, l1, l2, f);
        Quaternion q1 = limbRot(knee - hj, f), q2 = limbRot(ankle - knee, f);
        out[th] = {hj + Vector3RotateByQuaternion(I[th].centre - I[th].joint, q1), q1};
        out[sh] = {knee + Vector3RotateByQuaternion(I[sh].centre - I[sh].joint, q2), q2};
        out[ft] = {ankle + Vector3RotateByQuaternion(I[ft].centre - I[ft].joint, qy), qy};
    }
    // arms: hands stay on the real weapon, not on where it wants to be
    for (int side = 0; side < 2; side++) {
        PartId ua = side ? P_UARM_R : P_UARM_L, la = side ? P_LARM_R : P_LARM_L, ha = side ? P_HAND_R : P_HAND_L;
        Vector3 sj = out[P_CHEST].apply(I[ua].joint - I[P_CHEST].centre);
        const WeaponEntity* we = side ? in.right : in.left;
        Vector3 hand = sj + f * .30f * k + up * -.22f * k + r * (side ? .02f : -.02f), hdir = f;
        if (we) { hand = we->x.pos; hdir = normalize(hand - sj + f * .3f); }
        else if (!side && in.right && weaponDef(in.right->def).twoHanded) { hand = in.right->x.apply({0, -.20f, 0}); hdir = normalize(hand - sj); }
        float handLen = I[ha].joint.y - I[ha].centre.y;
        Vector3 wrist = hand - hdir * handLen;
        float l1 = I[ua].joint.y - I[la].joint.y, l2 = I[la].joint.y - I[ha].joint.y;
        Vector3 elbow = ikMid(sj, wrist, l1, l2, up * -1.f + r * (side ? .5f : -.5f) - f * .3f);
        Quaternion q1 = limbRot(elbow - sj, f), q2 = limbRot(wrist - elbow, f + up), q3 = limbRot(hdir, up);
        out[ua] = {sj + Vector3RotateByQuaternion(I[ua].centre - I[ua].joint, q1), q1};
        out[la] = {elbow + Vector3RotateByQuaternion(I[la].centre - I[la].joint, q2), q2};
        out[ha] = {wrist + Vector3RotateByQuaternion(I[ha].centre - I[ha].joint, q3), q3};
    }
}
