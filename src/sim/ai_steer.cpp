#include "sim/ai_steer.h"

void SteerWorld::setArena(const ArenaDef* a) {
    if (a == arena && a) return;
    arena = a; obs.clear();
    if (a) {
        radius = a->radius;
        for (auto& c : a->colliders) {
            if (c.shape == ArenaCollider::MESH) continue;
            Vector3 p = c.x.pos;
            float r = c.shape == ArenaCollider::CYLINDER ? c.half.x : std::max(c.half.x, c.half.z);
            if (r > 1.8f || p.y + c.half.y < .4f || p.y - c.half.y > 1.7f) continue;      // floors, walls, lintels
            if (sqrtf(p.x * p.x + p.z * p.z) > radius) continue;
            obs.push_back({p, r, false});
        }
    }
    fixed = obs.size();
}
void SteerWorld::refresh(const GameState& st) {
    obs.resize(fixed);
    for (auto& p : st.props) {
        if (p.broken || p.x.pos.y > 2.6f) continue;
        float r = 0; bool hz = false;
        switch (p.type) {
            case PROP_BARREL: r = .42f; break;
            case PROP_EXPLOSIVE: r = .55f; break;
            case PROP_CAGE: r = .75f; break;
            case PROP_COLUMN: r = .55f; break;
            case PROP_STATUE_HEAD: r = .55f; break;
            case PROP_SPIKES: r = 1.0f; hz = true; break;
            case PROP_SAW: r = 1.0f; hz = true; break;
            case PROP_BRAZIER: r = .65f; hz = true; break;
            case PROP_PENDULUM: r = 1.1f; hz = true; break;
            default: continue;
        }
        obs.push_back({p.x.pos, r * std::max(.3f, p.scale), hz});
    }
}
bool SteerWorld::nearHazard(Vector3 p, float m) const {
    for (auto& o : obs) {
        if (!o.hazard) continue;
        float dx = o.pos.x - p.x, dz = o.pos.z - p.z, r = o.r + m;
        if (dx * dx + dz * dz < r * r) return true;
    }
    return false;
}

Vector3 steer(const SteerWorld& sw, const SimWorld* sim, Vector3 pos, Vector3 want, Vector3 last, float bodyR) {
    want.y = 0; last.y = 0;
    float speed = std::min(1.f, length(want));
    constexpr int N = 16;
    constexpr float LOOK = 1.5f;
    static const auto dirs = [] { std::array<Vector3, N> d; for (int k = 0; k < N; k++) d[k] = yawForward(k * 2 * PI / N); return d; }();
    const Obstacle* near[12]; int nn = 0; bool inHazard = false;
    for (auto& o : sw.obs) {
        float dx = o.pos.x - pos.x, dz = o.pos.z - pos.z, r = o.r + bodyR + LOOK + .3f, d2 = dx * dx + dz * dz;
        if (d2 > r * r || nn == 12) continue;
        near[nn++] = &o;
        float q = o.r + bodyR + .1f;
        inHazard |= o.hazard && d2 < q * q;
    }
    if (speed < .05f && !inHazard) return {};
    Vector3 wd = normalize(want, {}), ld = normalize(last, {});
    float here = sqrtf(pos.x * pos.x + pos.z * pos.z);
    float score[N];
    for (int k = 0; k < N; k++) {
        Vector3 d = dirs[k], e = pos + d * LOOK;
        float s = dot(d, wd) + .22f * dot(d, ld);
        for (int n = 0; n < nn; n++) {
            const Obstacle& o = *near[n];
            Vector3 rel = o.pos - pos; rel.y = 0;
            float R = o.r + bodyR + (o.hazard ? .35f : .12f), dist = length(rel);
            if (dist < R) { s -= (o.hazard ? 3.f : .8f) * dot(d, rel) / std::max(.1f, dist); continue; }   // already in it: leave
            float along = std::clamp(dot(rel, d), 0.f, LOOK), miss = length(rel - d * along);
            if (miss < R) s -= (o.hazard ? 2.4f : 1.3f) * (1.15f - .5f * along / LOOK);
        }
        float out = sqrtf(e.x * e.x + e.z * e.z);
        if (out > sw.radius - .35f && out > here) s -= 1.6f;
        score[k] = s;
    }
    for (int tries = 0; tries < 6; tries++) {
        int b = 0;
        for (int k = 1; k < N; k++) if (score[k] > score[b]) b = k;
        Vector3 d = dirs[b];
        if (sim) {
            Vector3 from = pos + Vector3{0, .7f, 0}, hit;
            if (sim->rayStatic(from, from + d * (bodyR + .75f), &hit)) { score[b] -= 2.f; continue; }
            Vector3 edge = pos + d * .8f;
            if (!sim->rayStatic(edge + Vector3{0, .6f, 0}, edge - Vector3{0, 1.6f, 0})) { score[b] -= 4.f; continue; }
        }
        // Keep the exact wish when nothing forced a detour
        if (dot(d, wd) > cosf(PI / N + .02f)) d = wd;
        return d * std::max(speed, inHazard ? .8f : 0.f);
    }
    return {};
}
