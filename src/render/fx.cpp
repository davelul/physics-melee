// Drawn effects: impact flashes, slashes, dust and the speed strokes behind blades.
#include "render/impl.h"

void Renderer::Impl::sprite(int type, Vector3 pos, float size, float t, float seed, float extra, Vector3 axis, float stretch) {
    spr.push_back({pos, size, v4(axis, stretch), {(float)type, t, seed, extra}});
}

void Renderer::Impl::events(const FrameInput& in) {
    auto add = [&](int type, Vector3 p, float size, float life, Vector3 axis = {}, float stretch = 1, float extra = 0, Vector3 vel = {}) {
        if (flashes.size() < 256) flashes.push_back({type, p, size, axis, stretch, 0, life, rng.f(), extra, vel});
    };
    auto sparks = [&](Vector3 p, Vector3 n, int count, float sp) {
        for (int k = 0; k < count; k++) {
            Vector3 v = (rng.unit() + n * .8f + Vector3{0, .5f, 0}) * (sp * rng.range(.5f, 1.3f));
            add(5, p, rng.range(.012f, .022f), rng.range(.12f, .32f), v, rng.range(5, 11), 0, v);
        }
    };
    const GameState& st = *in.st;
    for (auto& e : st.events) switch (e.type) {
        case EV_CLASH: case EV_BLOCK: {
            float s = std::clamp(.16f + e.mag * .0022f, .16f, .52f);
            add(0, e.pos, s, .13f); sparks(e.pos, normalize(e.n, {0, 1, 0}), 4 + (int)(s * 18), 3.2f);
            break;
        }
        case EV_ARMOR_HIT: add(0, e.pos, std::clamp(.12f + e.mag * .0014f, .12f, .34f), .11f); sparks(e.pos, normalize(e.n, {0, 1, 0}), 5, 2.6f); break;
        case EV_ARMOR_DENT: add(7, e.pos, std::clamp(.16f + e.mag * .0015f, .16f, .4f), .20f); break;
        case EV_ARMOR_BREAK: add(0, e.pos, .5f, .18f); add(7, e.pos, .55f, .3f); sparks(e.pos, {0, 1, 0}, 14, 4); break;
        case EV_CRUSH: add(7, e.pos, std::clamp(.14f + e.mag * .0012f, .14f, .42f), .22f, {}, 1, 1); break;
        case EV_BONE_BREAK: add(7, e.pos, .3f, .2f); break;
        case EV_SPLIT: {
            // the stroke lies in the cut plane, along the blade's travel
            Vector3 d = e.dir - e.n * dot(e.dir, e.n);
            if (length(d) < .1f) d = cross(e.n, fabsf(e.n.y) < .8f ? Vector3{0, 1, 0} : Vector3{1, 0, 0});
            float s = std::clamp(.35f + sqrtf(std::max(0.f, e.mag)) * 2.2f, .35f, 1.f);
            add(3, e.pos, s, .20f, normalize(d), 1);
            break;
        }
        case EV_EXPLOSION: for (int k = 0; k < 7; k++) add(4, e.pos + rng.unit() * (k ? .55f : 0.f), rng.range(.6f, 1.3f), rng.range(.5f, .95f), {}, 1, 0, rng.unit() * .8f + Vector3{0, .9f, 0});
            add(0, e.pos, 1.6f, .2f); sparks(e.pos, {0, 1, 0}, 26, 7); break;
        case EV_FIRE: add(2, e.pos + Vector3{0, .2f, 0}, .25f, .5f, {0, 1, 0}, 1.4f, 1); break;
        case EV_LAND: case EV_BODYFALL: for (int k = 0; k < 3; k++) add(8, e.pos + Vector3{rng.range(-.25f, .25f), .06f, rng.range(-.25f, .25f)}, rng.range(.12f, .24f), .45f, {}, 1, 0, {rng.range(-.5f, .5f), .25f, rng.range(-.5f, .5f)}); break;
        case EV_ARROW_HIT: if (matIsMetal(e.mat) || e.mat == M_STONE) { add(0, e.pos, .15f, .1f); sparks(e.pos, {0, 1, 0}, 4, 2.5f); } break;
        default: break;
    }
}
void Renderer::Impl::updateFlashes(float dt) {
    for (auto& f : flashes) {
        f.t += dt / f.life;
        f.pos += f.vel * dt;
        if (f.type == 5) { f.vel.y -= 9 * dt; f.axis = f.vel; }
        if (f.t < 1) sprite(f.type, f.pos, f.size, f.t, f.seed, f.type == 2 ? 1 - f.t : f.extra, f.axis, f.stretch);
    }
    std::erase_if(flashes, [](const Flash& f) { return f.t >= 1; });
}

