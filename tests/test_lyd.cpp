// Offline checks of the synthesiser, the score, the mixer and the event mapping. No audio device or raylib needed.
//   test_lyd                 run the checks
//   test_lyd <folder>        also write every sound, 45 s of each mood and a mixed scene as WAV
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include "audio/synth.cpp"
#include "audio/bank.cpp"
#include "audio/music.cpp"
#include "audio/mixer.cpp"
#include "audio/soundscape.cpp"
#include "sim/host.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d %s  ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)
static std::string outDir;
using Clock = std::chrono::steady_clock;
static double cpuMs() { return std::clock() * 1000.0 / CLOCKS_PER_SEC; }      // not disturbed by a busy machine
static double ms(Clock::time_point a) { return std::chrono::duration<double, std::milli>(Clock::now() - a).count(); }

static void wav(const std::string& name, const std::vector<float>& d, int ch, int sr) {
    if (outDir.empty()) return;
    FILE* f = fopen((outDir + "/" + name + ".wav").c_str(), "wb"); if (!f) return;
    auto w4 = [&](uint32_t x) { fwrite(&x, 4, 1, f); }; auto w2 = [&](int x) { int16_t s = (int16_t)x; fwrite(&s, 2, 1, f); };
    uint32_t n = (uint32_t)d.size() * 2;
    fwrite("RIFF", 1, 4, f); w4(36 + n); fwrite("WAVEfmt ", 1, 8, f); w4(16); w2(1); w2(ch); w4(sr); w4(sr * ch * 2); w2(ch * 2); w2(16); fwrite("data", 1, 4, f); w4(n);
    for (float x : d) w2((int)(clampf(x, -1, 1) * 32767));
    fclose(f);
}
struct Stat { float peak = 0, rms = 0, dc = 0; bool ok = true; };
static Stat stat(const float* d, size_t n) {
    Stat s; double e = 0, m = 0;
    for (size_t i = 0; i < n; i++) { if (!std::isfinite(d[i])) { s.ok = false; continue; } s.peak = std::max(s.peak, std::fabs(d[i])); e += (double)d[i] * d[i]; m += d[i]; }
    s.rms = 10 * std::log10((float)(e / std::max<size_t>(1, n)) + 1e-12f); s.dc = (float)(m / std::max<size_t>(1, n)); return s;
}
// Energy-weighted mean of zero crossing rate and slope: a cheap stand-in for the spectral centroid.
static float brightness(const float* d, size_t n, int step, float sr) {
    double e = 1e-12, de = 0; for (size_t i = step; i < n; i += step) { double x = d[i], y = d[i] - d[i - step]; e += x * x; de += y * y; }
    return (float)(std::sqrt(de / e) * sr / TAU);
}

static void sounds() {
    float bright[SFX_COUNT]{}; double worst = 0;
    for (int i = 0; i < SFX_COUNT; i++) for (int v = 0; v < SFX[i].variants; v++) {
        auto t = Clock::now(); Buf b = renderSfx((Sfx)i, v); worst = std::max(worst, ms(t)); Stat s = stat(b.d.data(), b.d.size()); const char* n = SFX[i].name;
        wav(std::string(n) + "_" + std::to_string(v), b.d, 1, (int)b.sr);
        CHECK(s.ok, "%s", n); CHECK(s.peak < .975f && s.peak > .03f, "%s peak %.3f", n, s.peak); CHECK(std::fabs(s.dc) < .004f, "%s dc %.4f", n, s.dc);
        CHECK(std::fabs(loudness(b) - SFX[i].loud) < 1.2f, "%s loudness %.1f wanted %.1f", n, loudness(b), SFX[i].loud); CHECK(b.sec() > .015f && b.sec() < 12, "%s %.2f s", n, b.sec());
        bool loop = i == S_CROWD_LOOP || i == S_FIRE_LOOP || i == S_ARROW_FLY; int e = b.n();
        if (loop) { float step = 0; for (int k = 1; k < e; k++) step = std::max(step, std::fabs(b.d[k] - b.d[k - 1])); CHECK(std::fabs(b.d[0] - b.d[e - 1]) <= step * 1.05f, "%s seam", n); }
        else { Stat z = stat(&b.d[e - e / 50 - 1], e / 50 + 1); CHECK(z.peak < s.peak * .35f, "%s does not decay (%.3f of %.3f)", n, z.peak, s.peak); }
        bright[i] += brightness(b.d.data(), b.d.size(), 1, b.sr) / SFX[i].variants;
    }
    auto order = [&](Sfx a, Sfx b) { CHECK(bright[a] > bright[b] * 1.1f, "%s (%.0f Hz) should be brighter than %s (%.0f Hz)", SFX[a].name, bright[a], SFX[b].name, bright[b]); };
    order(S_WHOOSH_DAGGER, S_WHOOSH_SWORD); order(S_WHOOSH_SWORD, S_WHOOSH_GREAT); order(S_WHOOSH_GREAT, S_WHOOSH_BLUNT); order(S_CLASH_LIGHT, S_CLASH_HEAVY); order(S_PLATE_HIT, S_LEATHER_HIT);
    order(S_SCREAM, S_GRUNT); order(S_PAIN, S_ROAR); order(S_SLICE_LIGHT, S_BLUNT); order(S_STEP_LIGHT, S_STEP_HEAVY); order(S_DRUM_TEK, S_DRUM_DOUM); order(S_DRUM_DOUM, S_DRUM_BIG);
}

