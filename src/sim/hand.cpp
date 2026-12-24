#include "sim/hand.h"
#include "core/vec.h"

namespace {
const Vector2 GUARD{.22f, .12f};                 // where the blade rests
constexpr float LOOK = .0018f, DRAW = .0032f;    // radians and blade units per mouse count
constexpr float RIM = .94f;                      // how far out a cut starts and ends
float ease(float dt, float rate) { return 1 - expf(-rate * dt); }
}  // namespace

void Hand::look(Vector2 d, float k) {
    const Vector2 turn = Vector2{d.x, invert ? -d.y : d.y} * (LOOK * lookSens * k);
    yaw -= turn.x; pitch -= turn.y; swept = swept + turn;
}

// The way the mouse is going, or zero when it is as good as still.
Vector2 Hand::wish() const { return Vector2Length(flow) > 14 ? Vector2Normalize({flow.x, -flow.y}) : Vector2{}; }

void Hand::rest(float dt) {                      // back to guard, slowly enough that the simulation does not call it a swing
    if ((still += dt) < .45f) return;
    Vector2 e = GUARD - blade; float m = Vector2Length(e), step = std::min(m * 2.6f, .95f) * std::min(1.f, (still - .45f) * 3) * dt;
    if (m > 1e-4f) blade = blade + e * std::min(1.f, step / m);
}

void Hand::strike(Vector2 dir) {
    float l = Vector2Length(dir);
    if (l < .01f && thrusty) { phase = REST; next = false; still = 0; stab = .28f; return; }      // long enough to wait for the arm to come back
    if (l < .01f) dir = {blade.x > .05f ? -1.f : 1.f, -.24f}, l = Vector2Length(dir);     // forehand first, then back again
    if (low) dir = {dir.x > 0 ? .22f : -.22f, -1}, l = Vector2Length(dir);      // whoever lies down is chopped
    dir = dir / l;
    // The flick that gave the cut its direction also moved the eyes. If they were on the foe before it, go back there.
    back = {};
    if (off && off(yaw + swept.x, pitch + swept.y) < off(yaw, pitch) - .005f) back = swept;
    swept = {};
    a0 = dir * -RIM; a1 = dir * RIM; from = blade; still = 0; next = false;
    // the weapon has to get there too, so a heavy one takes its time
    const float way = Vector2Distance(blade, a0);
    phase = WINDUP; t = 0; T = way < .25f ? .03f : (.05f + .085f * way) * (.45f + .55f * heft);
}

bool Hand::stabbing(Intent& in, float dt) {
    if (stab <= 0) return false;
    stab -= dt; in.buttons = (in.buttons & ~B_ATTACK) | B_THRUST;
    return true;
}

bool Hand::run(Intent& in, float dt) {
    if (phase < WINDUP) return false;
    t += dt; still = 0;
    if (const float q = ease(dt, 30); back.x || back.y) { yaw += back.x * q; pitch += back.y * q; back = back * (1 - q); }
    if (phase == WINDUP) {
        const float x = std::min(1.f, t / T);
        blade = Vector2Lerp(from, a0, x * (2 - x));
        // to the other side the blade goes over the head, not through whoever stands in front
        if (from.x * a0.x < 0 && fabsf(from.x - a0.x) > .5f) blade.y += (1.f - blade.y) * .9f * sinf(PI * x * (2 - x));
        if (t >= T + .05f * heft) { phase = CUT; t = 0; T = .10f + .035f * heft; }
    } else if (phase == CUT) {
        blade = Vector2Lerp(a0, a1, std::min(1.f, t / T));
        if (t >= T) { phase = FOLLOW; t = 0; T = .06f + .11f * heft; }
    } else if (t >= T) {
        phase = REST;
        if (next) strike(nextDir);
    }
    if (phase == WINDUP || phase == CUT) in.buttons |= B_ATTACK; else if (phase == FOLLOW) in.buttons &= ~B_ATTACK;
    return phase != REST;
}

void Hand::step(Vector2 d, Intent& in, float dt) {
    const bool down = in.buttons & B_ATTACK, press = down && !was, lift = !down && was;
    was = down;
    flow = flow * expf(-dt / .10f) + d; swept = swept * expf(-dt / .12f);
    stabbing(in, dt);
    if (looking) {
        phase = REST; next = false; look(d, zoom);
        blade = Vector2Lerp(blade, GUARD, ease(dt, 3));
    } else if (in.buttons & B_BLOCK) {           // half eyes, half guard; also calls off a cut
        phase = REST; next = false; still = 0; look(d, .6f);
        blade = blade + Vector2{d.x, -d.y} * (DRAW * .55f * bladeSens);
        if (float l = Vector2Length(blade); l > 1) blade = blade / l;
    } else if (in.buttons & B_THRUST) {
        phase = REST; look(d, 1); still = 0;
    } else {
        if (phase >= WINDUP) {
            look(d, .45f);
            if (press) next = true, nextDir = {};
            if (next && Vector2Length(wish()) > 0 && t < T) nextDir = wish();
        }
        if (!run(in, dt)) {
            if (press) phase = HOLD, t = moved = 0;
            if (phase == HOLD) {
                t += dt; still = 0;
                const float gain = DRAW * bladeSens; moved += Vector2Length(d) * gain;
                if (moved > .16f) {              // drawing: the mouse is the blade
                    Vector2 nb = blade + Vector2{d.x, -d.y} * gain; float l = Vector2Length(nb);
                    if (l > 1) { const Vector2 over = nb * ((l - 1) / l / gain); look({over.x, -over.y}, .30f); nb = nb / l; }
                    blade = nb;
                } else {
                    look(d, .5f);
                    if (t > .2f) {               // held still: gather strength for a cut
                        const Vector2 to = Vector2{blade.x >= 0 ? RIM : -RIM, .24f};
                        blade = Vector2Lerp(blade, to, ease(dt, 5 / heft));
                    }
                }
                if (lift) { phase = REST; if (moved < .16f || (t < .16f && moved < .8f)) { strike(wish()); run(in, dt); } }
            } else { look(d, 1); rest(dt); }
        }
        if (lock && phase != REST && (!off || off(yaw, pitch) > .01f)) yaw += wrapAngle(lockYaw - yaw) * ease(dt, 4);
    }
    yaw = wrapAngle(yaw); pitch = std::clamp(pitch, -1.15f, .95f);
    in.yaw = yaw; in.pitch = pitch; in.blade = blade; in.buttons |= B_AIMED;
}
