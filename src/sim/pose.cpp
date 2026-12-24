#include "sim/mark.h"
#include "sim/pose.h"

namespace {
constexpr float D = DEG2RAD;
const Vector3 UP{0, 1, 0};

float smooth(float x) { x = saturate(x); return x * x * (3 - 2 * x); }
float mixf(float a, float b, float t) { return a + (b - a) * t; }
// Piecewise linear curve with eased segments.
float curve(float x, std::initializer_list<Vector2> k) {
    const Vector2* p = k.begin();
    for (const Vector2* q = p + 1; q != k.end(); p = q++)
        if (x < q->x) return mixf(p->y, q->y, smooth((x - p->x) / (q->x - p->x)));
    return p->y;
}
Quaternion rotX(float a) { return QuaternionFromAxisAngle({1, 0, 0}, a); }
Quaternion qm(Quaternion a, Quaternion b) { return QuaternionMultiply(a, b); }

// Rotation that points local -Y along `down` with local +Z near `front`.
Quaternion limbRot(Vector3 down, Vector3 front) {
    Vector3 y = Vector3Negate(normalize(down));
    return quatFromUpSide(y, cross(y, front));
}
// Two-bone IK; returns the middle joint. `bend` is the direction the joint should point.
Vector3 ikMid(Vector3 a, Vector3& c, float l1, float l2, Vector3 bend, Vector3* out = nullptr) {
    Vector3 ac = c - a;
    float d = std::clamp(length(ac), fabsf(l1 - l2) + 0.03f, (l1 + l2) * .995f);
    Vector3 u = normalize(ac, {0, -1, 0});
    c = a + u * d;
    float x = (l1 * l1 - l2 * l2 + d * d) / (2 * d), h = sqrtf(std::max(0.0f, l1 * l1 - x * x));
    Vector3 b = normalize(bend - u * dot(bend, u), {0, 0, 1});
    if (out) *out = b;
    return a + u * x + b * h;
}
// az = angle to the character's right, el = up.
Vector3 aimDir(float yaw, float az, float el) { return yawForward(yaw - az) * cosf(el) + UP * sinf(el); }

struct Torso { Xform pelvis, belly, chest, head; Vector3 shoulder[2]; float k, w; };   // shoulder [0]=right [1]=left like hands

// Pitches are forward bends in radians, heights in metres for a 1.8 m body.
struct Spine { float hip, back, pelvis, belly, chest, head; };
Spine mix(const Spine& a, const Spine& b, float t) {
    return {mixf(a.hip, b.hip, t), mixf(a.back, b.back, t), mixf(a.pelvis, b.pelvis, t), mixf(a.belly, b.belly, t), mixf(a.chest, b.chest, t), mixf(a.head, b.head, t)};
}
Spine risePose(float r, bool prone) {
    float p = prone ? curve(r, {{0, 86}, {.30f, 58}, {.62f, 46}, {1, 0}}) : curve(r, {{0, -82}, {.28f, -25}, {.60f, 48}, {1, 0}});
    float h = prone ? curve(r, {{0, .14f}, {.30f, .36f}, {.62f, .56f}, {1, .95f}}) : curve(r, {{0, .13f}, {.28f, .16f}, {.60f, .50f}, {1, .95f}});
    return {h, prone ? curve(r, {{0, .3f}, {.6f, .1f}, {1, 0}}) : curve(r, {{0, .1f}, {.6f, .12f}, {1, 0}}), p * D, p * .9f * D, p * .75f * D, p * .15f * D};
}

Torso computeTorso(const PoseInput& in) {
    const Actor& a = *in.a; const ActorSim& s = *in.s;
    Torso t; t.k = a.body.height / 1.8f; t.w = t.k * a.body.bulk;
    PartInfo ip = partInfo(a.body, P_PELVIS), ib = partInfo(a.body, P_BELLY), ic = partInfo(a.body, P_CHEST), ih = partInfo(a.body, P_HEAD);
    float speed = length(Vector3{in.moveVel.x, 0, in.moveVel.z}), run = saturate(speed / 5);
    float br = sinf(s.breath);
    const bool armed = in.right || in.left;
    float my = a.blade.y, act = std::max(s.swing, s.power * .7f);
    float lunge = s.thrustT > 0 ? curve(s.thrustT, {{0, -.3f}, {.09f, -.4f}, {.22f, 1}, {.36f, .8f}, {.55f, 0}}) : 0;
    float kick = s.kickT > 0 ? curve(.55f - s.kickT, {{0, 0}, {.18f, 1}, {.36f, 1}, {.55f, 0}}) : 0;
    float dodge = saturate(s.dodge * 8);
    float crouch = (armed ? .070f : .045f) + .035f * run + .03f * s.guard + .02f * act + .09f * std::max(0.f, lunge) + .10f * dodge + s.land + .02f * kick;
    // an aimed swing at something low brings the shoulders down to it
    const float stoop = s.aimed && armed ? saturate((.80f * t.k - s.bladeAt.y) / (.6f * t.k)) * act * (1 - s.crawl) : 0;
    crouch += .30f * stoop;
    // the pelvis is highest at mid-stance when walking, in the flight phase when running
    float bob = .018f * run * cosf(2 * s.gait + (run > .6f ? PI : 0));
    bool lame = s.legScore[0] < 1 || s.legScore[1] < 1;
    if (lame) bob -= .05f * run * std::max(0.f, sinf(s.gait + (s.legScore[1] < s.legScore[0] ? PI : 0)));
    if (s.hop > 0) bob += .05f * saturate(speed) * fabsf(sinf(s.gait));
    Spine stand{.98f - crouch + bob + .003f * br, 0, .03f, .07f + .07f * act - my * .10f * act, (.12f + .012f * br) + .15f * act - my * .26f * act + .05f * s.guard, -a.pitch * .65f + .04f};
    stand.pelvis += .10f * lunge - .32f * kick; stand.belly += .24f * lunge - .30f * kick; stand.chest += .36f * lunge - .18f * kick;
    stand.pelvis += .15f * s.land * 6; stand.chest += .35f * s.land * 6 + .25f * dodge;
    stand.pelvis += .14f * stoop; stand.belly += .40f * stoop; stand.chest += .52f * stoop;
    bool down = a.status & ST_DOWN;
    float drag = sinf(s.gait * 2);
    Spine belly{.13f / t.k * t.w, .34f, 86 * D, 70 * D, (down ? 66 : 52) * D - .04f * drag, (down ? 40 : 8) * D - a.pitch * .6f};
    Spine sp = mix(stand, belly, smooth(s.crawl));
    if (s.rise < 1) sp = mix(risePose(s.rise, s.prone), sp, s.crawl > .5f ? smooth(s.rise * 2) : smooth((s.rise - .6f) / .4f));

    float upright = 1 - smooth(s.crawl);
    const float swayY = .16f * run * sinf(s.gait) * upright * (1 - s.swing);     // shoulders turn against the hips
    float stance = -.28f * (1 - run) * upright * (in.right || in.left ? 1.f : .7f);
    if (s.aimW > 0 && in.right && weaponDef(in.right->def).cls == WC_BOW) stance -= .25f * s.aimW;
    Vector3 lean = s.lean * upright;
    float la = length(lean);
    Quaternion tl1 = QuaternionFromAxisAngle(normalize(cross(UP, lean), {1, 0, 0}), la * .55f), tl2 = QuaternionFromAxisAngle(normalize(cross(UP, lean), {1, 0, 0}), la);
    Quaternion qp = qm(tl1, qm(quatYaw(a.yaw + s.twistHip * upright + stance - swayY * .7f), rotX(sp.pelvis)));
    Quaternion qb = qm(tl2, qm(quatYaw(a.yaw + (s.twistHip + s.twistChest) * .5f + stance * .6f), rotX(sp.belly)));
    Quaternion qc = qm(tl2, qm(quatYaw(a.yaw + s.twistChest + stance * .35f + swayY), rotX(sp.chest)));
    Quaternion qh = qm(quatYaw(a.yaw + s.twistChest * .12f), rotX(sp.head));
    Vector3 f = yawForward(a.yaw);
    t.pelvis = {in.feet + UP * (sp.hip * t.k) - f * (sp.back * t.k), qp};
    // weight shifts over the front foot in a lunge, back in a kick, toward the good leg when hurt
    t.pelvis.pos += f * ((.16f * lunge - .05f * kick) * t.k * upright) + yawRight(a.yaw) * ((s.legScore[1] - s.legScore[0]) * .05f * t.k * upright);
    if (kick > 0) t.pelvis.pos -= yawRight(a.yaw) * (.05f * kick * t.k);
    auto chain = [](const Xform& p, const PartInfo& pi, const PartInfo& ci, Quaternion q) {
        Vector3 j = p.apply(ci.joint - pi.centre);
        return Xform{j + Vector3RotateByQuaternion(ci.centre - ci.joint, q), q};
    };
    t.belly = chain(t.pelvis, ip, ib, qb); t.chest = chain(t.belly, ib, ic, qc); t.head = chain(t.chest, ic, ih, qh);
    t.shoulder[0] = t.chest.apply(partInfo(a.body, P_UARM_R).joint - ic.centre);
    t.shoulder[1] = t.chest.apply(partInfo(a.body, P_UARM_L).joint - ic.centre);
    return t;
}
// Keeps the tip off the floor.
Vector3 clearFloor(Vector3 grip, Vector3 dir, float len, float ground) {
    float lo = (ground + .05f - grip.y) / len;
    if (dir.y >= lo) return dir;
    float y = std::clamp(lo, -.98f, .98f);
    Vector3 h = normalize(Vector3{dir.x, 0, dir.z}, {0, 0, 1});
    return h * sqrtf(1 - y * y) + UP * y;
}
// Second hand on a two-handed weapon, metres along the shaft from the first. It slides so both arms can reach.
float offhandY(const WeaponDef& d, const Xform& x, Vector3 shoulder, float k, float choke) {
    if (d.cls == WC_SWORD2H || d.cls == WC_FLAIL) return d.length > 1.25f ? -.20f : -.13f;
    if (d.cls == WC_CROSSBOW) return std::min(.36f, d.length * .45f);
    float hi = std::clamp(headStart(d) - .12f - choke, .14f, .46f) + choke, best = .14f + choke;
    for (float y = hi; y >= .13f + choke; y -= .04f) if (length(x.apply({0, y, 0}) - shoulder) < .57f * k) { best = y; break; }
    return best;
}
}  // namespace

