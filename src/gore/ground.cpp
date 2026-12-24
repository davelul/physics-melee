#include "gore/ground.h"
#include "world/arena.h"

void Ground::build(const ArenaDef& a) {
    items.clear();
    auto grow = [](Item& it, Vector3 p) { it.blo = Vector3Min(it.blo, p); it.bhi = Vector3Max(it.bhi, p); };
    for (auto& c : a.colliders) {
        Item it{};
        it.blo = {1e9f, 1e9f, 1e9f}; it.bhi = {-1e9f, -1e9f, -1e9f};
        if (c.shape == ArenaCollider::MESH) {
            if (!c.mesh) continue;
            for (size_t k = 0; k + 2 < c.mesh->i.size(); k += 3) {
                Item t = it; t.kind = TRI;
                t.ax = c.x.apply(c.mesh->v[c.mesh->i[k]].p); t.ay = c.x.apply(c.mesh->v[c.mesh->i[k + 1]].p); t.az = c.x.apply(c.mesh->v[c.mesh->i[k + 2]].p);
                Vector3 nn = cross(t.ay - t.ax, t.az - t.ax);
                if (length(nn) < 1e-9f) continue;
                t.c = normalize(nn);
                grow(t, t.ax); grow(t, t.ay); grow(t, t.az);
                items.push_back(t);
            }
            continue;
        }
        it.kind = c.shape == ArenaCollider::BOX ? BOX : CYL;
        it.c = c.x.pos; it.h = c.half;
        if (it.kind == CYL) it.h.z = it.h.x;
        it.ax = c.x.dir({1, 0, 0}); it.ay = c.x.dir({0, 1, 0}); it.az = c.x.dir({0, 0, 1});
        for (int k = 0; k < 8; k++) grow(it, it.c + it.ax * (k & 1 ? it.h.x : -it.h.x) + it.ay * (k & 2 ? it.h.y : -it.h.y) + it.az * (k & 4 ? it.h.z : -it.h.z));
        items.push_back(it);
    }
    int half = (int)ceilf(std::clamp(a.radius + 7, 8.f, 60.f));
    lo = (float)-half; n = half * 2;
    start.assign((size_t)n * n + 1, 0); top.assign((size_t)n * n, -1e9f); refs.clear();
    auto each = [&](const Item& it, auto&& f) {
        if (it.bhi.x < lo || it.bhi.z < lo || it.blo.x > -lo || it.blo.z > -lo) return;
        for (int z = cell(it.blo.z - .02f); z <= cell(it.bhi.z + .02f); z++)
            for (int x = cell(it.blo.x - .02f); x <= cell(it.bhi.x + .02f); x++) f((size_t)z * n + x);
    };
    for (auto& it : items) each(it, [&](size_t c) { start[c + 1]++; top[c] = std::max(top[c], it.bhi.y); });
    for (size_t c = 0; c + 1 < start.size(); c++) start[c + 1] += start[c];
    refs.resize(start.back());
    auto fill = start;
    for (size_t k = 0; k < items.size(); k++) each(items[k], [&](size_t c) { refs[fill[c]++] = (uint32_t)k; });
}

bool Ground::sweep(Vector3 a, Vector3 b, Vector3& hit, Vector3& nrm) const {
    if (!n || !inside(a)) return false;
    float best = 2; Vector3 d = b - a;
    float ylo = std::min(a.y, b.y);
    int x0 = cell(std::min(a.x, b.x)), x1 = cell(std::max(a.x, b.x)), z0 = cell(std::min(a.z, b.z)), z1 = cell(std::max(a.z, b.z));
    for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
        size_t c = (size_t)z * n + x;
        if (ylo > top[c]) continue;
        for (uint32_t r = start[c]; r < start[c + 1]; r++) {
            const Item& it = items[refs[r]];
            if (ylo > it.bhi.y) continue;
            if (it.kind == TRI) {
                float dn = dot(d, it.c), da = dot(it.ax - a, it.c);
                if (dn > -1e-9f || da > 0) continue;
                float t = da / dn;
                if (t > 1 || t >= best) continue;
                Vector3 p = a + d * t;
                if (dot(cross(it.ay - it.ax, p - it.ax), it.c) < -1e-7f || dot(cross(it.az - it.ay, p - it.ay), it.c) < -1e-7f || dot(cross(it.ax - it.az, p - it.az), it.c) < -1e-7f) continue;
                best = t; nrm = it.c;
                continue;
            }
            Vector3 o = a - it.c;
            float ol[3] = {dot(o, it.ax), dot(o, it.ay), dot(o, it.az)}, dl[3] = {dot(d, it.ax), dot(d, it.ay), dot(d, it.az)}, h[3] = {it.h.x, it.h.y, it.h.z};
            float t0 = -1e9f, t1 = 1e9f; Vector3 en{};
            const Vector3* ax[3] = {&it.ax, &it.ay, &it.az};
            bool miss = false;
            auto slab = [&](int k) {
                if (fabsf(dl[k]) < 1e-9f) { if (fabsf(ol[k]) > h[k]) miss = true; return; }
                float s = dl[k] > 0 ? 1.f : -1.f, e = (-h[k] * s - ol[k]) / dl[k], x2 = (h[k] * s - ol[k]) / dl[k];
                if (e > t0) { t0 = e; en = *ax[k] * -s; }
                t1 = std::min(t1, x2);
            };
            slab(1);
            if (it.kind == BOX) { slab(0); slab(2); }
            else {
                float A = dl[0] * dl[0] + dl[2] * dl[2], B = ol[0] * dl[0] + ol[2] * dl[2], C = ol[0] * ol[0] + ol[2] * ol[2] - h[0] * h[0];
                if (A < 1e-12f) { if (C > 0) miss = true; }
                else {
                    float D = B * B - A * C;
                    if (D < 0) miss = true;
                    else {
                        float s = sqrtf(D), e = (-B - s) / A;
                        if (e > t0) { t0 = e; en = normalize(it.ax * (ol[0] + dl[0] * e) + it.az * (ol[2] + dl[2] * e)); }
                        t1 = std::min(t1, (-B + s) / A);
                    }
                }
            }
            if (miss || t0 > t1 || t0 < 0 || t0 > 1 || t0 >= best) continue;
            best = t0; nrm = en;
        }
    }
    if (best > 1) return false;
    hit = a + d * best;
    return true;
}

