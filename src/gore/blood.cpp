#include "gore/blood.h"

// How much wider than the drop its splat is.
static float splatScale(float speed) { return 1.8f + std::min(speed * .28f, 2.8f); }

void Blood::clear() {
    drops.clear(); drops.reserve(MAX_DROPS); runs.clear(); runs.reserve(MAX_RUNS);
    for (auto& p : pools) p.on = false;
    wet.assign(G * G, 0.f);
}
Color Blood::colour(float f) {
    if (ink) { uint8_t k = (uint8_t)(16 + rng.i(12)); return {k, (uint8_t)(k - 3), (uint8_t)(k - 5), 255}; }
    float j = rng.range(.88f, 1.1f);
    return {(uint8_t)std::min(255.f, (128 + 72 * f) * j), (uint8_t)((6 + 12 * f) * j), (uint8_t)((10 + 6 * f) * j), 255};
}
void Blood::drop(Vector3 p, Vector3 v, float size, DropKind k, float pre) {
    Drop d{p, v, size, 0, 4, k, {}};
    switch (k) {
        case DK_SPARK: d.c = {255, (uint8_t)(150 + rng.i(90)), 60, 255}; d.life = rng.range(.15f, .55f); break;
        case DK_DUST: { uint8_t g = (uint8_t)(120 + rng.i(50)); d.c = {g, (uint8_t)(g * .9f), (uint8_t)(g * .74f), 255}; d.life = rng.range(.35f, .8f); break; }
        default: d.c = colour(rng.range(.35f, 1)); if (ink) d.kind = DK_INK;
    }
    if (pre > 0) { d.p += v * pre; d.v.y -= 9.81f * pre; d.age = pre; }
    if (drops.size() < MAX_DROPS) drops.push_back(d);
    else drops[recycle++ % MAX_DROPS] = d;
}
void Blood::burst(Vector3 p, Vector3 v, float jit, int n, float s0, float s1, float pj) {
    n = scaled((float)n);
    for (int k = 0; k < n; k++) {
        float u = rng.f();
        drop(p + rng.unit() * (pj * rng.f()), v * rng.range(.35f, 1.1f) + rng.unit() * (jit * rng.f()), s0 + (s1 - s0) * u * u * u);
    }
}
void Blood::stamp(Vector3 p, Vector3 n, Vector3 along, float el, float size, Color c, bool imp) {
    if (!out || out->size() >= (size_t)(imp ? MAX_DECALS + 60 : MAX_DECALS)) return;
    if (n.y < .5f && !imp) {            // the renderer keeps only a few hundred wall splats: spend them on what can be seen
        if (size < .011f || wallTokens < 1) return;
        wallTokens -= 1;
    }
    Vector3 t = along - n * dot(along, n);
    if (length(t) < 1e-4f) { float a = rng.range(0, 2 * PI); t = {cosf(a), 0, sinf(a)}; t = t - n * dot(t, n); if (length(t) < .1f) t = cross(n, {0, 0, 1}); el = 1; }
    out->push_back({p, n, normalize(t) * saturate((el - 1) * .28f), size * 1.35f, rng.next(), c});
    if (n.y > .5f) addWet(p, size * size * 3);
}
void Blood::addWet(Vector3 p, float area) {
    int x = (int)floorf(p.x / CELL) + G / 2, z = (int)floorf(p.z / CELL) + G / 2;
    int r = std::min(8, (int)(sqrtf(area / PI) / CELL + .3f));
    float each = area / ((2 * r + 1) * (2 * r + 1)) / (CELL * CELL);
    for (int b = z - r; b <= z + r; b++) for (int a = x - r; a <= x + r; a++)
        if (a >= 0 && b >= 0 && a < G && b < G) { float& w = wet[(size_t)b * G + a]; w = std::min(1.5f, w + each); }
}
float Blood::wetAt(Vector3 p) const {
    int x = (int)floorf(p.x / CELL) + G / 2, z = (int)floorf(p.z / CELL) + G / 2;
    return x >= 0 && z >= 0 && x < G && z < G && !wet.empty() ? wet[(size_t)z * G + x] : 0;
}
void Blood::feedPool(Vector3 p, Vector3 n, float litres) {
    Pool *best = nullptr, *victim = &pools[0];
    float bd = 1e9f;
    for (auto& q : pools) {
        if (q.on) { float d = length(q.p - p); if (d < q.r * .85f + .07f && d < bd) { bd = d; best = &q; } }
        if (!q.on) { if (victim->on) victim = &q; }
        else if (victim->on && q.age > victim->age) victim = &q;
    }
    if (!best) { best = victim; *best = Pool{}; best->on = true; best->p = p; best->n = n; best->seed = rng.next(); best->c = colour(.25f); }
    best->vol = std::min(best->vol + litres, 1.6f);
    best->age = 0;
}
void Blood::update(float dt) {
    wallTokens = std::min(wallTokens + dt * 30, 110.f);
    for (size_t k = 0; k < drops.size();) {
        Drop& d = drops[k];
        d.age += dt;
        bool dead = d.age > d.life || d.p.y < -8;
        if (!dead) {
            float sp = length(d.v), g = d.kind == DK_DUST ? 1.2f : 9.81f;
            float drag = d.kind == DK_DUST ? 3.f : std::min(.00045f / std::max(d.size, .0004f), .6f);
            d.v = d.v * (1 / (1 + drag * sp * dt)); d.v.y -= g * dt;
            Vector3 q = d.p + d.v * dt, hit, n;
            if (ground && ground->sweep(d.p, q, hit, n)) {
                float vn = -dot(d.v, n);
                if (d.kind == DK_SPARK) { d.v = (d.v + n * (1.5f * vn)) * .5f; d.p = hit + n * .003f; }
                else if (d.kind == DK_DUST) { d.v = d.v + n * vn; d.p = hit + n * .01f; }
                else {
                    dead = true;
                    float el = std::min(sp / std::max(vn, .5f), 5.f);       // 1/sin(impact angle)
                    float r = d.size * splatScale(sp) * rng.range(.8f, 1.5f);
                    if (r > .006f || rng.chance(.35f)) stamp(hit, n, d.v, el, r, d.c);
                    if (fabsf(n.y) < .4f && r > .016f && runs.size() < MAX_RUNS && rng.chance(.35f))
                        runs.push_back({hit, n, rng.range(.10f, .45f), rng.range(.14f, .40f), std::clamp(d.size * 1.3f, .006f, .010f), 0, d.c});
                    if (d.size > .005f && vn > 3.5f && load() < .7f) {       // crown splash
                        Drop s = d; Vector3 t = d.v + n * vn;
                        int m = 1 + rng.i(3);
                        dead = false;
                        for (int j = 0; j < m; j++) {
                            Drop b = s; b.p = hit + n * .004f; b.size = s.size * rng.range(.25f, .45f); b.age = 0;
                            b.v = t * rng.range(.15f, .45f) + n * rng.range(.5f, 1.7f) + rng.unit() * .8f;
                            if (dot(b.v, n) < .2f) b.v += n * (.4f - dot(b.v, n));
                            if (j == 0) drops[k] = b; else if (drops.size() < MAX_DROPS) drops.push_back(b);
                        }
                        k++; continue;
                    }
                }
            } else d.p = q;
        }
        if (dead) { drops[k] = drops.back(); drops.pop_back(); }
        else k++;
    }
    for (auto& p : pools) {
        if (!p.on) continue;
        p.age += dt;
        float target = sqrtf(p.vol * 1e-3f / .0016f / PI);          // litres spread to a 1.6 mm film
        p.r += (target - p.r) * (1 - expf(-dt * 1.1f));             // viscous creep
        if (p.r > .015f && p.r > p.stamped * 1.035f + .002f && out) {
            p.stamped = p.r;
            Color c = p.c;
            auto put = [&](Vector3 at, float r, uint32_t seed) { if (out->size() < MAX_DECALS + 60) out->push_back({at, p.n, Vector3{1, 0, 0} * .02f, r, seed, c}); };
            if (p.r < .10f) put(p.p, p.r * 1.7f, p.seed);
            else {                                                  // a big pool is several lobes that have run together
                put(p.p, p.r * 1.25f, p.seed);
                Rng q(p.seed); float a0 = q.range(0, 6.28f);
                for (int k = 0; k < 6; k++) {
                    float a = a0 + k * 2 * PI / 6 + q.range(-.3f, .3f), d = p.r * q.range(.40f, .72f);
                    Vector3 o{cosf(a) * d, 0, sinf(a) * d}, h = p.p + o, hh, hn;
                    if (ground && (!ground->sweep(h + Vector3{0, .1f, 0}, h - Vector3{0, .06f, 0}, hh, hn) || hn.y < .7f)) continue;   // do not float over edges
                    if (ground && ground->sweep(p.p + p.n * .03f, h + p.n * .03f, hh, hn)) continue;                                  // or creep into walls
                    put(h, p.r * q.range(.65f, .95f), p.seed + (uint32_t)k + 1);
                }
            }
            addWet(p.p, p.r * p.r * .4f);
        }
        if (p.age > 20) p.on = false;
    }
    for (size_t k = 0; k < runs.size();) {
        Run& r = runs[k];
        Vector3 down = normalize(Vector3{0, -1, 0} + r.n * r.n.y, {0, -1, 0});
        r.speed *= expf(-dt * .9f);
        float mv = r.speed * dt;
        r.acc += mv; r.left -= mv; r.p += down * mv;
        while (r.acc > r.size * 2.6f) { r.acc -= r.size * 2.6f; r.size *= .97f; stamp(r.p - down * r.acc, r.n, down, 5, r.size, r.c, true); }
        Vector3 h, n;
        if (r.left <= 0 || r.speed < .02f || (ground && ground->sweep(r.p + r.n * .02f, r.p + r.n * .02f + down * .02f, h, n))) { runs[k] = runs.back(); runs.pop_back(); }
        else k++;
    }
}
