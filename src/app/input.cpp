#include "app/input.h"
#include "rogue/items.h"
#include "sim/ai_motion.h"
#include "sim/mark.h"
#include "sim/pose.h"
#include "sim/world.h"
#include "world/arena.h"
#ifdef __EMSCRIPTEN__
#include "web/web.h"
#endif

namespace {
const Vector2 GUARD{.22f, .12f};                     // where the blade rests
constexpr float BLADE = .0034f;                      // blade units per mouse count: a two centimetre flick is a full swing
Vector3 lookOf(float yaw, float pitch) { return {sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch)}; }
#ifdef __EMSCRIPTEN__
Vector2 mouseDelta() { return web::mouseDelta(); }
bool dodgeKey() { return IsKeyDown(KEY_C); }         // Ctrl together with W would close the tab
#else
Vector2 mouseDelta() { return GetMouseDelta(); }
bool dodgeKey() { return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_C); }
#endif
float ease(float dt, float rate) { return 1 - expf(-rate * dt); }
float ramp(float x, float a, float b) { float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }
Vector2 stick(int pad, int ax, int ay) {             // round dead zone, gentle near the centre
    Vector2 v{GetGamepadAxisMovement(pad, ax), GetGamepadAxisMovement(pad, ay)};
    float l = Vector2Length(v);
    if (l < .16f) return {};
    float m = std::min(1.f, (l - .16f) / .80f);
    return v * (m / l);
}
}  // namespace