struct Roll { std::vector<Score::Note> n; };
static void score(const Bank& bank) {
    static const char* N[] = {"meny", "rolig", "kamp", "boss", "doed"};
    double cpu = 0, secs = 0; int held = 0, good = 0; auto m = std::make_unique<Score>();
    for (int mood = 0; mood < MU_COUNT; mood++) for (int seed = 1; seed <= 3; seed++) for (float I : {.1f, .85f}) {
        *m = Score{}; m->init(&bank, seed * 77); m->set(mood, I); Roll roll; m->traceCtx = &roll; m->trace = [](void* c, const Score::Note& n) { ((Roll*)c)->n.push_back(n); };
        const float len = seed == 1 && I > .5f ? outDir.empty() ? 20.f : 45.f : 16.f; std::vector<float> o; o.reserve((size_t)(len * SR * 2)); float L[Score::BLOCK], R[Score::BLOCK], S[Score::BLOCK];
        double t = cpuMs(); for (int k = 0; k < len * SR / Score::BLOCK; k++) { m->block(L, R, S); for (int i = 0; i < Score::BLOCK; i++) { o.push_back(L[i]); o.push_back(R[i]); } } cpu += cpuMs() - t; secs += len;
        Stat s = stat(o.data(), o.size()); if (seed == 1 && I > .5f) wav(std::string("musikk_") + N[mood], o, 2, SR);
        CHECK(s.ok, "%s", N[mood]); CHECK(s.peak < 1.8f, "%s peak %.2f", N[mood], s.peak); CHECK(s.rms > -29 && s.rms < -13, "%s seed %d rms %.1f", N[mood], seed, s.rms); CHECK(std::fabs(s.dc) < .004f, "%s dc %.4f", N[mood], s.dc);
        // Theory: one scale of seven notes, singable lines, melody consonant with the bass on long notes.
        int used = 0, leaps = 0, notes = 0, voices = 0; float prev = 0; bool classes[12]{};
        for (auto& n : roll.n) {
            if (n.inst == Score::I_DRUM || n.inst == Score::I_BUZZ) continue;
            classes[((int)n.pitch % 12 + 12) % 12] = true; voices++;
            if (n.art == 2 || (n.inst != Score::I_LEAD && n.inst != Score::I_FLUTE)) continue;
            if (n.inst == (mood == MU_FIGHT || mood == MU_BOSS ? Score::I_LEAD : Score::I_FLUTE)) { if (prev > 0) { notes++; leaps += std::fabs(n.pitch - prev) > 9; } prev = n.pitch; }
            if (n.dur < .5f) continue;
            float bass = 0; for (auto& b : roll.n) if (b.inst == Score::I_CHOIR && b.art == 0 && b.t < n.t + SR / 10) bass = b.pitch;
            if (bass > 0) { held++; int iv = ((int)(n.pitch - bass) % 12 + 12) % 12; good += iv != 1 && iv != 2 && iv != 6 && iv != 10 && iv != 11; }
        }
        for (bool c : classes) used += c;
        CHECK(voices > 20, "%s is empty", N[mood]); CHECK(used <= 7, "%s uses %d pitch classes", N[mood], used); CHECK(leaps * 6 <= notes, "%s seed %d: %d wide leaps in %d notes", N[mood], seed, leaps, notes);
    }
    cpu /= secs * 10; printf("score: %.2f %% of a core, %d of %d held notes consonant with the bass\n", cpu, good, held); CHECK(good * 100 >= held * 80, "%d of %d", good, held); CHECK(cpu < 3, "score uses %.1f %%", cpu);
    // The intensity must be audible, and a new mood must arrive within two seconds.
    float rms[2]; for (int k = 0; k < 2; k++) { *m = Score{}; m->init(&bank, 5); m->set(MU_FIGHT, k ? .95f : .05f); std::vector<float> o; float L[32], R[32], S[32]; for (int i = 0; i < 1500 * 20; i++) { m->block(L, R, S); if (i > 1500 * 6) o.insert(o.end(), L, L + 32); } rms[k] = stat(o.data(), o.size()).rms; }
    CHECK(rms[1] > rms[0] + 1.5f, "intensity %.1f -> %.1f dB", rms[0], rms[1]);
    { *m = Score{}; m->init(&bank, 5); m->set(MU_MENU, .5f); float L[32], R[32], S[32]; for (int i = 0; i < 1500 * 7 + 400; i++) m->block(L, R, S); m->set(MU_FIGHT, .5f); int k = 0; while (m->mood() != MU_FIGHT && k < 9000) { m->block(L, R, S); k++; } CHECK(k < 3000, "mood change took %.1f s", k / 1500.f); }
}

