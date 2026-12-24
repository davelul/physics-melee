#include "sim/mark.h"
#include "sim/world.h"

float headStart(const WeaponDef& d) {
    float y = d.length;
    for (auto& z : d.zones) if (std::max(z.a.y, z.b.y) > .1f) y = std::min(y, std::max(0.f, std::min(z.a.y, z.b.y)));
    return y;
}
float standingReach(const Actor& me, const WeaponDef& d, float y) {
    const float k = me.body.height / 1.8f, arm = (d.twoHanded ? .50f : .46f) * k, L = arm + d.length * (d.cls == WC_FLAIL ? .85f : .92f);
    const float drop = std::max(0.f, (y < .8f * k ? 1.0f : 1.2f) * k - y);       // low targets: the fighter stoops, and still loses some
    return sqrtf(std::max(.09f, L * L - drop * drop));
}
float lungeReach(const WeaponDef& d) { return .50f + .95f * saturate((1.25f - d.length) / .9f); }

bool stabs(const WeaponDef& d, float dist) {
    if (dist < d.length + .12f - std::max(0.f, headStart(d) - .30f)) return false;      // the point is past him already
    if (d.cls != WC_SPEAR && d.cls != WC_DAGGER && d.cls != WC_SWORD1H) return false;
    float point = 0, edge = 0;
    for (auto& z : d.zones) {
        if (z.type == Z_POINT && z.b.y >= d.length * .9f) point = std::max(point, z.sharp);
        else if (z.type == Z_EDGE) edge = std::max(edge, z.sharp);
    }
    return d.cls == WC_SPEAR || point > edge * 1.6f;
}

BladeMark bladeMark(const GameState& st, const Actor& me, float yaw, float pitch) {
    constexpr float NEAR_MISS = .15f;                 // radians around a body that still count as pointing at it
    const Vector3 eye = cameraPivot(me.pos, me.body.height, yaw), look = yawForward(yaw) * cosf(pitch) + Vector3{0, sinf(pitch), 0};
    BladeMark best; float bs = 1e9f;
    for (auto& o : st.actors) {
        if (!o.alive || o.team == me.team || o.id == me.id) continue;
        const Vector3 to = o.pos - me.pos;
        if (hypotf(to.x, to.z) > 5 || fabsf(to.y) > 3) continue;
        for (int k = 0; k < PART_COUNT; k++) {
            const Piece* p = st.piece(o.piece[k]);
            if (!p) continue;
            const Vector3 half = partInfo(o.body, (PartId)k).half, c = p->x.pos;
            const float t = dot(c - eye, look), r = std::max(.05f, (half.x + half.z) * .45f);
            if (t < .25f) continue;
            // the part as a capsule along its own length
            const Vector3 ax = p->x.dir({0, 1, 0}), q = eye + look * t;
            const float L = std::max(0.f, half.y - r);
            const Vector3 core = c + ax * std::clamp(dot(q - c, ax), -L, L), on = eye + look * std::max(.25f, dot(core - eye, look));
            const Vector3 off = on - core; const float miss = length(off);
            const float ang = atan2f(std::max(0.f, miss - r), t);
            if (ang > NEAR_MISS) continue;
            const float s = ang * 6 + t * .35f + (miss < r ? miss * .1f : .15f);
            if (s >= bs) continue;
            bs = s; best.actor = o.id; best.piece = p->id; best.off = ang;
            best.at = miss > r * .7f ? core + off * (r * .7f / miss) : on;
            const bool trunk = k == P_CHEST || k == P_BELLY || k == P_PELVIS;
            best.core = trunk || miss < r * .6f ? core + (best.at - core) * .4f : best.at;
            if (!trunk && k != P_HEAD && k < P_THIGH_L) if (const Piece* c2 = st.piece(o.piece[P_CHEST])) best.core = c2->x.apply({0, std::clamp(best.at.y - c2->x.pos.y, -.12f, .10f), 0});   // through the arm, into the man
        }
    }
    if (!best.actor) {                                // chest to chest the crosshair looks past them: take whoever is in front
        float near = 1.25f;
        for (auto& o : st.actors) if (o.alive && o.team != me.team) {
            const Vector3 to = o.pos - me.pos; const float l = hypotf(to.x, to.z);
            if (l >= near || fabsf(to.y) > 1.2f || fabsf(wrapAngle(atan2f(to.x, to.z) - yaw)) > (l < .9f ? 1.6f : 1.2f)) continue;
            if (const Piece* p = st.piece(o.piece[P_CHEST])) { near = l; best.off = .5f; best.actor = o.id; best.piece = p->id; best.at = best.core = p->x.pos + Vector3{0, sinf(pitch) * .5f, 0}; }
        }
    }
    if (const Actor* o = st.actor(best.actor)) if (const Piece* p = st.piece(o->piece[P_CHEST])) best.low = p->x.pos.y - me.pos.y < .75f;
    if (best.actor) best.dist = hypotf(best.at.x - me.pos.x, best.at.z - me.pos.z);
    return best;
}

bool lockOn(const GameState& st, const Actor& me, float yaw, float* lockYaw) {
    float best = 1e9f; Vector3 on{}; bool any = false;
    for (auto& o : st.actors) if (o.alive && o.team != me.team && !(o.status & ST_DOWN)) {
        const Piece* p = st.piece(o.piece[P_CHEST]);
        const Vector3 at = p ? p->x.pos : o.pos, e = at - me.pos; const float l = hypotf(e.x, e.z);
        if (l > 6.5f || l < .3f) continue;
        const float off = fabsf(wrapAngle(atan2f(e.x, e.z) - yaw));
        if (off > 1.05f) continue;
        if (float q = l + off * 3; q < best) best = q, on = at, any = true;
    }
    if (!any) return false;
    // the camera looks past the shoulder: turn until its line, not the body's, meets the foe
    float y = yaw;
    for (int k = 0; k < 4; k++) { const Vector3 e = on - cameraPivot(me.pos, me.body.height, y); y = atan2f(e.x, e.z); }
    const float l = hypotf(on.x - me.pos.x, on.z - me.pos.z);
    if (l < .8f) y = atan2f(on.x - me.pos.x, on.z - me.pos.z);      // too close for that
    *lockYaw = y;
    return true;
}