Intent LocalPlayer::gather(const Settings& s, const GameState& st, bool active, float dt) {
    Intent in;
    shakeMul = s.shake;
    dt = std::max(dt, 1e-4f);
    if (!active) skip = 2;                           // the cursor jumps when it is captured again
    uint16_t raw = 0;                                // what is really pressed
    auto b = [&](bool on, Button k) { if (on) in.buttons |= k; };
    const float inv = s.invertY ? -1.f : 1.f;
    // ---- what the hand needs to know about the fight ----
    const Actor* me = st.actor(st.run.players[std::clamp(slot, 0, MAX_PLAYERS - 1)].actor);
    const WeaponEntity* we = me ? st.weapon(me->weapon[0] ? me->weapon[0] : me->weapon[1]) : nullptr;
    const WeaponDef& wd = weaponDef(we ? we->def : 0);
    const bool melee = we && !isRanged(wd) && wd.cls != WC_THROWN, simple = s.style == 0;
    if (melee) {
        const BladeMark m = bladeMark(st, *me, yaw, pitch);
        hand.heft = swingMass(wd); hand.thrusty = stabs(wd, m.actor ? m.dist : 9); hand.low = m.low;
        hand.off = [&st, me](float y, float p) { return bladeMark(st, *me, y, p).off; };
        hand.lock = lockOn(st, *me, yaw, &hand.lockYaw);
    }
    hand.lookSens = s.mouseSens; hand.bladeSens = s.bladeSens; hand.invert = s.invertY;
    hand.zoom = aiming ? .55f : 1; hand.yaw = yaw; hand.pitch = pitch; hand.blade = blade;
    if (active && gamepad < 0) {
        Vector2 d = mouseDelta();
        if (skip > 0) { skip--; d = {}; }
        in.move = {(float)IsKeyDown(KEY_D) - IsKeyDown(KEY_A), (float)IsKeyDown(KEY_W) - IsKeyDown(KEY_S)};
        b(IsMouseButtonDown(MOUSE_BUTTON_LEFT), B_ATTACK); b(IsMouseButtonDown(MOUSE_BUTTON_RIGHT), B_BLOCK);
        b(IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) || IsMouseButtonDown(MOUSE_BUTTON_SIDE) || IsKeyDown(KEY_F), B_THRUST);
        b(IsKeyDown(KEY_SPACE), B_JUMP); b(dodgeKey(), B_DODGE); b(IsKeyDown(KEY_LEFT_SHIFT), B_SPRINT);
        b(IsKeyDown(KEY_E), B_INTERACT); b(IsKeyDown(KEY_Q), B_KICK); b(IsKeyDown(KEY_G), B_DROP);
        b(IsKeyDown(KEY_ONE), B_SLOT1); b(IsKeyDown(KEY_TWO), B_SLOT2); b(IsKeyDown(KEY_THREE), B_SLOT3);
        // The wheel stabs. One notch is one stab, so it is held for a moment.
        if (GetMouseWheelMove() != 0) held = .08f;
        if (held > 0) { held -= dt; in.buttons |= B_THRUST; }

        raw = in.buttons;
        const float px = Vector2Length(d);
        speed += (px / dt - speed) * ease(dt, 28);
        hand.looking = dead || !melee || IsKeyDown(KEY_LEFT_ALT);
        if (simple || hand.looking) {
            hand.step(d, in, dt); yaw = hand.yaw; pitch = hand.pitch; blade = hand.blade;
        } else {
            d.y *= inv;
            // A flick belongs to the blade, a slow drag mostly to the eyes. At the rim the camera takes what is left over.
            const float w = ramp(speed, 200, 1500), gain = BLADE * s.bladeSens * (.55f + .45f * w);
            Vector2 nb = blade + Vector2{d.x, -d.y} * gain, over{};
            float l = Vector2Length(nb);
            if (l > 1) { over = nb * ((l - 1) / l / std::max(gain, 1e-5f)); nb = nb / l; }
            blade = nb;
            const float share = (.00115f - .00055f * w) * s.mouseSens, rim = .00135f * s.mouseSens * (in.buttons & B_ATTACK ? .4f : 1.f);
            yaw -= d.x * share + over.x * rim;
            pitch += -d.y * share * .7f + over.y * rim * .7f;
            // Left alone, the arm comes back to guard; slowly enough that the simulation does not call it a swing.
            rest = speed > 30 || (in.buttons & (B_ATTACK | B_BLOCK | B_THRUST)) ? 0 : rest + dt;
            if (rest > .5f) {
                Vector2 e = GUARD - blade; float m = Vector2Length(e), step = std::min(m * 2.6f, .95f) * std::min(1.f, (rest - .5f) * 3) * dt;
                if (m > 1e-4f) blade = blade + e * std::min(1.f, step / m);
            }
        }
        // idle orbit around the fallen
        if (dead && px < .5f) yaw += .10f * dt;
    } else if (active && IsGamepadAvailable(gamepad)) {
        const int g = gamepad;
        in.move = stick(g, GAMEPAD_AXIS_LEFT_X, GAMEPAD_AXIS_LEFT_Y); in.move.y = -in.move.y;
        Vector2 rs = stick(g, GAMEPAD_AXIS_RIGHT_X, GAMEPAD_AXIS_RIGHT_Y); rs.y *= inv;
        auto down = [&](int k) { return IsGamepadButtonDown(g, k); };
        b(down(GAMEPAD_BUTTON_RIGHT_TRIGGER_1), B_THRUST); b(GetGamepadAxisMovement(g, GAMEPAD_AXIS_RIGHT_TRIGGER) > .0f || down(GAMEPAD_BUTTON_RIGHT_TRIGGER_2), B_ATTACK);
        b(GetGamepadAxisMovement(g, GAMEPAD_AXIS_LEFT_TRIGGER) > .0f || down(GAMEPAD_BUTTON_LEFT_TRIGGER_2), B_BLOCK);
        b(down(GAMEPAD_BUTTON_RIGHT_FACE_DOWN), B_JUMP); b(down(GAMEPAD_BUTTON_RIGHT_FACE_RIGHT), B_DODGE); b(down(GAMEPAD_BUTTON_LEFT_THUMB), B_SPRINT);
        b(down(GAMEPAD_BUTTON_RIGHT_FACE_LEFT), B_INTERACT); b(down(GAMEPAD_BUTTON_RIGHT_FACE_UP) || down(GAMEPAD_BUTTON_RIGHT_THUMB), B_KICK);
        b(down(GAMEPAD_BUTTON_LEFT_FACE_LEFT), B_SLOT1); b(down(GAMEPAD_BUTTON_LEFT_FACE_UP), B_SLOT2); b(down(GAMEPAD_BUTTON_LEFT_FACE_RIGHT), B_SLOT3);
        b(down(GAMEPAD_BUTTON_LEFT_FACE_DOWN), B_DROP);
        const float l = Vector2Length(rs);
        raw = in.buttons;
        // the trigger alone swings once through the crosshair; with the stick it follows the thumb
        if (simple && melee && !dead && l < .3f && (raw & ~last & B_ATTACK) && !(raw & B_BLOCK)) hand.strike({});
        if (dead || ranged || down(GAMEPAD_BUTTON_LEFT_TRIGGER_1)) {     // the stick is the eyes
            const float k = 3.1f * s.mouseSens * (.35f + .65f * l) * (aiming ? .45f : 1.f) * dt;
            yaw -= rs.x * k; pitch -= rs.y * k * .7f; held = 0;
            blade = Vector2Lerp(blade, GUARD, ease(dt, 6));
        } else if (melee && (hand.stabbing(in, dt) || hand.run(in, dt))) {
            blade = hand.blade;
            if (lock) yaw += wrapAngle(lockYaw - yaw) * ease(dt, 5);
        } else {                                                          // the stick is the blade
            Vector2 to = l > .02f ? Vector2{rs.x, -rs.y} : GUARD;
            blade = Vector2Lerp(blade, to, ease(dt, l > .02f ? 26.f * s.bladeSens : 4.f));
            held = fabsf(rs.x) > .75f ? held + dt : 0;                    // pushed and kept there: turn
            yaw -= rs.x * 2.4f * s.mouseSens * ramp(held, .22f, .55f) * dt;
            pitch += (-.10f - pitch) * ease(dt, .8f);
            if (lock && held < .3f) yaw += wrapAngle(lockYaw - yaw) * ease(dt, l > .1f || (in.buttons & (B_ATTACK | B_BLOCK | B_THRUST)) ? 5.f : 1.8f);
        }
    }
    if (dead && (raw & ~last & (B_ATTACK | B_JUMP))) next = true;
    last = raw;
    hand.off = nullptr;                              // it knew this frame's state only
    if (melee && !dead) in.buttons |= B_AIMED; else in.buttons &= ~B_AIMED;
    yaw = wrapAngle(yaw); pitch = std::clamp(pitch, -1.15f, .95f);
    if (Vector2Length(in.move) > 1) in.move = Vector2Normalize(in.move);
    in.yaw = yaw; in.pitch = pitch; in.blade = blade;
    return in;
}

