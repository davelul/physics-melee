#include "world/arena_kit.h"
#include <mutex>
using namespace mk;

std::shared_ptr<const ArenaDef> arenaGropa(uint16_t, uint32_t), arenaSlaktehuset(uint16_t, uint32_t), arenaKlosteret(uint16_t, uint32_t), arenaGalgehaugen(uint16_t, uint32_t),
    arenaSmia(uint16_t, uint32_t), arenaTronsalen(uint16_t, uint32_t), arenaIsen(uint16_t, uint32_t), arenaBeinhuset(uint16_t, uint32_t);

int arenaCount() { return 8; }
std::shared_ptr<const ArenaDef> buildArena(uint16_t id, uint32_t seed) {
    static std::mutex mx;
    static std::vector<std::pair<uint64_t, std::shared_ptr<const ArenaDef>>> cache;   // sim, renderer and gore all ask for the same one
    uint64_t key = (uint64_t)id << 32 | seed;
    std::lock_guard<std::mutex> lock(mx);
    for (auto& c : cache) if (c.first == key) return c.second;
    static decltype(&arenaGropa) const F[] = {arenaGropa, arenaSlaktehuset, arenaKlosteret, arenaGalgehaugen, arenaSmia, arenaTronsalen, arenaIsen, arenaBeinhuset};
    auto a = F[id % arenaCount()](id, seed);
    if (cache.size() >= 3) cache.erase(cache.begin());
    cache.push_back({key, a});
    return a;
}

float arenaFloorHeight(const ArenaDef& a, float x, float z) {
    float best = -1e9f;
    for (int k = 0; k < a.floorColliders; k++) {
        const ArenaCollider& c = a.colliders[k];
        if (c.shape == ArenaCollider::CYLINDER) {
            float dx = x - c.x.pos.x, dz = z - c.x.pos.z;
            if (dx * dx + dz * dz <= c.half.x * c.half.x) best = std::max(best, c.x.pos.y + c.half.y);
        } else if (c.shape == ArenaCollider::BOX) {   // slab test with a vertical ray
            Vector3 o = c.x.inv({x, 0, z}), d = c.x.invDir({0, 1, 0}); float t0 = -1e9f, t1 = 1e9f;
            for (int ax = 0; ax < 3; ax++) {
                float p = (&o.x)[ax], q = (&d.x)[ax], h = (&c.half.x)[ax];
                if (fabsf(q) < 1e-5f) { if (fabsf(p) > h) t1 = -1e9f; continue; }
                float u = (-h - p) / q, w = (h - p) / q;
                t0 = std::max(t0, std::min(u, w)); t1 = std::min(t1, std::max(u, w));
            }
            if (t1 >= t0) best = std::max(best, t1);
        } else {
            const CpuMesh& m = *c.mesh; Vector3 q = c.x.inv({x, 0, z});
            for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
                Vector3 A = m.v[m.i[t]].p, B = m.v[m.i[t + 1]].p, C = m.v[m.i[t + 2]].p;
                if (q.x < std::min({A.x, B.x, C.x}) || q.x > std::max({A.x, B.x, C.x}) || q.z < std::min({A.z, B.z, C.z}) || q.z > std::max({A.z, B.z, C.z})) continue;
                float det = (B.x - A.x) * (C.z - A.z) - (C.x - A.x) * (B.z - A.z);
                if (fabsf(det) < 1e-9f) continue;
                float u = ((q.x - A.x) * (C.z - A.z) - (C.x - A.x) * (q.z - A.z)) / det, w = ((B.x - A.x) * (q.z - A.z) - (q.x - A.x) * (B.z - A.z)) / det;
                if (u < -1e-4f || w < -1e-4f || u + w > 1.0002f) continue;
                best = std::max(best, A.y + (B.y - A.y) * u + (C.y - A.y) * w + c.x.pos.y);
            }
        }
    }
    return best < -1e8f ? 0 : best;
}

