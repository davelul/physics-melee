// GameState -> draw list.
#include "render/impl.h"

static Matrix matrixOf(const Xform& x, Vector3 s) {
    Matrix m = QuaternionToMatrix(x.rot);
    m.m0 *= s.x; m.m1 *= s.x; m.m2 *= s.x;
    m.m4 *= s.y; m.m5 *= s.y; m.m6 *= s.y;
    m.m8 *= s.z; m.m9 *= s.z; m.m10 *= s.z;
    m.m12 = x.pos.x; m.m13 = x.pos.y; m.m14 = x.pos.z;
    return m;
}
static Xform mix(const Xform& a, const Xform& b, float t) { return {lerp(a.pos, b.pos, t), QuaternionSlerp(a.rot, b.rot, t)}; }
static float objOf(uint32_t id) { return 2 + floorf(hashId(id) * 250); }

// A cord between two points as a scaled unit cylinder.
static CpuMesh unitRod() {
    CpuMesh m;
    const int n = 6;
    for (int k = 0; k < n; k++) for (int e = 0; e < 2; e++) { float a = 2 * PI * k / n; Vector3 d{cosf(a), 0, sinf(a)}; m.v.push_back({{d.x, (float)e, d.z}, d, SURF_LEATHER, 90}); }
    for (uint32_t k = 0; k < n; k++) { uint32_t a = k * 2, b = (k + 1) % n * 2; for (uint32_t i : {a, a + 1, b + 1, a, b + 1, b}) m.i.push_back(i); }
    return m;
}
static CpuMesh torus(float R, float r, float stretch, int seg, int tube, uint8_t surf) {
    CpuMesh m;
    for (int a = 0; a < seg; a++) for (int b = 0; b < tube; b++) {
        float u = 2 * PI * a / seg, w = 2 * PI * b / tube;
        Vector3 c{cosf(u) * R, sinf(u) * R * stretch, 0}, d = normalize(Vector3{cosf(u), sinf(u), 0} * cosf(w) + Vector3{0, 0, sinf(w)});
        m.v.push_back({c + d * r, d, surf, 128});
    }
    for (int a = 0; a < seg; a++) for (int b = 0; b < tube; b++) {
        uint32_t p = a * tube + b, q = ((a + 1) % seg) * tube + b, p1 = a * tube + (b + 1) % tube, q1 = ((a + 1) % seg) * tube + (b + 1) % tube;
        for (uint32_t i : {p, q, q1, p, q1, p1}) m.i.push_back(i);
    }
    return m;
}
enum Builtin { BI_ROD, BI_LINK };

const Renderer::Impl::Model& Renderer::Impl::model(uint32_t kind, uint32_t id) {
    uint32_t key = kind << 24 | id;
    auto it = models.find(key);
    if (it != models.end()) return it->second;
    CpuMesh m;
    if (kind == 0) m = buildWeaponMesh((uint16_t)id);
    else if (kind == 1) m = buildPropMesh((PropType)id);
    else if (kind == 2) m = buildProjectileMesh((uint16_t)id);
    else if (kind == 3) {
        BodyDef b;
        for (int p = 0; p < PART_COUNT && m.empty(); p++) if (armorDef((uint16_t)id).parts & (1u << p)) if (auto a = buildArmor(b, (PartId)p, (uint16_t)id)) m = *a;
        Vector3 lo, hi; if (!m.empty()) { m.bounds(lo, hi); for (auto& v : m.v) v.p -= (lo + hi) * .5f; }
    } else if (kind == 5) m = buildFlailBall((uint16_t)id);
    else m = id == BI_ROD ? unitRod() : torus(.62f, .22f, 1.45f, 14, 6, SURF_METAL);
    Model o;
    if (!m.empty()) o.g = pool.upload(m);
    return models[key] = o;
}
void Renderer::Impl::addItem(DrawItem d, const Xform& x, Vector3 s) {
    if (!d.mesh || !d.mesh->count) return;
    d.m = matrixOf(x, s);
    Vector3 c = (d.mesh->lo + d.mesh->hi) * .5f, h = (d.mesh->hi - d.mesh->lo) * .5f;
    d.centre = x.apply(c * s);
    d.radius = length(h * s) + .01f;
    items.push_back(d);
}