// How far a ball of radius r gets along dir before it meets a wall or pillar.
float LocalPlayer::clear(Vector3 from, Vector3 dir, float len, float r) const {
    if (!arena) return len;
    float best = len;
    for (size_t k = (size_t)std::max(0, arena->floorColliders); k < arena->colliders.size(); k++) {
        const ArenaCollider& c = arena->colliders[k];
        if (c.shape == ArenaCollider::MESH) continue;
        const Vector3 p = c.x.inv(from), d = c.x.invDir(dir), h = c.half + Vector3{r, r, r};
        float t0 = -1e9f, t1 = 1e9f;
        auto slab = [&](float o, float v, float e) {
            if (fabsf(v) < 1e-6f) { if (fabsf(o) > e) t1 = -1e9f; return; }
            float a = (-e - o) / v, b = (e - o) / v; if (a > b) std::swap(a, b);
            t0 = std::max(t0, a); t1 = std::min(t1, b);
        };
        slab(p.y, d.y, h.y);
        if (c.shape == ArenaCollider::BOX) { slab(p.x, d.x, h.x); slab(p.z, d.z, h.z); }
        else {
            float a = d.x * d.x + d.z * d.z, b = p.x * d.x + p.z * d.z, q = p.x * p.x + p.z * p.z - h.x * h.x;
            if (a < 1e-8f) { if (q > 0) continue; }
            else { float disc = b * b - a * q; if (disc < 0) continue; disc = sqrtf(disc); t0 = std::max(t0, (-b - disc) / a); t1 = std::min(t1, (-b + disc) / a); }
        }
        if (t1 >= t0 && t0 >= 0 && t0 < best) best = t0;            // starting inside does not count
    }
    return best;
}