static Vector3 closestOnTri(Vector3 p, Vector3 a, Vector3 b, Vector3 c) {
    Vector3 ab = b - a, ac = c - a, ap = p - a;
    float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    Vector3 bp = p - b; float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    Vector3 cp = p - c; float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    float k = 1 / (va + vb + vc);
    return a + ab * (vb * k) + ac * (vc * k);
}

int Ground::contacts(Vector3 p, float r, Contact* out, int max) const {
    if (!n || !inside(p)) return 0;
    int cnt = 0;
    int x0 = cell(p.x - r), x1 = cell(p.x + r), z0 = cell(p.z - r), z1 = cell(p.z + r);
    uint32_t seen[12]; int ns = 0;
    for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
        size_t c = (size_t)z * n + x;
        if (p.y - r > top[c]) continue;
        for (uint32_t q = start[c]; q < start[c + 1]; q++) {
            uint32_t id = refs[q];
            const Item& it = items[id];
            if (p.y - r > it.bhi.y || p.y + r < it.blo.y || p.x - r > it.bhi.x || p.x + r < it.blo.x || p.z - r > it.bhi.z || p.z + r < it.blo.z) continue;
            bool dup = false;
            for (int k = 0; k < ns; k++) dup |= seen[k] == id;
            if (dup) continue;
            Contact ct;
            if (it.kind == TRI) {
                Vector3 cp = closestOnTri(p, it.ax, it.ay, it.az), dd = p - cp;
                float side = dot(p - it.ax, it.c), l = length(dd);
                if (l > r || side < -.12f) continue;
                if (side < 0) { if (l > -side * 1.05f + 1e-4f) continue; ct = {it.c, side}; }   // slipped through the surface
                else ct = {l > 1e-5f ? dd / l : it.c, l};
            } else {
                Vector3 o = p - it.c;
                float x_ = dot(o, it.ax), y_ = dot(o, it.ay), z_ = dot(o, it.az);
                if (it.kind == BOX) {
                    float dx = fabsf(x_) - it.h.x, dy = fabsf(y_) - it.h.y, dz = fabsf(z_) - it.h.z;
                    Vector3 sx = it.ax * (x_ < 0 ? -1.f : 1.f), sy = it.ay * (y_ < 0 ? -1.f : 1.f), sz = it.az * (z_ < 0 ? -1.f : 1.f);
                    if (dx <= 0 && dy <= 0 && dz <= 0) ct = dy >= dx && dy >= dz ? Contact{sy, dy} : dx >= dz ? Contact{sx, dx} : Contact{sz, dz};
                    else {
                        Vector3 v = sx * std::max(dx, 0.f) + sy * std::max(dy, 0.f) + sz * std::max(dz, 0.f);
                        float l = length(v);
                        if (l > r) continue;
                        ct = {v / std::max(l, 1e-6f), l};
                    }
                } else {
                    float rr = sqrtf(x_ * x_ + z_ * z_), dr = rr - it.h.x, dy = fabsf(y_) - it.h.y;
                    Vector3 sr = rr > 1e-5f ? (it.ax * x_ + it.az * z_) / rr : it.ax, sy = it.ay * (y_ < 0 ? -1.f : 1.f);
                    if (dr <= 0 && dy <= 0) ct = dy >= dr ? Contact{sy, dy} : Contact{sr, dr};
                    else {
                        Vector3 v = sr * std::max(dr, 0.f) + sy * std::max(dy, 0.f);
                        float l = length(v);
                        if (l > r) continue;
                        ct = {v / std::max(l, 1e-6f), l};
                    }
                }
            }
            out[cnt++] = ct;
            if (ns < 12) seen[ns++] = id;
            if (cnt == max) return cnt;
        }
    }
    return cnt;
}

bool BodyCol::push(Vector3& p, float r, Vector3& n) const {
    Vector3 o = p - x.pos;
    float R = rad + r;
    if (dot(o, o) > R * R) return false;
    Vector3 q = x.invDir(o), h = half + Vector3{r, r, r};
    Vector3 u = q / h; float k = length(u);
    if (k >= 1) return false;
    Vector3 g = u / h; float gl = length(g);
    float pen; Vector3 ln;
    if (gl < 1e-4f) { pen = std::min({h.x, h.y, h.z}); ln = {0, 0, 1}; }
    else { pen = std::min((1 - k) * k / gl, .5f * std::min({h.x, h.y, h.z}) + (1 - k) * .02f); ln = g / gl; }
    if (cuts) for (auto& c : *cuts) {
        float s = dot(q, c.n) - c.d;
        if (s > r) return false;
        if (r - s < pen) { pen = r - s; ln = c.n; }
    }
    n = x.dir(ln);
    p += n * pen;
    return true;
}
