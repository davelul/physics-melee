// Arrows, bolts and thrown weapons: ballistic flight, exact sweeps, penetration by energy.
#include "sim/damage.h"

namespace {
float rayTri(Vector3 o, Vector3 d, Vector3 a, Vector3 b, Vector3 c) {   // d is not normalised; returns t in 0..1 or 2
    Vector3 e1 = b - a, e2 = c - a, h = cross(d, e2); float det = dot(e1, h);
    if (fabsf(det) < 1e-12f) return 2;
    float f = 1 / det; Vector3 s = o - a; float u = f * dot(s, h);
    if (u < 0 || u > 1) return 2;
    Vector3 q = cross(s, e1); float v = f * dot(d, q);
    if (v < 0 || u + v > 1) return 2;
    float t = f * dot(e2, q);
    return t >= 0 && t <= 1 ? t : 2;
}
struct Flight { float len, width, sharp, radius; bool blunt; };
Flight flightOf(const WeaponDef& d) {
    if (d.cls != WC_THROWN) return {.75f, .02f, 1.25f, .01f, false};
    Flight f{d.length, .035f, .8f, .03f, false};
    for (auto& z : d.zones) if (z.type != Z_BLUNT) { f.sharp = std::max(f.sharp, z.sharp); if (z.type == Z_EDGE) f.width = std::clamp(length(z.b - z.a) * .5f, .03f, .06f); }
    return f;
}
}  // namespace