// Shake and recoil from what happened to this player since last frame.
void LocalPlayer::feel(const GameState& st, const Actor* me) {
    if (!me) return;
    const Vector3 f = yawForward(yaw), r = yawRight(yaw);
    const WeaponEntity* w[2] = {st.weapon(me->weapon[0]), st.weapon(me->weapon[1])};
    auto mine = [&](uint32_t id) { return id && (id == me->weapon[0] || id == me->weapon[1]); };
    auto byMe = [&](Vector3 p) {                                    // was it my blade?
        for (auto* e : w) if (e) {
            Vector3 q = e->x.inv(p); float L = weaponDef(e->def).length; q.y -= std::clamp(q.y, 0.f, L);
            if (length(q) < .32f) return true;
        }
        return false;
    };
    auto add = [&](float s) { shake = std::min(1.f, shake + s * (1 - shake * .6f)); };
    auto push = [&](Vector3 dir, float s) { kickV = kickV + Vector2{-dot(dir, r), dir.y * .6f - .25f * fabsf(dot(dir, f))} * s; };
    float hits = 0, got = 0; Vector3 dirGot{}, dirHit{};
    for (auto& e : st.events) switch (e.type) {
        case EV_CUT: case EV_STAB: case EV_CRUSH: case EV_ARMOR_HIT: {
            const Piece* p = st.piece(e.a); float m = std::min(1.f, .15f + e.mag / 260);
            if (p && p->actor == me->id) { if (m > got) got = m, dirGot = normalize(e.dir); }
            else if (byMe(e.pos) && m > hits) hits = m, dirHit = normalize(e.dir);
            break;
        }
        case EV_CLASH: if (mine(e.a) || mine(e.b)) { float m = std::min(1.f, e.mag / 220); if (m > .06f) add(.10f + .28f * m), push(normalize(e.dir), -.5f * m); } break;
        case EV_BLOCK: if (mine(e.a)) add(.22f), push(normalize(e.dir), .9f); else if (mine(e.b)) add(.16f); break;
        case EV_DISMEMBER: if (e.a == me->id) add(.55f); else if (byMe(e.pos)) add(.16f); break;
        case EV_EXPLOSION: { float d = length(e.pos - feet); add(std::clamp(1.25f - d / 9, 0.f, 1.f)); if (d < 7) push(normalize(feet - e.pos), 2 * (1 - d / 7)); break; }
        case EV_KICK: if (e.a == me->id) add(.14f); break;
        case EV_LAND: if (e.a == me->id) add(std::min(.35f, e.mag * .05f)), kickV.y -= std::min(1.2f, .3f + e.mag * .15f); break;
        case EV_BODYFALL: if (length(e.pos - feet) < 4) if (const Actor* o = st.actor(e.a); o && o->body.height > 2.05f) add(.22f); break;
        case EV_BOW_RELEASE: if (e.a == me->id) add(.08f), kickV.y += .5f; break;
        default: break;
    }
    if (got > 0) add(.14f + .4f * got), push(dirGot, 2.0f * got);
    if (hits > 0) add(.05f + .20f * hits), push(dirHit, .7f * hits);
    float v = Vector2Length(kickV); if (v > 3) kickV = kickV * (3 / v);
}

