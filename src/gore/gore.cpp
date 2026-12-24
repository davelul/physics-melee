#include "gore/gore.h"
#include "gore/organs.h"
#include "gore/rope.h"
#include "rogue/items.h"
#include "world/arena.h"

namespace {
constexpr int MAX_GUTS = 10, MAX_NERVES = 12, MAX_CAPS = 4;
constexpr float STEP = 1 / 100.f;
}  // namespace

namespace gorefx {
struct Cap {                                 // a fresh cross-section that can bleed
    int cut = -1;
    Vector3 c{}, n{}, rim[10]{}, artery[2]{};
    int rims = 0, arteries = 1;
    float radius = 0, area = 0, age = 0, acc = 0;
    Vector3 prev{}, smear{};
    bool has = false;
};
struct PieceFx {
    uint32_t id = 0, seen = 0, meshRev = ~0u, woundRev = 0;
    Vector3 half{};
    std::shared_ptr<const CpuMesh> armor;    // last armour seen: raw material for shards
    Cap caps[MAX_CAPS];
    int ncap = 0;
    float woundAge = 99, woundAcc = 0;
    Vector3 cutDir{}; uint32_t cutFrame = 0; // blade direction of the latest EV_CUT
    uint32_t splitWith = 0, splitFrame = 0;
};
struct ActorFx {
    uint16_t id = 0; uint32_t seen = 0;
    uint32_t organs = 0;                     // bit per OrganKind that already left the body
    bool gut = false, skull = false;
    float dead = 0, phase = 0, headHurt = 9;
    float footWet[2]{}; bool planted[2]{};
};
struct WeaponFx { uint32_t id = 0, seen = 0; float wet = 0, drip = 0, acc = 0; Xform prev; bool has = false; };
}  // namespace gorefx
using namespace gorefx;

namespace {

OrganKind sitesOf(Mat m, int k) {            // k-th organ made of m, OG_COUNT when there are no more
    static const std::pair<Mat, OrganKind> T[] = {{M_BRAIN, OG_BRAIN_L}, {M_BRAIN, OG_BRAIN_R}, {M_EYE, OG_EYE_L}, {M_EYE, OG_EYE_R}, {M_HEART, OG_HEART}, {M_LUNG, OG_LUNG_L}, {M_LUNG, OG_LUNG_R},
        {M_LIVER, OG_LIVER}, {M_STOMACH, OG_STOMACH}, {M_STOMACH, OG_SPLEEN}, {M_KIDNEY, OG_KIDNEY_L}, {M_KIDNEY, OG_KIDNEY_R}};
    for (auto& t : T) if (t.first == m && k-- == 0) return t.second;
    return OG_COUNT;
}
float segDist(Vector3 a, Vector3 b, Vector3 p) { Vector3 d = b - a; float t = saturate(dot(p - a, d) / std::max(dot(d, d), 1e-8f)); return length(a + d * t - p); }
}  // namespace

struct Gore::Impl {
    Ground ground; Blood blood; Organs organs;
    std::vector<Rope> ropes{MAX_GUTS + MAX_NERVES};
    std::vector<PieceFx> px; std::vector<ActorFx> ax; std::vector<WeaponFx> wx;
    std::vector<BodyCol> bodies, movers;
    Rng rng{99};
    uint32_t frame = 0;
    bool gore = true;
    const GameState* st = nullptr;

    // ------------------------------------------------------------------ bookkeeping
    template <class V> static auto& track(V& v, uint32_t id, size_t hint) {
        if (hint < v.size() && v[hint].id == id) return v[hint];
        for (auto& e : v) if (e.id == id) return e;
        v.emplace_back(); v.back().id = (decltype(v.back().id))id;
        return v.back();
    }
    template <class V> auto* find(V& v, uint32_t id) { for (auto& e : v) if (e.id == id) return &e; return (typename V::value_type*)nullptr; }
    ActorFx* actorFx(uint32_t id) { return find(ax, id); }
    const BodyDef* bodyOf(const Piece& p) const { auto* a = st->actor(p.actor); return a ? &a->body : nullptr; }

    void findCaps(const Piece& p, PieceFx& f) {
        Cap old[MAX_CAPS]; int no = f.ncap;
        for (int k = 0; k < no; k++) old[k] = f.caps[k];
        f.ncap = 0;
        if (!p.flesh || p.cuts.empty()) return;
        int first = std::max(0, (int)p.cuts.size() - MAX_CAPS);
        const CpuMesh& m = *p.flesh;
        for (int ci = first; ci < (int)p.cuts.size(); ci++) {
            const CutPlane& c = p.cuts[ci];
            Cap q; q.cut = ci; q.n = c.n;
            Vector3 sum{};
            for (size_t t = 0; t + 2 < m.i.size(); t += 3) {
                const Vtx &a = m.v[m.i[t]], &b = m.v[m.i[t + 1]], &d = m.v[m.i[t + 2]];
                if (a.surf != SURF_CAP || b.surf != SURF_CAP || d.surf != SURF_CAP) continue;
                if (fabsf(dot(a.p, c.n) - c.d) > 1e-3f || fabsf(dot(b.p, c.n) - c.d) > 1e-3f || fabsf(dot(d.p, c.n) - c.d) > 1e-3f) continue;
                float ar = length(cross(b.p - a.p, d.p - a.p)) * .5f;
                q.area += ar; sum += (a.p + b.p + d.p) * (ar / 3);
            }
            if (q.area < 2e-4f) continue;
            q.c = sum / q.area; q.radius = sqrtf(q.area / PI);
            Vector3 u = normalize(cross(q.n, fabsf(q.n.y) < .9f ? Vector3{0, 1, 0} : Vector3{0, 0, 1})), w = cross(q.n, u);
            float ext[10]{};                                       // outline sampled in ten directions
            for (auto& v : m.v) {
                if (v.surf != SURF_CAP || fabsf(dot(v.p, c.n) - c.d) > 1e-3f) continue;
                Vector3 r = v.p - q.c; float l = length(r);
                int s = (int)((atan2f(dot(r, w), dot(r, u)) + PI) / (2 * PI) * 10) % 10;
                if (l > ext[s]) { ext[s] = l; q.rim[s] = v.p; }
            }
            for (int s = 0; s < 10; s++) if (ext[s] > 0) q.rim[q.rims++] = q.rim[s];
            if (!q.rims) q.rim[q.rims++] = q.c;
            bool neck = (p.part == P_HEAD || p.part == P_CHEST) && fabsf(q.n.y) > .6f;
            q.arteries = neck ? 2 : 1;
            Vector3 x = normalize(Vector3{1, 0, .3f} - q.n * dot(Vector3{1, 0, .3f}, q.n), u);
            q.artery[0] = q.c + x * (q.radius * .32f); q.artery[1] = q.c - x * (q.radius * .32f);
            for (int k = 0; k < no; k++) if (old[k].cut == ci) { q.age = old[k].age; q.acc = old[k].acc; q.prev = old[k].prev; q.smear = old[k].smear; q.has = old[k].has; }
            f.caps[f.ncap++] = q;
        }
    }