void Renderer::Impl::updateTrails(const FrameInput& in) {
    const float LIFE = .17f;
    trailV.clear();
    for (auto& w : in.st->weapons) {
        const WeaponDef& d = weaponDef(w.def);
        if (!w.holder || d.cls == WC_SHIELD || d.cls == WC_BOW || d.cls == WC_CROSSBOW || d.cls == WC_FIST) continue;
        auto& t = trail[w.id];
        t.seen = frame; t.bloody = w.bloody;
        Xform x{lerp(w.prevX.pos, w.x.pos, in.alpha), QuaternionSlerp(w.prevX.rot, w.x.rot, in.alpha)};
        bool flail = d.cls == WC_FLAIL && length(w.flailHead) > .001f;
        float from = d.cls == WC_SPEAR || d.cls == WC_POLEARM || d.cls == WC_HAMMER2H || d.cls == WC_AXE2H || d.cls == WC_AXE1H || d.cls == WC_MACE1H ? .72f : .34f;
        Vector3 tip = flail ? w.flailHead : x.apply({0, d.length, 0}), base = flail ? lerp(x.apply({0, d.length, 0}), tip, .6f) : x.apply({0, d.length * from, 0});
        if (!t.pts.empty() && now - t.pts.back().t < 1e-4f) t.pts.back() = {now, base, tip, t.pts.back().speed};
        else {
            float sp = t.pts.empty() ? 0 : length(tip - t.pts.back().tip) / std::max(.001f, now - t.pts.back().t);
            t.pts.push_back({now, base, tip, sp > 60 ? 0 : sp});
        }
    }
    for (auto it = trail.begin(); it != trail.end();) {
        auto& t = it->second;
        while (!t.pts.empty() && now - t.pts.front().t > LIFE) t.pts.pop_front();
        if (frame - it->second.seen > 30) { it = trail.erase(it); continue; }
        int n = (int)t.pts.size();
        const int SUB = 5;
        TrailVtx a{}, b{};
        bool have = false;
        for (int k = 0; k + 1 < n; k++) {
            auto P = [&](int i) -> const TrailPoint& { return t.pts[std::clamp(i, 0, n - 1)]; };
            for (int s = 0; s <= SUB; s++) {
                if (s == 0 && have) continue;
                float u = (float)s / SUB, u2 = u * u, u3 = u2 * u;
                float c0 = -.5f * u3 + u2 - .5f * u, c1 = 1.5f * u3 - 2.5f * u2 + 1, c2 = -1.5f * u3 + 2 * u2 + .5f * u, c3 = .5f * u3 - .5f * u2;
                Vector3 tp = P(k - 1).tip * c0 + P(k).tip * c1 + P(k + 1).tip * c2 + P(k + 2).tip * c3;
                Vector3 bs = P(k - 1).base * c0 + P(k).base * c1 + P(k + 1).base * c2 + P(k + 2).base * c3;
                float age = (now - Lerp(P(k).t, P(k + 1).t, u)) / LIFE, sp = Lerp(P(k).speed, P(k + 1).speed, u);
                float str = saturate((sp - 6.5f) / 6) * .9f, seed = floorf(hashId(it->first) * 60);
                TrailVtx c{bs, {age, 0, str, t.bloody}, seed}, d{tp, {age, 1, str, t.bloody}, seed};
                if (have) for (auto& v : {a, b, d, a, d, c}) trailV.push_back(v);
                a = c; b = d; have = true;
            }
        }
        ++it;
    }
}