Camera3D LocalPlayer::camera(const GameState& st, float alpha, float dt) {
    dt = std::clamp(dt, 1e-4f, .1f); clock += dt;
    if (uint32_t key = st.run.arena * 7919u + st.run.seed; key != arenaKey) { arenaKey = key; arena = buildArena(st.run.arena, st.run.seed); fresh = true; }

    // ---- whom to follow ----
    const int me = std::clamp(slot, 0, MAX_PLAYERS - 1);
    const Actor* own = st.actor(st.run.players[me].actor);
    if (own && !own->alive) own = nullptr;
    if (own && own->id != actor) { actor = own->id; if (deadT > 0 || fresh) yaw = own->yaw, pitch = -.10f; fresh = true; }
    if (own) { deadT = 0; chest = own->piece[P_CHEST]; } else deadT += dt;
    dead = !own;
    const Actor* a = own;
    if (!own && deadT > (actor ? 2.6f : 0.f)) {      // first a last look at the body, then a living friend
        if (next) watch++;
        const Actor* alive[MAX_PLAYERS]; int n = 0;
        for (int k = 1; k < MAX_PLAYERS; k++) if (const Actor* o = st.actor(st.run.players[(me + k) % MAX_PLAYERS].actor); o && o->alive) alive[n++] = o;
        if (n) a = alive[watch % n];
    }
    next = false;
    feel(st, own);

    // ---- what it is doing ----
    const Piece* body = st.piece(a ? a->piece[P_CHEST] : chest);
    const WeaponEntity* w0 = a ? st.weapon(a->weapon[0]) : nullptr; const WeaponEntity* w1 = a ? st.weapon(a->weapon[1]) : nullptr;
    float reach = .8f; bool bow = false, throws = false;
    for (auto* e : {w0, w1}) if (e) {
        const WeaponDef& d = weaponDef(e->def); reach = std::max(reach, d.length);
        bow |= d.cls == WC_BOW || d.cls == WC_CROSSBOW; throws |= d.cls == WC_THROWN;
    }
    ranged = own && bow; aiming = own && ((bow && ((last & (B_BLOCK | B_ATTACK)) != 0)) || (throws && own->draw > .1f));
    const bool flat = a && (a->status & (ST_KNOCKED | ST_DOWN));
    Vector3 vel = body ? body->vel : Vector3{}; const float run = hypotf(vel.x, vel.z);

    // ---- the pivot ----
    Vector3 at = a ? a->pos : body ? body->x.pos - Vector3{0, .2f, 0} : Vector3{0, arena ? arenaFloorHeight(*arena, 0, 0) : 0, 0};
    if (a) at -= Vector3{vel.x, 0, vel.z} * ((1 - alpha) * SIM_DT);          // between two ticks
    float h = CAM_HEIGHT * (a ? a->body.height / 1.8f : .55f);
    if (flat && body) h = std::clamp(body->x.pos.y - at.y + .55f, .75f, h);
    if (fresh || length(at - feet) > 4) { feet = at; height = h; if (fresh) dist = 3, wall = 9; }
    fresh = false;
    feet.x += (at.x - feet.x) * ease(dt, 30); feet.z += (at.z - feet.z) * ease(dt, 30);
    feet.y += (at.y - feet.y) * ease(dt, 11);                                 // stairs do not rattle the view
    height += (h - height) * ease(dt, 5);
    side += ((own ? 1.f : 0.f) - side) * ease(dt, 4);
    const Vector3 look = lookOf(yaw, pitch), r = yawRight(yaw);
    Vector3 head = feet + Vector3{0, height, 0};
    float out = CAM_SIDE * side;
    if (out > .01f) out = std::max(0.f, clear(head, r, out + .04f, .16f) - .04f);
    Vector3 pivot = head + r * out;

    // ---- distance ----
    float want = own ? 2.65f + std::max(0.f, reach - .8f) * .85f + std::min(run, 6.5f) * .05f : a ? 3.6f : 4.4f;
    if (flat) want += .5f;
    if (aiming) want = 1.75f;
    want = std::min(want, 4.6f);
    dist += (want - dist) * ease(dt, aiming ? 9.f : 3.2f);
    float open = clear(pivot, look * -1.f, dist + .1f, .18f) - .1f;
    if (arena && look.y > 0) {                                                // looking up: stay above the ground
        for (int k = 1; k <= 8; k++) { float d = dist * k / 8; Vector3 p = pivot - look * d; if (p.y < arenaFloorHeight(*arena, p.x, p.z) + .28f && hypotf(p.x, p.z) < arena->radius + 2) { open = std::min(open, dist * (k - 1) / 8 + .1f); break; } }
    }
    open = std::max(open, .35f);
    wall = open < wall ? wall + (open - wall) * ease(dt, 45) : wall + (open - wall) * ease(dt, 5);
    const float d = std::min(dist, wall);
    camPos = pivot - look * d + Vector3{0, .30f * std::max(0.f, 1 - d / 1.1f), 0};   // squeezed: look over the shoulder, not through the skull

    // ---- life ----
    shake = std::clamp(shake - dt * (.55f + 1.5f * shake), 0.f, 1.f);
    kickV = kickV + (kick * -210.f - kickV * 21.f) * dt; kick = kick + kickV * dt;
    const float sm = shakeMul, tr = shake * shake * sm, t = clock * 27;
    bob += dt * (1.2f + run * 1.55f);
    const float sway = own && !aiming ? .0022f + .0011f * std::min(run, 6.f) : .0012f;
    float oy = tr * .055f * (sinf(t * 1.1f) + sinf(t * 1.93f + 1)) * .6f + kick.x * .55f * sm + sway * sinf(bob * .5f) * sm;
    float op = tr * .050f * (sinf(t * 1.37f + 2) + sinf(t * 2.31f)) * .6f + kick.y * .55f * sm + sway * .8f * sinf(bob) * sm;
    float lateral = dot(vel, r);
    roll += ((own ? -lateral * .0028f : 0) - roll) * ease(dt, 6);
    const float rl = roll * sm + tr * .035f * sinf(t * 1.61f + .5f) + kick.x * .25f * sm;
    camPos += (r * sinf(t * 1.27f) + Vector3{0, 1, 0} * sinf(t * 1.71f + 1)) * (tr * .030f);

    float wf = 64 + 8 * ramp(run, 4.4f, 6.4f);
    if (aiming) wf = 50 - (own ? own->draw * 6 : 0);
    if (st.timeScale < .8f) wf -= 5;                                          // lean in when time slows
    if (own && (own->status & ST_DOWN)) wf += 5;
    fov += (wf - fov) * ease(dt, st.timeScale < .8f ? 10.f : 5.f);

    const Vector3 v = lookOf(yaw + oy, pitch + op), vr = yawRight(yaw + oy), up = normalize(cross(vr, v));
    camPos.y = std::max(camPos.y, (arena ? arenaFloorHeight(*arena, camPos.x, camPos.z) : 0) + .12f);

    // ---- the pad turns toward the nearest foe in view ----
    lock = false;
    if (gamepad >= 0 && own && !ranged) {
        float best = 1e9f;
        for (auto& o : st.actors) if (o.alive && o.team != own->team && !(o.status & ST_DOWN)) {
            Vector3 e = o.pos - own->pos; float l = hypotf(e.x, e.z); if (l > 6.5f || l < .3f) continue;
            float y = atan2f(e.x, e.z), off = fabsf(wrapAngle(y - yaw)); if (off > 1.05f) continue;
            if (float q = l + off * 3; q < best) best = q, lock = true, lockYaw = y;
        }
    }
    return {camPos, camPos + v * 4, normalize(up + vr * rl), fov, CAMERA_PERSPECTIVE};
}