// ---------------------------------------------------------------------------------------------------------- maker
ArenaMaker::ArenaMaker(uint16_t id, uint32_t seed, const char* name, float radius, Vector3 light, int paper)
    : v(*(a->visual = std::make_shared<CpuMesh>())), r(seed * 131u + id * 7919u + 17u) {
    a->id = id; a->name = name; a->radius = radius; a->lightDir = normalize(light); a->paper = paper;
}
std::shared_ptr<const ArenaDef> ArenaMaker::finish() {
    a->floorColliders = (int)floors.size();
    a->colliders.insert(a->colliders.begin(), floors.begin(), floors.end());
    bakeOcclusion(v, .2f, 1.5f, .62f);
    return a;
}
void ArenaMaker::solid(const CpuMesh& m, const Xform& x) {
    vis(m, x); Vector3 lo, hi; m.bounds(lo, hi);
    colBox({x.apply((lo + hi) * .5f), x.rot}, (hi - lo) * .5f);
}
void ArenaMaker::prop(PropType t, Vector3 p, float yaw, float scale, float phase) {
    Prop q; q.id = (uint32_t)a->props.size() + 1; q.type = t; q.x = q.prevX = at(p, yaw); q.scale = scale; q.t = phase; a->props.push_back(q);
}
bool ArenaMaker::spot(float rad, float minR, float maxR, Vector3& out) {
    for (int k = 0; k < 160; k++) {
        float q = sqrtf(r.range(minR * minR, maxR * maxR)), an = r.range(0, 2 * PI), x = sinf(an) * q, z = cosf(an) * q; bool ok = true;
        for (auto& d : taken) if (hypotf(x - d.x, z - d.z) < d.r + rad + .75f) { ok = false; break; }
        if (!ok) continue;
        block(x, z, rad); out = {x, ground(x, z), z}; return true;
    }
    return false;
}
float ArenaMaker::ground(float x, float z) const { ArenaDef t; t.colliders = floors; t.floorColliders = (int)floors.size(); return arenaFloorHeight(t, x, z); }
void ArenaMaker::enemy(float x, float z) { a->enemySpawns.push_back({x, ground(x, z) + .05f, z}); block(x, z, .6f); }
void ArenaMaker::players(float z, float sp) { for (int k = 0; k < MAX_PLAYERS; k++) { float x = (k - 1.5f) * sp; a->playerSpawns.push_back({x, ground(x, z) + .05f, z}); block(x, z, .8f); } }