void Renderer::Impl::gather(const FrameInput& in) {
    const GameState& st = *in.st;
    std::unordered_map<uint16_t, const Actor*> actors;
    for (auto& a : st.actors) actors[a.id] = &a;
    for (auto& p : st.pieces) {
        auto it = actors.find(p.actor);
        const Actor* a = it == actors.end() ? nullptr : it->second;
        BodyDef body = a ? a->body : BodyDef{};
        Xform x = mix(p.prevX, p.x, in.alpha);
        float s = body.height / 1.8f, w = s * body.bulk;
        DrawItem d;
        d.objId = p.attached ? objOf(p.actor) : objOf(p.id + 70000);
        d.lineId = 10;
        d.bloody = p.bloody; d.seed = hashId(p.id) * 50; d.piece = &p;
        d.bind = v4(partInfo(p.part).centre, (float)p.part);
        // cloth: players wear the light stripes, the rest get what their palette says
        float var = (float)((body.palette ? body.palette : (uint8_t)(body.seed % 5)) % 6);
        if (body.kind == AK_PLAYER) var = 2;
        d.scale = {w, s, w, var};
        if (a) {
            if (a->status & ST_FROZEN) d.flags |= FL_FROZEN;
            if (a->player >= 0 && p.attached && a->alive) { d.player = a->player; d.flags |= FL_HERO; d.maxFade = .85f; }
        }
        d.anat = bodyShape(body, p.part);
        d.mood = !a ? 0 : std::clamp(a->team == TEAM_ENEMIES ? -.7f + a->pain * 1.6f : -.3f + a->pain, -1.f, 1.f);
        d.shut = !a || !a->alive || (p.part == P_HEAD && !p.attached) ? .8f : sinf(in.time * .9f + d.seed) > .997f ? 1.f : 0.f;
        if (!p.wounds.empty()) {
            auto& e = woundAge[p.id];
            float born = e.seen ? now : now - 2;          // wounds that came with a new half are already bleeding
            e.seen = frame;
            std::vector<WoundAge> next;
            for (auto& o : p.wounds) {
                float b = born;
                for (auto& k : e.w) if (Vector3DistanceSqr(k.tip, o.tip) < 1e-8f) b = k.born;
                next.push_back({o.tip, b});
            }
            e.w = std::move(next);
        }
        if (p.flesh && !p.flesh->empty()) { d.mesh = bodyMesh(p.flesh); addItem(d, x); }
        if (p.armorMesh && !p.armorMesh->empty()) { d.mesh = bodyMesh(p.armorMesh); d.flags |= FL_ARMOR; d.lineId = 10 + 8.f * (int)p.part + 5; addItem(d, x); }
    }
    for (auto& a : st.actors) if (a.status & ST_BURN) for (int k : {P_CHEST, P_HEAD, P_UARM_L, P_UARM_R, P_THIGH_L, P_THIGH_R, P_PELVIS})
        if (const Piece* p = st.piece(a.piece[k])) sprite(2, lerp(p->prevX.pos, p->x.pos, in.alpha) + Vector3{0, .14f, 0}, k == P_CHEST ? .34f : .22f, 0, hashId(p->id), .85f, {0, 1, 0}, 1.3f);

    gatherWeapons(in);
    for (auto& p : st.props) {
        if (p.type == PROP_NONE || p.type >= PROP_COUNT || p.broken) continue;
        const Model& m = model(1, p.type);
        DrawItem d; d.mesh = &m.g; d.objId = objOf(p.id + 90000); d.lineId = 20; d.seed = hashId(p.id) * 30;
        Xform x = mix(p.prevX, p.x, in.alpha);
        addItem(d, x, {p.scale, p.scale, p.scale});
        if (p.type == PROP_BRAZIER) {
            Vector3 top = x.apply({0, m.g.hi.y * p.scale, 0}); float s = std::max(.18f, (m.g.hi.x - m.g.lo.x) * .42f * p.scale);
            sprite(2, top + Vector3{0, s * .95f, 0}, s, 0, hashId(p.id), 1, {0, 1, 0}, 1.5f);
            sprite(2, top + Vector3{s * .4f, s * .55f, 0}, s * .6f, 0, hashId(p.id + 1), 1, {0, 1, 0}, 1.5f);
        }
    }
    for (auto& p : st.projectiles) {
        const Model& m = model(2, p.def);
        DrawItem d; d.mesh = &m.g; d.objId = objOf(p.id); d.lineId = 20;
        Xform x = mix(p.prevX, p.x, in.alpha);
        if (const Piece* pc = p.stuckPiece ? st.piece(p.stuckPiece) : nullptr) x = mix(pc->prevX, pc->x, in.alpha).mul(p.stuckLocal);
        addItem(d, x);
        if (weaponDef(p.def).onHit & ST_BURN && !p.stuckPiece) sprite(2, x.pos, .12f, 0, hashId(p.id), 1, {0, 1, 0}, 1.4f);
    }
    if (in.extra && r.settings.gore) for (auto& e : *in.extra) {
        if (!e.mesh || e.mesh->empty()) continue;
        auto& k = extraMeshes[e.key];
        if (!k.g.vao || k.rev != e.rev) { pool.release(k.g); k.g = pool.upload(*e.mesh); k.rev = e.rev; }
        k.used = frame;
        DrawItem d; d.mesh = &k.g; d.bloody = e.bloody;
        d.objId = objOf((uint32_t)(e.key ^ e.key >> 32) + 5000); d.lineId = 40; d.seed = hashId((uint32_t)e.key) * 40;
        if (e.wet) d.flags |= FL_WET;
        d.tint = {e.tint.r / 255.f, e.tint.g / 255.f, e.tint.b / 255.f, e.wet ? 1.f : (e.tint.r + e.tint.g + e.tint.b < 750 ? e.tint.a / 255.f * .7f : 0)};
        addItem(d, e.x, {e.scale, e.scale, e.scale});
    }
    gatherLoot(in);
}

