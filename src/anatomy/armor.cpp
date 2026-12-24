// Armour as closed shells: an outer sheet, the same sheet pushed in by the thickness, and rims round every edge and opening.
#include <functional>
#include <map>
#include <mutex>
#include <tuple>
#include "anatomy/body.h"
#include "rogue/items.h"
using field::vec3;

namespace {
// Values of ArmorDef::look, in the order of ArmorLook in rogue/items.h
enum Look { PLAIN, HOOD, KETTLE, NASAL, GREAT_HELM, HOUNSKULL, HORNED, CROWN, SKULL, EXECUTIONER_HOOD, PADDED, RIVETED, LAMELLAR, FLUTED, FUR, RIBS, APRON, SPIKED };

uint8_t surfOf(Mat m) {
    switch (m) {
        case M_CLOTH: return SURF_CLOTH; case M_LEATHER: return SURF_LEATHER; case M_MAIL: return SURF_MAIL; case M_GOLD: return SURF_GOLD;
        case M_BONE: case M_HORN: return SURF_BONE; case M_WOOD: return SURF_WOOD; case M_OBSIDIAN: case M_STONE: return SURF_STONE;
        default: return SURF_METAL;
    }
}
const float D = DEG2RAD;

struct Row { float y, phi = 0, gap = 0; };       // phi as in the flesh lattice; gap = extra stand-off of this ring
struct Cell { vec3 c; float a; int r, s; };      // centre, angle from the front (-PI..PI, + toward -X), row, column
using GapFn = std::function<float(float a, vec3 p, int r)>;
using KeepFn = std::function<bool(const Cell&)>;
using SnapFn = std::function<vec3(vec3)>;        // pulls the corners of an opening onto a smooth outline

struct Smith {
    const BodyModel& m; const ArmorDef& def; PartId part; int left;
    float th;                                     // visible thickness, reference metres
    uint8_t surf; bool plate, soft;
    CpuMesh out;
    Rng rng;
    SnapFn snap;                                  // used by the next shell(s)

    Smith(const BodyModel& m, const ArmorDef& def, PartId part)
        : m(m), def(def), part(part), left(isRight(part) ? part - 3 : part), th(std::max(def.thickness, .0030f) / m.scale.x), surf(surfOf(def.mat)),
          plate(matIsMetal(def.mat) && def.mat != M_MAIL), soft(def.mat == M_CLOTH || def.mat == M_LEATHER || def.mat == M_MAIL), rng(def.id * 977u + part) {
        if (def.mat == M_MAIL) th = std::max(th, .0040f);
    }
    float wrapAng(int s, int n) const { float a = 2 * PI * s / n; return a > PI ? a - 2 * PI : a; }