    void sync(float dt) {
        frame++;
        bodies.clear();
        for (size_t k = 0; k < st->pieces.size(); k++) {
            const Piece& p = st->pieces[k];
            PieceFx& f = track(px, p.id, k);
            const BodyDef* bd = bodyOf(p);
            if (!f.seen) { f.half = partInfo(bd ? *bd : BodyDef{}, p.part).half; f.woundRev = p.wounds.empty() ? p.woundRev : 0; }
            f.seen = frame;
            if (f.meshRev != p.meshRev) { f.meshRev = p.meshRev; findCaps(p, f); }
            if (f.woundRev != p.woundRev) { f.woundRev = p.woundRev; f.woundAge = 0; }
            f.woundAge += dt;
            BodyCol b; b.x = p.x; b.half = f.half; b.rad = std::max({f.half.x, f.half.y, f.half.z}); b.vel = p.vel; b.ang = p.angVel;
            b.id = p.id; b.actor = p.actor; b.part = p.part; b.cuts = &p.cuts;
            bodies.push_back(b);
        }
        for (size_t k = 0; k < st->actors.size(); k++) {
            const Actor& a = st->actors[k];
            ActorFx& f = track(ax, a.id, k);
            f.seen = frame;
            f.dead = a.alive ? 0 : f.dead + dt;
            f.headHurt += dt;
            f.phase += dt * (a.alive ? 45 + 105 * saturate(a.blood) : 95 * expf(-f.dead * .22f) + 18) / 60;
            f.phase -= floorf(f.phase);
        }
        for (size_t k = 0; k < st->weapons.size(); k++) track(wx, st->weapons[k].id, k).seen = frame;
    }
    void prune() {      // after the events: they may still refer to what just vanished
        std::erase_if(px, [&](auto& f) { return f.seen != frame; });
        std::erase_if(ax, [&](auto& f) { return f.seen != frame; });
        std::erase_if(wx, [&](auto& f) { return f.seen != frame; });
        for (size_t k = 0; k < px.size() && k < st->pieces.size(); k++) px[k].armor = nullptr;
        for (size_t k = 0; k < st->pieces.size(); k++) if (st->pieces[k].armorMesh) track(px, st->pieces[k].id, k).armor = st->pieces[k].armorMesh;
    }

    // ------------------------------------------------------------------ spawning
    float bodyScale(const Piece& p) const { auto* b = bodyOf(p); return b ? b->height / 1.8f * sqrtf(b->bulk) : 1; }
    Vector3 scatter(const Piece* p, float up = .6f) { return (p ? p->vel * .75f : Vector3{}) + rng.unit() * rng.range(.2f, .7f) + Vector3{0, up * rng.f(), 0}; }
    void bits(OrganKind k, int n, Vector3 at, Vector3 v, float spread, float scale, uint16_t actor) {
        if (!gore) return;
        for (int j = 0; j < n; j++) {
            int i = organs.spawn(k, rng.i(4), at + rng.unit() * .02f, QuaternionFromAxisAngle(rng.unit(), rng.range(0, 6)), v * rng.range(.4f, 1.1f) + rng.unit() * (spread * rng.range(.3f, 1)), scale * rng.range(.85f, 1.15f), actor);
            organs.o[i].w = rng.unit() * rng.range(5, 24);
            organs.o[i].bloody = rng.range(.25f, .55f);
        }
    }
    int spawnSite(ActorFx& a, const Piece& p, const BodyDef& b, const OrganSite& s, Vector3 v) {
        a.organs |= 1u << s.kind;
        Vector3 at = p.x.apply(organLocal(b, s));
        int i = organs.spawn(s.kind, 0, at, p.x.rot, v, bodyScale(p), p.actor);
        organs.o[i].w = p.angVel * .5f + rng.unit() * 2;
        if (s.kind == OG_HEART) organs.o[i].beat = 9;
        return i;
    }
    Rope* newRope(Rope::Kind kind, int nodes) {
        int lo = kind == Rope::GUT ? 0 : MAX_GUTS, hi = kind == Rope::GUT ? MAX_GUTS : MAX_GUTS + MAX_NERVES;
        Rope* best = &ropes[lo];
        for (int k = lo; k < hi; k++) {
            if (!ropes[k].on) { best = &ropes[k]; break; }
            if (ropes[k].age > best->age) best = &ropes[k];
        }
        best->init(kind, nodes, rng);
        return best;
    }
    void openBelly(ActorFx& a, const Piece& pa, Vector3 la, Vector3 na, const Piece* pb, Vector3 lb, Vector3 nb) {
        if (a.gut || !gore) return;
        a.gut = true;
        float s = bodyScale(pa);
        Rope* r = newRope(Rope::GUT, 78 + rng.i(16));
        r->actor = pa.actor; r->radius *= s; r->spacing *= s;
        int half = pb ? r->n / 2 : r->n;
        r->end[0] = {pa.id, la, na, half};
        if (pb) r->end[1] = {pb->id, lb, nb, r->n - half};
        else { r->end[0].held = r->n - r->n / 2; r->end[1] = {pa.id, la + Vector3{.03f * s, 0, 0}, na, r->n / 2}; }   // a loop: both ends stay in
        Vector3 at = pa.x.apply(la);
        for (int k = 0; k < r->n; k++) { r->p[k] = at; r->v[k] = pa.vel; }
        r->lo = r->hi = at;
        blood.burst(at, pa.x.dir(na) * 1.2f + pa.vel, 1.2f, 30, .002f, .007f, .05f);
    }
    void dangleEye(ActorFx& a, const Piece& head, const BodyDef& b, OrganKind k, Vector3 kick) {
        if (a.organs & (1u << k) || !gore) return;
        a.organs |= 1u << k;
        int ns; const OrganSite* S = organSites(ns);
        for (int j = 0; j < ns; j++) if (S[j].kind == k) {
            Rope* r = newRope(Rope::NERVE, 9 + rng.i(5));
            float s = bodyScale(head);
            Vector3 l = organLocal(b, S[j]);
            r->actor = head.actor; r->tipRadius = .0155f * s;
            r->end[0] = {head.id, l + Vector3{0, 0, .008f}, {0, .1f, 1}, r->n};
            Vector3 at = head.x.apply(l);
            for (int q = 0; q < r->n; q++) { r->p[q] = at; r->v[q] = head.vel; }
            r->lo = r->hi = at;
            int i = organs.spawn(k, 0, at, head.x.rot, head.vel + kick, s, head.actor);
            organs.o[i].rope = (int)(r - ropes.data()); organs.o[i].ropeGen = r->gen; organs.o[i].bloody = .12f;
            blood.burst(at, head.x.dir({0, 0, 2.2f}) + head.vel, .8f, 14, .0015f, .004f);
        }
    }
    void burstSkull(ActorFx& a, const Piece& head, Vector3 dir, bool full) {
        const BodyDef* b = bodyOf(head); if (!b) return;
        Vector3 c = head.x.apply({0, .06f, 0}), d = normalize(dir, {0, 1, 0});
        blood.burst(c, d * 3.2f + Vector3{0, 1.2f, 0}, 3.6f, full ? 260 : 55, .0016f, .0095f, .07f);
        if (full) blood.burst(c, d * 1.6f + head.vel, 2.f, 90, .002f, .008f, .05f);
        if (!gore) return;
        bits(OG_TOOTH, full ? 7 : 3 + rng.i(3), head.x.apply({0, -.05f, .09f}), head.vel + d * 1.8f + head.x.dir({0, .3f, 1.6f}), 1.3f, 1.35f, head.actor);
        if (!full) { if (rng.chance(.45f)) dangleEye(a, head, *b, rng.chance(.5f) ? OG_EYE_L : OG_EYE_R, d * 2.f); bits(OG_SPLINTER, 2, c, head.vel + d * 2.f, 1.4f, .8f, head.actor); return; }
        if (a.skull) return;
        a.skull = true;
        bits(OG_SKULL, 6, c, head.vel + d * 2.2f + Vector3{0, .7f, 0}, 2.0f, bodyScale(head), head.actor);
        if (!(a.organs & (1u << OG_BRAIN_L))) {
            bits(OG_BRAINBIT, 9, c, head.vel + d * 2.0f + Vector3{0, .7f, 0}, 1.8f, 1.1f, head.actor);
            int ns; const OrganSite* S = organSites(ns);
            spawnSite(a, head, *b, S[rng.i(2)], head.vel + d * 1.4f + Vector3{0, 1.5f, 0});
            a.organs |= 1u << OG_BRAIN_L | 1u << OG_BRAIN_R;
        }
        dangleEye(a, head, *b, OG_EYE_L, d * 2.f); dangleEye(a, head, *b, OG_EYE_R, d * 2.f);
    }

