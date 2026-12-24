#include "audio/mixer.h"

namespace snd {
Mixer::Mixer(uint32_t seed) : runSeed(seed) { score.init(&bank, seed); revHp.set(140, SR); }

bool Mixer::push(const PlayCmd& c) {
    uint32_t h = head.load(std::memory_order_relaxed);
    if (h - tail.load(std::memory_order_acquire) >= 1024) return false;
    ring[h & 1023] = c; head.store(h + 1, std::memory_order_release); return true;
}

void Mixer::command(const PlayCmd& c) {
    Voice* keyed = nullptr; if (c.key) for (Voice& x : v) if (x.s && x.key == c.key && !x.dying) keyed = &x;
    if (c.type == PlayCmd::STOP) { if (keyed) keyed->dying = true; return; }
    float la = c.lp >= 18000 ? 1.f : 1.f - std::exp(-TAU * c.lp * 1.55f / SR);
    if (keyed) { keyed->tl = c.l; keyed->tr = c.r; keyed->rate = c.rate; keyed->a = la; keyed->send = c.send; return; }
    if (!c.s) return;

    int same = 0, live = 0; Voice *oldest = nullptr, *weak = nullptr, *slot = nullptr; float wb = 1e9f;
    for (Voice& x : v) {
        if (!x.s) { slot = &x; continue; }
        if (x.dying) continue;
        live++;
        if (x.id == c.id) { same++; if (!oldest || x.age > oldest->age) oldest = &x; }
        float w = x.prio + 2 * (x.tl + x.tr) - x.age * (B / (float)SR);        // loud, important and recent sounds survive
        if (w < wb) { wb = w; weak = &x; }
    }
    if (same >= SFX[c.id].maxInst && oldest) oldest->dying = true;
    else if (live >= VOICES && weak) { if (wb > c.prio + 2 * (c.l + c.r)) return; weak->dying = true; }
    if (!slot) return;                                                        // every spare slot is still fading: drop
    *slot = Voice{}; slot->s = c.s; slot->rate = c.rate; slot->l = slot->tl = c.l; slot->r = slot->tr = c.r; slot->send = c.send; slot->a = la;
    slot->key = c.key; slot->id = c.id; slot->prio = c.prio; slot->timeless = c.timeless; slot->delay = (int)(c.delay * SR); slot->p = c.start * (float)(c.s->d.size() - 3);
}

void Mixer::reverb(const float* in, float* L, float* R) {
    static const int LEN[8] = {1031, 1327, 1523, 1871, 2053, 2311, 2677, 3001};
    static const float G[8] = {.916f, .893f, .878f, .853f, .840f, .822f, .797f, .776f};     // RT60 = 1.7 s
    for (int i = 0; i < B; i++) {
        pre[fp & 2047] = revHp.hp(in[i]); float x = pre[(fp - 860) & 2047], o[8], sum = 0;
        for (int k = 0; k < 8; k++) { float y = fdn[k][(fp + 3072 - LEN[k]) % 3072]; damp[k] += .46f * (y - damp[k]); o[k] = damp[k] * G[k]; sum += o[k]; }
        sum *= .25f; int w = fp % 3072;
        for (int k = 0; k < 8; k++) fdn[k][w] = o[k] - sum + x * (k & 1 ? -.35f : .35f) + 1e-18f;
        L[i] += o[0] - o[2] + o[4] - o[6]; R[i] += o[1] - o[3] + o[5] - o[7];
        if (++fp >= 3072 * 2048) fp = 0;
    }
}

void Mixer::chunk() {
    flushDenormals();
    uint32_t t = tail.load(std::memory_order_relaxed), h = head.load(std::memory_order_acquire);
    while (t != h) command(ring[t++ & 1023]);
    tail.store(t, std::memory_order_release);

    uint32_t bt = beat.load(std::memory_order_relaxed);
    if (bt != lastBeat) { lastBeat = bt; silent = 0; } else if (silent < SR * 100) silent += B;
    bool idle = silent > SR; if (idle && silent <= SR + B) for (Voice& x : v) if (x.s && !x.timeless) x.dying = true;

    // Time. Slow motion bends every sound downwards, the score a little less.
    float ts = idle ? 1.f : clampf(timeScale.load(std::memory_order_relaxed), 0, 1);
    slow += (ts - slow) * (ts < slow ? .018f : .008f);
    float vr = .4f + .6f * slow, ml = 1.f / SR, wantDuck = duckReq.exchange(0);
    if (wantDuck > duckEnv) { duckEnv = std::min(wantDuck, duckEnv + .12f + wantDuck * .2f); if (duckEnv < wantDuck) duck(wantDuck); duckHold = .1f; }
    else if (duckHold > 0) duckHold -= B * ml; else duckEnv *= .9988f;
    float gsT = sfxVol.load(std::memory_order_relaxed), gmT = musicVol.load(std::memory_order_relaxed) * (1 - .62f * duckEnv) * (.75f + .25f * slow);
    gm += (gmT - gm) * .06f; gs += (gsT - gs) * .03f;

    float L[B] = {}, R[B] = {}, S[B] = {}; int act = 0;
    for (Voice& x : v) {
        if (!x.s) continue;
        if (x.delay > 0) { x.delay -= (int)(B * (x.timeless ? 1 : vr)); if (x.dying) x.s = nullptr; continue; }
        act++; x.age++;
        const int16_t* d = x.s->d.data(); int n = (int)x.s->d.size() - 3; double st = x.rate * x.s->sr * ml * (x.timeless ? 1.f : vr);
        float tl = x.dying ? 0 : x.tl, tr = x.dying ? 0 : x.tr, k = x.dying ? .006f : .0012f; bool end = false;
        for (int i = 0; i < B; i++) {
            int ip = (int)x.p; if (ip >= n) { if (x.s->loop) { x.p -= n; ip = (int)x.p; } else { end = true; break; } }
            float f = (float)(x.p - ip), a = d[ip > 0 ? ip - 1 : 0], b = d[ip], c = d[ip + 1], e = d[ip + 2]; x.p += st;
            float c1 = .5f * (c - a), c2 = a - 2.5f * b + 2 * c - .5f * e, c3 = .5f * (e - a) + 1.5f * (b - c);
            float y = (((c3 * f + c2) * f + c1) * f + b) * (1.f / 32768.f);
            x.y1 += x.a * (y - x.y1); x.y2 += x.a * (x.y1 - x.y2); y = x.y2;
            x.l += (tl - x.l) * k; x.r += (tr - x.r) * k;
            L[i] += y * x.l; R[i] += y * x.r; S[i] += y * x.send * (x.dying ? 0 : 1);
        }
        if (end || (x.dying && x.l + x.r < 2e-4f)) x.s = nullptr;
    }
    active.store(act, std::memory_order_relaxed);
    for (int i = 0; i < B; i++) { L[i] *= gs; R[i] *= gs; S[i] *= gs; }

    // Score, read through a tape that slows down with time.
    score.reseed(runSeed.load(std::memory_order_relaxed));
    score.set(idle && !holdMood.load(std::memory_order_relaxed) ? (int)MU_MENU : mood.load(std::memory_order_relaxed), intensity.load(std::memory_order_relaxed));
    float mr = .72f + .28f * slow; if (mr > .999f) mr = 1;
    for (int i = 0; i < B; i++) {
        while ((int)musPos + 2 > musN) {
            int keep = musN - (int)musPos; for (auto& m : mus) for (int k = 0; k < keep; k++) m[k] = m[(int)musPos + k];
            musPos -= (int)musPos; score.block(mus[0] + keep, mus[1] + keep, mus[2] + keep); musN = keep + B;
        }
        int p = (int)musPos; float f = (float)(musPos - p);
        L[i] += (mus[0][p] + (mus[0][p + 1] - mus[0][p]) * f) * gm; R[i] += (mus[1][p] + (mus[1][p + 1] - mus[1][p]) * f) * gm; S[i] += (mus[2][p] + (mus[2][p + 1] - mus[2][p]) * f) * gm;
        musPos += mr;
    }
    tonic.store(score.tonic(), std::memory_order_relaxed);
    reverb(S, L, R);

    if (slow < .985f) {
        float hz = 700 + 19000 * std::pow(slow, 2.1f); lpL.set(hz, .65f, SR); lpR.set(hz, .65f, SR); float w = clampf((.985f - slow) * 12, 0, 1);
        for (int i = 0; i < B; i++) { L[i] += (lpL.lp(L[i]) - L[i]) * w; R[i] += (lpR.lp(R[i]) - R[i]) * w; }
    } else { for (int i = 0; i < B; i++) { lpL.lp(L[i]); lpR.lp(R[i]); } }

    // Limiter with one block of look-ahead: the block that leaves now ends at a gain that already suits the next one.
    float g = master.load(std::memory_order_relaxed), pk = 0;
    for (int i = 0; i < B; i++) { L[i] *= g; R[i] *= g; if (!(std::fabs(L[i]) < 32) || !(std::fabs(R[i]) < 32)) L[i] = R[i] = 0; pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i]))); }
    float need = pk > .94f ? .94f / pk : 1.f, g1 = std::min({need, needPrev, limG + (1 - limG) * .006f + 1e-5f});
    for (int i = 0; i < B; i++) { float k = limG + (g1 - limG) * (i + 1) / B; out[i * 2] = pend[i * 2] * k; out[i * 2 + 1] = pend[i * 2 + 1] * k; pend[i * 2] = L[i]; pend[i * 2 + 1] = R[i]; }
    limG = g1; needPrev = need;
}

void Mixer::render(float* o, int frames) {
    while (frames > 0) {
        if (outPos >= B) { chunk(); outPos = 0; }
        int n = std::min(frames, B - outPos); std::copy(out + outPos * 2, out + (outPos + n) * 2, o);
        o += n * 2; outPos += n; frames -= n;
    }
}
}  // namespace snd