bool isRanged(const WeaponDef& d) { return d.cls == WC_BOW || d.cls == WC_CROSSBOW; }
bool isMelee(const WeaponDef& d) { return !isRanged(d) && d.cls != WC_SHIELD; }
float bladeReach(const WeaponDef& d) { return d.cls == WC_FLAIL ? d.length * .55f : d.length; }

WeaponFeel weaponFeel(const WeaponDef& d) {
    WeaponFeel w;
    bool two = d.twoHanded;
    float armI = two ? .24f : .10f, L = d.cls == WC_FLAIL ? d.length * .7f : d.length;
    w.inertia = d.mass * (d.com * d.com + .078f * L * L) + armI;
    if (w.inertia > 1) w.inertia = powf(w.inertia, .72f);     // the whole body gets behind the heavy ones
    w.torque = (two ? 40.f : 23.f) * (.4f + .6f * d.speed);
    // long shafts are held with the hands apart: more leverage
    if (d.cls == WC_SPEAR || d.cls == WC_POLEARM || d.cls == WC_SCYTHE || d.cls == WC_AXE2H || d.cls == WC_HAMMER2H) w.torque *= 1.55f;
    w.force = (two ? 520.f : 340.f) * d.speed;
    w.massEff = d.mass + (two ? 3.4f : 2.2f);
    w.maxSpin = 26;
    w.swung = isMelee(d);
    w.singleEdge = false;
    bool any = false, back = false;
    for (auto& z : d.zones) if (z.type != Z_POINT) { if (z.out.x > .5f || z.out.y < -.5f) any = true; if (z.type == Z_EDGE && (z.out.x < -.5f || length(z.out) < .1f)) back = true; }
    if (d.cls == WC_AXE1H || d.cls == WC_AXE2H || d.cls == WC_HAMMER2H || d.cls == WC_SCYTHE) any = true;
    w.singleEdge = any && !back;
    return w;
}