    void onSplit(const Event& e) {
        const Piece *pa = st->piece(e.a), *pb = st->piece(e.b);
        PieceFx* fa = find(px, e.a);
        Vector3 blade = fa && fa->cutFrame == frame ? fa->cutDir : e.dir;
        float bs = std::min(length(blade), 14.f); blade = normalize(blade, {0, 0, 0});
        const Piece* side[2] = {pa, pb};
        for (const Piece* p : side) {
            if (!p) continue;
            PieceFx* f = find(px, p->id);
            if (!f || !f->ncap) continue;
            const Cap& c = f->caps[f->ncap - 1];
            Vector3 n = p->x.dir(c.n);
            int cnt = blood.scaled(std::clamp(c.area * 8500, 16.f, 150.f));
            for (int k = 0; k < cnt; k++) {
                Vector3 l = lerp(c.c, c.rim[rng.i(c.rims)], sqrtf(rng.f()));
                float u = rng.f();
                blood.drop(p->x.apply(l) + n * .004f, p->vel * .8f + blade * (bs * rng.range(.05f, .42f)) + n * rng.range(.2f, 1.5f) + rng.unit() * .55f + Vector3{0, .5f, 0}, .0016f + .0062f * u * u, DK_BLOOD, rng.f() * .02f);
            }
        }
        const Piece* p = pa ? pa : pb;
        if (!p || p->cuts.empty() || !gore) return;
        const BodyDef* b = bodyOf(*p); ActorFx* a = actorFx(p->actor);
        if (!b || !a) return;
        if (PieceFx* f = find(px, e.a)) { f->splitWith = e.b; f->splitFrame = frame; }
        if (PieceFx* f = find(px, e.b)) { f->splitWith = e.a; f->splitFrame = frame; }
        CutPlane c = p->cuts.back();
        if (p == pb) c = {Vector3Negate(c.n), -c.d};               // now `a` is always the side below the plane
        float s = bodyScale(*p);
        Vector3 wn = p->x.dir(c.n), at = p->x.pos;
        if (PieceFx* f = find(px, p->id)) if (f->ncap) at = p->x.apply(f->caps[f->ncap - 1].c);
        Vector3 sling = blade * (bs * .12f);
        int ns; const OrganSite* S = organSites(ns);
        for (int k = 0; k < ns; k++) {
            if (S[k].part != p->part || a->organs & (1u << S[k].kind)) continue;
            Vector3 l = organLocal(*b, S[k]);
            float sd = dot(l, c.n) - c.d, r = S[k].r * s;
            bool gone = false;                                      // left with an earlier chunk
            for (size_t q = 0; q + 1 < p->cuts.size(); q++) gone |= dot(l, p->cuts[q].n) > p->cuts[q].d + r * .4f;
            if (gone || fabsf(sd) > r + .045f * s) continue;
            bool through = fabsf(sd) < r * .7f;
            const Piece* host = sd <= 0 ? (pa ? pa : pb) : (pb ? pb : pa);
            if (!through && S[k].kind != OG_HEART && !rng.chance(S[k].part == P_HEAD ? .7f : .8f)) continue;
            Vector3 push = wn * (sd <= 0 ? rng.range(.5f, 1.3f) : -rng.range(.5f, 1.3f));    // out through the opening
            int i = spawnSite(*a, *host, *b, S[k], host->vel * .8f + push + sling + Vector3{0, rng.range(.2f, 1.1f), 0});
            if (through) organs.cut(i, c.n, c.d - dot(l, c.n), sling);
        }
        bool torso = p->part <= P_CHEST;
        if (!a->gut && torso) {
            Vector3 g = Vector3{0, 1.10f, .02f} * Vector3{1, b->height / 1.8f, 1} - partInfo(*b, p->part).centre;   // middle of the abdominal cavity
            float sd = fabsf(dot(g, c.n) - c.d);
            if (p->part == P_BELLY || sd < .10f * s) {
                Vector3 l0 = {0, 0, 0}, l1 = l0;
                auto opening = [&](const Piece* q, Vector3& l) { if (PieceFx* f = q ? find(px, q->id) : nullptr) if (f->ncap) l = f->caps[f->ncap - 1].c + Vector3{0, 0, .025f}; };
                opening(pa, l0); opening(pb, l1);
                if (pa) openBelly(*a, *pa, l0, c.n, pb, l1, Vector3Negate(c.n));
                else openBelly(*a, *pb, l1, Vector3Negate(c.n), nullptr, {}, {});
            }
        }
        if (torso) {
            bits(OG_VERTEBRA, rng.chance(.6f) ? 1 : 0, at, scatter(p) + sling, .9f, s, p->actor);
            if (p->part == P_CHEST) bits(OG_RIB, 2 + rng.i(3), at, scatter(p) + sling, 1.2f, s, p->actor);
            bits(OG_CHUNK, 2 + rng.i(3), at, scatter(p, 1) + sling, 1.1f, s, p->actor);
        } else if (p->part == P_HEAD) {
            float up = dot(Vector3{0, .04f, 0}, c.n) - c.d;
            if (fabsf(up) < .07f * s) { bits(OG_SKULL, 2, at, scatter(p, 1) + sling, 1.4f, s, p->actor); bits(OG_BRAINBIT, 3, at, scatter(p, 1) + sling, 1.2f, s, p->actor); }
            if (dot(Vector3{0, -.06f, .08f}, c.n) - c.d > -.03f) bits(OG_TOOTH, rng.i(4), at, scatter(p, 1) + sling, 1.2f, 1, p->actor);
        } else {
            bits(OG_SPLINTER, 1 + rng.i(3), at, scatter(p, 1) + sling, 1.3f, s, p->actor);
            if (rng.chance(.55f)) bits(OG_CHUNK, 1, at, scatter(p, 1) + sling, .9f, s * .8f, p->actor);
        }
    }
    void onSpill(const Event& e) {
        const Piece* p = st->piece(e.a);
        if (!p) return;
        ActorFx* a = actorFx(p->actor); const BodyDef* b = bodyOf(*p); if (!a || !b) return;
        Mat m = e.i ? (Mat)e.i : e.mat;
        Vector3 d = normalize(e.dir, p->x.dir({0, 0, 1})), l = p->x.inv(e.pos), ln = p->x.invDir(d);
        blood.burst(e.pos, d * 1.6f + p->vel, 1.f, 22, .002f, .007f, .03f);
        if (!gore) return;
        if (m == M_GUT) {
            PieceFx* f = find(px, p->id);
            const Piece* other = f && f->splitFrame == frame ? st->piece(f->splitWith) : nullptr;
            openBelly(*a, *p, l, ln, other, l, Vector3Negate(ln));
            return;
        }
        if (m == M_EYE) { dangleEye(*a, *p, *b, a->organs & (1u << OG_EYE_L) ? OG_EYE_R : OG_EYE_L, d); return; }
        if (m == M_BONE || m == M_MARROW) { bits(p->part == P_CHEST ? OG_RIB : OG_SPLINTER, 1 + rng.i(3), e.pos, d * 1.5f + p->vel, 1.2f, 1, p->actor); return; }
        if (m == M_SPINE) { bits(OG_VERTEBRA, 1, e.pos, d * 1.2f + p->vel, .8f, 1, p->actor); return; }
        if (m == M_MUSCLE || m == M_FAT || m == M_SKIN) { bits(OG_CHUNK, 1 + rng.i(2), e.pos, d * 1.3f + p->vel, 1, 1, p->actor); return; }
        int ns; const OrganSite* S = organSites(ns);
        for (int k = 0;; k++) {
            OrganKind o = sitesOf(m, k);
            if (o == OG_COUNT) break;
            if (a->organs & (1u << o)) continue;
            for (int j = 0; j < ns; j++) if (S[j].kind == o) {
                int i = spawnSite(*a, *p, *b, S[j], p->vel * .8f + d * rng.range(.7f, 1.5f) + Vector3{0, .4f, 0});
                organs.o[i].p = e.pos + d * .02f;
            }
            if (m != M_BRAIN) break;                               // paired organs come one per event, the brain at once
        }
    }
    void shatter(const Event& e) {
        PieceFx* f = find(px, e.a); const Piece* p = st->piece(e.a);
        Vector3 at = e.pos;
        sparks(at, 24, 4);
        if (!f || !f->armor || f->armor->i.size() < 12 || f->armor->i.size() > 90000) return;
        Xform x = p ? p->x : Xform{at, {0, 0, 0, 1}};
        std::vector<CpuMesh> bitsM{*f->armor};
        int want = 5 + rng.i(4);
        for (int tries = 0; (int)bitsM.size() < want && tries < 14; tries++) {
            size_t big = 0;
            for (size_t k = 1; k < bitsM.size(); k++) if (bitsM[k].i.size() > bitsM[big].i.size()) big = k;
            Vector3 lo, hi; bitsM[big].bounds(lo, hi);
            Vector3 c = lerp(lo, hi, .5f) + (hi - lo) * Vector3{rng.range(-.2f, .2f), rng.range(-.2f, .2f), rng.range(-.2f, .2f)};
            Vector3 n = rng.unit();
            SplitResult r = splitMesh(bitsM[big], n, dot(n, c), SURF_METAL_CAP);
            if (!r.split || r.below.empty() || r.above.empty()) continue;
            bitsM[big] = std::move(r.below); bitsM.push_back(std::move(r.above));
        }
        for (auto& m : bitsM) {
            Vector3 lo, hi; m.bounds(lo, hi); Vector3 c = (lo + hi) * .5f;
            if (length(hi - lo) < .015f) continue;
            for (auto& v : m.v) v.p -= c;
            OrganShape s; s.parts = 1; s.tint[0] = WHITE; s.wet = false; s.half = Vector3Max((hi - lo) * .5f, {.003f, .003f, .003f});
            s.mesh[0] = std::make_shared<CpuMesh>(std::move(m));
            Vector3 out = normalize(x.dir(c), {0, 1, 0});
            int i = organs.spawnShape(std::move(s), OG_METAL, x.apply(c) + out * .02f, x.rot, (p ? p->vel : Vector3{}) + out * rng.range(1.4f, 3.4f) + e.dir * .15f + Vector3{0, rng.range(.6f, 2.2f), 0}, p ? p->actor : 0);
            organs.o[i].w = rng.unit() * rng.range(5, 18); organs.o[i].bloody = p ? p->bloody * .5f : 0;
        }
    }
    void sparks(Vector3 at, int n, float speed) { for (int k = 0; k < n; k++) { Vector3 u = rng.unit(); u.y = u.y * .7f + .25f; blood.drop(at, u * (speed * rng.range(.3f, 1)), rng.range(.0012f, .0026f), DK_SPARK); } }
    void dust(Vector3 at, int n, float r) { for (int k = 0; k < n; k++) { float a = rng.range(0, 2 * PI); Vector3 d{cosf(a), 0, sinf(a)}; blood.drop(at + d * (r * rng.f()) + Vector3{0, .03f, 0}, d * rng.range(.4f, 1.6f) + Vector3{0, rng.range(.2f, .9f), 0}, rng.range(.004f, .011f), DK_DUST); } }
    void soak(const Event& e, float amount, uint16_t victim) {     // the weapon that did it
        Vector3 at = e.pos;
        WeaponFx* best = nullptr; float bd = .45f;
        for (auto& w : st->weapons) {
            if (!w.holder || w.holder == victim) continue;
            float d = segDist(w.x.pos, w.x.apply({0, weaponDef(w.def).length, 0}), at);
            if (d < bd) { bd = d; best = find(wx, w.id); }
        }
        if (best) best->wet = std::min(1.f, best->wet + amount);
    }