// ---- floors
void ArenaMaker::floorDisc(float R, float y, uint8_t surf, int rings, uint8_t shade) {
    Soup s; const int seg = 48;
    for (int i = 0; i < rings; i++) for (int j = 0; j < seg; j++) {
        float a0 = R * i / rings, a1 = R * (i + 1) / rings, t0 = 2 * PI * j / seg, t1 = 2 * PI * (j + 1) / seg;
        auto P = [&](float q, float t) { return Vector3{sinf(t) * q, y, cosf(t) * q}; };
        s.quad(P(a0, t0), P(a1, t0), P(a1, t1), P(a0, t1), surf, (uint8_t)(shade * r.range(.93f, 1.05f)));
    }
    vis(s.done(30, false));
    floors.push_back({ArenaCollider::CYLINDER, at({0, y - 1, 0}), {R, 1, R}, nullptr});
}
static void tile(Soup& s, const std::vector<Vector3>& p, float gap, float depth, uint8_t shade) {   // CCW seen from above
    size_t n = p.size(); Vector3 c{}; for (auto& q : p) c += q / (float)n;
    std::vector<Vector3> in, lo;
    for (auto& q : p) { Vector3 d = normalize(c - q); in.push_back(q + d * (gap + .022f)); lo.push_back(q + d * gap - Vector3{0, .016f, 0}); }
    for (size_t k = 0; k < n; k++) {
        size_t q = (k + 1) % n; s.tri(c, in[k], in[q], SURF_STONE, shade); s.quad(lo[k], lo[q], in[q], in[k], SURF_STONE, (uint8_t)(shade * .82f));
        s.quad(lo[k] - Vector3{0, depth, 0}, lo[q] - Vector3{0, depth, 0}, lo[q], lo[k], SURF_STONE, (uint8_t)(shade * .4f));
    }
}
void ArenaMaker::floorTilesRound(float r0, float r1, float y, float ts, bool col) {
    Soup s; int rings = std::max(1, (int)((r1 - r0) / ts + .5f));
    for (int i = 0; i < rings; i++) {
        float a0 = r0 + (r1 - r0) * i / rings, a1 = r0 + (r1 - r0) * (i + 1) / rings; int n = std::max(6, (int)(2 * PI * (a0 + a1) * .5f / (ts * 1.25f))); float off = r.f();
        std::vector<float> cut; for (int k = 0; k < n; k++) cut.push_back((k + off + r.range(-.16f, .16f)) * 2 * PI / n);
        for (int k = 0; k < n; k++) {
            float t0 = cut[k], t1 = k + 1 < n ? cut[k + 1] : cut[0] + 2 * PI; std::vector<Vector3> p; auto P = [&](float q, float t) { return Vector3{sinf(t) * q, y, cosf(t) * q}; };
            int m = a0 < .01f ? 0 : 1 + (int)(ts * 1.2f / .8f);
            p.push_back(P(a1, t0)); for (int j = 1; j <= m; j++) p.push_back(P(a1, t0 + (t1 - t0) * j / m)); if (!m) p.push_back(P(a1, t1));
            if (a0 > .01f) for (int j = m; j >= 0; j--) p.push_back(P(a0, t0 + (t1 - t0) * j / m)); else p.push_back(P(0, 0));
            tile(s, p, .012f, .03f, (uint8_t)r.range(108, 146));
        }
    }
    const int seg = 48; for (int j = 0; j < seg; j++) { float t0 = 2 * PI * j / seg, t1 = 2 * PI * (j + 1) / seg; auto P = [&](float q, float t) { return Vector3{sinf(t) * q, y - .04f, cosf(t) * q}; }; s.quad(P(r0, t0), P(r1, t0), P(r1, t1), P(r0, t1), SURF_STONE, 40); }
    vis(s.done(12, false));
    if (col) floors.push_back({ArenaCollider::CYLINDER, at({0, y - 1, 0}), {r1, 1, r1}, nullptr});
}
void ArenaMaker::floorTilesRect(float x0, float x1, float z0, float z1, float y, float ts, float missing, bool col) {
    Soup s; int nz = std::max(1, (int)((z1 - z0) / ts + .5f)); float dz = (z1 - z0) / nz;
    for (int j = 0; j < nz; j++) {
        float x = x0, za = z0 + dz * j, zb = za + dz;
        while (x < x1 - .01f) {
            float w = ts * r.range(.85f, 1.6f); if (x == x0) w *= r.range(.5f, 1); if (x1 - x - w < ts * .4f) w = x1 - x;
            float xe = x + w; uint8_t sh = (uint8_t)r.range(108, 146);
            if (!r.chance(missing)) {
                if (r.chance(.12f)) {   // cracked across
                    float u = r.range(.3f, .7f), q = r.range(.3f, .7f); Vector3 m0{x + w * u, y, zb}, m1{x + w * q, y, za}, mm{x + w * .5f, y, (za + zb) * .5f + r.range(-.08f, .08f)};
                    tile(s, {{x, y, zb}, m0, mm, m1, {x, y, za}}, .010f, .03f, sh); tile(s, {m0, {xe, y, zb}, {xe, y, za}, m1, mm}, .010f, .03f, (uint8_t)(sh * .92f));
                } else tile(s, {{x, y, zb}, {xe, y, zb}, {xe, y, za}, {x, y, za}}, .012f, .03f, sh);
            }
            x = xe;
        }
    }
    int nx = std::max(1, (int)((x1 - x0) / 2)), mz = std::max(1, (int)((z1 - z0) / 2));
    if (missing <= 0) for (int i = 0; i < nx; i++) for (int j = 0; j < mz; j++) { float a0 = x0 + (x1 - x0) * i / nx, a1 = x0 + (x1 - x0) * (i + 1) / nx, b0 = z0 + (z1 - z0) * j / mz, b1 = z0 + (z1 - z0) * (j + 1) / mz; s.quad({a0, y - .04f, b1}, {a1, y - .04f, b1}, {a1, y - .04f, b0}, {a0, y - .04f, b0}, SURF_STONE, 40); }
    vis(s.done(12, false));
    if (col) floors.push_back({ArenaCollider::BOX, at({(x0 + x1) * .5f, y - 1, (z0 + z1) * .5f}), {(x1 - x0) * .5f, 1, (z1 - z0) * .5f}, nullptr});
}
void ArenaMaker::floorHeight(float R, float cell, const std::function<float(float, float)>& h, uint8_t surf, const std::function<float(float, float)>& sh) {
    int n = (int)ceilf(R / cell); Soup s;
    auto P = [&](int i, int j) { float x = i * cell, z = j * cell; return Vector3{x, h(x, z), z}; };
    for (int i = -n; i < n; i++) for (int j = -n; j < n; j++) {
        float cx = (i + .5f) * cell, cz = (j + .5f) * cell; if (hypotf(cx, cz) > R + cell) continue;
        const uint8_t q = 128; Vector3 A = P(i, j), B = P(i + 1, j), C = P(i + 1, j + 1), D = P(i, j + 1);
        if ((i + j) & 1) { s.tri(A, D, C, surf, q); s.tri(A, C, B, surf, q); } else { s.tri(A, D, B, surf, q); s.tri(B, D, C, surf, q); }
    }
    CpuMesh m = s.done(60, false); tintBy(m, [&](const Vtx& q) { return sh(q.p.x, q.p.z); }); vis(m);
    floors.push_back({ArenaCollider::MESH, {}, {}, std::make_shared<CpuMesh>(m)});
}
void ArenaMaker::platform(float x0, float x1, float z0, float z1, float y, float ts) {
    floorTilesRect(x0, x1, z0, z1, y, ts, 0, false);
    floors.push_back({ArenaCollider::BOX, at({(x0 + x1) * .5f, y * .5f - .25f, (z0 + z1) * .5f}), {(x1 - x0) * .5f, y * .5f + .25f, (z1 - z0) * .5f}, nullptr});
    auto side = [&](Vector3 p, Vector3 q, float yaw) {
        float len = length(q - p); int n = std::max(1, (int)(len / .9f)); Vector3 out = yawForward(yaw);
        for (int k = 0; k < n; k++) { Vector3 c = lerp(p, q, (k + .5f) / n) - out * .12f; vis(stone({len / n * .5f - .008f, y * .5f, .12f}, .03f, r, .012f), {c.x, y * .5f - .004f, c.z}, yaw); }
    };
    side({x0, 0, z0}, {x1, 0, z0}, PI); side({x0, 0, z1}, {x1, 0, z1}, 0); side({x0, 0, z0}, {x0, 0, z1}, -PI / 2); side({x1, 0, z0}, {x1, 0, z1}, PI / 2);
}
void ArenaMaker::stairs(Vector3 p, float yaw, float w, int n, float rise, float run) {
    Xform b = at(p, yaw);
    for (int k = 0; k < n; k++) {
        float y = rise * (k + 1), z = run * k; int m = std::max(1, (int)(w / 1.3f)); float len = run * (n - k);
        for (int q = 0; q < m; q++) vis(stone({w / m * .5f - .006f, rise * .5f, run * .5f + .04f}, .02f, r, .004f, SURF_STONE, .1f), b.mul(at({-w * .5f + w * (q + .5f) / m, y - rise * .5f - .002f, z + run * .5f + .04f})));
        floors.push_back({ArenaCollider::BOX, b.mul(at({0, y * .5f - .1f, z + len * .5f})), {w * .5f, y * .5f + .1f, len * .5f}, nullptr});
    }
}