Xform weaponTarget(const PoseInput& in, int hand) {
    const Actor& a = *in.a; const ActorSim& s = *in.s;
    const WeaponEntity* we = hand ? in.left : in.right;
    const WeaponDef& d = weaponDef(we ? we->def : 0);
    Torso t = computeTorso(in);
    const float k = t.k, ground = in.feet.y;
    const Vector3 f = yawForward(a.yaw), r = yawRight(a.yaw);
    const Vector3 sh = t.shoulder[hand], mid = (t.shoulder[0] + t.shoulder[1]) * .5f;
    const float side = hand ? -1.f : 1.f;               // +1 = to the right
    const bool other = hand ? in.right != nullptr : in.left != nullptr;
    const bool shieldUp = in.left && weaponDef(in.left->def).cls == WC_SHIELD;
    const float low = smooth(s.crawl);
    float mx = a.blade.x, my = a.blade.y;
    const float armR = .60f * k;
    auto reach = [&](Vector3 p, Vector3 from, float m) { Vector3 e = p - from; float l = length(e); return l > m ? from + e * (m / l) : p; };

    if (s.rise < .55f && s.crawl < .5f) {               // getting up: the weapon stays low and out of the way
        Vector3 p = sh + f * .30f * k + r * (.12f * side * k); p.y = std::max(ground + .14f, sh.y - .5f * k);
        Vector3 dir = normalize(f * .9f + r * (.35f * side) + UP * .12f);
        if (d.cls == WC_SHIELD) return {p + UP * .1f, quatFromUpSide(normalize(UP + f * .5f), cross(UP, normalize(f - r * .6f)))};
        return {p, quatFromUpSide(dir, UP * -1)};
    }
    if (d.cls == WC_SHIELD) {
        float g = s.guard;
        float az = mixf(-34 * D, (mx * 36 - 17) * D, g), el = mixf(0, my * 28 * D + a.pitch * .7f, g);
        if (other && !g) az += mx * .15f;
        Vector3 n = aimDir(a.yaw, az, el);
        Vector3 rest = sh + f * .27f * k - r * .13f * k - UP * .20f * k;
        Vector3 up = mid + n * (.44f * k) + UP * ((my * .16f - .06f) * k) + r * (mx * .10f - .07f) * k;
        Vector3 p = reach(lerp(rest, up, g), sh, armR * .97f);
        p = lerp(p, sh + f * .42f * k + UP * -.05f, low);
        // bigger shields must clear the floor
        p.y = std::max(p.y, ground + std::min(d.length, .62f) + .04f - .25f * low);
        Vector3 u = normalize(UP + r * (g * mx * .25f) + f * (.12f * (1 - g)));
        return {p, quatFromUpSide(u, cross(u, n))};
    }
    if (d.cls == WC_BOW) {
        Vector3 aim = s.aim;
        Vector3 up = normalize(cross(cross(aim, UP), aim), UP);
        up = normalize(up + cross(aim, UP) * .22f);     // slightly canted
        Xform hi{t.shoulder[1] + aim * (.565f * k), quatFromUpSide(up, aim)};
        Vector3 ld = normalize(UP * .55f + f * .45f - r * .55f);
        Xform lo{t.shoulder[1] + (f * .22f - r * .10f - UP * .40f) * k, quatFromUpSide(ld, normalize(f - r * .4f))};
        lo.pos.y = std::max(lo.pos.y, ground + .35f);
        float w = smooth(s.aimW);
        return {lerp(lo.pos, hi.pos, w), QuaternionSlerp(lo.rot, hi.rot, w)};
    }
    if (d.cls == WC_CROSSBOW) {
        Vector3 aim = s.aim, hr = normalize(cross(aim, UP), r);
        float w = smooth(s.aimW), load = (1 - a.draw) * (1 - w);
        Vector3 ld = normalize(f * .8f - r * .45f - UP * (.15f + .5f * load));
        Xform hi{sh + aim * (.24f * k) + UP * (.02f * k) - hr * (.04f * k), quatFromUpSide(aim, cross(aim, cross(hr, aim)))};     // bolt +Y, top +Z
        Xform lo{sh + (f * .25f - UP * .28f - r * .08f) * k, quatFromUpSide(ld, cross(ld, cross(normalize(cross(ld, UP), r), ld)))};
        return {lerp(lo.pos, hi.pos, w), QuaternionSlerp(lo.rot, hi.rot, w)};
    }

    // ---- everything that is swung ----
    const bool two = d.twoHanded && !(hand ? a.partDisabled(P_HAND_R) : a.partDisabled(P_HAND_L)) && !other;
    const bool dual = hand && in.right && isMelee(weaponDef(in.right->def));
    if (hand) mx = -mx;                                  // mirrored: dual blades open and cross like scissors
    if (hand && !dual) mx = a.blade.x * -1;
    const bool pole = d.cls == WC_SPEAR || d.cls == WC_POLEARM || d.cls == WC_SCYTHE;
    const float ex = std::max(s.swing, s.power * .55f), pw = s.power;
    const float chestYaw = a.yaw + s.twistChest, sg = side;
    auto A = [&](float yaw, float az, float el) { return aimDir(yaw, az * sg, el); };   // az toward this hand's own side

    float gaz = (hand ? mx : std::clamp(mx + s.handLag, -1.f, 1.f)) * (two ? 50 : 60) * D + (two ? 10 : 14) * D;
    float gel = (-26 + my * (my > 0 ? 74 : 50) + ex * 10) * D + a.pitch * .25f;
    float ext = (two ? .32f + .22f * ex : .36f + (s.aimed ? .26f : .21f) * ex) + .04f * pw;
    if (pole) { gel -= 10 * D * (1 - ex); ext -= .04f; }
    Vector3 from = two ? lerp(mid, sh, .35f) : s.aimed ? lerp(mid, sh, 1 - .35f * ex) + f * (.06f * k * ex) : sh;
    float midAz = 0, midEl = a.pitch * .55f + 2 * D;     // where the middle of a swing points
    if (s.aimed) {
        const Vector3 to = in.feet + s.bladeAt;
        // someone inside the head of a long weapon: draw the hands back
        const float need = headStart(d) + .10f, room = length(to - from) / k;
        if (headStart(d) > .3f && d.cls != WC_FLAIL) ext -= std::clamp(ext + need - s.choke - room, 0.f, ext + .10f) * std::max(ex, .5f);
        const Vector3 g0 = from + A(a.yaw, (two ? 10 : 14) * D, (-26 + ex * 10) * D + a.pitch * .25f) * (ext * k), m = to - g0;
        const float flat = hypotf(m.x, m.z);
        midEl = std::clamp(atan2f(m.y, std::max(flat, .25f)), -70 * D, 60 * D);
        if (flat > .2f) midAz = std::clamp(wrapAngle(a.yaw - atan2f(m.x, m.z)) * sg, -40 * D, 40 * D);
    }
    Vector3 grip = from + A(chestYaw, gaz, gel) * (ext * k);
    float gEl = (pole ? 14 : two ? 48 : 44) * D, gAz = (pole ? -6 : -14) * D;
    const float out = fabsf(mx);
    float az = mx * (102 + 22 * pw) * D + gAz * (1 - ex) * (1 - out) + midAz * ex * (1 - out);
    float el = mixf(my * 52 * D + gEl * (1 - .62f * out), my * 84 * D + midEl * (s.aimed ? 1 - .55f * out : 1.f), ex);
    el = std::clamp(el, -75 * D, 118 * D);
    Vector3 dir = A(a.yaw, az, el);

    if (s.guard > 0 && !shieldUp) {                      // blade across the body, moved around by the mouse
        float over = saturate((my - .15f) * 1.4f);
        float th = mixf(72, 8, over) * D;
        Vector3 right = r * side;
        Vector3 gd = normalize(UP * sinf(th) - right * cosf(th) + f * .22f);
        float hold = pole ? .25f * d.length : .36f * d.length;
        Vector3 c = mid + f * (.40f * k) + right * (mx * .20f * k) + UP * ((my * .26f + .02f) * k);
        Vector3 gp = reach(c - gd * hold, from, (two ? .46f : .52f) * k);
        grip = lerp(grip, gp, s.guard); dir = normalize(lerp(dir, gd, s.guard));
    }
    if (d.cls == WC_THROWN && a.draw > 0) {              // wind up behind the ear
        float w = smooth(a.draw * 1.5f);
        Vector3 gp = sh + (r * .16f * side - f * .22f + UP * .30f) * k;
        Vector3 td = d.length > .8f ? s.aim : normalize(UP * .7f - f * .6f);
        if (d.length > .8f) gp = sh + (r * .10f * side - f * .12f + UP * .20f) * k;
        grip = lerp(grip, gp, w); dir = normalize(lerp(dir, td, w));
    }
    if (s.thrustT > 0 && (!hand || !in.right)) {
        float w = smooth(s.thrustT / .06f) * (1 - smooth((s.thrustT - .38f) / .17f));
        float e = curve(s.thrustT, {{0, .30f}, {.09f, .14f}, {.17f, .58f}, {.36f, .58f}, {.55f, .36f}});
        Vector3 td = normalize(s.aim + r * (a.blade.x * .10f) + UP * (my * .08f));
        Vector3 gp = from + (td * (two ? e * .92f : e) + r * (.05f * side) - UP * (two ? .16f : .10f) * (1 - e)) * k;
        if (pole && two) gp = from + (td * e * .85f + r * (.08f * side) - UP * .14f) * k;
        grip = lerp(grip, gp, w); dir = normalize(lerp(dir, td, w));
    }
    if (low > 0) {                                       // on the belly: sweep at ankle height
        Vector3 gp = sh + A(a.yaw, mx * 45 * D + 20 * D, -.15f) * (.42f * k);
        gp.y = ground + (.17f + .10f * std::max(0.f, my)) * k;
        Vector3 ld = A(a.yaw, mx * 85 * D, (6 + my * 35) * D);
        grip = lerp(grip, gp, low); dir = normalize(lerp(dir, ld, low));
    }
    if (low < 1) {                                       // at full sprint the weapon is carried low and pumps with the stride
        float run = smooth((length(Vector3{in.moveVel.x, 0, in.moveVel.z}) - 4.6f) / 1.4f) * (1 - low) * (1 - ex) * (1 - s.guard) * (s.thrustT > 0 || a.draw > 0 ? 0.f : 1.f);
        float osc = sinf(s.gait + (hand ? PI : 0));
        Vector3 gp = (two ? mid : sh) + (f * (.26f + .09f * osc) + r * (side * (two ? .12f : .12f)) - UP * (.34f - .05f * osc)) * k;
        Vector3 rd = normalize(f * (pole ? .9f : .35f) + r * (side * (pole ? .1f : .55f)) + UP * (pole ? .25f : .75f));
        grip = lerp(grip, gp, run * .85f); dir = normalize(lerp(dir, rd, run * .7f));
    }
    grip = reach(grip, sh, armR);
    grip.y = std::max(grip.y, ground + .10f);
    dir = clearFloor(grip, dir, d.length - s.choke, ground);
    // Resting edge: down and forward. While moving, drive() rolls the edge into the swing.
    return {grip - dir * s.choke, quatFromUpSide(dir, normalize(f * .6f - UP))};
}