    void events() {
        for (auto& e : st->events) if (e.type == EV_CUT) if (PieceFx* f = find(px, e.a)) { f->cutDir = e.dir; f->cutFrame = frame; }
        for (auto& e : st->events) if (e.type == EV_ORGAN_SPILL && (e.i ? e.i : e.mat) != M_GUT) onSpill(e);       // explicit spills win over guesses
        for (auto& e : st->events) if (e.type == EV_SPLIT) if (PieceFx *a = find(px, e.a), *b = find(px, e.b); a && b) { a->splitWith = e.b; b->splitWith = e.a; a->splitFrame = b->splitFrame = frame; }
        for (auto& e : st->events) switch (e.type) {
            case EV_CUT: case EV_STAB: case EV_CRUSH: {
                const Piece* p = st->piece(e.a); uint16_t victim = p ? p->actor : 0;
                Vector3 pv = p ? p->vel : Vector3{};
                if (matIsMetal(e.mat)) { sparks(e.pos, 5, 3); break; }
                if (e.mat != M_NONE && !matIsFlesh(e.mat)) break;
                float sp = std::clamp(length(e.dir), 3.f, 13.f), en = std::clamp(e.mag, 5.f, 400.f);
                Vector3 d = normalize(e.dir, {0, 1, 0});
                if (e.type == EV_CUT) {
                    int n = blood.scaled(5 + en * .13f);
                    for (int k = 0; k < n; k++) {
                        float back = rng.chance(.22f) ? -.35f : 1, u = rng.f();
                        blood.drop(e.pos + rng.unit() * .012f, d * (sp * back * rng.range(.10f, .62f)) + e.n * rng.range(-.8f, .8f) + rng.unit() * .6f + pv * .6f + Vector3{0, .5f, 0}, .0013f + .0052f * u * u * u, DK_BLOOD, rng.f() * .01f);
                    }
                    soak(e, .16f, victim);
                    if (e.mat == M_BONE || e.mat == M_SPINE) if (rng.chance(.3f)) bits(OG_SPLINTER, 1, e.pos, d * (sp * .25f), 1.2f, .7f, victim);
                } else if (e.type == EV_STAB) {
                    blood.burst(e.pos, d * -2.4f + pv, .9f, (int)(8 + en * .08f), .0015f, .005f);
                    soak(e, .2f, victim);
                } else {
                    blood.burst(e.pos, d * 1.4f + pv + Vector3{0, .8f, 0}, 1.2f + en * .008f, (int)(en * .10f), .0013f, .005f, .02f);
                    soak(e, .08f, victim);
                    if (p && p->part == P_HEAD) if (ActorFx* a = actorFx(victim)) { a->headHurt = 0; if (en > 90 && rng.chance(.5f)) bits(OG_TOOTH, 1 + rng.i(2), p->x.apply({0, -.05f, .09f}), pv + d * 1.5f + p->x.dir({0, .5f, 1.2f}), 1.1f, 1, victim); }
                }
                break;
            }
            case EV_SPLIT: onSplit(e); soak(e, .5f, st->piece(e.a) ? st->piece(e.a)->actor : 0); break;
            case EV_ORGAN_SPILL: if ((e.i ? e.i : e.mat) == M_GUT) onSpill(e); break;
            case EV_BONE_BREAK: {
                const Piece* p = st->piece(e.a); if (!p) break;
                ActorFx* a = actorFx(p->actor);
                if (p->part == P_HEAD && a) { a->headHurt = 0; burstSkull(*a, *p, e.dir, false); }
                else { bits(p->part == P_CHEST ? OG_RIB : OG_SPLINTER, 1 + rng.i(2), e.pos, p->vel + normalize(e.dir) * 1.2f + Vector3{0, .8f, 0}, 1.1f, .9f, p->actor); blood.burst(e.pos, p->vel + Vector3{0, 1, 0}, 1.3f, 16, .0015f, .005f, .02f); }
                break;
            }
            case EV_DEATH: {
                const Actor* v = st->actor(e.a); ActorFx* a = actorFx(e.a); if (!v || !a) break;
                const Piece* head = st->piece(v->piece[P_HEAD]);
                if (head && ((e.i == DC_BRAIN && a->headHurt < .5f) || (e.i == DC_CRUSH && a->headHurt < 1.f))) burstSkull(*a, *head, e.dir, true);
                break;
            }
            case EV_ARMOR_BREAK: shatter(e); break;
            case EV_ARMOR_HIT: sparks(e.pos, matIsMetal(e.mat) ? 4 + (int)std::min(e.mag * .03f, 10.f) : 1, 3.2f); break;
            case EV_CLASH: case EV_BLOCK: sparks(e.pos, 5 + (int)std::min(e.mag * .05f, 14.f), 4); break;
            case EV_BODYFALL: {
                dust(e.pos, 16, .35f);
                float w = blood.wetAt(e.pos); if (w > .25f) blood.burst(e.pos + Vector3{0, .03f, 0}, {0, 1.4f, 0}, 1.4f, (int)(30 * std::min(w, 1.f)), .0015f, .005f, .3f);
                break;
            }
            case EV_LAND: dust(e.pos, 10, .15f); break;
            case EV_EXPLOSION: dust(e.pos, 60, .8f); sparks(e.pos, 50, 9); break;
            default: break;
        }
    }

