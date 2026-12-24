#include "gore/rope.h"

void Rope::init(Kind k, int nodes, Rng& r) {
    uint32_t g = gen + 1, rv = rev;
    CpuMesh keep = std::move(mesh);
    *this = Rope{};
    mesh = std::move(keep); gen = g; rev = rv;
    on = true; kind = k; n = std::min(nodes, MAXN);
    if (k == GUT) { spacing = .048f; radius = .0165f; largeFrom = n - n / 5; feed = 2.6f; }
    else { spacing = .011f; radius = .0026f; largeFrom = n; feed = 3; }
    for (int j = 0; j < n; j++) { link[j] = j + 1 < n; out[j] = false; grime[j] = r.f(); p[j] = v[j] = {}; }
}

void Rope::sever(int k) {
    if (k < 0 || k + 1 >= n || !link[k]) return;
    link[k] = false; cuts++; asleep = false; quiet = 0;
}

void Rope::step(float h, const Ground& g, const BodyCol* const* bodies, int nb, const Xform* const anchor[2], const Vector3 av[2]) {
    age += h;
    Vector3 q[MAXN];
    // --- the part that is still inside
    for (int e = 0; e < 2; e++) {
        RopeEnd& E = end[e];
        if (!E.held) continue;
        if (!anchor[e]) { E.held = 0; continue; }
        Vector3 ex = anchor[e]->apply(E.local), od = anchor[e]->dir(E.out);
        int first = e ? n - E.held : E.held - 1;              // node at the opening
        int step = e ? 1 : -1;
        for (int k = 0; k < E.held; k++) {
            int i = first + step * k;
            p[i] = ex - od * (spacing * .55f * std::min(k, 4)); v[i] = av[e];
        }
        // Pay out when pushed or pulled
        int next = first - step;
        int keep = kind == NERVE ? 1 : 3;
        bool other = next >= 0 && next < n && !heldNode(next);
        float stretch = other && link[std::min(first, next)] ? length(p[next] - p[first]) / spacing : 1.3f;
        if (E.held > keep && (stretch > 1.12f || !other)) {
            E.held--;
            v[first] = av[e] + od * (.5f + feed * (.5f + grime[first])) + Vector3{grime[(first * 7) % n] - .5f, 0, grime[(first * 13) % n] - .5f} * (feed * .6f);
        }
    }
    if (feed > 0) feed = std::max(0.f, feed - h * 1.6f);
    if (feed > .3f) for (int e = 0; e < 2; e++) {             // the belly squeezes: extra slack leaves even without tension
        RopeEnd& E = end[e];
        if (E.held > 3 && kind == GUT) { ooze += h * feed / spacing * .5f; while (ooze > 1 && E.held > 3) { ooze -= 1; E.held--; int i = e ? n - E.held - 1 : E.held; Vector3 od = anchor[e]->dir(E.out); v[i] = av[e] + od * (.6f + feed * grime[i]); } }
    }
    for (int k = 0; k < n; k++) {
        q[k] = p[k];
        if (heldNode(k)) continue;
        out[k] = true;
        v[k].y -= 9.81f * h;
        v[k] = v[k] * (1 - std::min(.5f, 1.1f * h));
        float s = length(v[k]);
        if (s > 11) v[k] = v[k] * (11 / s);
        p[k] += v[k] * h;
    }
    // --- constraints
    auto w = [&](int k) { return heldNode(k) ? 0.f : 1.f; };
    auto pull = [&](int a, int b, float rest, float kS, float kC) {
        Vector3 d = p[b] - p[a]; float l = length(d);
        if (l < 1e-6f) return;
        float wa = w(a), wb = w(b);
        if (wa + wb == 0) return;
        float c = (l - rest) * (l > rest ? kS : kC) / (l * (wa + wb));
        p[a] += d * (c * wa); p[b] -= d * (c * wb);
    };
    int its = kind == NERVE ? 4 : 6;
    for (int it = 0; it < its; it++) {
        if (it & 1) { for (int k = n - 2; k >= 0; k--) if (link[k]) pull(k, k + 1, spacing, 1, .7f); }
        else for (int k = 0; k + 1 < n; k++) if (link[k]) pull(k, k + 1, spacing, 1, .7f);
        for (int k = it & 1; k + 2 < n; k += 2) if (link[k] && link[k + 1]) {      // no sharp kinks
            float r2 = spacing * 1.45f;
            if (length(p[k + 2] - p[k]) < r2) pull(k, k + 2, r2, 0, .4f);
        }
    }
    if (kind == GUT) for (int k = 0; k + 7 < n; k++) {         // the mesentery gathers it into loops
        bool ok = true;
        for (int j = 0; j < 7; j++) ok &= link[k + j];
        float rest = spacing * (2.6f + 2.2f * grime[k / 7]);
        if (ok && length(p[k + 7] - p[k]) > rest) pull(k, k + 7, rest, std::min(.9f * h * 6, .05f), 0);
    }
    // A chain cannot be longer than itself: keeps fast bodies from stretching it like rubber.
    for (int e = 0; e < 2; e++) if (end[e].held) {
        int f = e ? n - end[e].held : end[e].held - 1, st = e ? -1 : 1;
        Vector3 c = p[f];
        for (int k = 1, i = f + st; i >= 0 && i < n && !heldNode(i) && link[st > 0 ? i - 1 : i]; i += st, k++) {
            float lim = spacing * k * 1.06f + .01f; Vector3 d = p[i] - c; float l = length(d);
            if (l > lim) p[i] = c + d * (lim / l);
        }
    }
    // --- self collision, so that it heaps up instead of lying in one plane
    float dd = radius * 2.05f;
    if (kind == GUT) for (int a = 0; a < n; a++) {
        if (heldNode(a)) continue;
        for (int b = a + 3; b < n; b++) {
            float dy = p[b].y - p[a].y;
            if (dy > dd || dy < -dd) continue;
            float dx = p[b].x - p[a].x; if (dx > dd || dx < -dd) continue;
            float dz = p[b].z - p[a].z, l2 = dx * dx + dy * dy + dz * dz;
            if (l2 >= dd * dd || heldNode(b)) continue;
            float l = sqrtf(l2);
            Vector3 u = l > 1e-5f ? Vector3{dx / l, dy / l, dz / l} : Vector3{0, 1, 0};
            Vector3 mv = u * ((dd - l) * .35f);
            p[a] -= mv; p[b] += mv;
        }
    }
    // --- the world
    lo = {1e9f, 1e9f, 1e9f}; hi = Vector3Negate(lo);
    for (int k = 0; k < n; k++) {
        if (heldNode(k)) continue;
        float r = k == n - 1 && tipRadius > 0 ? tipRadius : radius * (k >= largeFrom ? 1.45f : 1);
        auto rub = [&](Vector3 nn, Vector3 surfV, float mu, float pen) {
            Vector3 d = p[k] - q[k] - surfV * h; Vector3 t = d - nn * dot(d, nn);
            float l = length(t), f = mu * (pen + 9.81f * h * h);
            p[k] -= l < f + 4e-5f ? t : t * std::min(1.f, f / l + .04f);
        };
        for (int b = 0; b < nb; b++) {
            Vector3 nn, was = p[k];
            if (bodies[b]->push(p[k], r, nn)) rub(nn, bodies[b]->velAt(p[k]), .55f, length(p[k] - was));
        }
        Contact ct[4]; int c = g.contacts(p[k], r, ct, 4);
        for (int j = 0; j < c; j++) {
            float pen = r - ct[j].dist;
            if (pen <= 0) continue;
            p[k] += ct[j].n * pen;
            rub(ct[j].n, {}, .5f, pen);
        }
        lo = Vector3Min(lo, p[k]); hi = Vector3Max(hi, p[k]);
    }
    float fastest = 0; int free = 0; float sum = 0;
    for (int k = 0; k < n; k++) {
        if (heldNode(k)) continue;
        v[k] = (p[k] - q[k]) / h;
        float s = length(v[k]);
        fastest = std::max(fastest, s); sum += s; free++;
        if (link[k] && k + 1 < n && length(p[k + 1] - p[k]) > spacing * 2.6f && age > .5f) sever(k);     // torn
    }
    bool calm = free && sum / free < .035f && fastest < .22f && feed <= 0;
    quiet = calm ? quiet + h : 0;
    if (quiet > .5f || (age > 20 && !end[0].held && !end[1].held && sum / std::max(free, 1) < .1f)) asleep = true;
}