void computePose(const PoseInput& in, Xform out[PART_COUNT]) {
    const Actor& a = *in.a; const ActorSim& s = *in.s;
    const Torso t = computeTorso(in);
    const float k = t.k, w = t.w, low = smooth(s.crawl), ground = in.feet.y;
    const Vector3 f = yawForward(a.yaw), r = yawRight(a.yaw);
    PartInfo I[PART_COUNT];
    for (int p = 0; p < PART_COUNT; p++) I[p] = partInfo(a.body, (PartId)p);
    out[P_PELVIS] = t.pelvis; out[P_BELLY] = t.belly; out[P_CHEST] = t.chest; out[P_HEAD] = t.head;
    auto place = [&](PartId p, Vector3 joint, Quaternion q) { out[p] = {joint + Vector3RotateByQuaternion(I[p].centre - I[p].joint, q), q}; };

    // ---- legs ----
    for (int side = 0; side < 2; side++) {
        PartId th = side ? P_THIGH_R : P_THIGH_L, sh = side ? P_SHIN_R : P_SHIN_L, ft = side ? P_FOOT_R : P_FOOT_L;
        const ActorSim::Foot& fo = s.foot[side];
        float sg = side ? 1.f : -1.f, ankH = I[ft].joint.y;
        Vector3 hj = t.pelvis.apply(I[th].joint - I[P_PELVIS].centre);
        float l1 = I[th].joint.y - I[sh].joint.y, l2 = I[sh].joint.y - I[ft].joint.y;
        float toe = 0;                                   // foot pitch, + = toes down
        Vector3 ankle = fo.pos + UP * (ankH + fo.lift), knee = yawForward(fo.yaw) + r * (sg * .18f);
        float yaw = fo.yaw;
        if (!fo.swing) {                                 // roll over the toes when the body has moved on
            float back = dot(hj - fo.pos, normalize(Vector3{in.moveVel.x, 0, in.moveVel.z}, f)) / k;
            if (length(in.moveVel) > .4f) toe = saturate((back - .16f) * 2.4f) * .95f;
            ankle += UP * (sinf(toe) * .10f * k);
            ankle += yawForward(fo.yaw) * ((1 - cosf(toe)) * .1f * k);
        } else toe = .55f * sinf(fo.t * PI) * saturate(length(in.moveVel) * .3f) * (fo.t < .5f ? 1.f : .1f);
        if (s.air > 0) {
            Vector3 dangle = hj + Vector3{0, -(side ? .66f : .74f) * k, 0} + f * ((side ? -.16f : .12f) * k) + r * (sg * .05f * k);
            ankle = lerp(ankle, dangle, s.air); toe = mixf(toe, .5f, s.air); yaw = a.yaw + wrapAngle(yaw - a.yaw) * (1 - s.air);
        }
        if (side == (s.legScore[1] > 0 ? 1 : 0) && s.kickT > 0) {
            float q = .55f - s.kickT;
            float e = curve(q, {{0, 0}, {.16f, .15f}, {.24f, 1}, {.33f, 1}, {.55f, 0}}), c = curve(q, {{0, 0}, {.14f, 1}, {.38f, 1}, {.55f, 0}});
            Vector3 kd = aimDir(a.yaw, 0, std::clamp(a.pitch * .7f, -.45f, .35f));
            Vector3 tgt = lerp(hj + f * .22f * k - UP * .28f * k, hj + kd * (.84f * k) + UP * .02f, e);
            ankle = lerp(ankle, tgt, c); toe = mixf(toe, -.25f, c); knee = lerp(knee, f + UP * .8f, c); yaw = a.yaw;
        }
        if (s.rise < 1 && s.crawl < .5f) {
            float q = s.rise;
            bool lead = side == 0;
            float z = s.prone ? (lead ? curve(q, {{0, -.72f}, {.30f, -.42f}, {.52f, .16f}, {1, .12f}}) : curve(q, {{0, -.72f}, {.35f, -.52f}, {.75f, -.34f}, {1, -.12f}}))
                              : (lead ? curve(q, {{0, .62f}, {.28f, .40f}, {.6f, .22f}, {1, .12f}}) : curve(q, {{0, .66f}, {.28f, .28f}, {.6f, -.02f}, {1, -.12f}}));
            Vector3 g = in.feet + f * (z * k) + r * (sg * mixf(.16f, .11f, q) * w); g.y = ground + ankH;
            if (s.prone && !lead) { g.y += .05f * (1 - q); toe = 1.0f * (1 - smooth((q - .5f) * 2)); }
            float b = 1 - smooth((q - .8f) * 5);
            ankle = lerp(ankle, g, b); knee = lerp(knee, s.prone && q < .4f ? f * .4f - UP : f + UP * .5f, b);
        }
        if (low > 0) {                                   // one sound leg pushes, the other trails
            float ph = sinf(s.gait + side * PI);
            float push = s.legScore[side] > 0 ? saturate(.5f + .5f * ph) : 0;
            Vector3 g = in.feet - f * ((.34f + .80f - .30f * push) * k) + r * (sg * (.13f + .16f * push) * w); g.y = ground + ankH * .8f + .02f;
            ankle = lerp(ankle, g, low); knee = lerp(knee, r * (sg * (.3f + push)) - UP * .5f + f * .2f, low); toe = mixf(toe, 1.2f, low); yaw = a.yaw;
        }
        ankle.y = std::max(ankle.y, ground + .03f);
        Vector3 bend, kn = ikMid(hj, ankle, l1, l2, knee, &bend);
        place(th, hj, limbRot(kn - hj, bend)); place(sh, kn, limbRot(ankle - kn, bend));
        place(ft, ankle, qm(quatYaw(yaw), rotX(toe)));
    }

    // ---- arms: the hands stay on the real weapon, not on where it wants to be ----
    const WeaponEntity* bow = in.right && weaponDef(in.right->def).cls == WC_BOW ? in.right : nullptr;
    for (int side = 0; side < 2; side++) {               // 0 = left arm, 1 = right arm
        PartId ua = side ? P_UARM_R : P_UARM_L, la = side ? P_LARM_R : P_LARM_L, ha = side ? P_HAND_R : P_HAND_L;
        const float sg = side ? 1.f : -1.f;              // + = toward the right
        Vector3 sj = t.shoulder[side ? 0 : 1];
        const float handLen = I[ha].joint.y - I[ha].centre.y;
        const WeaponEntity* we = side ? in.right : in.left;
        const WeaponEntity* held = nullptr; float gripY = 0;
        if (we && !(bow && side)) { held = we; if (weaponFeel(weaponDef(we->def)).swung && weaponDef(we->def).cls != WC_SHIELD) gripY = s.choke; }
        else if (!side && bow) held = bow;
        else if (!side && in.right && weaponDef(in.right->def).twoHanded) { held = in.right; gripY = offhandY(weaponDef(in.right->def), in.right->x, sj, k, s.choke); }
        else if (side && in.left && weaponDef(in.left->def).twoHanded) { held = in.left; gripY = offhandY(weaponDef(in.left->def), in.left->x, sj, k, s.choke); }
        const bool xbow = held && weaponDef(held->def).cls == WC_CROSSBOW;
        Vector3 hand, handUp, along;                     // centre of the fist, thumb-side axis, knuckle direction
        Vector3 elbowDir = UP * -1.f + r * (sg * .30f) - f * .40f;
        bool solid = false;
        if (held) {
            hand = held->x.apply({0, gripY, xbow && gripY <= 0 ? -.02f : 0.f});
            handUp = held->x.dir(UP);
            Vector3 out_ = normalize(hand - sj);
            Vector3 ed = held->x.dir(xbow ? Vector3{0, 0, 1} : Vector3{1, 0, 0}); if (dot(ed, out_) < 0) ed = Vector3Negate(ed);
            along = out_ + ed * .55f + f * .2f;
            if (weaponDef(held->def).cls == WC_SHIELD) { along = out_ + f * .5f; elbowDir = UP * -1.f + r * (sg * .4f); }
            elbowDir += r * (sg * .35f * saturate((hand.y - sj.y) / (.3f * k) + .5f));
            solid = true;
        } else if (side && bow) {
            Vector3 ax = bow->x.dir({1, 0, 0});
            Vector3 str = bow->x.pos - ax * ((.17f + .46f * a.draw) * k);
            Vector3 rest = sj + (f * .20f + r * .10f - UP * .46f) * k;
            hand = lerp(rest, str, smooth(s.aimW * 1.4f)); handUp = UP * .6f + f * .3f; along = ax;
            elbowDir = lerp(elbowDir, UP * .25f + r * .9f - f * .7f, s.aimW);
            solid = s.aimW > .6f;
        } else {
            // empty hands: boxing guard, punches, or just swinging along
            const bool fists = !in.right && !in.left;
            float run = saturate(length(in.moveVel) / 5), osc = sinf(s.gait + (side ? 0 : PI)) * (.12f + .20f * run) * saturate(length(in.moveVel));
            Vector3 guard = sj + (f * (.27f + (side ? 0 : .08f)) - r * (sg * .07f) - UP * .06f) * k;
            Vector3 relax = sj + (f * (.13f + osc) + r * (sg * .11f) - UP * (.45f - .10f * run)) * k;
            float g = fists ? .85f - .5f * run : .25f;
            if (in.left && side) g = .6f;
            hand = lerp(relax, guard, g); handUp = lerp(f, UP - r * (sg * .3f), g); along = lerp(UP * -1, f + UP * .5f, g);
            if (fists && s.swing > .05f) {               // hooks and uppercuts follow the mouse
                float mx = a.blade.x, my = a.blade.y;
                Vector3 hk = sj + aimDir(a.yaw + s.twistChest, mx * 65 * D - sg * 5 * D, my * 45 * D) * (.52f * k);
                float use = s.swing * (side == (mx - s.prevBlade.x > 0 ? 0 : 1) ? .9f : .35f);
                hand = lerp(hand, hk, use); along = lerp(along, hk - sj, use);
            }
            float pt = s.punchT[side ? 0 : 1];
            if (pt > 0) {
                float e = curve(.36f - pt, {{0, 0}, {.07f, -.25f}, {.15f, 1}, {.20f, 1}, {.36f, 0}});
                Vector3 tgt = sj + s.aim * (.63f * k);
                hand = hand + (tgt - hand) * e; along = lerp(along, s.aim, saturate(e)); elbowDir = lerp(elbowDir, r * sg - UP * .5f, saturate(e));
            }
        }
        if (s.rise < .55f && s.crawl < .5f && !solid) {  // push off the floor
            Vector3 g = sj + (s.prone ? f * .16f : f * -.24f) * k + r * (sg * .10f * k); g.y = ground + .05f;
            float b = 1 - smooth((s.rise - .35f) / .2f);
            hand = lerp(hand, g, b); along = lerp(along, UP * -1 + f * .4f, b); handUp = lerp(handUp, f, b); elbowDir = lerp(elbowDir, f * -1 + r * (sg * .8f), b);
        }
        if (low > 0 && !solid) {                         // pull the body along, hand over hand
            float u = s.gait / (2 * PI) + (side ? .5f : 0); u -= floorf(u);
            float z = u < .6f ? mixf(.52f, .07f, u / .6f) : mixf(.07f, .52f, smooth((u - .6f) / .4f));
            Vector3 g = sj + f * (z * k) + r * (sg * .10f * k); g.y = ground + .04f + (u > .6f ? sinf((u - .6f) / .4f * PI) * .13f * k : 0);
            if ((a.status & ST_DOWN) && side) { g = t.belly.pos + r * .06f * k; g.y = std::max(g.y - .02f, ground + .05f); }   // holds the wound
            hand = lerp(hand, g, low); along = lerp(along, f - UP * .35f, low); handUp = lerp(handUp, r * (-sg), low); elbowDir = lerp(elbowDir, r * sg + UP * .35f, low);
        }
        handUp = normalize(handUp, UP); along = normalize(along, f);
        along = normalize(along - handUp * (dot(along, handUp) * (solid ? .85f : 1.f)), f);
        Vector3 wrist = hand - along * handLen;
        float l1 = I[ua].joint.y - I[la].joint.y, l2 = I[la].joint.y - I[ha].joint.y;
        Vector3 bend, el = ikMid(sj, wrist, l1, l2, elbowDir, &bend);
        Quaternion q1 = limbRot(el - sj, Vector3Negate(bend)), q2 = limbRot(wrist - el, Vector3Negate(bend)), q3 = limbRot(along, handUp);
        // the forearm shares the wrist's twist
        Vector3 ax = normalize(wrist - el), z2 = Vector3RotateByQuaternion({0, 0, 1}, q2), z3 = Vector3RotateByQuaternion({0, 0, 1}, q3);
        z3 = normalize(z3 - ax * dot(z3, ax), z2);
        float tw = std::clamp(atan2f(dot(cross(z2, z3), ax), dot(z2, z3)), -150 * D, 150 * D);
        q2 = qm(QuaternionFromAxisAngle(ax, std::clamp(tw * .55f, -80 * D, 80 * D)), q2);
        place(ua, sj, q1); place(la, el, q2); place(ha, wrist, q3);
    }
}