    // ------------------------------------------------------------------ continuous effects
    bool floorUnder(Vector3 p, float down, Vector3& hit, Vector3& n) const { return ground.sweep(p + Vector3{0, .06f, 0}, p - Vector3{0, down, 0}, hit, n); }

    void leak(const Piece& p, Vector3 at, float r, float amp, float litres, float dt, Vector3& smear) {     // pools and smears where a bleeding opening is near the floor
        Vector3 h, n; float sp = length(p.vel);
        if (!floorUnder(at, .22f + r, h, n)) { smear = at; return; }
        if (sp < .55f) { if (gore) blood.feedPool(h, n, litres * dt); smear = h; return; }
        Vector3 d = h - smear;
        if (length(d) > .6f) smear = h;
        else if (length(d) > std::max(.03f, r * .7f)) { blood.stamp(h - d * .5f, n, d, 2.6f, std::clamp(r * (.35f + .5f * amp), .012f, .09f), blood.colour(.35f)); smear = h; }
    }

    void bleed(float dt) {
        if (!gore) return;
        size_t np = st->pieces.size();
        for (size_t k = 0; k < np; k++) {
            const Piece& p = st->pieces[k];
            PieceFx& f = track(px, p.id, k);
            const Actor* a = st->actor(p.actor); ActorFx* af = actorFx(p.actor);
            float hb = 0, pressure = 0;
            if (a && af) {
                float t = af->phase; hb = .16f + .84f * (t < .38f ? powf(sinf(PI * t / .38f), 1.5f) : 0);
                pressure = a->alive ? saturate((a->blood - .04f) * 1.5f) : expf(-af->dead * .33f) * saturate(.35f + a->blood);
                if (af->organs & (1u << OG_HEART)) pressure = 0;
            }
            for (int c = 0; c < f.ncap; c++) {
                Cap& q = f.caps[c];
                Vector3 now = p.x.apply(q.c), n = p.x.dir(q.n);
                if (!q.has) { q.prev = now; q.smear = now; q.has = true; }
                float size = std::clamp(q.area / .009f, .25f, 2.6f);
                float amp;
                if (p.attached) {
                    amp = std::max(saturate(p.bleed * 25), expf(-q.age / 9) * .85f);
                    float drive = amp * pressure;
                    static const float V[PART_COUNT] = {3.4f, 3.4f, 5.4f, 5, 4, 3.3f, 2.4f, 4, 3.3f, 2.4f, 4.3f, 3.4f, 2.2f, 4.3f, 3.4f, 2.2f};
                    float speed = V[p.part] * sqrtf(drive) * (.30f + .70f * hb);
                    q.acc += dt * 460 * std::min(size + .35f, 1.3f) * drive * hb * std::clamp(1.2f - blood.load(), .15f, 1.f);
                    while (q.acc > 1) {
                        q.acc -= 1;
                        float u = rng.f(), s = rng.f();
                        Vector3 src = p.x.apply(q.artery[rng.i(q.arteries)]);
                        Vector3 dir = normalize(n + p.x.dir({sinf(af->phase * 9) * .10f, 0, cosf(af->phase * 7) * .10f}));
                        blood.drop(src - (now - q.prev) * s, dir * (speed * rng.range(.86f, 1.05f)) + rng.unit() * (.10f + .05f * speed) + p.vel * .9f, .0017f + .0050f * u * u, DK_BLOOD, s * dt);
                    }
                } else amp = expf(-q.age / 4.5f);
                if (amp > .03f) {                                      // ooze over the lowest edge of the cut
                    int low = 0; float y = 1e9f;
                    for (int j = 0; j < q.rims; j++) { float yy = p.x.apply(q.rim[j]).y; if (yy < y) { y = yy; low = j; } }
                    if (rng.f() < dt * 90 * amp * size) {
                        Vector3 at = p.x.apply(lerp(q.rim[low], q.rim[rng.i(q.rims)], rng.f() * .5f));
                        blood.drop(at, p.vel * .9f + n * (.55f * amp) + rng.unit() * .12f, rng.range(.002f, .0055f));
                    }
                    leak(p, p.x.apply(lerp(q.c, q.rim[low], .8f)), q.radius, amp, (p.attached ? .085f : .06f) * amp * size + p.bleed * .6f, dt, q.smear);
                }
                q.prev = now; q.age += dt;
            }
            if (p.part == P_HEAD && af && af->skull && af->dead < 12) {               // what is left of a crushed skull keeps running
                Vector3 at = p.x.apply({rng.range(-.05f, .05f), .05f, rng.range(-.04f, .05f)}); float amp = expf(-af->dead * .3f);
                if (rng.f() < dt * 80 * amp) blood.drop(at + Vector3{0, -.04f, 0}, p.vel * .9f + rng.unit() * .3f, rng.range(.002f, .005f));
                Vector3 sm = at; leak(p, at, .08f, amp, .09f * amp, dt, sm);
            }
            if (!p.wounds.empty() && (p.bleed > 1e-4f || f.woundAge < 14)) {      // open wounds that did not go through
                const Wound& w = p.wounds.back();
                if (w.kind == Wound::GASH || w.kind == Wound::STAB || p.bleed > .004f) {
                    float amp = std::max(saturate(p.bleed * 22), .55f * expf(-f.woundAge / 4) * saturate(w.depth * 14));
                    Vector3 l = w.kind == Wound::CRUSH || w.kind == Wound::BURN ? w.tip : w.tip - w.dir * w.depth;
                    Vector3 at = p.x.apply(l + w.edge * (w.halfLen * rng.range(-.7f, .7f))), n = p.x.dir(Vector3Negate(w.dir));
                    f.woundAcc += dt * amp * (26 + 90 * hb * pressure);
                    while (f.woundAcc > 1) {
                        f.woundAcc -= 1; float u = rng.f();
                        bool jet = f.woundAge < 3 && w.depth > .035f && p.attached;
                        blood.drop(at, p.vel * .9f + n * (jet ? 2.3f * hb * pressure * amp + .2f : .15f) + rng.unit() * .15f, .0015f + .0036f * u * u);
                    }
                    if (amp > .05f) { Vector3 sm = f.ncap ? f.caps[0].smear : at; leak(p, at, .03f, amp, .02f * amp + p.bleed * .6f, dt, sm); }
                }
            }
        }
    }