static float scene(Mixer& mx, Soundscape& sc, GameState& st, const std::vector<Vector3>& ears, float sec, std::vector<float>* rec = nullptr) {
    std::vector<float> b(1600); int peakVoices = 0;
    for (int f = 0; f < sec * 60; f++) { sc.step(st, ears, {{0, 0, 1}}, 1 / 60.f); st.events.clear(); mx.render(b.data(), 800); peakVoices = std::max(peakVoices, mx.active.load()); if (rec) rec->insert(rec->end(), b.begin(), b.end()); }
    return (float)peakVoices;
}

static void events(Mixer& mx) {
    double t = cpuMs();
#ifdef __EMSCRIPTEN__
    mx.bank.work();
#else
    { std::thread a([&] { mx.bank.work(); }), b([&] { mx.bank.work(); }), c([&] { mx.bank.work(); }); a.join(); b.join(); c.join(); }
#endif
    double cost = cpuMs() - t; CHECK(mx.bank.complete(), "bank"); size_t bytes = 0; for (auto& a : mx.bank.s) for (auto& x : a) bytes += x.d.size() * 2; printf("bank: %d sounds, %.0f ms of CPU, %.1f MB\n", Bank::jobs(), cost, bytes / 1e6);
    CHECK(cost < 4000, "start-up %.0f ms", cost);
    score(mx.bank);

    Soundscape sc(mx, 9); GameState st; st.run.phase = RP_FIGHT; st.run.enemiesLeft = 3; std::vector<Vector3> ears{{0, 2, -3}};
    for (int k = 0; k < 4; k++) { Actor a; a.id = (uint16_t)(k + 1); a.team = k ? TEAM_ENEMIES : TEAM_PLAYERS; a.player = k ? -1 : 0; a.pos = {k * 1.f - 1, 0, k * 1.5f}; a.body.kind = k == 3 ? AK_BRUTE : k == 2 ? AK_FANATIC : k ? AK_RAIDER : AK_PLAYER;
        for (int p = 0; p < PART_COUNT; p++) { Piece q; q.id = (uint32_t)(st.pieces.size() + 1); q.actor = a.id; q.part = (PartId)p; q.x.pos = a.pos + Vector3{0, 1, 0}; a.piece[p] = q.id; st.pieces.push_back(q); }
        WeaponEntity w; w.id = 100 + k; w.def = 1 + k % 2; w.holder = a.id; w.x.pos = a.pos; a.weapon[0] = w.id; st.weapons.push_back(w); st.actors.push_back(a); }
    // Everything at once, twice: every event type with several materials.
    std::vector<float> rec; float most = 0; Rand r(4);
    for (int round = 0; round < 2; round++) for (int e = 1; e < EV_COUNT; e++) {
        for (Mat m : {M_SKIN, M_BONE, M_STEEL, M_MAIL, M_LEATHER, M_WOOD}) for (int k = 0; k < 2; k++) {
            uint32_t a = 1 + r.i(64), b = 0; if (e == EV_CLASH || e == EV_BLOCK || e == EV_SWING) { a = 100 + r.i(4); b = k ? 100 + r.i(4) : 0; } else if (e == EV_DISMEMBER || e >= EV_FOOTSTEP) a = 1 + r.i(4);
            st.events.push_back({(EvType)e, m, (int16_t)r.i(e == EV_ORGAN_SPILL ? 14 : 9), a, b, {r.range(-3, 3), 1, r.range(0, 5)}, {}, {}, e == EV_CROWD || e == EV_PAIN ? r.u() : r.range(2, 200)}); }
        most = std::max(most, scene(mx, sc, st, ears, .5f, &rec));
    }
    Stat s = stat(rec.data(), rec.size()); wav("alle_hendelser", rec, 2, SR); int silent = 0;
    CHECK(s.ok, "mix"); CHECK(s.peak <= .945f, "limiter let %.3f through", s.peak); CHECK(most <= Mixer::SLOTS, "%.0f voices", most); printf("all events: peak %.2f rms %.1f dB, %.0f voices\n", s.peak, s.rms, most);
    for (int i = 0; i < SFX_COUNT; i++) if (!sc.played[i] && !strstr(SFX[i].name, "DRUM") && !strstr(SFX[i].name, "UI_") && i != S_FIRE_LOOP && i != S_ARROW_FLY && i != S_HEARTBEAT && i != S_SLOWMO && i != S_WEAPON_DROP && i != S_ROAR && !strstr(SFX[i].name, "BLOCK") && !strstr(SFX[i].name, "WHOOSH") && i != S_CROSSBOW && i != S_BOW_RELEASE && i != S_BODYFALL_ARMOR && i != S_STEP_ARMOR && i != S_CACKLE && i != S_WARCRY && i != S_CLASH_WOOD && i != S_STEP_HEAVY && i != S_BELL) { silent++; printf("never played: %s\n", SFX[i].name); }
    CHECK(silent == 0, "%d sounds have no trigger", silent);

    // A sound on the right is heard on the right (at yaw 0 right is -X); distance makes it weaker; slow motion makes it darker.
    mx.musicVol = 0; auto one = [&](Vector3 p, float scale, std::vector<Vector3> e) { scene(mx, sc, st, e, 4); st.timeScale = scale; scene(mx, sc, st, e, 1); sc.crowdHeat = 0; st.events.push_back({EV_ARMOR_HIT, M_STEEL, 0, 5, 0, p, {}, {}, 60}); std::vector<float> o; scene(mx, sc, st, e, .4f, &o); st.timeScale = 1; return o; };
    st.run.phase = RP_LOBBY; for (auto& a : st.actors) a.alive = a.id == 1;
    auto side = [](const std::vector<float>& o, int c) { double e = 0; for (size_t i = c; i < o.size(); i += 2) e += o[i] * o[i]; return e; };
    auto right = one({-4, 1, -3}, 1, ears), far = one({-20, 1, -3}, 1, ears), slow = one({-4, 1, -3}, .25f, ears), split = one({-30, 1, 0}, 1, {{0, 2, 0}, {-31, 2, 0}});
    CHECK(side(right, 1) > 3 * side(right, 0), "panning"); CHECK(side(far, 1) < .3 * side(right, 1), "distance"); CHECK(side(split, 1) > side(split, 0) && side(split, 1) > side(far, 1), "split screen");
    CHECK(brightness(slow.data(), slow.size(), 2, SR) < .55f * brightness(right.data(), right.size(), 2, SR), "slow motion");
    // Leaving the game: loops stop and the menu theme takes over by itself.
    mx.musicVol = .6f; std::vector<float> b(SR * 2); for (int k = 0; k < 6; k++) mx.render(b.data(), SR); CHECK(mx.score.mood() == MU_MENU, "mood %d", mx.score.mood());
}