// ---- boundaries
void ArenaMaker::roundWall(float R, float dep, float bl, float course, const std::function<float(float)>& height, const std::vector<Gap>& gaps, float colH) {
    auto open = [&](float t) { for (auto& g : gaps) if (fabsf(wrapAngle(t - g.ang)) < g.half) return true; return false; };
    int n = (int)(2 * PI * R / bl);
    for (int c = 0; c < 40; c++) {
        float y = c * course; bool any = false;
        for (int k = 0; k < n; k++) {
            float t = (k + (c & 1 ? .5f : 0)) * 2 * PI / n, top = height(t); if (y + course * .5f > top) continue;
            any = true; if (open(t)) continue;
            float d = dep * r.range(.94f, 1.06f), jut = r.range(-.03f, .03f);
            vis(stone({bl * .5f * (R + dep) / R - .008f, course * .5f - .006f, d * .5f}, .035f, r, .02f), {sinf(t) * (R + dep * .5f + jut), y + course * .5f, cosf(t) * (R + dep * .5f + jut)}, t);
        }
        if (!any) break;
    }
    int m = 36; for (int k = 0; k < m; k++) { float t = (k + .5f) * 2 * PI / m; colBox(at({sinf(t) * (R + .5f), colH * .5f - .5f, cosf(t) * (R + .5f)}, t), {(R + 1) * tanf(PI / m), colH * .5f + .5f, .5f}); }
}
void ArenaMaker::wall(Vector3 p0, Vector3 p1, float h, float dep, float bl, float course, float ragged, bool col) {
    Vector3 d = normalize(p1 - p0), out{d.z, 0, -d.x}; float len = length(p1 - p0), yaw = atan2f(-out.x, -out.z);
    int n = std::max(1, (int)(len / bl + .5f)), rows = std::max(1, (int)(h / course + .5f)); float w = len / n;
    for (int c = 0; c < rows; c++) for (int k = 0; k <= n; k++) {
        float a0 = (c & 1 ? k - .5f : k) * w, a1 = a0 + w; a0 = std::max(a0, 0.f); a1 = std::min(a1, len); if (a1 - a0 < .05f) continue;
        if (ragged > 0 && c * course > h * (1 - ragged * (.5f + .5f * sinf((a0 + a1) * .9f + h * 7) * cosf((a0 + a1) * .37f)))) continue;
        Vector3 q = p0 + d * ((a0 + a1) * .5f) + out * (dep * .5f + r.range(-.02f, .02f));
        vis(stone({(a1 - a0) * .5f - .007f, course * .5f - .006f, dep * .5f}, .03f, r, .015f), {q.x, p0.y + (c + .5f) * course, q.z}, yaw);
    }
    if (col) { Vector3 q = (p0 + p1) * .5f + out * .5f; colBox(at({q.x, p0.y + 3, q.z}, yaw), {len * .5f + .5f, 3.5f, .5f}); }
}
void ArenaMaker::gate(Vector3 p, float yaw, float w, float h, bool port) {
    Xform b = at(p, yaw); float sy = h - w * .5f - .1f;
    vis(arch(w * .5f, sy, .45f, .8f, false, r.next()), b.mul(at({0, 0, -.2f})));
    CpuMesh dark; Soup s; float d = -1.6f, W = w * .5f + .05f;   // black tunnel
    s.quad({-W, 0, d}, {W, 0, d}, {W, h + .3f, d}, {-W, h + .3f, d}, SURF_STONE, 4); s.quad({-W, 0, 0}, {-W, 0, d}, {-W, h, d}, {-W, h, 0}, SURF_STONE, 14); s.quad({W, 0, d}, {W, 0, 0}, {W, h, 0}, {W, h, d}, SURF_STONE, 14); s.quad({-W, .01f, 0}, {W, .01f, 0}, {W, .01f, d}, {-W, .01f, d}, SURF_STONE, 20); s.quad({-W, h, d}, {W, h, d}, {W, h, 0}, {-W, h, 0}, SURF_STONE, 10);
    vis(s.done(20, false), b);
    if (port) vis(gridBars(w + .1f, h, (int)(w / .24f), (int)(h / .5f), .026f), b.mul(at({0, 0, -.25f})));
    colBox(b.mul(at({0, h * .5f, -.75f})), {w * .5f + .4f, h * .5f + .2f, .5f});
}