    void weapons(float dt) {
        for (size_t k = 0; k < st->weapons.size(); k++) {
            const WeaponEntity& w = st->weapons[k]; WeaponFx& f = track(wx, w.id, k);
            const WeaponDef& d = weaponDef(w.def);
            f.wet = std::max(f.wet, std::min(w.bloody, .6f) * .35f);
            if (!f.has) { f.prev = w.x; f.has = true; }
            if (dt <= 0) continue;
            Vector3 tip = w.x.apply({0, d.length * .97f, 0}), tip0 = f.prev.apply({0, d.length * .97f, 0}), tv = (tip - tip0) / dt;
            float sp = length(tv);
            if (sp < 45 && f.wet > .04f) {
                if (sp > 6.5f) {                                       // cast-off: a line of drops flung along the arc
                    f.acc += dt * f.wet * 260 * std::min(sp / 12, 1.6f) * std::clamp(1.1f - blood.load(), .1f, 1.f);
                    while (f.acc > 1) {
                        f.acc -= 1; float s = rng.f(), u = rng.f(), along = 1 - .55f * u * u;
                        Vector3 a = f.prev.apply({0, d.length * along, 0}), b = w.x.apply({0, d.length * along, 0});
                        blood.drop(lerp(a, b, s), (b - a) / dt * rng.range(.72f, .95f) + rng.unit() * .35f, .0014f + .0040f * rng.f() * u, DK_BLOOD, (1 - s) * dt);
                    }
                    f.wet = std::max(f.wet - dt * .55f, 0.f);
                } else if ((f.drip -= dt * (.4f + f.wet * 2.2f)) < 0) {
                    f.drip = rng.range(.15f, .5f);
                    Vector3 low = tip.y < w.x.pos.y ? tip : w.x.apply({0, d.length * .15f, 0});
                    blood.drop(low, tv * .8f, rng.range(.0022f, .0042f)); f.wet *= .97f;
                }
            }
            if (gore && sp > 3.5f && sp < 45) for (auto& z : d.zones) {      // blades also cut what already lies around
                if (z.type != Z_EDGE) continue;
                Vector3 a0 = f.prev.apply(z.a), b0 = f.prev.apply(z.b), a1 = w.x.apply(z.a), b1 = w.x.apply(z.b);
                Vector3 lo = Vector3Min(Vector3Min(a0, b0), Vector3Min(a1, b1)) - Vector3{.05f, .05f, .05f}, hi = Vector3Max(Vector3Max(a0, b0), Vector3Max(a1, b1)) + Vector3{.05f, .05f, .05f};
                for (auto& r : ropes) {
                    if (!r.on || r.age < .3f || r.lo.x > hi.x || r.lo.y > hi.y || r.lo.z > hi.z || r.hi.x < lo.x || r.hi.y < lo.y || r.hi.z < lo.z) continue;
                    Vector3 at;
                    if (r.slice(a0, b0, a1, b1, .03f, at)) { blood.burst(at, tv * .12f + Vector3{0, .8f, 0}, 1, 16, .0015f, .005f); f.wet = std::min(1.f, f.wet + .1f); }
                }
                for (int j = 0; j < Organs::MAX; j++) {
                    Organ& x = organs.o[j];
                    if (!x.on || x.age < .35f || x.rope >= 0 || x.shape.soft <= 0) continue;
                    if (x.p.x < lo.x || x.p.y < lo.y || x.p.z < lo.z || x.p.x > hi.x || x.p.y > hi.y || x.p.z > hi.z) continue;
                    float R = std::max({x.shape.half.x, x.shape.half.y, x.shape.half.z}) * x.scale;
                    if (R < .018f) continue;
                    for (int s = 0; s <= 3; s++) {
                        Vector3 a = lerp(a0, a1, s / 3.f), b = lerp(b0, b1, s / 3.f);
                        if (segDist(a, b, x.p) > R * .6f) continue;
                        Vector3 e = normalize(b - a), n = normalize(cross(e, tv));
                        Vector3 ln = Vector3RotateByQuaternion(n, QuaternionInvert(x.q));
                        Vector3 at = x.p;
                        if (organs.cut(j, ln, dot(a - at, n), tv * .10f + Vector3{0, .7f, 0})) blood.burst(at, tv * .15f, 1.2f, 14, .0015f, .005f);
                        else x.v += tv * .15f;
                        break;
                    }
                }
            }
            f.prev = w.x;
        }
    }

