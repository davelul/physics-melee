#include "sim/ai_steer.h"
#include <cstring>
#include <queue>
#include "world/hazards.h"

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
            float R = o.r + bodyR + (o.hazard ? .2f : .12f), dist = length(rel);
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
            Vector3 from = pos + Vector3{0, .9f, 0}, hit;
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

// ------------------------------------------------------------------------------- walking map
namespace { constexpr float STEP = .43f; }

void NavGrid::bake(const SimWorld& w, float radius) {
    org = -(radius + 2.5f); n = (int)ceilf(-2 * org / CELL);
    height.assign((size_t)n * n, 99.f); extra.assign((size_t)n * n, 0); fields.clear();
    const bool lava = w.arena() && !strcmp(w.arena()->name, "Smia");
    for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) {
        Vector3 p{org + (x + .5f) * CELL, 2.1f, org + (z + .5f) * CELL}, hit;
        float r = sqrtf(p.x * p.x + p.z * p.z);
        if (r > radius + 2.4f || !w.rayStatic(p, {p.x, -2.5f, p.z}, &hit) || hit.y > 1.7f) continue;
        if (lava && r > LAVA_R0 && r < LAVA_R1 && hit.y < LAVA_Y + .08f) continue;
        height[z * n + x] = hit.y;
    }
}
void NavGrid::updateProps(const SteerWorld& sw) {
    std::fill(extra.begin(), extra.end(), (uint8_t)0);
    for (auto& o : sw.obs) {
        float r = o.r + (o.hazard ? .35f : .2f), wide = r + .5f;
        for (int z = at(o.pos.z - wide); z <= at(o.pos.z + wide); z++) for (int x = at(o.pos.x - wide); x <= at(o.pos.x + wide); x++) {
            float dx = org + (x + .5f) * CELL - o.pos.x, dz = org + (z + .5f) * CELL - o.pos.z, d = sqrtf(dx * dx + dz * dz);
            uint8_t& e = extra[z * n + x];
            if (d < r) e = std::max<uint8_t>(e, o.hazard ? 254 : 200); else if (d < wide) e = std::max<uint8_t>(e, 20);
        }
    }
}
void NavGrid::aim(uint16_t id, Vector3 pos) {
    if (!n) return;
    Field* f = nullptr; for (auto& q : fields) if (q.id == id) f = &q;
    if (!f) { if (fields.size() >= 6) fields.erase(fields.begin()); fields.push_back({id, {}}); f = &fields.back(); }
    f->d.assign(height.size(), 1e9f);
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    int s = cell(pos); f->d[s] = 0; q.push({0, s});
    while (!q.empty()) {
        auto [d, c] = q.top(); q.pop();
        if (d > f->d[c]) continue;
        int cx = c % n, cz = c / n;
        float h = height[c] < 90 ? height[c] : pos.y;
        for (int k = 0; k < 8; k++) {
            static const int DX[] = {1, -1, 0, 0, 1, 1, -1, -1}, DZ[] = {0, 0, 1, -1, 1, -1, 1, -1};
            int x = cx + DX[k], z = cz + DZ[k]; if (x < 0 || z < 0 || x >= n || z >= n) continue;
            int o = z * n + x; if (!open(o) || fabsf(height[o] - h) > STEP) continue;
            if (k > 3 && (!open(cz * n + x) || !open(z * n + cx))) continue;    // no squeezing past corners
            float hug = 0;                                                       // rather not scrape along walls
            for (int j = 0; j < 4; j++) { int a = x + DX[j], b = z + DZ[j]; if (a >= 0 && b >= 0 && a < n && b < n && !open(b * n + a)) hug = .6f; }
            float nd = d + (k > 3 ? 1.414f : 1.f) * (1 + hug + extra[o] * .06f);
            if (nd < f->d[o]) { f->d[o] = nd; q.push({nd, o}); }
        }
    }
}
bool NavGrid::clear(Vector3 a, Vector3 b) const {
    Vector3 d = b - a; d.y = 0; float l = length(d); d = normalize(d);
    Vector3 side{-d.z * .28f, 0, d.x * .28f};
    float ph = height[cell(a)];
    for (float t = .25f; t < l; t += .25f) {
        Vector3 p = a + d * t; int c = cell(p);
        if (!open(c) || extra[c] > 50 || (ph < 90 && fabsf(height[c] - ph) > STEP)) return false;
        for (float s : {-1.f, 1.f}) { int e = cell(p + side * s); if (!open(e) || extra[e] > 200) return false; }
        ph = height[c];
    }
    return true;
}
Vector3 NavGrid::lead(uint16_t id, Vector3 from, Vector3 to) const {
    Vector3 direct = to - from; direct.y = 0;
    const Field* f = nullptr; for (auto& q : fields) if (q.id == id) f = &q;
    if (!n || !f || length(direct) < 1.6f || clear(from, to)) return normalize(direct, {});
    // Follow the field a few cells ahead and cut corners where the view allows it
    int c = cell(from), best = c;
    if (f->d[c] > 1e8f) {   // standing in a blocked cell: any neighbour that leads somewhere
        int cx = c % n, cz = c / n; float bd = 1e8f;
        for (int z = std::max(0, cz - 2); z <= std::min(n - 1, cz + 2); z++) for (int x = std::max(0, cx - 2); x <= std::min(n - 1, cx + 2); x++)
            if (f->d[z * n + x] < bd) bd = f->d[z * n + x], best = z * n + x;
        if (bd >= 1e8f) return normalize(direct, {});
        Vector3 p{org + (best % n + .5f) * CELL - from.x, 0, org + (best / n + .5f) * CELL - from.z};
        return normalize(p, {});
    }
    Vector3 out = normalize(direct, {});
    for (int k = 0; k < 7; k++) {
        int cx = c % n, cz = c / n, nb = c; float bd = f->d[c];
        for (int z = std::max(0, cz - 1); z <= std::min(n - 1, cz + 1); z++) for (int x = std::max(0, cx - 1); x <= std::min(n - 1, cx + 1); x++)
            if (f->d[z * n + x] < bd && ((x == cx || z == cz) || (open(cz * n + x) && open(z * n + cx)))) bd = f->d[z * n + x], nb = z * n + x;
        if (nb == c) break;
        c = nb;
        Vector3 p{org + (c % n + .5f) * CELL, from.y, org + (c / n + .5f) * CELL};
        if (k > 0 && !clear(from, p)) break;
        out = normalize(Vector3{p.x - from.x, 0, p.z - from.z}, out);
    }
    return out;
}