    void tri(CpuMesh& o, vec3 a, vec3 b, vec3 c, Vector3 na, Vector3 nb, Vector3 nc, uint8_t sf, uint8_t sh) const {
        Vector3 p[3] = {shapeToLocal(m, part, a), shapeToLocal(m, part, b), shapeToLocal(m, part, c)}, n[3] = {na, nb, nc};
        auto eq = [](Vector3 x, Vector3 y) { return x.x == y.x && x.y == y.y && x.z == y.z; };
        if (eq(p[0], p[1]) || eq(p[1], p[2]) || eq(p[0], p[2])) return;
        bool r = isRight(part);
        for (int k : {0, r ? 2 : 1, r ? 1 : 2}) {
            Vector3 q = n[k]; if (r) q.x = -q.x;
            o.i.push_back((uint32_t)o.v.size()); o.v.push_back({p[k], q, sf, sh});
        }
    }
    // Turns a grid of outer points into a shell. (nr rows) x (ns columns), wrapping round.
    void shell(std::vector<vec3> P, int nr, int ns, const KeepFn& keep, float thick, uint8_t sf, uint8_t shOut = 140, bool shadeRows = false) {
        auto id = [&](int r, int s) { return r * ns + (s + ns) % ns; };
        std::vector<uint8_t> K((nr - 1) * ns, 1);
        for (int r = 0; r + 1 < nr; r++) for (int s = 0; s < ns; s++) if (keep) {
            vec3 c = (P[id(r, s)] + P[id(r, s + 1)] + P[id(r + 1, s)] + P[id(r + 1, s + 1)]) * .25f;
            float a = 2 * PI * (s + .5f) / ns; if (a > PI) a -= 2 * PI;
            K[r * ns + s] = keep({c, a, r, s});
        }
        if (snap) for (int r = 0; r < nr; r++) for (int s = 0; s < ns; s++) {
            int in = 0, all = 0;
            for (int q : {r - 1, r}) if (q >= 0 && q + 1 < nr) for (int c : {s - 1, s}) { all++; in += K[q * ns + (c + ns) % ns]; }
            if (in && in < all) { vec3 q = snap(P[id(r, s)]); if (length(q - P[id(r, s)]) < .030f) P[id(r, s)] = q; }
        }
        std::vector<Vector3> N(P.size());
        for (int r = 0; r + 1 < nr; r++) for (int s = 0; s < ns; s++) {
            Vector3 a = P[id(r, s)].rl(), b = P[id(r, s + 1)].rl(), d = P[id(r + 1, s)].rl(), e = P[id(r + 1, s + 1)].rl();
            Vector3 n = cross(e - a, b - d);
            for (int k : {id(r, s), id(r, s + 1), id(r + 1, s), id(r + 1, s + 1)}) N[k] += n;
        }
        // A pole is ns vertices on one spot: they must share a normal or the inner sheet tears there
        for (int r : {0, nr - 1}) if (length(P[id(r, 0)] - P[id(r, ns / 2)]) < 1e-6f) {
            Vector3 n{}; for (int s = 0; s < ns; s++) n += N[id(r, s)];
            for (int s = 0; s < ns; s++) N[id(r, s)] = n;
        }
        std::vector<vec3> I(P.size());
        for (size_t k = 0; k < P.size(); k++) { N[k] = normalize(N[k]); I[k] = P[k] - vec3(N[k]) * thick; }
        CpuMesh o;
        auto shade = [&](int r) { return (uint8_t)std::clamp(shOut - (shadeRows && (r & 1) == 0 ? 34 : 0), 0, 255); };
        for (int r = 0; r + 1 < nr; r++) for (int s = 0; s < ns; s++) {
            if (!K[r * ns + s]) continue;
            int a = id(r, s), b = id(r, s + 1), d = id(r + 1, s), e = id(r + 1, s + 1);
            auto quad = [&](int i, int j, int k, int l) {   // outer i j k l counter-clockwise, inner the other way
                bool alt = length(P[i] - P[k]) > length(P[j] - P[l]);
                int t[2][3] = {{i, j, alt ? l : k}, {alt ? j : i, k, l}};
                for (auto& q : t) {
                    tri(o, P[q[0]], P[q[1]], P[q[2]], N[q[0]], N[q[1]], N[q[2]], sf, shade(r));
                    tri(o, I[q[2]], I[q[1]], I[q[0]], Vector3Negate(N[q[2]]), Vector3Negate(N[q[1]]), Vector3Negate(N[q[0]]), sf, 60);
                }
            };
            quad(a, d, e, b);
            auto rim = [&](int i, int j) {   // edge i -> j as it runs on this cell's outer boundary
                Vector3 n = normalize(cross(I[i].rl() - P[i].rl(), P[j].rl() - P[i].rl()));
                tri(o, P[i], I[i], I[j], n, n, n, sf, 150); tri(o, P[i], I[j], P[j], n, n, n, sf, 150);
            };
            auto kept = [&](int rr, int ss) { return rr >= 0 && rr + 1 < nr && K[rr * ns + (ss + ns) % ns]; };
            if (!kept(r, s - 1)) rim(a, d);
            if (!kept(r + 1, s)) rim(d, e);
            if (!kept(r, s + 1)) rim(e, b);
            if (!kept(r - 1, s)) rim(b, a);
        }
        weld(o);
        out.append(o);
    }
    static float ell2(float x, float y, float cx, float cy, float rx, float ry) { return sqrtf((x - cx) * (x - cx) / (rx * rx) + (y - cy) * (y - cy) / (ry * ry)); }
    // Merge identical corners so the mesh stays light
    static void weld(CpuMesh& o) {
        std::vector<uint32_t> ord(o.v.size()), map(o.v.size());
        for (uint32_t k = 0; k < ord.size(); k++) ord[k] = k;
        auto key = [&](uint32_t k) { const Vtx& v = o.v[k]; return std::tie(v.p.x, v.p.y, v.p.z, v.n.x, v.n.y, v.n.z, v.shade); };
        std::sort(ord.begin(), ord.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
        std::vector<Vtx> v;
        for (size_t k = 0; k < ord.size(); k++) {
            if (!k || key(ord[k - 1]) != key(ord[k])) v.push_back(o.v[ord[k]]);
            map[ord[k]] = (uint32_t)v.size() - 1;
        }
        for (auto& i : o.i) i = map[i];
        o.v = std::move(v);
    }
    // A sheet that follows the body at a distance
    void wrap(std::vector<Row> rows, int ns, float ax, float az, float cx, float cz, float y0, float y1, const GapFn& gap, const KeepFn& keep = {}, int sf = -1, float t = -1, bool pole = false, bool alongZ = false, bool lames = false) {
        if (t < 0) t = th;
        const Skin skin{left, m.shape[left]};
        std::vector<vec3> P;
        for (size_t r = 0; r < rows.size(); r++) for (int s = 0; s < ns; s++) {
            float a = 2 * PI * s / ns, c = cosf(rows[r].phi), sn = sinf(rows[r].phi), u = -sinf(a) * ax, v = cosf(a) * az, l = sqrtf(u * u + v * v);
            float along = std::clamp(rows[r].y, y0, y1);
            vec3 o, d;
            if (pole && r + 1 == rows.size()) c = 0, sn = rows[r].phi < 0 ? -1.f : 1.f;
            if (alongZ) { o = vec3(cx, cz, along); d = vec3(u / l * c, -v / l * c, sn); }
            else { o = vec3(cx, along, cz); d = vec3(u / l * c, sn, v / l * c); }
            float h = skin.shoot(o, d) + t + .0025f + rows[r].gap;
            vec3 q = o + d * h;
            float w = rows[r].y - along;           // rows past the end of the part continue straight on
            if (alongZ) q.z += w; else q.y += w;
            q = q + d * (gap ? gap(a > PI ? a - 2 * PI : a, q, (int)r) : 0.f);
            P.push_back(q);
        }
        shell(P, (int)rows.size(), ns, keep, t, sf < 0 ? surf : (uint8_t)sf, 140, lames);
    }
    // Overlapping bands: each one stands out at its lower edge
    static std::vector<Row> lames(float y0, float y1, int n, float g) {
        std::vector<Row> r;
        for (int k = 0; k < n; k++) { r.push_back({y0 + (y1 - y0) * k / n, 0, g}); r.push_back({y0 + (y1 - y0) * (k + 1) / n - .0012f, 0, k + 1 < n ? 0.f : g * .3f}); }
        return r;
    }
    static std::vector<Row> even(float y0, float y1, float step) {
        std::vector<Row> r; int n = std::max(1, (int)roundf((y1 - y0) / step));
        for (int k = 0; k <= n; k++) r.push_back({y0 + (y1 - y0) * k / n});
        return r;
    }
    // Round tapering bar through points: horns, claws, bones, straps. Closed.
    void bar(const std::vector<vec3>& c, const std::vector<float>& rad, int seg, uint8_t sf, float flat = 1) {
        CpuMesh o; std::vector<vec3> P; int n = (int)c.size();
        Vector3 side = normalize(cross((c[1] - c[0]).rl(), Vector3{.31f, .87f, .39f}));
        for (int k = 0; k < n; k++) {
            Vector3 t = normalize((c[std::min(k + 1, n - 1)] - c[std::max(k - 1, 0)]).rl());
            side = normalize(side - t * dot(side, t)); Vector3 up = cross(t, side);
            for (int s = 0; s < seg; s++) { float a = 2 * PI * s / seg; P.push_back(c[k] + vec3(side * (cosf(a) * rad[k] * flat) + up * (sinf(a) * rad[k]))); }
        }
        auto nrm = [&](int k, int s) { return normalize((P[k * seg + s % seg] - c[k]).rl()); };
        for (int k = 0; k + 1 < n; k++) for (int s = 0; s < seg; s++) {
            vec3 a = P[k * seg + s], b = P[k * seg + (s + 1) % seg], d = P[(k + 1) * seg + s], e = P[(k + 1) * seg + (s + 1) % seg];
            tri(o, a, b, e, nrm(k, s), nrm(k, s + 1), nrm(k + 1, s + 1), sf, 130); tri(o, a, e, d, nrm(k, s), nrm(k + 1, s + 1), nrm(k + 1, s), sf, 130);
        }
        for (int e = 0; e < 2; e++) {
            int k = e ? n - 1 : 0; Vector3 t = normalize((c[e ? n - 1 : 0] - c[e ? n - 2 : 1]).rl());
            for (int s = 0; s < seg; s++) {
                vec3 a = P[k * seg + s], b = P[k * seg + (s + 1) % seg];
                e ? tri(o, c[k], a, b, t, t, t, sf, 130) : tri(o, c[k], b, a, t, t, t, sf, 130);
            }
        }
        weld(o);
        out.append(o);
    }
    void spike(vec3 base, vec3 dir, float len, float r, uint8_t sf) {
        vec3 d(normalize(dir.rl()));
        bar({base - d * .008f, base + d * (len * .45f), base + d * len}, {r, r * .62f, r * .06f}, 6, sf);
    }
    // Stand on the outside of the body, seen from the part's axis
    vec3 surface(float cx, float y, float cz, float a, float elev, float off, vec3* dir = nullptr) {
        const Skin skin{left, m.shape[left]};
        vec3 d(-sinf(a) * cosf(elev), sinf(elev), cosf(a) * cosf(elev)), o(cx, y, cz);
        if (dir) *dir = d;
        return o + d * (skin.shoot(o, d) + off);
    }
    void studs(float cx, float cz, std::initializer_list<float> ys, int n, float a0, float a1, float off, float r = .0075f) {
        for (float y : ys) for (int k = 0; k < n; k++) {
            vec3 d, p = surface(cx, y, cz, a0 + (a1 - a0) * (k + .5f) / n, 0, off, &d);
            bar({p - d * .004f, p + d * .0045f}, {r, r * .45f}, 5, def.mat == M_GOLD ? (uint8_t)SURF_GOLD : (uint8_t)SURF_METAL);
        }
    }

    // ------------------------------------------------------------------------ helmets
    struct Ring { float y, s; float rx, rf, rb; };   // s scales the radii (0 = pole)
    float hair() const { float h = m.shape[P_HEAD].f.z; return h >= 0 ? h : .010f; }
    void helm(const std::vector<Ring>& R, int ns, const std::function<vec3(vec3, float, int)>& bend, const KeepFn& keep, uint8_t sf, float t, float cz = -.002f) {
        std::vector<vec3> P;
        const float g = hair() * .8f + t;
        for (size_t r = 0; r < R.size(); r++) for (int s = 0; s < ns; s++) {
            float a = 2 * PI * s / ns; if (a > PI) a -= 2 * PI;
            float c = cosf(a), rz = c > 0 ? R[r].rf : R[r].rb;
            vec3 q(-sinf(a) * (R[r].rx + g) * R[r].s, R[r].y + (R[r].y > 1.72f ? g : 0), cz + c * (rz + g) * R[r].s);
            if (bend && R[r].s > 0) q = bend(q, a, (int)r);
            P.push_back(q);
        }
        shell(P, (int)R.size(), ns, keep, t, sf);
    }
    static void dome(std::vector<Ring>& R, float y, float h, float rx, float rf, float rb, int n, float pow = 1) {
        for (int k = 1; k <= n; k++) { float f = PI * .5f * k / n; R.push_back({y + h * sinf(f), k == n ? 0 : powf(cosf(f), pow), rx, rf, rb}); }
    }
    void head(int look) {
        const float FX = .084f, FF = .106f, FB = .102f;
        float t = th;
        auto comb = [&](float h) { return [=, this](vec3 p, float a, int) { float k = std::max(0.f, 1 - fabsf(p.x) / .022f); (void)a; if (p.y > 1.74f) p.y += h * k * k; else if (p.z < 0) p.z -= h * .5f * k * k; return p; }; };
        std::vector<Ring> R;
        switch (look) {
            case KETTLE:
                R = {{1.704f, 1.62f, FX, FF, FB}, {1.7045f, 1.60f, FX, FF, FB}, {1.713f, 1.42f, FX, FF, FB}, {1.721f, 1.22f, FX, FF, FB}, {1.728f, 1.05f, FX, FF, FB}, {1.738f, 1.02f, FX, FF, FB}, {1.752f, 1.0f, FX, FF, FB}};
                dome(R, 1.752f, .078f, FX, FF, FB, 6, .85f);
                helm(R, 30, comb(.010f), {}, surf, t);
                bar({vec3(.082f, 1.715f, .01f), vec3(.071f, 1.630f, .03f), vec3(.034f, 1.565f, .062f), vec3(0, 1.549f, .075f), vec3(-.034f, 1.565f, .062f), vec3(-.071f, 1.630f, .03f), vec3(-.082f, 1.715f, .01f)}, {.005f, .005f, .005f, .006f, .005f, .005f, .005f}, 4, SURF_LEATHER);
                break;
            case GREAT_HELM: {
                const float y[] = {1.535f, 1.556f, 1.580f, 1.605f, 1.630f, 1.655f, 1.6735f, 1.6895f, 1.708f, 1.735f, 1.762f};
                for (float v : y) R.push_back({v, 1.0f + (v < 1.56f ? .03f : 0), .094f, .124f, .108f});
                R.push_back({1.779f, .97f, .094f, .120f, .108f}); R.push_back({1.790f, .72f, .094f, .116f, .108f}); R.push_back({1.797f, .36f, .094f, .116f, .108f}); R.push_back({1.800f, 0, .094f, .116f, .108f});
                helm(R, 32, [&](vec3 p, float a, int r) {
                    if (p.z > 0) p.z += .016f * std::max(0.f, 1 - fabsf(p.x) / .05f) * (p.y < 1.78f ? 1.f : .3f);     // keel
                    if (r == 6 || r == 7) p = p + vec3(-sinf(a), 0, cosf(a)) * .004f;                                  // lip of the slit
                    return p;
                }, [](const Cell& c) { return !(c.r == 6 && fabsf(c.a) < 1.05f && fabsf(c.a) > .20f); }, surf, t);
                for (int k = -1; k <= 1; k += 2) for (int j = 0; j < 3; j++) spike(vec3(.036f * k + .012f * j * k, 1.625f, .128f - .010f * j + hair()), vec3(0, 0, 1), .0045f, .005f, SURF_METAL);
                break;
            }
            case HOUNSKULL: {
                for (float v : {1.550f, 1.572f, 1.598f, 1.622f, 1.646f, 1.664f, 1.6775f, 1.6905f, 1.710f, 1.733f}) R.push_back({v, v < 1.56f ? .96f : 1.0f, .088f, .112f, .104f});
                dome(R, 1.745f, .082f, .088f, .112f, .104f, 6, .9f);
                helm(R, 32, [&](vec3 p, float a, int r) {
                    float s = std::max(0.f, 1 - fabsf(a) / .95f), y = (p.y - 1.628f) / .062f, k = std::max(0.f, 1 - y * y);
                    p.z += .092f * s * s * k; p.x *= 1 - .45f * s * k;                                                 // the snout
                    if (p.y > 1.76f) { float f = (p.y - 1.76f) / .07f; p.z -= .022f * f; p.y += .018f * f * f; }         // skull drawn to a point at the back
                    if ((r == 6 || r == 7) && p.z > 0) p.z += .005f;
                    return p;
                }, [](const Cell& c) { return !(c.r == 6 && fabsf(c.a) < .98f && fabsf(c.a) > .19f); }, surf, t);
                aventail(1.560f, .012f);
                break;
            }
            case NASAL: case HORNED: {
                for (float v : {1.632f, 1.652f, 1.676f, 1.700f}) R.push_back({v, 1.0f + (v < 1.64f ? .05f : 0), FX, FF, FB});
                R.push_back({1.718f, 1.035f, FX, FF, FB}); R.push_back({1.735f, 1.02f, FX, FF, FB}); R.push_back({1.7365f, .985f, FX, FF, FB});
                dome(R, 1.742f, look == NASAL ? .118f : .088f, FX, FF, FB, 6, look == NASAL ? 1.35f : .95f);
                helm(R, 30, [&](vec3 p, float a, int) {
                    float k = std::max(0.f, 1 - fabsf(fabsf(remainderf(a, PI * .5f))) / .12f);
                    if (p.y > 1.738f) p = p + vec3(p.x, 0, p.z) * (.05f * k);                                            // riveted bands
                    if (p.y < 1.705f && p.z > .05f) p.z += .018f + (1.70f - p.y) * .12f;                                 // nose guard stands clear
                    return p;
                }, [](const Cell& c) { return c.r >= 3 || fabsf(c.a) < .18f || fabsf(c.a) > 1.95f; }, surf, t);
                if (look == HORNED) for (int s = -1; s <= 1; s += 2) {
                    std::vector<vec3> c; std::vector<float> r;
                    for (int k = 0; k <= 8; k++) { float f = k / 8.f, a = f * 1.75f; c.push_back(vec3(s * (.074f + hair() + .105f * sinf(a)), 1.758f + .125f * (1 - cosf(a)) + .02f * f, -.008f + .055f * f * f)); r.push_back(.0235f * (1 - f * .94f) * (1 + .06f * (k & 1))); }
                    bar(c, r, 8, SURF_BONE);
                }
                break;
            }
            case CROWN:
                R = {{1.722f, 1.06f, FX, FF, FB}, {1.7255f, 1.10f, FX, FF, FB}, {1.733f, 1.06f, FX, FF, FB}, {1.750f, 1.08f, FX, FF, FB}, {1.758f, 1.12f, FX, FF, FB}, {1.764f, 1.09f, FX, FF, FB}, {1.782f, 1.12f, FX, FF, FB}};
                helm(R, 32, [&](vec3 p, float, int r) { if (r == 6) { int s = (int)roundf(atan2f(-p.x, p.z + .002f) / (2 * PI) * 32) & 3; p.y += s == 0 ? .046f : s == 2 ? .010f : -.012f; } return p; }, {}, SURF_GOLD, t);
                for (int k = 0; k < 8; k++) { float a = 2 * PI * k / 8; vec3 d(-sinf(a), 0, cosf(a)); float rz = d.z > 0 ? FF : FB; vec3 p(d.x * (FX + hair()) * 1.10f, 1.7415f + hair(), d.z * (rz + hair()) * 1.10f); spike(p, d, .010f, .0085f, SURF_GLOW); }
                break;
            case SKULL: {
                for (float v : {1.585f, 1.598f, 1.612f, 1.632f, 1.650f, 1.667f, 1.684f, 1.701f, 1.718f, 1.738f}) R.push_back({v, v < 1.60f ? .93f : v < 1.65f ? .97f : 1.f, .086f, .118f, .100f});
                dome(R, 1.748f, .080f, .086f, .116f, .102f, 6, .85f);
                snap = [](vec3 p) {
                    if (p.z < .04f || p.y < 1.664f || p.y > 1.705f || fabsf(p.x) < .012f) return p;
                    float cx = p.x > 0 ? .040f : -.040f, e = ell2(p.x, p.y, cx, 1.684f, .024f, .0205f);
                    return vec3(cx + (p.x - cx) / e, 1.684f + (p.y - 1.684f) / e, p.z);
                };
                helm(R, 32, [&](vec3 p, float a, int r) {
                    if (r == 0 && fabsf(a) < 1.f) p.y += ((int)roundf(a / (2 * PI) * 32) & 1) ? .009f : -.004f;           // teeth
                    if (p.z > .06f && p.y > 1.698f && p.y < 1.722f) p.z += .010f;                                       // brow
                    if (p.z > .06f && p.y < 1.665f) p.z += .012f * std::max(0.f, 1 - fabsf(p.x) / .06f);
                    return p;
                }, [](const Cell& c) {
                    bool eye = c.r >= 5 && c.r <= 6 && fabsf(c.a) > .18f && fabsf(c.a) < .62f, nose = c.r >= 3 && c.r <= 4 && fabsf(c.a) < .19f;
                    return !eye && !nose && !(c.r < 2 && fabsf(c.a) > 1.2f);
                }, SURF_BONE, std::max(t, .006f));
                snap = nullptr;
                for (int s = -1; s <= 1; s += 2) spike(vec3(s * .055f, 1.79f + hair(), .02f), vec3(s * .5f, 1, .2f), .055f, .011f, SURF_BONE);
                break;
            }
            case EXECUTIONER_HOOD: {
                for (float v : {1.470f, 1.492f, 1.516f, 1.542f, 1.566f, 1.590f, 1.614f, 1.638f, 1.658f, 1.673f, 1.691f, 1.712f, 1.735f}) {
                    float k = field::anat_key(v, 1.47f, 1.575f, 1.45f, 1.0f);
                    R.push_back({v, 1, .086f * k, v < 1.56f ? .100f * k * .92f : .118f, .102f * k});
                }
                dome(R, 1.742f, .105f, .086f, .112f, .102f, 6, 1.15f);
                helm(R, 30, [&](vec3 p, float a, int r) { float n = field::anat_noise(p * 22.f); if (r < 12) p = p + vec3(-sinf(a), 0, cosf(a)) * (.010f * (n - .4f)); return p; },
                    [](const Cell& c) { return !(c.r == 9 && fabsf(c.a) > .19f && fabsf(c.a) < .62f); }, surf, t, 0);
                break;
            }
            default: hood(look); break;
        }
    }
    // Mail curtain hanging from a helmet to the shoulders
    void aventail(float top, float gap) {
        std::vector<Ring> R;
        for (float v : {1.462f, 1.485f, 1.508f, 1.532f}) { float k = field::anat_key(v, 1.46f, 1.54f, 1.55f, 1.0f); R.push_back({v, k, .080f, .086f, .092f}); }
        R.push_back({top, 1.f, .080f, .088f, .092f}); R.push_back({top + .022f, 1.f, .080f, .088f, .092f});
        helm(R, 26, {}, {}, SURF_MAIL, .004f, gap - .012f);
    }
    void hood(int) {
        const bool cloth = def.mat == M_CLOTH, mail = def.mat == M_MAIL;
        std::vector<Ring> R;
        // mail and cloth hang over the shoulders, a leather cap stops under the ears
        const float lo = def.mat == M_LEATHER ? 1.60f : 1.465f;
        for (float v : {1.465f, 1.490f, 1.515f, 1.540f, 1.565f, 1.588f, 1.610f, 1.632f, 1.655f, 1.678f, 1.700f, 1.720f, 1.742f}) {
            if (v < lo) continue;
            float k = field::anat_key(v, 1.465f, 1.56f, 1.52f, 1.0f), low = field::anat_key(v, 1.55f, 1.62f, 1.f, 0.f);
            R.push_back({v, 1, (.084f - .006f * low) * k, (.106f - .010f * low) * k * .93f + .006f, (.100f - .008f * low) * k});
        }
        dome(R, 1.746f, cloth ? .090f : .072f, .083f, .100f, .101f, 6, cloth ? 1.1f : .9f);
        if (def.mat != M_LEATHER) snap = [](vec3 p) { if (p.z < .0f) return p; float e = ell2(p.x, p.y, 0, 1.655f, .060f, .080f); return vec3(p.x / e, 1.655f + (p.y - 1.655f) / e, p.z); };
        helm(R, 28, [&](vec3 p, float a, int) {
            if (!cloth) return p;
            p = p + vec3(-sinf(a), 0, cosf(a)) * (.012f * (field::anat_noise(p * 19.f) - .3f));
            if (p.y > 1.70f && p.z < 0) p.z -= .035f * field::anat_sat((p.y - 1.70f) / .09f);         // slack at the back
            return p;
        }, [&](const Cell& c) {
            if (def.mat == M_LEATHER) return c.c.y > 1.728f || fabsf(c.a) > 1.15f;
            return !(c.c.z > .02f && ell2(c.c.x, c.c.y, 0, 1.655f, .060f, .080f) < 1);
        }, surf, mail ? .004f : th);
        snap = nullptr;
        if (def.mat == M_LEATHER) bar({vec3(.080f, 1.62f, .0f), vec3(.060f, 1.585f, .03f), vec3(0, 1.549f, .072f), vec3(-.060f, 1.585f, .03f), vec3(-.080f, 1.62f, .0f)}, {.005f, .005f, .005f, .005f, .005f}, 4, SURF_LEATHER);
    }

    // ------------------------------------------------------------------------ surface treatment by look
    GapFn finish(float ns, float base) {
        const int look = def.look;
        const float seed = def.id * 3.1f;
        if (look == PADDED || (def.mat == M_CLOTH && look != PLAIN)) return [=, this](float a, vec3 p, int) { return base + .0055f * fabsf(cosf(a * ns * .25f)) + .003f * field::anat_noise(p * 30.f); };
        if (look == FUR) return [=, this](float a, vec3 p, int r) { float h = field::anat_hash(vec3(roundf(a * 40), (float)r, seed)); return base + .004f + .020f * h * h; };
        if (look == FLUTED) return [=, this](float a, vec3, int) { float k = fabsf(remainderf(a * 5, PI)) / (PI * .5f); return base + .0045f * (1 - k) * (cosf(a) > -.2f ? 1.f : .3f) + .012f * std::max(0.f, 1 - fabsf(a) / .22f); };
        if (soft) return [=, this](float a, vec3 p, int) { (void)a; return base + .006f * field::anat_noise(p * 17.f + vec3(seed, 0, 0)); };
        return [=, this](float, vec3, int) { return base; };
    }
    void chest() {
        const int look = def.look, N = 40;
        const float d = D;
        if (look == RIBS) { ribs(); return; }
        std::vector<Row> R;
        const bool bands = look == LAMELLAR || look == RIVETED;
        if (bands) R = lames(1.215f, 1.40f, look == LAMELLAR ? 6 : 4, .0065f); else R = even(1.205f, 1.40f, .024f);
        for (float p : {13.f, 25.f, 37.f, 49.f, 60.f}) R.push_back({1.40f, p * d});
        if (soft && look != APRON) R.push_back({1.40f, 66 * d, .004f});
        const float hole = soft && look != APRON ? .165f : .148f, armR = soft ? .070f : .080f;
        KeepFn keep = [=, this](const Cell& c) {
            float ax = fabsf(c.c.x);
            if (look == APRON) return fabsf(c.a) < 1.05f && c.c.y < 1.425f && ax < .150f - .6f * std::max(0.f, c.c.y - 1.32f);
            if (ax > hole && ell2(c.c.z, c.c.y, -.004f, 1.440f, .070f, armR) < 1) return false;       // arm holes
            return !(c.c.z > .0f && ell2(c.c.x, c.c.y, 0, 1.515f, .066f, .056f) < 1);                 // throat
        };
        if (look != APRON) snap = [=, this](vec3 p) {
            if (fabsf(p.x) > hole - .02f) { float e = ell2(p.z, p.y, -.004f, 1.440f, .070f, armR); return vec3(p.x, 1.440f + (p.y - 1.440f) / e, -.004f + (p.z + .004f) / e); }
            if (p.z > -.01f && p.y > 1.44f) { float e = ell2(p.x, p.y, 0, 1.515f, .066f, .056f); return vec3(p.x / e, 1.515f + (p.y - 1.515f) / e, p.z); }
            return p;
        };
        GapFn f = finish(N, plate ? .004f : .002f);
        GapFn g = [=, this](float a, vec3 p, int r) {
            float o = f(a, p, r);
            if (plate && look != LAMELLAR && p.z > 0) o += .010f * std::max(0.f, 1 - fabsf(p.x) / .10f) * field::anat_sat((1.44f - p.y) * 9.f);   // peascod: deflects thrusts
            if (look == APRON) o += .006f;
            return o;
        };
        wrap(R, N, .17f, .115f, 0, -.002f, 1.22f, 1.40f, g, keep, look == FUR ? SURF_HAIR : -1, -1, false, false, bands);
        snap = nullptr;
        if (look == APRON) for (int s = -1; s <= 1; s += 2) {
            std::vector<vec3> c; std::vector<float> r;
            for (int k = 0; k <= 8; k++) { float a = (28 + k * 16.f) * d; vec3 p = surface(s * .062f, 1.40f, 0, 0, a, .009f); if (a > PI * .5f) p = surface(s * .062f, 1.40f, 0, PI, PI - a, .009f); c.push_back(p); r.push_back(.007f); }
            bar(c, r, 5, SURF_LEATHER, 1.8f);
        }
        if (look == RIVETED) studs(0, 0, {1.235f, 1.282f, 1.328f}, 14, -PI, PI, th + .012f);
        if (look == SPIKED) for (float y : {1.27f, 1.36f}) for (float a : {-.95f, -.42f, .42f, .95f, 2.4f, -2.4f}) { vec3 n, p = surface(0, y, 0, a, 0, th + .006f, &n); spike(p, n + vec3(0, .15f, 0), .055f, .012f, surf); }
        if (look == FUR) {   // paws tied across the breast
            bar({vec3(-.10f, 1.45f, .085f), vec3(-.05f, 1.405f, .128f), vec3(0, 1.385f, .137f), vec3(.05f, 1.405f, .128f), vec3(.10f, 1.45f, .085f)}, {.016f, .014f, .010f, .014f, .016f}, 6, SURF_HAIR);
        }
    }
    void ribs() {   // bones lashed on: one ring per bone
        const bool torso = part <= P_CHEST;
        if (torso) {
            const float y0 = part == P_CHEST ? 1.235f : 1.09f; const int n = part == P_CHEST ? 5 : 3;
            for (int k = 0; k < n; k++) for (int s = -1; s <= 1; s += 2) {
                std::vector<vec3> c; std::vector<float> r;
                for (int j = 0; j <= 9; j++) {
                    float a = s * (.16f + j * .30f), y = std::min(y0 + k * .042f + .010f * j * .5f, part == P_CHEST ? 1.43f : 1.25f);
                    c.push_back(surface(0, y, 0, a, 0, .008f)); r.push_back(.0095f - .004f * fabsf(j / 9.f - .4f) * 1.6f);
                }
                bar(c, r, 6, SURF_BONE);
            }
            std::vector<vec3> c; std::vector<float> r;
            for (int j = 0; j <= 7; j++) { float y = y0 - .015f + j * (part == P_CHEST ? .030f : .022f); c.push_back(surface(0, y, 0, 0, 0, .010f)); r.push_back(j & 1 ? .015f : .011f); }
            bar(c, r, 7, SURF_BONE);
            // leather backing so that there is something to cut
            wrap(even(part == P_CHEST ? 1.215f : 1.075f, part == P_CHEST ? 1.36f : 1.215f, .03f), 34, .17f, .115f, 0, 0, part == P_CHEST ? 1.22f : 1.06f, part == P_CHEST ? 1.40f : 1.22f, {}, {}, SURF_LEATHER, .003f);
            return;
        }
        const bool arm = part < P_THIGH_L; const float cx = arm ? .215f : .095f, y0 = arm ? .945f : .14f, y1 = arm ? 1.115f : .43f;
        for (int k = 0; k < 5; k++) {
            float a = arm ? -PI * .5f + (k - 2) * .55f : (k - 2) * .5f;
            std::vector<vec3> c; std::vector<float> r;
            for (int j = 0; j <= 6; j++) { float f = j / 6.f; c.push_back(surface(cx, y0 + (y1 - y0) * f, 0, a, 0, .008f)); r.push_back(.0075f + .006f * powf(fabsf(f - .5f) * 2, 4)); }
            bar(c, r, 6, SURF_BONE);
        }
        for (float f : {.2f, .8f}) { float y = y0 + (y1 - y0) * f; wrap({{y - .010f, 0, .001f}, {y, 0, .002f}, {y + .010f, 0, .001f}}, 18, 1, 1, cx, 0, arm ? .90f : .09f, arm ? 1.16f : .50f, [=, this](float a, vec3, int) { return .014f * field::anat_sat(1.7f - 1.1f * fabsf(remainderf(a + (arm ? PI * .5f : 0.f), 2 * PI))); }, {}, SURF_LEATHER, .003f); }
    }
    void belly() {
        const int look = def.look, N = 38;
        if (look == RIBS) { ribs(); return; }
        const bool bands = (plate && look != SPIKED) || look == RIVETED;
        std::vector<Row> R = bands ? lames(1.052f, 1.232f, look == LAMELLAR ? 6 : 4, .0070f) : even(1.050f, 1.232f, .026f);
        GapFn f = finish(N, .002f);
        wrap(R, N, .15f, .10f, 0, 0, 1.06f, 1.22f, [=, this](float a, vec3 p, int r) {
            return f(a, p, r) + (plate ? .004f + .012f * field::anat_sat((1.12f - p.y) * 12.f) : 0.f) + (look == APRON ? .007f : 0.f);
        }, [=, this](const Cell& c) { return look != APRON || fabsf(c.a) < 1.25f; }, look == FUR ? SURF_HAIR : -1, -1, false, false, bands);
        if (look == RIVETED) studs(0, 0, {1.075f, 1.120f, 1.165f}, 13, -PI, PI, th + .013f);
        if (look == APRON) wrap({{1.085f, 0, .006f}, {1.097f, 0, .008f}, {1.109f, 0, .006f}}, 30, .15f, .10f, 0, 0, 1.06f, 1.22f, [](float a, vec3, int) { return fabsf(a) < 1.35f ? .013f : .0f; }, {}, SURF_LEATHER, .003f);
    }
    void pelvis() {   // skirts and tassets; they flare so that the legs can move under them
        const int look = def.look, N = 40;
        const bool bands = plate || look == LAMELLAR;
        std::vector<Row> R = bands ? lames(.880f, 1.056f, 5, .0060f) : even(look == APRON ? .800f : .850f, 1.056f, .026f);
        GapFn f = finish(N, .003f);
        wrap(R, N, .16f, .105f, 0, 0, .925f, 1.06f, [=, this](float a, vec3 p, int r) {
            float k = field::anat_sat((1.03f - p.y) / .17f);
            return f(a, p, r) + (plate ? .040f : .030f) * k * k + (soft && look != PADDED ? .012f * k * cosf(a * 9) : 0) + (look == APRON ? .008f : 0);
        }, [=, this](const Cell& c) {
            if (look == APRON) return fabsf(c.a) < 1.15f;
            if (!plate) return !(c.c.y < .925f && fabsf(c.a) < .10f) && !(c.c.y < .925f && fabsf(c.a) > PI - .10f);
            return !(c.r < 6 && (fabsf(c.a) < .17f || fabsf(c.a) > PI - .17f));    // two hinged plates below the fauld
        }, look == FUR ? SURF_HAIR : -1, -1, false, false, bands);
    }
    void upperArm() {
        const int look = def.look, N = 26;
        const float d = D;
        if (soft && look != RIVETED) {   // sleeve
            std::vector<Row> R = even(1.200f, 1.44f, .026f);
            for (float p : {24.f, 46.f, 66.f, 80.f}) R.push_back({1.44f, p * d});
            R.push_back({1.44f, 90 * d});
            GapFn f = finish(N, .002f);
            wrap(R, N, 1, 1, .2075f, 0, 1.16f, 1.44f, [=, this](float a, vec3 p, int r) { return f(a, p, r) + (look == FUR ? .006f : 0) + (r < 2 ? .003f : 0); }, {}, look == FUR ? SURF_HAIR : -1, -1, true);
            return;
        }
        // pauldron: a cap over the shoulder and lames down the arm, open toward the neck
        std::vector<Row> R = lames(1.325f, 1.44f, 3, .0085f);
        for (float p : {22.f, 42.f, 60.f, 76.f}) R.push_back({1.44f, p * d, .010f});
        R.push_back({1.44f, 90 * d, .009f});
        GapFn f = finish(N, .006f);
        const bool big = look == FLUTED || look == SPIKED;
        wrap(R, N, 1, 1, .2075f, 0, 1.16f, 1.44f, [=, this](float a, vec3 p, int r) { return f(a, p, r) * (p.y > 1.46f ? .7f : 1.f) + (big ? .006f : 0) + (r == 0 ? .008f : 0); },
            [](const Cell& c) { return !(c.a > .55f && c.a < 2.6f && c.c.y < 1.455f); }, -1, -1, true, false, true);      // +a is toward the ribs
        // the tube round the biceps
        wrap(even(1.205f, 1.345f, .028f), 20, 1, 1, .2095f, 0, 1.16f, 1.44f, [=, this](float, vec3, int r) { return .001f + (r == 0 ? .005f : 0); });
        if (look == SPIKED) for (auto [a, e] : {std::pair{-1.57f, .15f}, {-1.57f, .75f}, {-.7f, .45f}, {-2.4f, .45f}}) { vec3 n, p = surface(.205f, 1.44f, 0, a, e, th + .014f, &n); spike(p, n, .065f, .013f, surf); }
        if (look == FLUTED) {   // haute-piece: the upright guard by the neck
            std::vector<vec3> c; std::vector<float> r;
            for (int k = 0; k <= 6; k++) { float a = (-.9f + k * .3f); vec3 p = surface(.205f, 1.44f, 0, a - 1.57f + 1.57f, 1.05f, th + .012f); p.x = .185f; p.z = .052f * sinf(a * 1.4f); p.y += .012f * cosf(a * 1.4f); c.push_back(p); r.push_back(.010f); }
            bar(c, r, 5, surf, .5f);
        }
    }
    void foreArm() {
        const int look = def.look, N = 22;
        if (look == RIBS) { ribs(); return; }
        const bool claws = look == SPIKED && !plate;
        std::vector<Row> R = plate ? even(.925f, 1.120f, .024f) : even(.930f, 1.100f, .026f);
        if (plate) { R.push_back({1.1225f, 0, .006f}); R.push_back({1.140f, 0, .012f}); R.push_back({1.160f, 0, .014f}); R.push_back({1.178f, 0, .010f}); R.push_back({1.192f, 0, .003f}); }
        GapFn f = finish(N, .002f);
        wrap(R, N, 1, 1, .215f, 0, .90f, 1.16f, [=, this](float a, vec3 p, int r) { return f(a, p, r) + (r == 0 ? .006f : 0) + (p.y > 1.122f ? .012f * std::max(0.f, -cosf(a)) : 0); },
            [=, this](const Cell& c) { return !(c.c.y > 1.122f && fabsf(c.a) < 1.35f) && !(!plate && def.mat != M_MAIL && look != FUR && c.a > 1.3f && c.a < 1.85f); }, look == FUR ? SURF_HAIR : -1);   // the crook stays open; leather is laced on the inside
        if (look == RIVETED) studs(.215f, 0, {.965f, 1.065f}, 7, -PI * .5f - 1.5f, -PI * .5f + 1.5f, th + .004f, .0055f);
        if (plate) { vec3 n, p = surface(.215f, 1.158f, 0, PI, 0, th + .022f, &n); spike(p, n, look == SPIKED ? .06f : .020f, .013f, surf); }   // elbow cop
        if (claws) for (float y : {.98f, 1.04f, 1.10f}) { vec3 n, p = surface(.215f, y, 0, -2.2f, 0, th, &n); spike(p, n + vec3(0, .7f, 0), .05f, .010f, SURF_BONE); }
    }
    void hand() {
        const int look = def.look, N = 22;
        const float d = D;
        // back of the hand, knuckles and a flaring cuff; the palm stays free for the grip
        std::vector<Row> R;
        for (float p : {-62.f, -44.f, -26.f}) R.push_back({.80f, p * d, plate ? .001f : 0});
        for (float y : {.80f, .815f, .8295f}) R.push_back({y});
        R.push_back({.831f, 0, plate ? .005f : 0}); R.push_back({.848f, 0, plate ? .003f : 0}); R.push_back({.866f}); R.push_back({.884f}); R.push_back({.900f, 0, .002f});
        const float cuff = plate ? .020f : def.mat == M_MAIL ? .006f : .012f;
        R.push_back({.920f, 0, cuff * .4f}); R.push_back({.942f, 0, cuff}); if (soft || look == FLUTED) R.push_back({.962f, 0, cuff * 1.35f});
        const bool open = plate || surf == SURF_BONE;
        wrap(R, N, 1, 1.25f, .2135f, .002f, .80f, .90f, [=, this](float a, vec3 p, int) { return (open && p.y < .838f ? .0035f * fabsf(cosf(p.z * 165.f)) : 0) + (look == FUR ? .01f : 0) + (p.y > .905f ? .006f * std::max(0.f, fabsf(sinf(a))) : 0); },
            [=, this](const Cell& c) { return !(c.c.y < .872f && (open ? c.a > .75f && c.a < 2.4f : c.a > 1.1f && c.a < 2.0f && c.c.y < .84f)); }, look == FUR ? SURF_HAIR : -1);
        if (look == SPIKED || look == FUR) for (int k = 0; k < 4; k++) {   // claws grow from the knuckles
            float z = -.0285f + k * .019f; std::vector<vec3> c; std::vector<float> r;
            for (int j = 0; j <= 5; j++) { float f = j / 5.f; c.push_back(vec3(.246f - .050f * f * f, .785f - .098f * f + .012f * f * f, z * (1 + .35f * f))); r.push_back(.0072f * (1 - .92f * f)); }
            bar(c, r, 6, plate ? surf : (uint8_t)SURF_BONE);
        }
        if (look == RIVETED) for (int k = 0; k < 4; k++) spike(vec3(.249f, .815f, -.0285f + k * .019f), vec3(1, 0, 0), .008f, .006f, SURF_METAL);
    }
    void thigh() {
        const int look = def.look, N = 28;
        std::vector<Row> R;
        if (plate) {
            R = {{.458f, 0, .010f}, {.474f, 0, .007f}, {.476f, 0, .014f}, {.495f, 0, .016f}, {.515f, 0, .016f}, {.535f, 0, .012f}, {.5365f, 0, .005f}};
            for (auto& r : look == LAMELLAR ? lames(.560f, .845f, 7, .0065f) : even(.560f, .845f, .030f)) R.push_back(r);
        } else R = even(look == APRON ? .560f : .520f, look == APRON ? .82f : .885f, .030f);
        GapFn f = finish(N, .003f);
        wrap(R, N, 1, 1, .095f, 0, .50f, .93f, [=, this](float a, vec3 p, int r) {
            float o = f(a, p, r);
            if (plate && p.y < .537f) o += .012f * std::max(0.f, cosf(a)) + (fabsf(a + 1.57f) < .5f ? .010f : 0);     // knee cop with a wing outside
            if (look == APRON) o += .014f + .02f * field::anat_sat((.70f - p.y) * 5.f);
            return o;
        }, [=, this](const Cell& c) {
            if (look == APRON) return fabsf(c.a) < 1.2f;
            if (!plate) return true;
            return c.c.y < .54f ? fabsf(c.a) < 1.75f : fabsf(c.a) < 2.05f;                                        // plates leave the back of the leg open
        }, look == FUR ? SURF_HAIR : -1, -1, false, false, look == LAMELLAR);
        if (plate || look == RIVETED) wrap({{.70f, 0, .001f}, {.712f, 0, .002f}, {.724f, 0, .001f}}, 22, 1, 1, .095f, 0, .50f, .93f, [](float a, vec3, int) { return fabsf(a) < 2.0f ? -.004f : 0.f; }, [](const Cell& c) { return fabsf(c.a) > 1.8f; }, SURF_LEATHER, .003f);
    }
    void shin() {
        const int look = def.look, N = 24;
        if (look == RIBS) { ribs(); return; }
        const bool boot = soft && def.mat != M_MAIL && look != RIVETED;
        std::vector<Row> R = even(boot ? .085f : .105f, boot ? .40f : .455f, .028f);
        if (boot) { R.push_back({.4025f, 0, .009f}); R.push_back({.365f, 0, .013f}); }                                   // turned-down cuff
        GapFn f = finish(N, .002f);
        const int last = (int)R.size();
        wrap(R, N, 1, 1, .095f, 0, .09f, .50f, [=, this](float a, vec3 p, int r) {
            float o = f(a, p, r) + (r == 0 && plate ? .007f : 0) + (r + 1 == last && plate ? .006f : 0);
            if (plate) o += .010f * std::max(0.f, 1 - fabsf(a) / .30f);                                                // shin ridge
            return o;
        }, [=, this](const Cell& c) { return !plate || look == FLUTED || fabsf(c.a) < 1.9f; }, look == FUR ? SURF_HAIR : -1);
        if (look == RIVETED) for (float y : {.18f, .36f}) wrap({{y, 0, .001f}, {y + .011f, 0, .002f}, {y + .022f, 0, .001f}}, 20, 1, 1, .095f, 0, .09f, .50f, [](float a, vec3, int) { return fabsf(a) < 1.9f ? .006f : 0.f; }, {}, SURF_LEATHER, .003f);
        if (look == SPIKED) { vec3 n, p = surface(.095f, .44f, 0, 0, 0, th + .008f, &n); spike(p, n, .05f, .012f, surf); }
    }
    void foot() {
        const int look = def.look, N = 22;
        const float d = D;
        std::vector<Row> R;                             // along the foot, heel to toe
        R.push_back({-.035f, -90 * d}); for (float p : {-64.f, -42.f, -20.f}) R.push_back({-.035f, p * d});
        if (plate) for (auto& r : lames(-.034f, .108f, 5, .0045f)) { Row q = r; q.gap = .0045f - r.gap; R.push_back(q); }
        else for (auto& r : even(-.035f, .108f, .024f)) R.push_back(r);
        for (float p : {20.f, 40.f, 60.f, 78.f}) R.push_back({.108f, p * d, look == FLUTED ? .010f * p / 78.f : 0});
        R.push_back({.108f, 90 * d, look == FLUTED ? .022f : 0.f});
        const Skin skin{left, m.shape[left]};
        std::vector<vec3> P;
        GapFn f = finish(N, .001f);
        for (size_t r = 0; r < R.size(); r++) for (int s = 0; s < N; s++) {
            float a = 2 * PI * s / N, c = r == 0 || r + 1 == R.size() ? 0.f : cosf(R[r].phi), u = sinf(a) * 1.1f, v = cosf(a), l = sqrtf(u * u + v * v);
            vec3 o(.0985f, .040f, R[r].y), q(u / l * c, v / l * c, sinf(R[r].phi) >= 0 && c == 0 ? 1.f : c == 0 ? -1.f : sinf(R[r].phi));
            float h = skin.shoot(o, q) + th + .0025f + R[r].gap + (c > 0 && v > -.3f ? f(a > PI ? a - 2 * PI : a, o + q * .05f, (int)r) : 0);
            vec3 p = o + q * h; p.y = std::max(p.y, -.003f + (v > -.5f ? .002f : 0));
            P.push_back(p);
        }
        shell(P, (int)R.size(), N, [=, this](const Cell& c) { return !(c.c.y > .068f && c.c.z < .045f && c.c.z > -.052f && fabsf(c.a) < 1.35f); }, th, look == FUR ? (uint8_t)SURF_HAIR : surf);
        if (look == FUR) for (int k = 0; k < 4; k++) { float x = .072f + k * .018f; bar({vec3(x, .030f, .155f), vec3(x * 1.02f, .026f, .185f), vec3(x * 1.03f, .010f, .200f)}, {.007f, .005f, .0006f}, 5, SURF_BONE); }
    }
    void build() {
        int look = def.look;
        switch (left) {
            case P_HEAD:
                if (look == PLAIN || look > EXECUTIONER_HOOD) look = plate ? (look == SPIKED ? (int)NASAL : (int)KETTLE) : surf == SURF_BONE ? (int)SKULL : (int)HOOD;   // any def gives something sensible
                if (look == HOOD && plate) look = NASAL;
                head(look);
                if (def.look == SPIKED) spike(vec3(0, 1.84f + hair(), -.002f), vec3(0, 1, 0), .09f, .013f, surf);
                break;
            case P_CHEST: chest(); break;
            case P_BELLY: belly(); break;
            case P_PELVIS: pelvis(); break;
            case P_UARM_L: upperArm(); break;
            case P_LARM_L: foreArm(); break;
            case P_HAND_L: hand(); break;
            case P_THIGH_L: thigh(); break;
            case P_SHIN_L: shin(); break;
            default: foot(); break;
        }
    }
};
}  // namespace

std::shared_ptr<const CpuMesh> buildArmor(const BodyDef& b, PartId part, const ArmorDef& def) {
    if (!(def.parts >> part & 1)) return nullptr;
    Smith s(bodyModel(b), def, part);
    s.build();
    return s.out.empty() ? nullptr : std::make_shared<CpuMesh>(std::move(s.out));
}
std::shared_ptr<const CpuMesh> buildArmor(const BodyDef& b, PartId part, uint16_t id) {
    const ArmorDef& def = armorDef(id);
    if (!id || !(def.parts >> part & 1)) return nullptr;
    struct Entry { std::shared_ptr<const CpuMesh> m; uint64_t used; };
    static std::mutex mx;
    static std::map<std::tuple<int, uint32_t, float, float, int, int, int>, Entry> cache;
    static uint64_t clock = 0;
    const auto key = std::make_tuple((int)b.kind, variantSeed(b), b.height, b.bulk, (int)b.palette, (int)part, (int)id);
    {
        std::scoped_lock l(mx);
        if (auto it = cache.find(key); it != cache.end()) { it->second.used = ++clock; return it->second.m; }
    }
    auto m = buildArmor(b, part, def);
    std::scoped_lock l(mx);
    if (cache.size() > 400) {
        std::vector<uint64_t> u;
        for (auto& e : cache) u.push_back(e.second.used);
        std::nth_element(u.begin(), u.begin() + u.size() / 2, u.end());
        std::erase_if(cache, [lim = u[u.size() / 2]](auto& e) { return e.second.used < lim; });
    }
    return (cache[key] = {m, ++clock}).m;
}
// ------------------------------------------------------------------------------- crumpling
static std::shared_ptr<const CpuMesh> crumple(const CpuMesh& base, const std::vector<Dent>& dents, bool flesh) {
    auto m = std::make_shared<CpuMesh>(base);
    if (dents.empty() || base.empty()) return m;
    const size_t n = base.v.size();
    std::vector<Vector3> move(n, Vector3{});
    std::vector<float> hurt(n, 0.f);
    Vector3 lo, hi; base.bounds(lo, hi);
    for (size_t di = 0; di < dents.size(); di++) {
        const Dent& d = dents[di];
        const Vector3 dir = normalize(d.dir, {0, 0, -1});
        const float R = std::max(d.radius, .012f);
        // How much room is there behind the dent? The far wall limits the depth and does not move.
        float nearS = 1e9f, farS = -1e9f;
        for (auto& v : base.v) {
            Vector3 q = v.p - d.pos; float s = dot(q, dir);
            if (length(q - dir * s) < R * .8f) { nearS = std::min(nearS, s); farS = std::max(farS, s); }
        }
        if (farS < nearS) continue;
        nearS = std::max(nearS, -R);
        const float span = std::max(farS - nearS, .02f);
        const float depth = std::min(std::max(d.depth, 0.f), span * .42f);
        Vector3 u = normalize(fabsf(dir.y) < .9f ? cross(Vector3{0, 1, 0}, dir) : cross(Vector3{1, 0, 0}, dir)), w = cross(dir, u);
        const float phase = (float)((di * 37 + (size_t)(fabsf(d.pos.x + d.pos.y * 3 + d.pos.z * 7) * 1000)) % 628) * .01f;
        for (size_t k = 0; k < n; k++) {
            Vector3 q = base.v[k].p - d.pos;
            float s = dot(q, dir), a2 = dot(q, q);
            if (a2 > R * R * 3.2f) continue;
            float back = field::anat_sat(1.35f - (s - nearS) / (span * .55f));         // 0 on the far wall
            if (back <= 0) continue;
            float r = sqrtf(a2) / R, x = dot(q, u), y = dot(q, w), ang = atan2f(y, x) + phase;
            float in = r < 1 ? (1 - r * r) * (1 - r * r) : 0;
            // buckled star around the blow, metal pushed up around the edge, small crumples in between
            float ring = std::max(0.f, 1 - fabsf(r - 1.05f) / .55f);
            float star = (fabsf(sinf(ang * 2.5f)) - .45f) * ring;
            float crumple = (field::anat_noise(field::vec3(base.v[k].p * 46.f) + field::vec3(phase * 5, 0, 0)) - .5f) * std::max(0.f, 1.25f - r);
            float push = in * (flesh ? 1.10f : 1.f) - .20f * ring * ring + .16f * star + .34f * crumple;
            move[k] += dir * ((depth * push + (flesh ? .005f * field::anat_sat(2.6f - 2.f * r) : 0)) * back) - (u * x + w * y) * (depth / R * .22f * in * back);
            hurt[k] = std::max(hurt[k], back * std::max(0.f, 1.35f - r));
        }
    }
    // Overlapping blows add up, but never past the middle of the piece
    const Vector3 h = (hi - lo) * .5f;
    const float lim = std::max(.012f, .55f * std::min({h.x, h.y, h.z}));
    for (size_t k = 0; k < n; k++) {
        float l = length(move[k]);
        if (l > lim) move[k] = move[k] * (lim / l);
        m->v[k].p += move[k];
        if (!flesh) m->v[k].shade = (uint8_t)std::clamp((int)m->v[k].shade - (int)(46 * std::min(1.f, hurt[k])), 8, 255);
    }
    smoothNormals(*m, .5f);
    if (flesh) return m;
    // Broken-up highlights: triangles in the crumple get half-flat normals of their own
    const size_t tris = m->i.size();
    for (size_t t = 0; t + 2 < tris; t += 3) {
        uint32_t *id = &m->i[t];
        if (std::max({hurt[id[0]], hurt[id[1]], hurt[id[2]]}) < .25f) continue;
        Vector3 f = normalize(cross(m->v[id[1]].p - m->v[id[0]].p, m->v[id[2]].p - m->v[id[0]].p));
        for (int c = 0; c < 3; c++) {
            Vtx v = m->v[id[c]];
            v.n = normalize(lerp(v.n, f, .5f), f);
            id[c] = (uint32_t)m->v.size();
            m->v.push_back(v);
        }
    }
    // Drop the corners nobody uses any more, or a plate that is hit again and again would keep growing
    std::vector<uint32_t> to(m->v.size(), ~0u);
    std::vector<Vtx> v;
    v.reserve(m->v.size());
    for (auto& i : m->i) {
        if (to[i] == ~0u) { to[i] = (uint32_t)v.size(); v.push_back(m->v[i]); }
        i = to[i];
    }
    m->v = std::move(v);
    return m;
}
std::shared_ptr<const CpuMesh> applyDents(const CpuMesh& base, const std::vector<Dent>& dents) { return crumple(base, dents, false); }
std::shared_ptr<const CpuMesh> crushFlesh(const CpuMesh& base, const std::vector<Dent>& dents) { return crumple(base, dents, true); }