    void feet() {
        for (size_t k = 0; k < st->actors.size(); k++) {
            const Actor& a = st->actors[k]; ActorFx& f = track(ax, a.id, k);
            if (!a.alive) continue;
            for (int s = 0; s < 2; s++) {
                const Piece* p = st->piece(a.piece[s ? P_FOOT_R : P_FOOT_L]);
                if (!p) { f.planted[s] = false; continue; }
                float hy = partInfo(a.body, p->part).half.y;
                Vector3 sole = p->x.apply({0, -hy, 0}), h, n;
                bool down = length(p->vel) < 1.3f && floorUnder(sole, .05f, h, n);
                float w = down ? blood.wetAt(h) : 0;
                if (w > .12f) f.footWet[s] = std::max(f.footWet[s], std::min(1.f, .45f + w));
                if (down && !f.planted[s]) {
                    if (w > .12f) {
                        for (int j = blood.scaled(6 * std::min(w, 1.f)); j > 0; j--) { Vector3 u = rng.unit(); u.y = fabsf(u.y) + .2f; blood.drop(h + Vector3{0, .01f, 0}, u * rng.range(.4f, 1.2f), rng.range(.0014f, .003f)); }
                    }
                    if (f.footWet[s] > .10f) {
                        Vector3 fw = p->x.dir({0, 0, 1}); fw.y = 0; fw = normalize(fw, {0, 0, 1});
                        float g = f.footWet[s], sc = a.body.height / 1.8f; Color c = blood.colour(.2f); c.a = (uint8_t)(90 + 165 * g);
                        blood.stamp(h + fw * (.075f * sc), n, fw, 1.9f, .072f * sc * (.6f + .4f * g), c, true);
                        blood.stamp(h - fw * (.065f * sc), n, fw, 1.1f, .054f * sc * (.6f + .4f * g), c, true);
                        f.footWet[s] *= .80f;
                    }
                }
                f.planted[s] = down;
            }
        }
    }