// A real bout with bots through the whole chain.
static void bout(Mixer& mx) {
    Soundscape sc(mx, 2); Host host(3); host.join(0, "Test"); std::vector<float> rec, b(1600); double cpu = 0; float t = 0;
    for (int f = 0; f < 60 * 10; f++) {
        GameState& st = host.state(); const Actor* me = st.actor(st.run.players[0].actor); Intent in; in.blade = {sinf(t * 7), .3f * sinf(t * 2.3f)}; Vector3 ear{0, 2, -3};
        if (me) { const Actor* e = nullptr; for (auto& a : st.actors) if (a.alive && a.team != me->team && (!e || length(a.pos - me->pos) < length(e->pos - me->pos))) e = &a; in.yaw = me->yaw; if (e) { Vector3 d = e->pos - me->pos; in.yaw = atan2f(d.x, d.z); in.move.y = length(d) > 1.3f ? 1.f : 0.f; } ear = me->pos + yawForward(me->yaw) * -2.8f + Vector3{0, 2, 0}; }
        host.input(0, in); host.tick(); host.tick(); t += 1 / 60.f;
        auto c = Clock::now(); sc.step(st, {ear}, {}, 1 / 60.f); st.events.clear(); mx.render(b.data(), 800); cpu += ms(c); rec.insert(rec.end(), b.begin(), b.end());
    }
    Stat s = stat(rec.data(), rec.size()); wav("kamp_med_bot", rec, 2, SR); int kinds = 0; for (int p : sc.played) kinds += p > 0;
    printf("bout: peak %.2f rms %.1f dB, %d kinds of sound, everything %.2f %% of a core\n", s.peak, s.rms, kinds, cpu / 100); CHECK(s.ok && s.peak <= .945f && s.rms > -35 && s.rms < -12, "peak %.2f rms %.1f", s.peak, s.rms); CHECK(kinds >= 3, "%d", kinds);
}

int main(int argc, char** argv) {
    if (argc > 1) outDir = argv[1];
    flushDenormals(); auto t = Clock::now();
    auto mx = std::make_unique<Mixer>(3); sounds(); events(*mx); bout(*mx);
    printf("%s, %.1f s\n", fails ? "FAILED" : "ok", ms(t) / 1000); return fails ? 1 : 0;
}