// ---- backdrop
void ArenaMaker::mountains(float R0, float h0, float h1, uint8_t shade, float base, float from, float to) {
    // overlapping peaks, each a jagged pyramid with a lit and a dark side
    Soup s; Vector3 L = a->lightDir; float ph = r.range(0, 9);
    for (int layer = 1; layer >= 0; layer--) {
        int n = (int)((layer ? 17 : 23) * (to - from) / (2 * PI));
        for (int k = 0; k < n; k++) {
            float t = from + (to - from) * (k + r.range(-.3f, .3f)) / n, e = saturate(.45f + .3f * sinf(t * 3 + ph) + .25f * sinf(t * 7 + ph * 2)), h = (h0 + (h1 - h0) * e) * r.range(.75f, 1.15f) * (layer ? 1.25f : .7f), R = R0 * (layer ? 1.25f : 1.f);
            Vector3 c{sinf(t) * R, base, cosf(t) * R}, top = c + Vector3{r.range(-.1f, .1f) * h, h, r.range(-.1f, .1f) * h}; const int N = 9; Vector3 lo[N], mi[N], hi[N];
            for (int j = 0; j < N; j++) {
                float q = 2 * PI * (j + r.range(-.25f, .25f)) / N, w = std::min(h * (j & 1 ? r.range(.7f, .85f) : r.range(.95f, 1.2f)), R - 45); Vector3 d{sinf(q), 0, cosf(q)};
                lo[j] = c + d * w; mi[j] = lerp(lo[j], top, .42f) + d * (h * (j & 1 ? -.10f : .05f)) + Vector3{0, r.range(-.05f, .05f) * h, 0}; hi[j] = lerp(lo[j], top, .74f) + d * (h * (j & 1 ? -.045f : .03f));
            }
            auto put = [&](Vector3 A, Vector3 B, Vector3 C, float k2) { Vector3 f = normalize(cross(B - A, C - A)); s.tri(A, B, C, SURF_STONE, (uint8_t)std::clamp(shade * k2 * (dot(f, L) < -.1f ? 1.25f : .62f), 0.f, 255.f)); };
            for (int j = 0; j < N; j++) { int q = (j + 1) % N; put(lo[j], lo[q], mi[q], .9f); put(lo[j], mi[q], mi[j], .9f); put(mi[j], mi[q], hi[q], 1); put(mi[j], hi[q], hi[j], 1); put(hi[j], hi[q], top, 1.15f); }
        }
    }
    vis(s.done(5, false));
}
void ArenaMaker::sun(Vector3 dir, float dist, float size, int rays, bool glow, bool crescent) {
    Vector3 c = normalize(dir) * dist, n = normalize(c) * -1.f, u = normalize(cross({0, 1, 0}, n)), w = cross(n, u); Soup s; const int N = 40;
    auto P = [&](float t, float q, float z = 0) { return c + u * (cosf(t) * q) + w * (sinf(t) * q) + n * z; };
    if (!crescent) for (int k = 0; k < N; k++) s.tri(c, P(2 * PI * k / N, size), P(2 * PI * (k + 1) / N, size), glow ? SURF_GLOW : SURF_BONE, 215);
    else for (int k = 0; k < N; k++) { float t0 = PI * k / N - 1.1f, t1 = PI * (k + 1) / N - 1.1f; auto I = [&](float t, int q) { float e = sinf(PI * q / N); return P(t, size * (1 - .62f * e)); }; s.quad(I(t0, k), P(t0, size), P(t1, size), I(t1, k + 1), glow ? SURF_GLOW : SURF_BONE, 215); }
    // engraver's halo: broken rings and tapering rays
    for (int k = 0; k < rays; k++) { float t = 2 * PI * (k + .5f) / rays, l = k & 1 ? 1.75f : 2.5f, q = .012f; V3 e0 = P(t - q * 1.4f, size * 1.25f, 1), e1 = P(t + q * 1.4f, size * 1.25f, 1), e2 = P(t, size * l, 1); s.tri(e1, e0, e2, SURF_STONE, 25); }
    vis(s.done(5, false));
}
void ArenaMaker::castle(Vector3 p, float yaw, float s) {
    CpuMesh m; auto tower = [&](float x, float z, float w, float h, bool spire) {
        m.append(lathe({{w * 1.15f, 0}, {w, h * .12f}, {w, h * .8f}, {w * 1.25f, h * .86f}, {w * 1.25f, h}}, 8, SURF_STONE, 25), at({x, 0, z}));
        for (int k = 0; k < 8; k += 2) { float a = k * PI / 4; m.append(box({w * .28f, w * .22f, w * .2f}, 0, SURF_STONE), at({x + sinf(a) * w * 1.05f, h + w * .2f, z + cosf(a) * w * 1.05f}, a)); }
        if (spire) m.append(cone({x, h, z}, {x, h + w * 4.2f, z}, w * 1.15f, 8, SURF_STONE, 20, 60));
        for (int k = 0; k < 3; k++) m.append(box({w * .1f, w * .28f, w * .05f}, 0, SURF_STONE, 5), at({x, h * (.3f + .2f * k), z + w}));
    };
    tower(0, 0, 3, 17, true); tower(-9, 2, 2.2f, 11, true); tower(8, 1, 2.5f, 13, false); tower(15, 3, 1.8f, 8, true); tower(-16, 4, 2, 7, false);
    m.append(box({16, 3.4f, 1}, 0, SURF_STONE, 118), at({0, 3.2f, 2.5f})); m.append(box({4.6f, 5, 3}, 0, SURF_STONE, 128), at({3.2f, 4.5f, .5f})); for (int k = 0; k < 14; k++) m.append(box({.55f, .5f, .4f}, 0, SURF_STONE), at({-15.f + k * 2.3f, 7, 2.9f}));
    m.append(rock({24, 7, 14}, 2, r, .3f), at({0, -5.4f, 0}));
    vis(scaled(m, {s, s, s}), p, yaw);
}
void ArenaMaker::spruces(int n, float R0, float R1, float h0, float h1, float y) {
    for (int k = 0; k < n; k++) {
        float t = r.range(0, 2 * PI), R = r.range(R0, R1), h = r.range(h0, h1), w = h * r.range(.15f, .2f); CpuMesh m = lathe({{h * .02f, -.3f}, {h * .016f, h * .2f}}, 5, SURF_WOOD, 40, 0, 1, 1, 60);
        int L = 4; for (int q = 0; q < L; q++) { float u = (float)q / L, b = h * (.13f + .8f * u * .85f), k2 = w * (1 - u * .8f); m.append(lathe({{0, b + h * .03f}, {k2, b - h * .03f}, {k2 * .3f, b + h * .16f}, {0, b + h * .27f}}, 7, SURF_WOOD, 25, r.range(0, 1), 1, 1, (uint8_t)(45 + 14 * q))); }
        vis(m, {sinf(t) * R, y, cosf(t) * R});
    }
}
void ArenaMaker::ground(float R0, float R1, float y, uint8_t surf, uint8_t shade) {
    Soup s; const int seg = 48; float rs[5] = {R0, R0 + (R1 - R0) * .12f, R0 + (R1 - R0) * .3f, R0 + (R1 - R0) * .6f, R1};
    for (int i = 0; i < 4; i++) for (int j = 0; j < seg; j++) { float t0 = 2 * PI * j / seg, t1 = 2 * PI * (j + 1) / seg; auto P = [&](float q, float t) { return Vector3{sinf(t) * q, y, cosf(t) * q}; }; s.quad(P(rs[i], t0), P(rs[i + 1], t0), P(rs[i + 1], t1), P(rs[i], t1), surf, (uint8_t)(shade * r.range(.9f, 1.05f))); }
    vis(s.done(30, false));
}