    // ------------------------------------------------------------------ simulation of loose matter
    void simulate(float dt) {
        if (dt <= 0) return;
        int steps = std::clamp((int)ceilf(dt / STEP), 1, 5); float h = dt / steps;
        movers.clear();
        for (auto& b : bodies) if (dot(b.vel, b.vel) > .16f || dot(b.ang, b.ang) > 2) movers.push_back(b);
        for (auto& r : ropes) {
            if (!r.on) continue;
            const Xform* anchor[2]{}; Vector3 av[2]{};
            const BodyCol* anc[2]{};
            for (int e = 0; e < 2; e++) {
                if (r.end[e].held) for (auto& b : bodies) if (b.id == r.end[e].piece) { anc[e] = &b; anchor[e] = &b.x; av[e] = b.velAt(b.x.apply(r.end[e].local)); break; }
                if (r.end[e].held && !anc[e]) r.asleep = false;
                if (anc[e] && dot(av[e], av[e]) > .09f) r.asleep = false;
            }
            float m = .06f;
            auto near_ = [&](const BodyCol& b) { float R = b.rad + m; return b.x.pos.x > r.lo.x - R && b.x.pos.x < r.hi.x + R && b.x.pos.y > r.lo.y - R && b.x.pos.y < r.hi.y + R && b.x.pos.z > r.lo.z - R && b.x.pos.z < r.hi.z + R; };
            if (r.asleep) {
                for (auto& b : movers) if (near_(b)) { r.asleep = false; r.quiet = 0; break; }
                if (r.asleep) { r.age += dt; continue; }
            }
            const BodyCol* list[28]; int nb = 0;
            for (auto& b : bodies) if (nb < 28 && near_(b)) list[nb++] = &b;
            for (int s = 0; s < steps && !r.asleep; s++) {
                Xform ax2[2]; const Xform* ap[2]{};                    // anchors move smoothly through the frame
                for (int e = 0; e < 2; e++) if (anchor[e]) { ax2[e] = *anchor[e]; ax2[e].pos -= anc[e]->vel * (h * (steps - 1 - s)); ap[e] = &ax2[e]; }
                r.step(h, ground, list, nb, ap, av);
            }
            if (r.kind == Rope::GUT && r.age < 6 && rng.f() < dt * 26) {
                int k = rng.i(r.n);
                if (!r.heldNode(k)) { blood.drop(r.p[k], r.v[k] * .7f, rng.range(.0015f, .0035f)); Vector3 hp, hn; if (length(r.v[k]) > .25f && floorUnder(r.p[k], .05f, hp, hn)) blood.stamp(hp, hn, r.v[k], 2.6f, r.radius * 1.1f, blood.colour(.35f)); }
            }
            r.buildMesh();
        }
        for (int k = 0; k < Organs::MAX; k++) {
            Organ& x = organs.o[k];
            if (!x.on) continue;
            if (x.rope >= 0) {
                Rope& r = ropes[x.rope];
                bool whole = r.on && r.gen == x.ropeGen && r.end[0].held;
                for (int j = 0; whole && j + 1 < r.n; j++) whole = r.link[j];
                if (whole) {
                    x.p = r.p[r.n - 1]; x.v = r.v[r.n - 1]; x.age += dt; x.asleep = false;
                    if (r.n > 3 && !r.heldNode(r.n - 3)) {
                        Vector3 z = normalize(x.p - r.p[r.n - 3], {0, -1, 0}), y = normalize(Vector3{0, 1, 0} - z * z.y, {0, 0, 1});
                        x.q = QuaternionSlerp(x.q, quatFromUpSide(y, cross(y, z)), std::min(1.f, dt * 18));
                    }
                    continue;
                }
                x.rope = -1;
                if (r.on && r.gen == x.ropeGen) r.tipRadius = 0;
            }
            if (x.asleep) {
                x.age += dt;
                float R = std::max({x.shape.half.x, x.shape.half.y, x.shape.half.z}) * x.scale;
                for (auto& b : movers) { Vector3 d = b.x.pos - x.p; float rr = b.rad + R; if (dot(d, d) < rr * rr) { x.asleep = false; x.quiet = 0; break; } }
                if (x.asleep) continue;
            }
            for (int s = 0; s < steps && x.on && !x.asleep; s++) organs.step(x, h, ground, bodies.data(), (int)bodies.size(), blood);
        }
        separate();
    }
    void separate() {      // organs do not lie inside each other
        for (int a = 0; a < Organs::MAX; a++) {
            Organ& x = organs.o[a];
            if (!x.on || x.asleep || x.rope >= 0 || x.age < .15f) continue;
            float ra = cbrtf(x.shape.half.x * x.shape.half.y * x.shape.half.z) * x.scale;
            for (int b = 0; b < Organs::MAX; b++) {
                Organ& y = organs.o[b];
                if (a == b || !y.on || (b < a && !y.asleep)) continue;
                Vector3 d = x.p - y.p; float R = ra + cbrtf(y.shape.half.x * y.shape.half.y * y.shape.half.z) * y.scale, l2 = dot(d, d);
                if (l2 > R * R || l2 < 1e-9f) continue;
                float l = sqrtf(l2); Vector3 n = d / l;
                x.p += n * ((R - l) * .25f);
                float vn = dot(x.v - y.v, n); if (vn < 0) x.v -= n * (vn * .6f);
                if (!y.asleep) { y.p -= n * ((R - l) * .25f); if (vn < 0) y.v += n * (vn * .6f); }
            }
        }
    }
};

Gore::Gore() : im(new Impl) {
    im->blood.ground = &im->ground; im->blood.clear();
    extra.reserve(700); drops.reserve(Blood::MAX_DROPS); newDecals.reserve(Blood::MAX_DECALS + 64);
    im->px.reserve(512); im->bodies.reserve(512); im->movers.reserve(512);
    organShape(OG_LIVER, 0);     // build the library now, not in the middle of a fight
}
Gore::~Gore() = default;

void Gore::loadArena(uint16_t id, uint32_t seed) {
    im->ground.build(*buildArena(id, seed));
    im->blood.clear(); im->organs.clear();
    for (auto& r : im->ropes) r.on = false;
    im->px.clear(); im->ax.clear(); im->wx.clear();
    extra.clear(); drops.clear(); newDecals.clear();
}

void Gore::update(const GameState& st, float dt) {
    Impl& g = *im;
    dt = std::isfinite(dt) ? std::clamp(dt, 0.f, .05f) : 0;
    newDecals.clear(); extra.clear(); drops.clear();
    g.st = &st; g.blood.out = &newDecals; g.blood.ink = !enabled;
    if (g.gore && !enabled) { g.organs.clear(); for (auto& r : g.ropes) r.on = false; for (auto& p : g.blood.pools) p.on = false; g.blood.drops.clear(); g.blood.runs.clear(); }
    g.gore = enabled;
    g.sync(dt);
    g.events();
    g.prune();
    g.weapons(dt);
    if (dt > 0) { g.bleed(dt); g.feet(); }
    g.simulate(dt);
    g.blood.update(dt);

    g.organs.draw(extra);
    for (size_t k = 0; k < g.ropes.size(); k++) {
        Rope& r = g.ropes[k];
        if (!r.on || r.mesh.empty()) continue;
        Color c = r.kind == Rope::GUT ? Color{236, 150, 132, 255} : Color{204, 92, 80, 255};
        extra.push_back({&r.mesh, 1ull << 62 | 3ull << 40 | k, r.rev, {}, 1, .22f, c, true});
    }
    for (auto& d : g.blood.drops) drops.push_back({d.p, d.size, d.v, d.age, d.c});
    g.st = nullptr;
}