void Renderer::Impl::gatherWeapons(const FrameInput& in) {
    const GameState& st = *in.st;
    auto rod = [&](DrawItem d, Vector3 a, Vector3 b, float rad) {
        Vector3 v = b - a; float l = length(v);
        if (l < 1e-4f) return;
        d.mesh = &model(4, BI_ROD).g; d.clipY = 1e9f; d.bend = 0; d.lineId = 30;
        addItem(d, {a, quatFromUpSide(v, {1, 0, .1f})}, {rad, l, rad});
    };
    for (auto& w : st.weapons) {
        const WeaponDef& def = weaponDef(w.def);
        if (def.cls == WC_FIST && !w.def) continue;
        const Model& m = model(0, w.def);
        Xform x = mix(w.prevX, w.x, in.alpha);
        DrawItem d; d.mesh = &m.g; d.objId = objOf(w.id + 40000); d.lineId = 20; d.bloody = w.bloody; d.seed = hashId(w.id) * 50;
        const Actor* a = w.holder ? st.actor(w.holder) : nullptr;
        if (a && a->player >= 0) { d.player = a->player; d.maxFade = .35f; }
        if (w.durability <= 0 && def.cls != WC_FLAIL) d.clipY = def.length * .45f;
        if (def.cls == WC_BOW || def.cls == WC_CROSSBOW) {
            bool cross = def.cls == WC_CROSSBOW;
            Vector3 tipT{}, tipB{};
            if (!bowNocks(w.def, tipT, tipB)) { addItem(d, x); continue; }
            float draw = a ? saturate(a->draw) : 0;
            d.bend = cross ? 0 : draw * .17f / std::max(.2f, fabsf(tipT.y));   // bows shoot along +X, crossbows along +Y
            addItem(d, x);
            auto tipAt = [&](Vector3 t) { return cross ? x.apply(t) : x.apply({t.x - d.bend * t.y * t.y, t.y, t.z}); };
            const Vector3 fly = cross ? Vector3{0, 1, 0} : Vector3{1, 0, 0};
            Vector3 top = tipAt(tipT), bot = tipAt(tipB);
            Vector3 nock = lerp(top, bot, .5f);
            if (a) nock += x.dir(fly * (-draw * (cross ? .16f : .42f)));
            rod(d, top, nock, .0026f); rod(d, nock, bot, .0026f);
            if (a && draw > .02f) {
                const Model& ar = model(2, w.def);
                DrawItem q; q.mesh = &ar.g; q.objId = objOf(w.id + 41000); q.lineId = 20; q.player = d.player; q.maxFade = .35f;
                Vector3 aim = x.dir(fly);
                addItem(q, {nock + aim * -ar.g.lo.y + x.dir({0, 0, cross ? .008f : 0.f}), quatFromUpSide(aim, cross ? Vector3{0, 1, .01f} : Vector3{0, 1, 0})});
            }
            continue;
        }
        addItem(d, x);
        if (def.cls == WC_FLAIL && length(w.flailHead) > .001f) {
            Vector3 tip = x.apply({0, m.g.hi.y, 0}), h = w.flailHead, v = h - tip;
            float l = length(v), span = .34f, link = .034f;
            for (auto& z : def.zones) if (z.type == Z_BLUNT) span = std::max(.2f, z.radius * 5);
            float sag = sqrtf(std::max(0.f, span * span - l * l)) * .45f;
            int n = std::clamp((int)(std::max(l, span) / link), 3, 24);
            Vector3 prev = tip, prevLink = tip;
            DrawItem c = d; c.mesh = &model(4, BI_LINK).g; c.clipY = 1e9f; c.lineId = 30;
            for (int k = 1; k <= n; k++) {
                float t = (float)k / n;
                Vector3 p = lerp(tip, h, t) - Vector3{0, sag * 4 * t * (1 - t), 0}, dir = p - prev;
                Quaternion q = quatFromUpSide(dir, k % 2 ? Vector3{1, 0, .2f} : Vector3{.2f, 0, 1});
                addItem(c, {(p + prev) * .5f, q}, {.013f, std::max(.012f, length(dir) * .62f), .013f});
                prevLink = prev; prev = p;
            }
            DrawItem b = d; b.mesh = &model(5, w.def).g; b.clipY = 1e9f; b.lineId = 25;
            addItem(b, {h, quatFromUpSide(h - prevLink, x.dir({1, 0, 0}))});
        }
    }
}