bool Rope::slice(Vector3 a0, Vector3 b0, Vector3 a1, Vector3 b1, float r, Vector3& at) {
    if (cuts >= 9) return false;
    // Distance from a link's midpoint to the swept quad (sampled in time)
    for (int s = 0; s <= 4; s++) {
        Vector3 a = lerp(a0, a1, s / 4.f), d = lerp(b0, b1, s / 4.f) - a; float L2 = std::max(dot(d, d), 1e-6f);
        for (int k = 2; k + 3 < n; k++) {
            if (!link[k] || !link[k - 1] || !link[k + 1] || heldNode(k) || heldNode(k + 1)) continue;
            Vector3 m = (p[k] + p[k + 1]) * .5f;
            float t = saturate(dot(m - a, d) / L2);
            if (length(a + d * t - m) < r) { at = m; sever(k); return true; }
        }
    }
    return false;
}

void Rope::buildMesh() {
    mesh.v.clear(); mesh.i.clear();
    rev++;
    int from = 0, to = n - 1;
    if (end[0].held) from = std::max(0, end[0].held - 2);
    if (end[1].held) to = std::min(n - 1, n - end[1].held + 1);
    constexpr int SUB = 3;
    Vector3 pt[MAXN * SUB + 1]; float rd[MAXN * SUB + 1]; uint8_t sh[MAXN * SUB + 1];
    const int ring = kind == GUT ? 7 : 5, sub = kind == GUT ? SUB : 1;
    for (int a = from; a < to;) {
        if (!link[a]) { a++; continue; }
        int b = a;
        while (b < to && link[b]) b++;
        int c = 0;
        for (int k = a; k <= b; k++) {
            Vector3 p0 = p[std::max(k - 1, a)], p1 = p[k], p2 = p[std::min(k + 1, b)], p3 = p[std::min(k + 2, b)];
            for (int s = 0; s < (k == b ? 1 : sub); s++) {
                float t = (float)s / sub, t2 = t * t, t3 = t2 * t;
                pt[c] = (p1 * 2 + (p2 - p0) * t + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * t2 + (p1 * 3 - p0 - p2 * 3 + p3) * t3) * .5f;
                float x = (k + t) * spacing, r = radius, dark = 1;
                if (kind == GUT) {
                    if (k >= largeFrom) { float hs = fabsf(sinf(x * 52)); r *= 1.28f + .34f * hs; dark = .55f + .45f * hs; }
                    else {
                        float g = grime[k] + (grime[std::min(k + 1, n - 1)] - grime[k]) * t;       // peristaltic bulges
                        float ripple = sinf(x * 95 + g * 5);
                        r *= .80f + .38f * g + .07f * ripple; dark = .74f + .20f * g + .12f * ripple;
                    }
                    if (link[b] == false && b < n - 1 && k == b) r *= .8f;
                }
                rd[c] = r; sh[c] = (uint8_t)std::clamp(dark * 128, 20.f, 140.f); c++;
            }
        }
        appendTube(mesh, pt, rd, sh, c, ring, SURF_SKIN);
        a = b + 1;
    }
}