void projectilesStep(CombatState& c, SimWorld& w, float dt) {
    auto& all = w.st.projectiles;
    for (size_t k = 0; k < all.size(); k++) {
        all[k].age += dt; all[k].prevX = all[k].x;
        if (all[k].stuckPiece) {
            const Xform* on = nullptr;
            if (auto* p = w.st.piece(all[k].stuckPiece)) on = &p->x;
            else if (auto* e = w.st.weapon(all[k].stuckPiece)) on = &e->x;
            if (on) all[k].x = on->mul(all[k].stuckLocal), all[k].vel = {}; else all[k].age = 1e9f;
            continue;
        }
        if (length(all[k].vel) < .01f) continue;     // resting in the ground
        Projectile pr = all[k];                      // splits below may emit, but never touch the vector
        const WeaponDef& d = weaponDef(pr.def);
        const Flight f = flightOf(d);
        const float mass = std::max(.02f, d.projMass);
        pr.vel.y -= 9.8f * dt;
        pr.vel = pr.vel * (1 - .0012f * length(pr.vel) * dt);
        Vector3 from = pr.x.pos, to = from + pr.vel * dt;
        const Actor* owner = w.st.actor(pr.owner);
        const ActorSim* os = w.actorSim(pr.owner);
        float power = os ? os->damageMul : 1.f, t0 = 0;
        uint32_t skip[4]{}; int skips = 0;
        for (int guard = 0; guard < 5 && t0 < 1; guard++) {
            float best = 1; int what = 0; uint32_t hit = 0; Vector3 hp{}, hn{};
            Vector3 a = lerp(from, to, t0), seg = to - a;
            if (w.rayStatic(a, to, &hp, &hn)) { best = saturate(length(hp - a) / std::max(1e-5f, length(seg))); what = 1; }
            for (auto& e : w.st.weapons) {
                const WeaponDef& sd = weaponDef(e.def);
                if (sd.cls != WC_SHIELD || !e.holder || e.holder == pr.owner) continue;
                const Actor* h = w.st.actor(e.holder);
                if (owner && h && owner->team == h->team) continue;
                Vector3 m = a + seg * .5f - e.x.pos;
                if (length(m) > length(seg) * .5f + sd.length + .6f) continue;
                auto& mesh = c.shieldMesh[e.def];
                if (!mesh) mesh = std::make_shared<CpuMesh>(buildWeaponMesh(e.def));
                Vector3 la = e.prevX.inv(a), ls = e.x.inv(to) - la;
                for (size_t i = 0; i + 2 < mesh->i.size(); i += 3) {
                    Vector3 A = mesh->v[mesh->i[i]].p, B = mesh->v[mesh->i[i + 1]].p, C = mesh->v[mesh->i[i + 2]].p;
                    float t = rayTri(la, ls, A, B, C);
                    if (t < best) { best = t; what = 2; hit = e.id; hn = e.x.dir(normalize(cross(B - A, C - A))); }
                }
            }
            for (auto& p : w.st.pieces) {
                if (!p.flesh || (p.actor == pr.owner && (p.attached || pr.age < .3f))) continue;
                const Actor* v = w.st.actor(p.actor);
                if (owner && v && v->alive && owner->player >= 0 && v->player >= 0) continue;
                PieceInj& in = injOf(c, p);
                Vector3 m = p.x.apply(in.mid), n = normalize(seg);
                Vector3 r = m - a; float al = std::clamp(dot(r, n), 0.f, length(seg));
                if (length(r - n * al) > in.radius + .3f) continue;
                if (std::find(skip, skip + skips, p.id) != skip + skips) continue;
                float t = traceFlesh(bodyOf(w, p), p, in, p.prevX.inv(a), p.x.inv(to), f.width * .25f);
                if (t < best) { best = t; what = 3; hit = p.id; }
            }
            if (!what) { t0 = 1; break; }
            float th = t0 + (1 - t0) * best;
            Vector3 pos = lerp(from, to, th), dir = normalize(pr.vel);
            float speed = length(pr.vel), E = .5f * mass * speed * speed * power;
            auto bounce = [&](Vector3 n, float keep) {
                pr.vel = (pr.vel - n * (dot(pr.vel, n) * 1.7f)) * keep + c.rng.unit() * (speed * keep * .25f);
                from = pos + n * .01f; to = from + pr.vel * dt * (1 - th); pr.x.pos = from; t0 = 1;
            };
            auto stick = [&](uint32_t id, const Xform& on, float deep) {
                pr.x = {pos + dir * deep, quatFromUpSide(dir, pr.x.dir({1, 0, 0}))};
                pr.stuckPiece = id; if (id) pr.stuckLocal = on.inverse().mul(pr.x);
                pr.vel = {}; pr.age = 0; t0 = 1; to = pr.x.pos;
            };
            if (what == 1) {
                float square = -dot(dir, hn);
                w.emit({EV_ARROW_HIT, M_STONE, 0, pr.id, 0, pos, dir * speed, hn, E});
                if (square < .3f && speed > 8) bounce(hn, .5f);
                else if (speed < 4 && square > .3f && fabsf(dir.y) < .5f) bounce(hn, .3f);
                else stick(0, {}, std::min(.09f, E * .0012f));
                break;
            }
            if (what == 2) {
                WeaponEntity* e = w.st.weapon(hit);
                Mat sm = weaponDef(e->def).mat;
                if (dot(hn, dir) > 0) hn = Vector3Negate(hn);
                w.emit({EV_BLOCK, sm, 0, hit, pr.id, pos, dir * speed, hn, E});
                w.emit({EV_ARROW_HIT, sm, 0, pr.id, hit, pos, dir * speed, hn, E});
                w.weaponImpulse(hit, pos, dir * (mass * speed));
                if (matIsMetal(sm) || -dot(dir, hn) < .35f) bounce(hn, .25f); else stick(hit, e->x, std::min(.12f, .02f + E * .0008f));
                break;
            }
            // ---- a body
            Piece* p = w.st.piece(hit);
            uint16_t victim = p->actor;
            const Actor* v = w.st.actor(victim);
            const bool live = v && v->alive && p->attached;
            const PartId part = p->part;
            if (live && owner && owner->team == v->team) E *= .35f;
            if (live) credit(w, victim, pr.owner);
            Vector3 lp = p->x.inv(pos), ld = p->x.invDir(dir);
            float tough = live ? toughness(*v) : 1;
            uint16_t armor = p->armor;
            ArmorHit ah = strikeArmor(c, w, hit, lp, ld, SK_STAB, E, .02f, f.sharp, .02f, 0);
            p = w.st.piece(hit);
            bodyImpulse(w, hit, pos, dir * (mass * speed * 1.6f));
            if (!ah.defeated) {
                w.emit({EV_ARROW_HIT, armorDef(armor).mat, 0, pr.id, hit, pos, dir * speed, Vector3Negate(dir), E});
                bluntTrauma(c, w, hit, pos, dir, ah.passed, .02f, 0, false);
                Mat am = armorDef(armor).mat;
                if (am == M_CLOTH || am == M_LEATHER || am == M_MAIL) { p = w.st.piece(hit); stick(hit, p->x, .012f); }
                else bounce(p->x.dir(skinNormal(bodyOf(w, *p), *p, lp)), .22f);
                break;
            }
            bool freeze = live && (v->status & ST_FROZEN) && ah.passed > 28;
            float e = ah.passed, e0 = e;
            StabResult r = stabTissue(c, w, hit, lp, ld, f.len, f.width, e, tough / f.sharp * 2.6f);   // the shaft drags
            float depth = std::max(r.depth, .012f);
            Wound wd; wd.kind = Wound::STAB; wd.dir = ld; wd.depth = depth; wd.tip = lp + ld * depth;
            wd.edge = normalize(cross(ld, fabsf(ld.y) < .8f ? Vector3{0, 1, 0} : Vector3{1, 0, 0})); wd.halfLen = std::max(.007f, f.width * .5f); wd.width = std::max(.005f, f.width * .3f);
            putWound(w, hit, wd, nullptr);
            w.emit({EV_ARROW_HIT, r.bone ? M_BONE : M_MUSCLE, (int16_t)part, pr.id, hit, pos, dir * speed, Vector3Negate(dir), E});
            w.emit({EV_STAB, r.bone ? M_BONE : M_SKIN, (int16_t)part, hit, 0, pos, dir * speed, Vector3Negate(dir), e0 - e});
            if (live) {
                stagger(c, w, victim, part, E * .7f, 1);
                if (d.onHit) applyStatus(w, victim, d.onHit);
                if (os && os->lifesteal > 0) if (Actor* o = w.st.actor(pr.owner)) { o->blood = std::min(1.f, o->blood + os->lifesteal * std::min(.3f, (e0 - e) / 160)); c.act[pr.owner].lastBlood = o->blood; }
            }
            if (freeze) { shatterFrozen(c, w, hit, lp); pr.vel = pr.vel * .3f; t0 = th; if (skips < 4) skip[skips++] = hit; continue; }
            float left = sqrtf(saturate(e / std::max(E, .01f)));
            if (r.exited && left * speed > 14 && skips < 4) {      // straight through and on
                skip[skips++] = hit; pr.vel = pr.vel * left; t0 = th;
                w.emit({EV_STAB, M_MUSCLE, (int16_t)part, hit, 0, p->x.apply(lp + ld * r.depth), dir * (speed * left), dir, e});
                continue;
            }
            p = w.st.piece(hit);
            if (p->attached) c.inj[hit].arrows++;
            stick(hit, p->x, depth);
            break;
        }
        if (!pr.stuckPiece && length(pr.vel) > .01f) pr.x = {to, quatFromUpSide(pr.vel, pr.x.dir({1, 0, 0}))};
        all[k] = pr;
    }
    std::erase_if(all, [](const Projectile& p) { return p.age > 30 || p.x.pos.y < -40; });
    if (all.size() > 160) all.erase(all.begin(), all.begin() + (all.size() - 160));
}