void Renderer::Impl::gatherLoot(const FrameInput& in) {
    for (auto& p : in.st->pickups) {
        float ph = in.time * 1.6f + hashId(p.id) * 6;
        Vector3 c = p.pos + Vector3{0, .72f + .05f * sinf(ph), 0};
        const Model* m = p.kind == IK_WEAPON ? &model(0, p.item) : p.kind == IK_ARMOR ? &model(3, p.item) : nullptr;
        if (m && m->g.count) {
            Vector3 mid = (m->g.lo + m->g.hi) * .5f; float ext = length(m->g.hi - m->g.lo);
            float s = std::min(1.f, .95f / std::max(ext, .01f));
            Quaternion q = QuaternionMultiply(quatYaw(ph * .55f), QuaternionFromAxisAngle({0, 0, 1}, p.kind == IK_WEAPON ? .55f : 0));
            DrawItem d; d.mesh = &m->g; d.objId = 2 + floorf(hashId(p.id + 60000) * 250); d.lineId = 20;
            Xform x{{}, q}; x.pos = c - x.dir(mid * s);
            addItem(d, x, {s, s, s});
            sprite(1, c, .55f, 0, hashId(p.id), -1);
        } else sprite(1, c, .40f, 0, hashId(p.id), (float)std::min<int>(p.kind, 7));
    }
}
