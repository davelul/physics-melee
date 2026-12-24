#include "audio/music.h"

namespace snd {
static const int8_t DORIAN[7] = {0, 2, 3, 5, 7, 9, 10}, AEOLIAN[7] = {0, 2, 3, 5, 7, 8, 10}, PHRYGIAN[7] = {0, 1, 3, 5, 7, 8, 10}, PHRYG_DOM[7] = {0, 1, 4, 5, 7, 8, 10};
enum { M44, M128, M34, M78 };

// Eight-bar progressions as scale degrees; bars 4 and 8 are the resting points of the two half phrases.
static const int8_t PROG_DOR[4][8] = {{0, 0, 6, 0, 0, 2, 6, 0}, {0, 3, 6, 4, 0, 3, 6, 0}, {0, 6, 0, 4, 2, 6, 4, 0}, {0, 2, 3, 4, 0, 6, 3, 0}};
static const int8_t PROG_AEO[4][8] = {{0, 5, 6, 4, 0, 5, 6, 0}, {0, 6, 5, 6, 0, 2, 6, 0}, {0, 0, 5, 6, 3, 0, 6, 0}, {0, 3, 0, 4, 5, 2, 6, 0}};
static const int8_t PROG_PHR[4][8] = {{0, 1, 0, 6, 0, 1, 6, 0}, {0, 0, 1, 1, 5, 6, 1, 0}, {0, 5, 1, 1, 0, 3, 1, 0}, {0, 6, 5, 1, 0, 6, 1, 0}};

// Drum patterns: X accent, x normal, o ghost (played sometimes). Rows: war drum, frame drum low, frame drum high, bone rattle.
static const char* DRUMS[4][3][4] = {
    {{"X.....x...X.....", "X..x..X...x.X...", "....X..o....X.oo", "x.x.x.x.x.x.x.x."},
     {"X..X....X.....x.", "X.o.x...X.o.x.x.", "..X...X...X..oX.", "..x...x...x...x."},
     {"X.......X..x....", "X.xxX.xxX.xxX.xx", "....X.......X..o", "x.xxx.xxx.xxx.xx"}},
    {{"X.....X.....", "X.xX.xX.xX.x", "...X.....X.o", "x.xx.xx.xx.x"},
     {"X..x..X....x", "X..X.xX..X.x", "..x.x...x.xo", "xxxxxxxxxxxx"},
     {"X........x..", "X.x..xX.x..x", "...X.o...Xoo", "x..x..x..x.."}},
    {{"X...........", "X.......x...", "....x...x.o.", "..x...x...x."},
     {"X.......x...", "X..x..x.....", "....X.o.X...", "x.x.x.x.x.x."},
     {"X.....x.....", "X...x...x.o.", "..o.X.o.X.o.", "x...x...x..."}},
    {{"X...X...X.....", "X..xX..xX..x.x", "..x...x...X.x.", "x.x.x.x.x.x.x."},
     {"X.......X..X..", "X.xxX.xxX.xxxx", "....X.......X.", "xxxxxxxxxxxxxx"},
     {"X..x....X...x.", "X.x.X.x.X.xX.x", "..X...X...o.X.", "x..xx..xx..x.x"}}};
// Ostinato of the low strings: 0 root, 4 fifth, 7 octave, 1 upper and 6 lower neighbour.
static const char* RIFF[4][3] = {{"0.000.000.000.04", "0.0.7.0.0.4.7.0.", "000.000.000.0.6."},
                                 {"0.00.00.00.4", "0.70.40.70.1", "0.00.44.00.6"},
                                 {"0...4...7...", "0.0.4.0.7.4.", "0..0..4..0.."},
                                 {"0.0.7.0.0.0.4.", "0.000.000.0.1.", "0..00..00.4.6."}};
static const char* HARP[4][3] = {{"0...4...7.4.9...", "0.4.7.9.7.4.7...", "0.....4.7...4..."},
                                 {"0.47.97.4...", "0..4.79.74..", "0.4..7.9..7."},
                                 {"0...4.7.9.7.", "0.4.7.9.7.4.", "0.....7.4..."},
                                 {"0...4...7.9.7.", "0.4.7...9.7.4.", "0...7...4....."}};

void Score::init(const Bank* b, uint32_t seed) {
    bank = b; runSeed = seed; rollRun();
    droneBody[0].set(230, 2.5f, SR); droneBody[1].set(690, 3, SR); droneBody[2].set(1450, 3, SR); buzzBp.set(2700, 1.3f, SR); droneLp.set(700, SR);
    leadBody[0].set(300, 3, SR); leadBody[1].set(640, 4, SR); leadBody[2].set(1300, 3.5f, SR); leadBody[3].set(2850, 2.5f, SR);
    bassBody[0].set(115, 2, SR); bassBody[1].set(260, 2.5f, SR); bassBody[2].set(780, 2, SR);
}
void Score::reseed(uint32_t seed) { if (seed != runSeed) { runSeed = seed; pendingSeed = true; } }
void Score::rollRun() {
    pendingSeed = false; rng = Rand(runSeed ^ 0xA5A5u); Rand r(runSeed * 31u + 5);
    tonicOff = r.i(6) - 2;                                                  // C .. F
    // The tune of this run: an arch with a sequence (bar 3 repeats bar 1 a step higher). Every mood plays the same tune its own way.
    float w = 0;
    for (int k = 0; k < 16; k++) { w = clampf(w + r.range(-1.8f, 1.8f), -2.5f, 2.5f); contour[k] = (int)std::lround(w + 3 * std::sin(3.1416f * (k + 1) / 15.f)); }
    for (int k = 0; k < 4; k++) contour[8 + k] = contour[k] + 1 + (runSeed & 1);
}

float Score::degPitch(int d) const { int o = d >= 0 ? d / 7 : -((6 - d) / 7); return 62.f + tonicOff + 12 * o + scale[d - o * 7]; }
int Score::nearestChord(int d, int root) {
    int best = d, bd = 99;
    for (int k = d - 4; k <= d + 4; k++) { int c = ((k - root) % 7 + 7) % 7; if (c == 0 || c == 2 || c == 4) { int q = std::abs(k - d) * 2 + (c == 2 ? 0 : 1) * (k == d ? 0 : 1); if (q < bd) { bd = q; best = k; } } }
    return best;
}

void Score::push(int64_t t, Inst i, float pitch, float vel, float dur, uint8_t art) {
    if (qn >= MAXV * 4) return;
    int k = qn++; t = std::max(t, now);
    while (k > 0 && q[k - 1].t > t) { q[k] = q[k - 1]; k--; }
    q[k] = {t, dur, pitch, clampf(vel, 0, 1.3f), i, art};
}
void Score::at(float step, Inst i, float pitch, float vel, float durSteps, float loose, uint8_t art) {
    push(barAt + (int64_t)(step * stepLen + rng.gauss() * .0045f * loose * SR), i, pitch, vel * (1 + .08f * rng.gauss()), (float)(durSteps * stepLen / SR), art);
}
void Score::drum(float step, Sfx s, float vel, float loose) { at(step, I_DRUM, (float)s, vel, 1, loose * .7f); }

void Score::startMood(int m) {
    cur = m; barNo = -3; section = -1; Rand& r = rng; int mt; float bpm; const int8_t* sc; const int8_t(*pr)[8];
    switch (m) {
    case MU_MENU: mt = M34; bpm = r.range(74, 82); sc = r.chance(.6f) ? AEOLIAN : DORIAN; break;
    case MU_CALM: mt = r.chance(.6f) ? M128 : M34; bpm = mt == M128 ? r.range(84, 94) : r.range(98, 110); sc = DORIAN; break;
    case MU_FIGHT: mt = r.chance(.5f) ? M44 : M128; bpm = r.range(128, 142); sc = r.chance(.45f) ? AEOLIAN : r.chance(.5f) ? DORIAN : PHRYGIAN; break;
    case MU_BOSS: mt = r.chance(.55f) ? M78 : M44; bpm = r.range(148, 160); sc = r.chance(.5f) ? PHRYGIAN : PHRYG_DOM; break;
    default: mt = M44; bpm = r.range(50, 56); sc = AEOLIAN; break;
    }
    static const Meter MT[4] = {{16, 4, {4, 4, 4, 4}, 4}, {12, 4, {3, 3, 3, 3}, 3}, {12, 3, {4, 4, 4, 0}, 4}, {14, 3, {4, 4, 6, 0}, 4}};
    meter = MT[mt]; stepLen = 60.0 * SR / bpm / meter.perBeat;
    std::copy(sc, sc + 7, scale);
    pr = sc == DORIAN ? PROG_DOR : sc == AEOLIAN ? PROG_AEO : PROG_PHR;
    int p = r.i(4); for (int k = 0; k < 8; k++) prog[k] = pr[p][k];
    drumPat = r.i(3); bassPat = r.i(3); pluckPat = r.i(3); leadKind = m == MU_MENU || m == MU_DEATH ? 1 : 0; breakdown = false;
    choirV[0] = -14; choirV[1] = -10; choirV[2] = -7;
    inten = wantIntensity;
}

void Score::composeSection() {
    section++; Rand& r = rng;
    uint32_t rA = runSeed * 7 + cur * 13 + (section / 3), rB = rng.next();
    int reg = cur == MU_FIGHT || cur == MU_BOSS ? 2 : 1;
    if (section > 0) {
        drumPat = r.i(3); if (r.chance(.6f)) bassPat = r.i(3); if (r.chance(.5f)) pluckPat = r.i(3);
        leadKind = r.i(3);
    }
    breakdown = (cur == MU_FIGHT || cur == MU_BOSS) && section % 3 == 2;
    phrase(A, rA, 0, reg, 0, false); phrase(A2, rA, 0, reg, 4, true); phrase(B, rB, 5, reg + 3, 0, false);
}

// Four bars of melody. Beat groups land on chord tones that follow the contour of the run; everything between them moves by step.
void Score::phrase(Phrase& out, uint32_t rhythm, int from, int reg, int bar0, bool cadence) {
    Rand r(rhythm); out.count = 0;
    bool slow = cur == MU_MENU || cur == MU_DEATH, fast = cur == MU_FIGHT || cur == MU_BOSS;
    static const uint8_t C4[5] = {8, 10, 11, 14, 9}, C3[4] = {4, 5, 7, 6}, C6[4] = {36, 44, 38, 42};      // onsets, first step = highest bit
    int cell[3][4]; bool hold[3][4];
    for (int b = 0; b < 2; b++) for (int g = 0; g < meter.groups; g++) {
        float u = r.u(); int L = meter.group[g];
        if (L == 4) cell[b][g] = slow ? C4[u < .55f ? 0 : u < .85f ? 1 : u < .95f ? 4 : 3] : C4[u < .22f ? 0 : u < .58f ? 1 : u < .76f ? 2 : u < .9f ? 3 : 4];
        else if (L == 3) cell[b][g] = C3[u < .3f ? 0 : u < .65f ? 1 : u < .87f ? 2 : 3];
        else cell[b][g] = C6[r.i(4)];
        hold[b][g] = g > 0 && r.chance(slow ? .4f : fast ? .12f : .2f);
    }
    for (int g = 0; g < 4; g++) { cell[2][g] = cell[0][g]; hold[2][g] = hold[0][g]; }

    int anchor[3 * 4 + 1], na = 0, prev = reg + contour[from & 15];
    for (int b = 0; b < 3; b++) for (int g = 0; g < meter.groups; g++) {
        int want = reg + contour[(b * 4 + g + from) & 15]; want = std::clamp(want, prev - 3, prev + 3);
        int c = nearestChord(want, prog[(bar0 + b) & 7]);
        if (na > 1 && c == anchor[na - 1] && c == anchor[na - 2]) c = nearestChord(c + (want >= prev ? 2 : -2), prog[(bar0 + b) & 7]);
        if (c > prev + 4) c -= 2; else if (c < prev - 4) c += 2;               // no wider leap than a fifth, still a chord tone
        anchor[na++] = prev = c;
    }
    int goal = cadence ? 0 : 4; while (goal < prev - 3) goal += 7; while (goal > prev + 4) goal -= 7;
    if (!cadence) goal = nearestChord(goal, prog[(bar0 + 3) & 7]);
    anchor[na] = goal + 1;

    auto add = [&](int bar, int step, int deg) { if (out.count < 72) out.n[out.count++] = {(int8_t)(bar * 16 + step), 1, (int8_t)deg}; };
    for (int b = 0, a = 0; b < 3; b++) for (int g = 0, s = 0; g < meter.groups; s += meter.group[g], g++, a++) {
        int L = meter.group[g], on[6], n = 0;
        for (int k = 0; k < L; k++) if (cell[b][g] >> (L - 1 - k) & 1) on[n++] = k;
        int from0 = anchor[a], to = anchor[a + 1];
        if (hold[b][g] && a > 0) continue;
        for (int k = 0; k < n; k++) {
            int d = from0;
            if (k > 0) {
                if (to == from0) d = from0 + (k & 1 ? (contour[a & 15] & 1 ? 1 : -1) : 0);
                else { int dist = to - from0, dir = dist > 0 ? 1 : -1; d = from0 + (std::abs(dist) >= n ? (int)std::lround((float)dist * k / n) : k <= n - std::abs(dist) ? -dir * (k == 1 && n > 2) : to - dir * (n - k)); }
            }
            add(b, s + on[k], d);
        }
    }
    // Last bar: fall (or rise) by step into the resting note, then breathe.
    int g0 = meter.group[0], h = g0 == 3 ? 2 : 2;
    add(3, 0, goal + (cadence ? 1 : 2)); add(3, h, cadence ? goal - 1 : goal + 1); add(3, g0, goal);
    int total = 4 * 16;
    for (int k = 0; k < out.count; k++) {
        auto abs = [&](int i) { return i < out.count ? (out.n[i].step >> 4) * meter.steps + (out.n[i].step & 15) : 3 * meter.steps + meter.steps - (slow ? 2 : meter.perBeat); };
        out.n[k].dur = (int8_t)std::clamp(abs(k + 1) - abs(k), 1, total);
    }
}

void Score::fill(int len, float vel) {
    int s0 = meter.steps - len;
    for (int s = s0; s < meter.steps; s++) {
        float u = (float)(s - s0 + 1) / len; if (rng.chance(.12f)) continue;
        bool acc = (s - s0) % (meter.perBeat == 3 ? 3 : 2) == 0;
        drum((float)s, u > .55f && acc ? S_DRUM_BIG : S_DRUM_DOUM, vel * (.45f + .5f * u) * (acc ? 1 : .7f));
        if (len >= 6 && u > .5f) drum(s + .5f, S_DRUM_TEK, vel * .5f * u);
    }
}

void Score::drums() {
    int mi = meter.perBeat == 3 ? M128 : meter.steps == 16 ? M44 : meter.steps == 14 ? M78 : M34;
    const char* const* pat = DRUMS[mi][drumPat];
    bool fight = cur == MU_FIGHT, boss = cur == MU_BOSS, intro = barNo < 0; float I = inten;
    float lv[4] = {0, 0, 0, 0};                              // big, doum, tek, rattle
    if (fight || boss) {
        float J = boss ? std::max(I, .55f) : I;
        lv[0] = intro ? .75f : J > .3f || breakdown ? .55f + .35f * J : 0; lv[1] = .6f + .25f * J; lv[2] = intro ? 0 : J > .15f ? .45f + .35f * J : 0; lv[3] = J > .45f ? .5f + .4f * J : 0;
    } else if (cur == MU_CALM) { if (barNo >= 0 || I > .5f) { lv[1] = .5f + .3f * I; lv[2] = barNo >= 4 ? .38f + .4f * I : 0; lv[3] = barNo >= 8 || I > .5f ? .4f : 0; if (I > .6f) lv[0] = .5f; } }
    else if (cur == MU_MENU) { if (barNo >= 8 || section > 0) { lv[1] = .42f; lv[2] = barNo % 16 >= 8 ? .3f : 0; } if ((barNo & 3) == 0) drum(0, S_DRUM_BIG, .45f, .3f); }
    else { drum(0, S_DRUM_BIG, .5f, .3f); drum(1.6f, S_DRUM_BIG, .32f, .3f); }
    int fillLen = 0;
    if ((fight || boss) && barNo >= -1) { int b = barNo & 15; if (barNo == -1 || b == 15) fillLen = meter.steps * 3 / 4; else if ((b & 7) == 7) fillLen = meter.steps / 2; else if ((b & 3) == 3) fillLen = meter.perBeat; }
    else if (cur == MU_CALM && (barNo & 7) == 7) fillLen = meter.perBeat;
    static const Sfx DS[4] = {S_DRUM_BIG, S_DRUM_DOUM, S_DRUM_TEK, S_DRUM_RATTLE};
    for (int l = 0; l < 4; l++) if (lv[l] > 0) for (int s = 0; s < meter.steps - (l == 3 ? 0 : fillLen); s++) {
        char c = pat[l][s]; if (c == '.' || (c == 'o' && !rng.chance(.55f))) continue;
        drum((float)s, DS[l], lv[l] * (c == 'X' ? 1.f : c == 'x' ? .66f : .4f), l == 0 ? .5f : 1);
    }
    if (fillLen) fill(fillLen, cur == MU_CALM ? .5f : .75f + .25f * I);
    if ((fight && I > .75f) || (boss && I > .4f)) for (int g = 1, s = meter.group[0]; g < meter.groups; s += meter.group[g++]) if (g & 1) drum((float)s, S_DRUM_ANVIL, .7f);
    if (boss && barNo >= 0 && (barNo & 1)) { drum(0, S_DRUM_HUH, .85f, .3f); drum((float)meter.group[0], S_DRUM_HUH, .75f, .3f); }
    else if (fight && I > .6f && (barNo & 3) == 3) drum(0, S_DRUM_HUH, .7f, .3f);
    if ((barNo & 15) == 0 && cur != MU_FIGHT) drum(0, S_BELL, boss ? .9f : .7f, 0);
    if (cur == MU_DEATH && (barNo & 1)) drum(0, S_BELL, .8f, 0);
}

void Score::harmony() {
    int root = prog[barNo & 7]; bool fight = cur == MU_FIGHT || cur == MU_BOSS; int mi = meter.perBeat == 3 ? M128 : meter.steps == 16 ? M44 : meter.steps == 14 ? M78 : M34;
    if (root > 4) root -= 7;                                 // keep the bass within a sixth of the tonic
    if (fight) {
        const char* p = RIFF[mi][bassPat]; bool sparse = inten < .25f && cur == MU_FIGHT; int s0 = 0, g = 0;
        for (int s = 0; s < meter.steps; s++) {
            if (s - s0 >= meter.group[g]) { s0 = s; g++; }
            char c = p[s]; if (c == '.' || (sparse && s != s0)) continue;
            int d = c - '0'; if (d == 6) d = -1;
            at((float)s, I_BASS, degPitch(root + d) - 24, s == s0 ? 1.f : .7f, sparse ? 2.5f : .85f, .6f);
        }
        if (inten > .35f || cur == MU_BOSS) for (int k = 0, s = 0; k < meter.groups; s += meter.group[k++]) at((float)s, I_BUZZ, 0, k == 0 ? 1.f : .7f, 1, .5f);
    } else at(0, I_BASS, degPitch(root) - 24, cur == MU_CALM ? .55f : .5f, meter.steps * .92f, 1, 1);

    bool arp = cur == MU_CALM || cur == MU_MENU || (cur == MU_DEATH && barNo >= 4) || (cur == MU_FIGHT && inten < .3f);
    if (arp) { const char* p = HARP[mi][pluckPat];
        for (int s = 0; s < meter.steps; s++) if (p[s] != '.' && !(s && rng.chance(.08f))) at((float)s, I_PLUCK, degPitch(prog[barNo & 7] + p[s] - '0') - (prog[barNo & 7] > 3 ? 24 : 12), s ? .6f : .85f, 4, 1.4f);
        if ((barNo & 7) == 7) for (int k = 0; k < 3; k++) at(k * .22f, I_PLUCK, degPitch(k * 2) - 12, .5f, 4, .5f); }

    // Choir: root at the bottom, the two upper voices take the nearest chord tones.
    int pr = prog[barNo & 7]; auto near = [](int from, int cls) { int d = ((cls - from) % 7 + 7) % 7; return d > 3 ? from + d - 7 : from + d; };
    choirV[0] = near(choirV[0], pr); if (choirV[0] < -16) choirV[0] += 7; if (choirV[0] > -9) choirV[0] -= 7;
    int a = near(choirV[1], pr + 4), b = near(choirV[1], pr + 2); choirV[1] = std::abs(a - choirV[1]) <= std::abs(b - choirV[1]) ? a : b; bool third = choirV[1] == b && a != b;
    choirV[2] = near(choirV[2], third ? pr + 4 : (cur == MU_BOSS || cur == MU_DEATH || cur == MU_CALM) ? pr + 2 : pr);
    if (choirV[1] > -5) choirV[1] -= 7; else if (choirV[1] < -13) choirV[1] += 7;
    if (choirV[1] <= choirV[0]) choirV[1] += 7;
    if (choirV[2] > 0) choirV[2] -= 7;
    if (choirV[2] <= choirV[1]) for (choirV[2] = choirV[1] + 1;; choirV[2]++) { int c = ((choirV[2] - pr) % 7 + 7) % 7; if (c == 0 || c == 4 || c == 2) break; }
    bool stab = cur == MU_BOSS && (barNo & 2) && barNo >= 0;
    if (stab) for (int g = 0, s = 0; g < meter.groups; s += meter.group[g++]) for (int k = 0; k < 3; k++) at((float)s, I_CHOIR, degPitch(choirV[k]), .95f, meter.group[g] * .55f, .3f, (uint8_t)k);
    else for (int k = 0; k < 3; k++) at(0, I_CHOIR, degPitch(choirV[k]), .7f, meter.steps * 1.02f, .3f, (uint8_t)k);
}

void Score::melody() {
    if (barNo < 0) return;
    bool fight = cur == MU_FIGHT || cur == MU_BOSS;
    int b = barNo & 15; if (breakdown && b < 8) return;
    if (cur == MU_FIGHT && inten < .12f && section == 0 && b < 4) return;
    const Phrase& P = b < 4 ? A : b < 8 ? A2 : b < 12 ? B : A2;
    float vel = fight ? .72f + .28f * inten : .62f; int root = prog[barNo & 7];
    bool harpa = leadKind != 1, fl = leadKind != 0 || (fight && inten > .8f);
    for (int k = 0; k < P.count; k++) {
        const Mel& m = P.n[k]; if ((m.step >> 4) != (b & 3)) continue;
        float s = (float)(m.step & 15), p = degPitch(m.deg), acc = s == 0 ? 1.f : .86f, len = m.dur - (m.dur >= meter.perBeat ? .35f : .12f);
        bool legato = k > 0 && std::abs(P.n[k - 1].deg - m.deg) <= 2 && s != 0;
        if (m.dur >= 2 && rng.chance(fight ? .3f : .4f)) {       // ornament: quick upper neighbour, sometimes a full mordent
            float g = (float)(.06 * SR / stepLen); float up = degPitch(m.deg + 1);
            if (harpa) at(s - g * .2f, I_LEAD, up, vel * .8f, g, .2f, 2); if (fl) at(s - g * .2f, I_FLUTE, up + 12, vel * .7f, g, .2f, 2);
            s += g * .8f; len -= g; legato = true;
            if (m.dur >= 4 && rng.chance(.4f)) { if (harpa) { at(s, I_LEAD, p, vel * .8f, g, .2f, 2); at(s + g, I_LEAD, up, vel * .7f, g, .2f, 2); } s += 2 * g; len -= 2 * g; }
        }
        if (harpa) {
            at(s, I_LEAD, p, vel * acc, len, .8f, legato);
            if (inten > .55f || (section & 1)) { int d = nearestChord(m.deg - 2, root); if (d >= m.deg) d = m.deg - 2; at(s, I_LEAD2, degPitch(d), vel * acc * .8f, len, 1, legato); }
            else if (s < 1) at(0, I_LEAD2, degPitch(m.deg > 4 ? 0 : -3), vel * .6f, meter.steps * .9f, 1);      // open string
        }
        if (fl) at(s, I_FLUTE, p + 12, vel * acc * (harpa ? .7f : 1), len, 1, legato);
    }
}

void Score::nextBar() {
    if (pendingSeed) { rollRun(); cur = -1; }
    if (cur != wantMood) startMood(wantMood);
    if (++barNo >= 0 && (barNo & 15) == 0) composeSection();
    inten += (wantIntensity - inten) * .65f;
    drums(); harmony(); melody();
    float I = inten;
    //                                 lead  lead2 bass  flute pluck choir drums drone
    static const float LV[MU_COUNT][8] = {{.8f, .5f, .5f, .9f, .9f, .55f, .8f, .8f}, {.75f, .5f, .55f, .85f, 1, .22f, .8f, .5f}, {1, .7f, .85f, .75f, .8f, .4f, 1, .6f}, {1, .8f, 1, .8f, .6f, 1, 1.05f, .8f}, {.8f, .5f, .5f, .9f, .6f, .9f, .9f, .7f}};
    for (int k = 0; k < 8; k++) gainTgt[k] = LV[cur][k];
    if (cur == MU_FIGHT) { gainTgt[2] *= .75f + .35f * I; gainTgt[5] = I < .35f && !breakdown && barNo >= 0 ? 0 : .35f + .6f * I; gainTgt[7] *= 1.1f - .3f * I; }
    if (cur == MU_MENU && barNo < 4) gainTgt[5] = 0;
}

void Score::moodChange(int64_t t) {
    int keep = 0; for (int k = 0; k < qn; k++) if (q[k].t < t) q[keep++] = q[k];
    qn = keep; barAt = t; nextBar();
}

void Score::fire(const Note& n) {
    if (trace) trace(traceCtx, n);
    int64_t off = n.t + (int64_t)(n.dur * SR);
    switch (n.inst) {
    case I_LEAD: case I_LEAD2: case I_BASS: {
        int k = n.inst == I_LEAD ? 0 : n.inst == I_LEAD2 ? 1 : 2 + (nextPluck++ & 1); Bowed& b = bow[k]; bool sh = n.dur < .22f && n.inst == I_BASS;
        b.to = midiHz(n.pitch); b.glide = n.art ? .0022f : .02f; if (b.env < .02f || (!n.art && n.inst == I_BASS)) b.hz = b.to;
        b.vel = n.vel; b.off = off; b.tgt = 1; b.age = n.art == 2 ? b.age : 0;
        b.att = 1.f / ((sh ? .006f : n.inst == I_BASS ? .09f : n.art ? .018f : .034f) * SR); b.rel = 1.f / ((sh ? .035f : .07f) * SR); break; }
    case I_FLUTE: flute.to = midiHz(n.pitch); if (flute.env < .02f || !n.art) flute.hz = flute.to; flute.vel = n.vel; flute.off = off; flute.tgt = 1; if (!n.art) flute.chiff = 1; flute.age = 0; break;
    case I_PLUCK: {
        Pluck& p = pluck[nextPluck++ & 7]; float per = SR / midiHz(n.pitch); p.damp = .42f; p.len = std::clamp((int)(per - p.damp - .3f), 8, 1199); float fr = per - p.damp - p.len; p.frac = (1 - fr) / (1 + fr);
        float a = .25f + .5f * n.vel, y = 0, y2 = 0, mean = 0; for (int k = 0; k < p.len; k++) { y += a * (nz.n() - y); y2 += .55f * (y - y2); p.d[k] = y2; mean += y2; }
        mean /= p.len; int pick = p.len / 5; for (int k = 0; k < p.len; k++) tmp[k] = p.d[k] - mean; for (int k = 0; k < p.len; k++) p.d[k] = (tmp[k] - tmp[(k + p.len - pick) % p.len]) * n.vel;
        p.p = 0; p.y = p.xm = p.ym = 0; p.e = n.vel; p.loss = std::exp(-6.9f * per / (SR * 2.6f)); p.pan = nz.range(.25f, .75f); break; }
    case I_CHOIR: choir[n.art].to = midiHz(n.pitch); if (chEnv < .02f) choir[n.art].hz = choir[n.art].to; chTgt = 1; chOff = off; chVel = n.vel; break;
    case I_BUZZ: buzzTgt = n.vel; break;
    case I_DRUM: {
        Sfx s = (Sfx)(int)n.pitch; const Sample* sm = bank ? bank->get(s, nz.next()) : nullptr; if (!sm) break;
        Hit& h = hit[nextHit++ % 20]; h.s = sm; h.p = 0; bool tuned = s == S_BELL;
        h.rate = sm->sr / SR * (tuned ? std::exp2(tonicOff / 12.f) : nz.range(.97f, 1.03f));
        float pan = s == S_DRUM_TEK ? .66f : s == S_DRUM_RATTLE ? .28f : s == S_DRUM_ANVIL ? .75f : s == S_DRUM_DOUM ? .44f : .5f, mix = s == S_DRUM_BIG ? .72f : s == S_DRUM_TEK ? 1.5f : s == S_DRUM_RATTLE ? 1.7f : 1.f, g = n.vel * n.vel * mix / 32768.f;
        h.l = g * std::sqrt(2 * (1 - pan)); h.r = g * std::sqrt(2 * pan); h.snd = g * SFX[s].send; break; }
    default: break;
    }
}

static inline float fsin(float p) { float x = 2 * p - 1, y = 4 * x * (1 - std::fabs(x)); return -(.775f * y + .225f * y * std::fabs(y)); }

void Score::block(float* L, float* R, float* send) {
    if (cur < 0) { barAt = now; nextBar(); }
    int64_t barLen = (int64_t)(meter.steps * stepLen);
    if (wantMood != cur && (wantMood >= MU_FIGHT || cur == MU_MENU)) {           // urgent: do not wait for the bar line
        double beat = stepLen * meter.perBeat, pos = (now - barAt) / beat;
        if (pos > .5 && pos - std::floor(pos) < BLOCK / beat) { moodChange(now); barLen = (int64_t)(meter.steps * stepLen); }
    }
    // The next bar is written half a beat early so that notes may anticipate the bar line.
    if (now + (int64_t)(.03f * SR) >= barAt + barLen) { barAt += barLen; nextBar(); }
    int f = 0; while (f < qn && q[f].t < now + BLOCK) fire(q[f++]);
    if (f) { for (int k = f; k < qn; k++) q[k - f] = q[k]; qn -= f; }

    const float ks = 1.f - std::exp(-(float)BLOCK / (.35f * SR));
    for (int k = 0; k < 8; k++) gain[k] += ((layers >> k & 1 ? gainTgt[k] : 0) - gain[k]) * ks;
    for (int i = 0; i < BLOCK; i++) L[i] = R[i] = send[i] = 0;
    const float inv = 1.f / SR; const bool hard = cur == MU_FIGHT || cur == MU_BOSS;

    // bowed strings
    float lead[BLOCK] = {}, bass[BLOCK] = {};
    for (int v = 0; v < 4; v++) {
        Bowed& b = bow[v]; if (now >= b.off) b.tgt = 0;
        if (b.tgt == 0 && b.env < 1e-3f) { b.env = 0; continue; }
        b.age += BLOCK; bool low = v >= 2; float vibD = low ? .0012f : .0045f * clampf((b.age * inv - .16f) * 4, 0, 1);
        float press = .35f + .65f * b.vel; b.lp.set((low ? 420.f + 1500 * b.env * press * (hard ? 1.25f : .6f) : 1500.f + 5600 * b.env * press) , .8f, SR); b.bow.set(low ? 1400.f : 3500.f, SR);
        float* o = low ? bass : lead; float g = b.vel * gain[low ? 2 : v] * (low ? 1.15f : 1.f);
        for (int i = 0; i < BLOCK; i++) {
            b.hz += (b.to - b.hz) * b.glide; b.env += (b.tgt > 0 ? (1 - b.env) * b.att * 2.2f : -b.env * b.rel * 2.2f);
            b.vph += 5.3f * inv; if (b.vph > 1) b.vph -= 1;
            float inc = b.hz * (1 + vibD * fsin(b.vph)) * inv, x = b.a.tick(inc);
            if (low) x = .7f * x + .5f * b.b.tick(inc * 1.0035f);
            x += b.bow.lp(nz.n()) * (b.a.p < .3f ? .5f : .12f);                 // rosin
            o[i] += b.lp.lp(x) * b.env * g;
        }
    }
    for (int i = 0; i < BLOCK; i++) {
        float x = lead[i], y = .3f * x + 1.0f * leadBody[0].bp(x) + .85f * leadBody[1].bp(x) + .75f * leadBody[2].bp(x) + .95f * leadBody[3].bp(x);
        y = sat(y * .9f) * .23f; float z = bass[i]; z = .45f * z + .9f * bassBody[0].bp(z) + .8f * bassBody[1].bp(z) + .45f * bassBody[2].bp(z); z = sat(z * .9f) * .2f;
        L[i] += y * 1.05f + z; R[i] += y * .85f + z; send[i] += y * .38f + z * .1f;
    }
    // bone flute
    if (now >= flute.off) flute.tgt = 0;
    if (flute.tgt > 0 || flute.env > 1e-3f) {
        flute.age += BLOCK; flute.breath.set(std::min(9000.f, flute.hz * 2), 3, SR); float g = flute.vel * gain[3] * .125f, vd = clampf((flute.age * inv - .2f) * 3, 0, 1);
        for (int i = 0; i < BLOCK; i++) {
            flute.hz += (flute.to - flute.hz) * .0035f; flute.env += flute.tgt > 0 ? (1 - flute.env) * .0009f : -flute.env * .0006f; flute.chiff *= .9991f;
            flute.vph += 5.1f * inv; if (flute.vph > 1) flute.vph -= 1; float vb = fsin(flute.vph) * vd;
            flute.ph += flute.hz * (1 + .004f * vb - .012f * flute.chiff) * inv; if (flute.ph >= 1) flute.ph -= 1;
            float p2 = flute.ph * 2, p3 = flute.ph * 3; p2 -= (int)p2; p3 -= (int)p3; float n = flute.breath.bp(nz.n());
            float x = (fsin(flute.ph) + .24f * fsin(p2) + .1f * fsin(p3)) * (1 + .09f * vb) + n * (.22f + .9f * flute.chiff);
            x *= flute.env * g; L[i] += x * .8f; R[i] += x * 1.1f; send[i] += x * .6f;
        }
    }
    // lyre
    for (Pluck& p : pluck) {
        if (p.e < .0008f) continue;
        float g = gain[4] * .36f, pl = std::sqrt(2 * (1 - p.pan)) * g, pr = std::sqrt(2 * p.pan) * g;
        for (int i = 0; i < BLOCK; i++) {
            float x = p.d[p.p], y = ((1 - p.damp) * x + p.damp * p.y) * p.loss; p.y = x;
            float ap = p.frac * y + p.xm - p.frac * p.ym; p.xm = y; p.ym = ap; p.d[p.p] = ap; if (++p.p >= p.len) p.p = 0;
            L[i] += x * pl; R[i] += x * pr; send[i] += x * g * .35f;
        }
        p.e *= std::exp(-6.9f * BLOCK / (SR * 2.6f)); 
    }
    // male choir
    if (now >= chOff) chTgt = 0;
    if ((chTgt > 0 || chEnv > 1e-3f) && (gain[5] > .004f || gainTgt[5] > 0)) {
        float want = cur == MU_BOSS ? .85f : cur == MU_FIGHT ? .3f + .5f * inten : cur == MU_DEATH ? .45f : .15f; vowel += (want - vowel) * .004f;
        static const float O[4] = {390, 760, 2350, 3100}, AH[4] = {690, 1120, 2500, 3250}, Q[4] = {4.5f, 7, 12, 14}, G[4] = {1, .75f, .22f, .13f};
        for (int k = 0; k < 4; k++) for (int c = 0; c < 2; c++) form[c][k].set(mixf(O[k], AH[k], vowel) * (c ? 1.02f : .985f), Q[k], SR);
        float at = chVel > .8f ? .0012f : .00012f, rel = chVel > .8f ? .0004f : .00012f, g = chVel * gain[5] * .25f, dt[3][3];
        for (int v = 0; v < 3; v++) for (int k = 0; k < 3; k++) { choir[v].drift[k] = clampf(choir[v].drift[k] + nz.n() * .0004f, -.004f, .004f); dt[v][k] = (1 + (k - 1) * .0045f + choir[v].drift[k]) * inv; }
        for (int i = 0; i < BLOCK; i++) {
            chEnv += chTgt > 0 ? (1 - chEnv) * at : -chEnv * rel; float l = 0, r = 0, b = nz.n() * .35f;
            for (int v = 0; v < 3; v++) { Choir& c = choir[v]; c.hz += (c.to - c.hz) * .0011f; float a = c.s[0].tick(c.hz * dt[v][0]), m = c.s[1].tick(c.hz * dt[v][1]), z = c.s[2].tick(c.hz * dt[v][2]); l += a + .7f * m + .25f * z; r += .25f * a + .7f * m + z; }
            l += b; r += b; float yl = 0, yr = 0; for (int k = 0; k < 4; k++) { yl += form[0][k].bp(l) * G[k]; yr += form[1][k].bp(r) * G[k]; }
            yl *= chEnv * g; yr *= chEnv * g; L[i] += yl; R[i] += yr; send[i] += (yl + yr) * .32f;
        }
    }
    // hurdy-gurdy drone: root, fifth, octave, with the wheel's uneven turning; the trompette string barks on accents
    {
        float root = midiHz(38.f + tonicOff), g = gain[7] * .06f, h[5] = {root, root * 1.498f, root * 2, root * 1.0028f, root * 1.9955f};
        for (int i = 0; i < BLOCK; i++) {
            wheel += (hard ? 2.3f : 1.1f) * inv; if (wheel >= 1) wheel -= 1;
            float am = 1 + .14f * fsin(wheel), x = 0; for (int k = 0; k < 5; k++) x += drone[k].tick(h[k] * inv);
            buzz += (buzzTgt - buzz) * (buzzTgt > buzz ? .01f : .0005f); if (buzz > buzzTgt * .9f) buzzTgt = 0;
            float y = droneLp.lp(x) * .5f + droneBody[0].bp(x) * .8f + droneBody[1].bp(x) * .55f + droneBody[2].bp(x) * .3f;
            float z = buzzBp.bp(std::max(0.f, drone[2].p - .55f) * 2 * buzz + nz.n() * .06f * buzz) * 1.1f;
            y = (y * am + z * 1.6f) * g; L[i] += y; R[i] += y * .92f; send[i] += y * .2f;
        }
    }
    // drums and bells
    for (Hit& h : hit) {
        if (!h.s) continue;
        const int16_t* d = h.s->d.data(); int n = (int)h.s->d.size() - 3; float g = gain[6];
        for (int i = 0; i < BLOCK; i++) {
            int k = (int)h.p; if (k >= n) { h.s = nullptr; break; }
            float fr = (float)(h.p - k), x = (d[k] + (d[k + 1] - d[k]) * fr) * g; h.p += h.rate;
            L[i] += x * h.l; R[i] += x * h.r; send[i] += x * h.snd;
        }
    }
    now += BLOCK;
}
}  // namespace snd
