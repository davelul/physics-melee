#include "net/net_state.h"
#include <algorithm>
#include <chrono>
#include "anatomy/anatomy.h"
#include "rogue/items.h"
#include "sim/world.h"
#include "world/arena.h"

// =============================================================================== fields
// One io() per struct; S is ByteWriter or ByteReader. The reader validates: a value that would be unsafe either gets
// clamped or fails the whole message.
namespace {
template <class S> void ioVec(S& s, Vector3& v) { s.f32(v.x); s.f32(v.y); s.f32(v.z); }
template <class S> void ioPos(S& s, Vector3& v) {   // 0.5 mm steps, 24 bits per axis
    for (float* f : {&v.x, &v.y, &v.z}) {
        uint8_t b[3]{};
        if constexpr (!S::reading) {
            uint32_t q = std::isfinite(*f) ? (uint32_t)(int32_t)std::lround(std::clamp(*f, -4000.f, 4000.f) * 2000) : 0u;
            for (int k = 0; k < 3; k++) b[k] = (uint8_t)(q >> (8 * k));
        }
        for (auto& k : b) s.u8(k);
        if constexpr (S::reading) *f = (float)((int32_t)((uint32_t)b[0] << 8 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 24) >> 8) / 2000;
    }
}
template <class S> void ioQ16(S& s, float& f, float range) {
    int16_t q = 0;
    if constexpr (!S::reading) q = std::isfinite(f) ? (int16_t)std::lround(std::clamp(f / range, -1.f, 1.f) * 32767) : (int16_t)0;
    s.i16(q);
    if constexpr (S::reading) f = std::max(-1.f, (float)q / 32767.0f) * range;
}
template <class S> void ioXform(S& s, Xform& x) {   // 17 bytes
    ioPos(s, x.pos);
    ioQ16(s, x.rot.x, 1); ioQ16(s, x.rot.y, 1); ioQ16(s, x.rot.z, 1); ioQ16(s, x.rot.w, 1);
    if constexpr (S::reading) {
        float l = QuaternionLength(x.rot);
        x.rot = l > .5f && l < 2 ? QuaternionNormalize(x.rot) : Quaternion{0, 0, 0, 1};
    }
}
template <class S> void ioVec16(S& s, Vector3& v, float range) { ioQ16(s, v.x, range); ioQ16(s, v.y, range); ioQ16(s, v.z, range); }
template <class S> void ioUnit(S& s, Vector3& v) { ioVec16(s, v, 1); if constexpr (S::reading) v = normalize(v); }

template <class S> void io(S& s, Wound& w) {   // always sizeof(WoundBlob) bytes
    s.num8(w.kind, Wound::BURN + 1);
    ioVec16(s, w.tip, 1.5f); ioUnit(s, w.dir); ioUnit(s, w.edge);
    ioQ16(s, w.depth, 1); ioQ16(s, w.halfLen, 1); ioQ16(s, w.width, .5f);
}
template <class S> void io(S& s, CutPlane& c) {   // exact: the client must get the same mesh
    ioVec(s, c.n); s.f32(c.d);
    if constexpr (S::reading) if (fabsf(length(c.n) - 1) > .02f || fabsf(c.d) > 100) s.fail();
}
template <class S> void io(S& s, Dent& d) {
    ioVec(s, d.pos); ioVec(s, d.dir); s.f32(d.radius); s.f32(d.depth);
    if constexpr (S::reading) if (length(d.pos) > 10 || length(d.dir) > 1.1f || d.radius < 1e-3f || d.radius > 5 || fabsf(d.depth) > 1) s.fail();
}
template <class S> void io(S& s, BodyDef& b) {
    s.num8(b.kind, AK_COUNT); s.u32(b.seed); s.clamped(b.height, .3f, 6); s.clamped(b.bulk, .3f, 5); s.u8(b.palette);
}
template <class S> void io(S& s, Actor& a) {   // vitals, pose and aim travel in snapshots
    s.u16(a.id); io(s, a.body); s.num8(a.team, TEAM_ENEMIES + 1);
    uint8_t pl = (uint8_t)(a.player + 1); s.num8(pl, MAX_PLAYERS + 1); a.player = (int8_t)(pl - 1);
    s.flag(a.alive); s.u32(a.status); s.u16(a.disabledParts);
    for (auto& p : a.piece) s.var(p);
    for (auto& w : a.weapon) s.var(w);
    s.str(a.name);
}
template <class S> void io(S& s, WeaponEntity& w) {
    s.var(w.id); s.def16(w.def, weaponDefs().size()); s.u16(w.holder); s.num8(w.hand, 2);
}
template <class S> void io(S& s, Projectile& p) {
    s.var(p.id); s.def16(p.def, weaponDefs().size()); s.u16(p.owner); s.var(p.stuckPiece);
    if (p.stuckPiece) ioXform(s, p.stuckLocal);
}
template <class S> void io(S& s, Prop& p) {
    s.var(p.id); s.def16(p.type, PROP_COUNT); s.clamped(p.scale, 0, 100); s.flag(p.broken);
}
template <class S> void io(S& s, Pickup& p) {
    s.var(p.id); s.u8(p.kind); s.u16(p.item); s.i32(p.amount); ioPos(s, p.pos);
}
template <class S> void io(S& s, Event& e) {
    s.num8(e.type, EV_COUNT); s.num8(e.mat, MAT_COUNT);
    uint8_t has = 0;
    if constexpr (!S::reading) has = (uint8_t)((e.i != 0) | (e.a != 0) << 1 | (e.b != 0) << 2 | (length(e.dir) > 1e-4f) << 3 | (length(e.n) > 1e-4f) << 4);
    s.u8(has);
    if (has & 1) s.i16(e.i);
    if (has & 2) s.var(e.a);
    if (has & 4) s.var(e.b);
    ioPos(s, e.pos);
    if (has & 8) ioVec16(s, e.dir, 100);
    if (has & 16) ioVec16(s, e.n, 1);
    s.f32(e.mag);
}
template <class S> void io(S& s, Offer& o) { s.u8(o.kind); s.u16(o.item); s.i32(o.cost); s.flag(o.taken); }
template <class S, class T, class F> void ioList(S& s, std::vector<T>& v, size_t cap, F each) {
    uint8_t n = (uint8_t)std::min({v.size(), cap, (size_t)255});
    s.u8(n);
    if constexpr (S::reading) {
        if (n > cap) { s.fail(); return; }
        v.assign(n, T{});
    }
    for (size_t k = 0; k < n && s.ok; k++) each(v[k]);
}
template <class S> void io(S& s, PlayerSlot& p) {   // comboTime travels in snapshots
    s.flag(p.connected); s.flag(p.ready); s.str(p.name); s.u16(p.actor); s.def16(p.startWeapon, weaponDefs().size()); s.u8(p.startClass);
    s.i32(p.gold); s.i32(p.kills); s.i32(p.dismembers); s.i32(p.combo);
    for (auto& w : p.weapons) s.def16(w, weaponDefs().size());
    s.num8(p.activeSlot, 3);
    for (auto& a : p.armor) s.def16(a, armorDefs().size());
    s.i32(p.arrows);
    ioList(s, p.relics, 255, [&](uint16_t& r) { s.def16(r, relicDefs().size()); });
    ioList(s, p.offers, 32, [&](Offer& o) { io(s, o); });
}
template <class S> void io(S& s, RunState& r) {     // phaseTime travels in snapshots, players on their own
    s.num8(r.phase, RP_VICTORY + 1); s.i32(r.act); s.i32(r.wave); s.i32(r.enemiesLeft); s.u32(r.seed);
    s.def16(r.arena, (size_t)std::max(1, arenaCount())); s.u16(r.bossActor); s.str(r.banner);
}

enum Op : uint8_t { OP_ACTOR = 1, OP_PIECE, OP_PIECE_SOFT, OP_WEAPON, OP_WEAPON_SOFT, OP_PROJECTILE, OP_PROP, OP_PICKUP, OP_RUN, OP_PLAYER, OP_DELETE, OP_EVENT };
enum Kind : uint8_t { K_ACTOR, K_PIECE, K_WEAPON, K_PROJECTILE, K_PROP, K_PICKUP, K_COUNT };
constexpr uint8_t MOVING = 8;   // record flag: has been moving since the last record this client was sent
uint64_t keyOf(Kind k, uint32_t id) { return (uint64_t)k << 32 | id; }

static_assert(SIM_DT > .999 / TICK_RATE && SIM_DT < 1.001 / TICK_RATE);
constexpr float BLEED_RANGE = .5f;                 // litres/s that map to 255
constexpr size_t MAX_CUTS = 200, MAX_DENTS = 200;
constexpr size_t SNAP_PAYLOAD = 1150;              // stays below every sane MTU with headers
constexpr size_t SNAP_BUDGET = 1450, SNAP_SHARE = 150, SNAP_HARD = 3000;   // bytes per 30 Hz snapshot: total, least for what is not alive, most for what is

uint32_t fnv(const uint8_t* d, size_t n, uint32_t h = 2166136261u) { for (size_t k = 0; k < n; k++) h = (h ^ d[k]) * 16777619u; return h; }

// ------------------------------------------------------------------------------- quantised transforms
constexpr float SQRT_HALF = 0.70710678f;
struct QRot { uint32_t big = 3; int32_t c[3]{}; };
QRot packRot(Quaternion q, int bits) {
    float v[4] = {q.x, q.y, q.z, q.w}, l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]);
    QRot r;
    if (!(l > 1e-6f) || !std::isfinite(l)) return r;
    r.big = 0;
    for (uint32_t k = 1; k < 4; k++) if (fabsf(v[k]) > fabsf(v[r.big])) r.big = k;
    float s = (v[r.big] < 0 ? -1.f : 1.f) / l * (float)((1 << (bits - 1)) - 1) / SQRT_HALF;
    for (uint32_t k = 0, o = 0; k < 4; k++) if (k != r.big) r.c[o++] = (int32_t)std::lround(v[k] * s);
    return r;
}
Quaternion unpackRot(const QRot& r, int bits) {
    float v[4]{}, sum = 0;
    for (uint32_t k = 0, o = 0; k < 4; k++) if (k != r.big) { v[k] = (float)r.c[o++] * SQRT_HALF / (float)((1 << (bits - 1)) - 1); sum += v[k] * v[k]; }
    v[r.big] = sqrtf(std::max(0.f, 1 - sum));
    return QuaternionNormalize({v[0], v[1], v[2], v[3]});
}
int32_t mm(float v, int32_t lim = 131071) { return std::isfinite(v) ? (int32_t)std::lround(std::clamp(v * 1000, (float)-lim, (float)lim)) : 0; }
template <class S> void ioRot(S& s, QRot& r, int bits) { s.bits(r.big, 2); for (auto& c : r.c) s.sbits(c, bits); }

struct RawPos { int32_t v[3]{}; };
RawPos toRaw(Vector3 p) { return {{mm(p.x), mm(p.y), mm(p.z)}}; }
Vector3 fromRaw(const RawPos& r) { return {(float)r.v[0] / 1000, (float)r.v[1] / 1000, (float)r.v[2] / 1000}; }
template <class S> void ioRaw(S& s, RawPos& r) { for (auto& c : r.v) s.sbits(c, 18); }
template <class S> void ioUnitBits(S& s, float& v, float lo, float hi, int n) {
    uint32_t q = 0, top = (1u << n) - 1;
    if constexpr (!S::reading) q = std::isfinite(v) ? (uint32_t)std::lround((std::clamp(v, lo, hi) - lo) / (hi - lo) * (float)top) : 0u;
    s.bits(q, n);
    if constexpr (S::reading) v = lo + (hi - lo) * (float)q / (float)top;
}
template <class S> void ioBig(S& s, float& v) {   // float, bit exact; the reader turns non-finite into 0
    uint32_t q = 0;
    if constexpr (!S::reading) memcpy(&q, &v, 4);
    s.bits(q, 32);
    if constexpr (S::reading) { memcpy(&v, &q, 4); if (!std::isfinite(v)) v = 0; }
}

// An actor with the limbs it still has. A limb's position follows from its parent through the joint, so only the slack
// is sent. Class 0 = under 2 mm: nothing (errors do not add up, each guess is compared with the true position),
// 1 = 4 bits per axis, 2 = 8 bits, 3 = absolute.
constexpr int ROT_PART = 9, ROT_BODY = 12;
constexpr int SLACK_BITS[3] = {0, 4, 8};
struct ActorPose {
    Vector3 pos{}; float yaw = 0, pitch = 0; Vector2 blade{}; float draw = 0;
    float hp = 1, blood = 1, stamina = 1, pain = 0, poise = 1;
    uint16_t mask = 0;
    Xform part[PART_COUNT];
};
template <class S> void ioActorHead(S& s, ActorPose& a) {
    RawPos p = toRaw(a.pos); ioRaw(s, p); if constexpr (S::reading) a.pos = fromRaw(p);
    ioUnitBits(s, a.yaw, -PI, PI, 12); ioUnitBits(s, a.pitch, -1.6f, 1.6f, 9);
    ioUnitBits(s, a.blade.x, -1, 1, 9); ioUnitBits(s, a.blade.y, -1, 1, 9); ioUnitBits(s, a.draw, 0, 1, 6);
    ioUnitBits(s, a.hp, 0, 1, 7); ioUnitBits(s, a.blood, 0, 1, 7); ioUnitBits(s, a.stamina, 0, 1, 7);
    ioUnitBits(s, a.pain, 0, 1, 6); ioUnitBits(s, a.poise, 0, 2, 7);
    uint32_t m = a.mask; s.bits(m, 16); a.mask = (uint16_t)m;
}
// `body` null: reads past the parts without knowing the skeleton.
template <class S> void ioActorParts(S& s, ActorPose& a, const BodyDef* body) {
    Xform got[PART_COUNT];   // what the client will have: predictions must build on decoded values
    for (int k = 0; k < PART_COUNT; k++) {
        if (!(a.mask & 1u << k)) continue;
        QRot r;
        if constexpr (!S::reading) r = packRot(a.part[k].rot, ROT_PART);
        ioRot(s, r, ROT_PART);
        got[k].rot = unpackRot(r, ROT_PART);
        Vector3 guess{};
        bool chained = false;
        PartId up = partInfo((PartId)k).parent;
        if (up != P_NONE && (a.mask & 1u << up)) {
            chained = true;
            if (body) {
                PartInfo me = partInfo(*body, (PartId)k), pa = partInfo(*body, up);
                guess = got[up].apply(me.joint - pa.centre) - got[k].dir(me.joint - me.centre);
            }
        }
        uint32_t cls = 3; int32_t d[3]{};
        if constexpr (!S::reading) {
            if (chained) {
                Vector3 e = a.part[k].pos - guess;
                int32_t top = 0;
                for (int c = 0; c < 3; c++) { d[c] = mm((&e.x)[c]); top = std::max(top, std::abs(d[c])); }
                cls = top <= 2 ? 0 : top < 8 ? 1 : top < 128 ? 2 : 3;
            }
        }
        if (chained) s.bits(cls, 2);
        if (cls == 3 || !chained) {
            RawPos p = toRaw(a.part[k].pos); ioRaw(s, p); got[k].pos = fromRaw(p);
        } else {
            if (cls) for (auto& c : d) s.sbits(c, SLACK_BITS[cls]); else for (auto& c : d) c = 0;
            got[k].pos = guess + Vector3{(float)d[0], (float)d[1], (float)d[2]} * .001f;
        }
        if constexpr (S::reading) a.part[k] = got[k];
    }
}
struct BodyPose { Xform x; Vector3 ext{}; };   // ext: ball of a flail (relative) / prop phase in ext.x
template <class S> void ioBodyPose(S& s, BodyPose& b, Kind kind) {
    RawPos p = toRaw(b.x.pos); ioRaw(s, p);
    QRot r = packRot(b.x.rot, ROT_BODY); ioRot(s, r, ROT_BODY);
    if constexpr (S::reading) b.x = {fromRaw(p), unpackRot(r, ROT_BODY)};
    if (kind == K_WEAPON) {
        uint32_t ball = length(b.ext) > 1e-3f; s.bits(ball, 1);
        if (ball) for (float* f : {&b.ext.x, &b.ext.y, &b.ext.z}) { int32_t v = mm(*f, 4095); s.sbits(v, 13); *f = (float)v / 1000; }
    }
    if (kind == K_PROP) ioBig(s, b.ext.x);
}
}  // namespace

// =============================================================================== shared
void ioIntent(ByteWriter& s, Intent& v) {
    ioQ16(s, v.move.x, 1); ioQ16(s, v.move.y, 1);
    float yaw = std::isfinite(v.yaw) ? remainderf(v.yaw, 2 * PI) : 0;
    ioQ16(s, yaw, 3.2f); ioQ16(s, v.pitch, 2); ioQ16(s, v.blade.x, 1); ioQ16(s, v.blade.y, 1); s.u16(v.buttons);
}
void ioIntent(ByteReader& s, Intent& v) {
    ioQ16(s, v.move.x, 1); ioQ16(s, v.move.y, 1);
    ioQ16(s, v.yaw, 3.2f); ioQ16(s, v.pitch, 2); ioQ16(s, v.blade.x, 1); ioQ16(s, v.blade.y, 1); s.u16(v.buttons);
    float l = Vector2Length(v.move);
    if (l > 1) v.move = v.move * (1 / l);
    v.pitch = std::clamp(v.pitch, -1.3f, 1.3f);
}
void ioMeta(ByteWriter& s, MetaCommand& v) { s.num8(v.type, 256); s.i16(v.a); s.i16(v.b); s.str(v.text); }
void ioMeta(ByteReader& s, MetaCommand& v) { s.num8(v.type, MC_EQUIP + 1); s.i16(v.a); s.i16(v.b); s.str(v.text); }

const char* netRejectText(uint8_t c) {
    switch (c) {
        case NR_FULL: return "Spillet er fullt (4 av 4 spillere).";
        case NR_VERSION: return "Verten har en annen versjon av RØDSNITT. Begge må ha samme versjon.";
        case NR_CONTENT: return "Verten har andre spilldata enn deg. Begge må ha samme versjon av RØDSNITT.";
        case NR_CLOSED: return "Verten avsluttet spillet.";
        case NR_KICKED: return "Du ble koblet fra av verten.";
        case NR_BAD_DATA: return "Fikk ugyldige data over nettet. Forbindelsen ble brutt.";
        case NR_LEFT: return "Du forlot spillet.";
        default: return "Mistet forbindelsen til verten.";
    }
}
uint32_t netContentHash() {
    std::vector<uint8_t> b; ByteWriter w(b);
    auto text = [&](const char* t) { w.raw(t, strlen(t) + 1); };
    auto milli = [&](float f) { w.i32((int32_t)std::lround(f * 1000)); };
    for (int n : {(int)PART_COUNT, (int)MAT_COUNT, (int)AK_COUNT, (int)WC_COUNT, (int)EV_COUNT, (int)PROP_COUNT, (int)IK_LIMB, (int)MC_EQUIP, (int)RP_VICTORY, arenaCount()}) w.i32(n);
    for (auto& d : weaponDefs()) { w.u16(d.id); text(d.name); w.u8(d.cls); w.u8(d.look); milli(d.length); milli(d.mass); w.i32(d.cost); }
    for (auto& d : armorDefs()) { w.u16(d.id); text(d.name); w.u32(d.parts); w.u8(d.look); milli(d.hp); }
    for (auto& d : relicDefs()) { w.u16(d.id); text(d.name); }
    for (auto& d : enemyDefs()) { w.u8(d.kind); text(d.name); milli(d.height); milli(d.bulk); }
    for (auto& d : classDefs()) { text(d.name); w.u16(d.weapon); }
    for (int k = 0; k < PART_COUNT; k++) { const PartInfo& p = partInfo((PartId)k); for (float f : {p.centre.x, p.centre.y, p.centre.z, p.joint.x, p.joint.y, p.joint.z}) milli(f); }
    return fnv(b.data(), b.size());
}

// =============================================================================== host
namespace {
bool cosmetic(EvType t) { return t == EV_FOOTSTEP || t == EV_SWING || t == EV_FIRE; }
bool frequent(EvType t) { return t == EV_CUT || t == EV_STAB || t == EV_CRUSH || t == EV_ARMOR_HIT || t == EV_CLASH || t == EV_BLOCK || t == EV_PAIN; }
template <class T> bool sameBytes(const T& a, const T& b) { return memcmp(&a, &b, sizeof(T)) == 0; }
template <class T> size_t commonPrefix(const std::vector<T>& a, const std::vector<T>& b) {
    size_t k = 0; while (k < a.size() && k < b.size() && sameBytes(a[k], b[k])) k++; return k;
}
uint8_t q8(float v, float hi) { return (uint8_t)std::lround(saturate(v / hi) * 255); }
WoundBlob woundBlob(Wound w) {
    WoundBlob o{}; std::vector<uint8_t> b; b.reserve(o.size()); ByteWriter s(b); io(s, w);
    std::copy_n(b.begin(), std::min(b.size(), o.size()), o.begin());
    return o;
}
}  // namespace

void StateSource::collect(const GameState& st) {
    if (st.tick != lastTick) { netTick += st.tick > lastTick && st.tick - lastTick < 100000 ? st.tick - lastTick : 1; lastTick = st.tick; }
    for (auto& e : st.events) (cosmetic(e.type) ? fx : reliable).push_back(e);
    if (fx.size() > 48) fx.erase(fx.begin(), fx.end() - 48);
    constexpr size_t CAP = 64;
    if (reliable.size() > CAP) {   // a flood of hits: keep the strongest, and everything that is not a hit
        std::vector<float> m;
        for (auto& e : reliable) if (frequent(e.type)) m.push_back(e.mag);
        size_t keep = std::max<size_t>(16, CAP - std::min(CAP, reliable.size() - m.size()));
        if (m.size() > keep) {
            std::nth_element(m.begin(), m.begin() + (long)keep, m.end(), std::greater<>());
            float least = m[keep];
            std::erase_if(reliable, [&](Event& e) { return frequent(e.type) && !(e.mag > least); });
        }
    }
}
void StateSource::header(const GameState& st, ByteWriter& w, bool bootstrap) { w.u8(NM_STATE); w.u32(bootstrap ? serial : serial + 1); w.u32(netTick); w.flag(bootstrap); w.f64(st.time); }

void StateSource::encode(Shadow& sh, const GameState& st, double now, bool force, ByteWriter& w) {
    uint32_t gen = ++sh.gen;
    std::vector<uint8_t> tmp;
    auto blob = [&](Blob& b, Op op, auto& value) {   // true: changed, caller appends the parts that are not compared
        tmp.clear(); ByteWriter t(tmp);
        io(t, const_cast<std::remove_cvref_t<decltype(value)>&>(value));
        bool fresh = b.gen == 0; b.gen = gen;
        if (!fresh && b.b == tmp) return false;
        b.b = tmp;
        w.u8(op); w.raw(tmp.data(), tmp.size());
        return true;
    };
    auto xf = [&](const Xform& x) { Xform c = x; ioXform(w, c); };
    for (auto& a : st.actors) if (blob(sh.actors[a.id], OP_ACTOR, a)) { Vector3 p = a.pos; ioPos(w, p); w.f32(a.yaw); }
    for (auto& p : st.pieces) {
        PieceShadow& s = sh.pieces[p.id];
        bool fresh = s.gen == 0; s.gen = gen;
        bool moved = fresh || s.attached != p.attached;
        bool heavy = moved || s.meshRev != p.meshRev || s.armor != p.armor || s.actor != p.actor;
        bool wounds = heavy || (s.woundRev != p.woundRev && (force || now - s.woundAt > .05));
        uint8_t soft[3] = {q8(p.armorHp, 1), q8(p.bloody, 1), q8(p.bleed, BLEED_RANGE)};
        if (!wounds) {
            bool diff = false;
            for (int k = 0; k < 3; k++) diff |= std::abs(soft[k] - s.soft[k]) >= 6 || (soft[k] == 0) != (s.soft[k] == 0);
            if (diff && (force || now - s.softAt > .15)) {
                w.u8(OP_PIECE_SOFT); w.var(p.id); w.raw(soft, 3);
                std::copy(soft, soft + 3, s.soft); s.softAt = now;
            }
            continue;
        }
        w.u8(OP_PIECE); w.var(p.id); w.u16(p.actor); w.u8(p.part); w.u8((uint8_t)(p.attached | moved << 1)); w.u16(p.armor);
        w.raw(soft, 3); std::copy(soft, soft + 3, s.soft); s.softAt = now;
        if (moved) xf(p.x);
        std::vector<CutPlane> cuts(p.cuts.begin(), p.cuts.begin() + (long)std::min(p.cuts.size(), MAX_CUTS));
        std::vector<Dent> dents(p.dents.begin(), p.dents.begin() + (long)std::min(p.dents.size(), MAX_DENTS));
        auto tail = [&](auto& cur, auto& old) {
            size_t keep = commonPrefix(cur, old);
            w.u8((uint8_t)keep); w.u8((uint8_t)(cur.size() - keep));
            for (size_t k = keep; k < cur.size(); k++) io(w, cur[k]);
            old = cur;
        };
        tail(cuts, s.cuts); tail(dents, s.dents);
        size_t n = std::min(p.wounds.size(), (size_t)MAX_WOUNDS), skip = p.wounds.size() - n;
        std::vector<WoundBlob> wb;
        w.u8((uint8_t)n);
        for (size_t k = 0; k < n; k++) {
            wb.push_back(woundBlob(p.wounds[skip + k]));
            auto it = std::find(s.wounds.begin(), s.wounds.end(), wb.back());
            if (it != s.wounds.end()) w.u8((uint8_t)(it - s.wounds.begin()));
            else { w.u8(255); w.raw(wb.back().data(), wb.back().size()); }
        }
        s.wounds = std::move(wb); s.woundAt = now;
        s.actor = p.actor; s.armor = p.armor; s.attached = p.attached; s.meshRev = p.meshRev; s.woundRev = p.woundRev;
    }
    for (auto& e : st.weapons) {
        Blob& b = sh.weapons[e.id];
        uint8_t soft[2] = {q8(e.durability, 1), q8(e.bloody, 1)};
        if (blob(b, OP_WEAPON, e)) { w.raw(soft, 2); xf(e.x); std::copy(soft, soft + 2, b.soft); b.softAt = now; continue; }
        bool diff = false;
        for (int k = 0; k < 2; k++) diff |= std::abs(soft[k] - b.soft[k]) >= 6 || (soft[k] == 0) != (b.soft[k] == 0);
        if (diff && (force || now - b.softAt > .15)) { w.u8(OP_WEAPON_SOFT); w.var(e.id); w.raw(soft, 2); std::copy(soft, soft + 2, b.soft); b.softAt = now; }
    }
    for (auto& p : st.projectiles) if (blob(sh.projectiles[p.id], OP_PROJECTILE, p)) { xf(p.x); Vector3 v = p.vel; ioVec16(w, v, 300); w.f32(std::min(p.age, 1e6f)); }
    for (auto& p : st.props) if (blob(sh.props[p.id], OP_PROP, p)) { xf(p.x); w.f32(p.t); }
    for (auto& p : st.pickups) blob(sh.pickups[p.id], OP_PICKUP, p);
    // Rate limited, so that a field which turns out to change every tick costs little.
    if (force || now - sh.run.softAt > .05) if (blob(sh.run, OP_RUN, st.run)) { w.f32(st.run.phaseTime); sh.run.softAt = now; }
    for (int k = 0; k < MAX_PLAYERS; k++) {
        const PlayerSlot& p = st.run.players[k];
        Blob& b = sh.player[k];
        if (!force && b.gen && now - b.softAt < .05) continue;
        tmp.clear(); ByteWriter t(tmp); io(t, const_cast<PlayerSlot&>(p));
        if (b.gen && b.b == tmp) continue;
        b.gen = gen; b.b = tmp; b.softAt = now;
        w.u8(OP_PLAYER); w.u8((uint8_t)k); w.raw(tmp.data(), tmp.size()); w.f32(p.comboTime);
    }
    auto gone = [&](auto& map, Kind kind) {
        for (auto it = map.begin(); it != map.end();) {
            if (it->second.gen == gen) { ++it; continue; }
            w.u8(OP_DELETE); w.u8(kind); w.var(it->first);
            it = map.erase(it);
        }
    };
    gone(sh.actors, K_ACTOR); gone(sh.pieces, K_PIECE); gone(sh.weapons, K_WEAPON); gone(sh.projectiles, K_PROJECTILE); gone(sh.props, K_PROP); gone(sh.pickups, K_PICKUP);
}
bool StateSource::changes(const GameState& st, double now, bool force, std::vector<uint8_t>& out) {
    out.clear(); ByteWriter w(out);
    header(st, w, false);
    size_t empty = out.size();
    encode(shared, st, now, force, w);
    for (auto& e : reliable) { w.u8(OP_EVENT); io(w, e); }
    reliable.clear();
    if (out.size() == empty) return false;
    serial++;
    return true;
}
bool StateSource::effects(std::vector<uint8_t>& out) {
    out.clear();
    if (fx.empty()) return false;
    ByteWriter w(out);
    w.u8(NM_FX); w.u32(netTick);
    for (auto& e : fx) { io(w, e); if (out.size() > SNAP_PAYLOAD - 60) break; }
    fx.clear();
    return true;
}
void StateSource::full(const GameState& st, double now, std::vector<uint8_t>& out) {
    out.clear(); ByteWriter w(out);
    header(st, w, true);
    Shadow blank;
    encode(blank, st, now, true, w);
}

void StateSource::record(const GameState& st) {
    recs.clear(); recBytes.clear(); pieceAt.clear();
    still = netTick == recordTick ? still + 1 : 0; recordTick = netTick;
    for (uint32_t k = 0; k < st.pieces.size(); k++) pieceAt[st.pieces[k].id] = k;
    std::vector<bool> placed(st.pieces.size(), false);
    auto add = [&](Kind kind, uint32_t id, uint16_t owner, float weight, bool must, const Xform& x, auto body) {
        size_t at = recBytes.size();
        BitWriter w(recBytes);
        w.bits(kind, 3); w.bits(0, 1); w.var(id);   // the free bit is MOVING, set per receiver
        body(w);
        w.align();
        size_t len = recBytes.size() - at, core = kind == K_PROP ? len - 5 : len;   // the phase alone is not worth 30 Hz
        recs.push_back({keyOf(kind, id), fnv(recBytes.data() + at, core), fnv(recBytes.data() + at + core, len - core), (uint32_t)at, (uint16_t)len, owner, x.pos.y < -15 ? .05f : weight, must, {}});   // (fallen out of the world)
        RawPos rp = toRaw(x.pos); QRot rr = packRot(x.rot, ROT_BODY);
        for (int k = 0; k < 3; k++) { recs.back().q[(size_t)k] = rp.v[k]; recs.back().q[(size_t)k + 3] = rr.c[k]; }
    };
    for (auto& a : st.actors) {
        ActorPose p{a.pos, wrapAngle(std::isfinite(a.yaw) ? remainderf(a.yaw, 2 * PI) : 0), a.pitch, a.blade, a.draw, a.hp, a.blood, a.stamina, a.pain, a.poise, 0, {}};
        for (int k = 0; k < PART_COUNT; k++) {
            auto it = a.piece[k] ? pieceAt.find(a.piece[k]) : pieceAt.end();
            if (it == pieceAt.end()) continue;
            p.mask |= (uint16_t)(1u << k); p.part[k] = st.pieces[it->second].x; placed[it->second] = true;
        }
        auto ch = a.piece[P_CHEST] ? pieceAt.find(a.piece[P_CHEST]) : pieceAt.end();
        float speed = ch != pieceAt.end() ? std::min(4.f, length(st.pieces[ch->second].vel)) : 0;   // a body that is falling right now is worth looking at
        add(K_ACTOR, a.id, a.id, 4 + 6 * speed, a.alive, ch != pieceAt.end() ? st.pieces[ch->second].x : Xform{a.pos}, [&](BitWriter& w) { ioActorHead(w, p); ioActorParts(w, p, &a.body); });
    }
    for (size_t k = 0; k < st.pieces.size(); k++) {
        const Piece& p = st.pieces[k];
        if (placed[k]) continue;
        BodyPose b{p.x, {}};
        add(K_PIECE, p.id, 0, 2 + 2 * std::min(6.f, length(p.vel)), false, p.x, [&](BitWriter& w) { ioBodyPose(w, b, K_PIECE); });
    }
    for (auto& e : st.weapons) {
        BodyPose b{e.x, weaponDef(e.def).cls == WC_FLAIL ? e.flailHead - e.x.pos : Vector3{}};
        add(K_WEAPON, e.id, e.holder, 4, e.holder != 0, e.x, [&](BitWriter& w) { ioBodyPose(w, b, K_WEAPON); });
    }
    for (auto& p : st.projectiles) {
        if (p.stuckPiece) continue;
        BodyPose b{p.x, {}};
        add(K_PROJECTILE, p.id, 0, 8, false, p.x, [&](BitWriter& w) { ioBodyPose(w, b, K_PROJECTILE); });
    }
    for (auto& p : st.props) {
        BodyPose b{p.x, {p.t, 0, 0}};
        add(K_PROP, p.id, 0, 4, false, p.x, [&](BitWriter& w) { ioBodyPose(w, b, K_PROP); });
    }
    if (st.run.phaseTime != lastPhase) phaseDir = st.run.phaseTime > lastPhase ? 1 : -1; else phaseDir = 0;
    lastPhase = st.run.phaseTime;
}

void StateSource::snapshot(Peer& p, const GameState& st, uint16_t own, bool ownOnly, double now, double rtt, std::vector<std::vector<uint8_t>>& packets) {
    const double resend = std::max(.08, rtt * 1.3 + .02);
    packets.clear(); order.clear();
    if (!ownOnly) { p.gen++; p.fullCount++; }
    for (uint32_t k = 0; k < recs.size(); k++) {
        const Rec& r = recs[k];
        if (ownOnly && (!r.must || !own || r.owner != own)) continue;
        auto& e = p.ents[r.key];
        if (!ownOnly) e.gen = p.gen;
        if (e.sent && e.hash == r.hash) {
            bool phase = e.soft != r.soft && now - e.at > .2;
            if (!phase && (e.confirmed || now - e.at < resend)) { e.prio = 0; e.rested = true; continue; }
        }
        // Debris that only trembles waits until there is room to spare
        int32_t far = 0;
        for (size_t c = 0; c < 6; c++) far = std::max(far, std::abs(e.q[c] - r.q[c]) >> (c < 3 ? 0 : 2));
        e.prio += !e.sent ? r.weight + 25 : far <= 3 ? .1f : r.weight;
        order.push_back({r.must ? 1e6f + e.prio + (r.owner == own ? 1e6f : 0) : e.prio, k});
    }
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return a.first > b.first; });
    size_t total = 0, must = 0, repay = ownOnly ? 0 : std::min<size_t>(p.debt, 500);   // bursts of STATE take room from debris
    p.debt -= repay;
    auto open = [&](bool withRun) {
        auto& d = packets.emplace_back(); ByteWriter w(d);
        auto& l = p.log[++p.seq & 255];
        l.seq = p.seq; l.open = true; l.keys.clear();
        w.u8(NM_SNAP); w.u16(p.seq); w.u32(netTick); w.u8((uint8_t)(still > 5 ? 0 : std::lround(std::clamp(st.timeScale, 0.f, 2.5f) * 100))); w.flag(withRun);
        if (withRun) { w.f32(st.run.phaseTime); w.u8((uint8_t)(phaseDir + 1)); for (auto& s : st.run.players) w.q8(s.comboTime, 0, 25.5f); }
    };
    if (!ownOnly) open(p.fullCount % 8 == 1);   // even an empty one keeps the client's clock right
    for (auto& [prio, k] : order) {
        const Rec& r = recs[k];
        if (!ownOnly) {   // sorted: `must` come first. The rest always gets a share, and big records are not passed over for small ones
            if (r.must) must = total + r.len;
            if (r.must ? must > SNAP_HARD : total >= std::max(SNAP_BUDGET - repay, must + SNAP_SHARE)) { if (r.must) continue; break; }
        }
        if (packets.empty() || packets.back().size() + r.len > SNAP_PAYLOAD) open(false);
        auto& d = packets.back();
        d.insert(d.end(), recBytes.begin() + r.at, recBytes.begin() + r.at + r.len);
        total += r.len;
        auto& e = p.ents[r.key];
        if (e.sent && !e.rested) d[d.size() - r.len] |= MOVING;
        e.rested = false; e.q = r.q;
        if (!e.sent || e.hash != r.hash || e.soft != r.soft) e.since = p.seq;
        e.hash = r.hash; e.soft = r.soft; e.sent = true; e.confirmed = false; e.at = now; e.prio = 0;
        p.log[p.seq & 255].keys.push_back(r.key);
    }
    if (!ownOnly && p.fullCount % 64 == 0) std::erase_if(p.ents, [&](auto& kv) { return kv.second.gen != p.gen; });
}
void StateSource::acknowledge(Peer& p, uint16_t seq, uint32_t mask) {
    if ((int16_t)(p.seq - seq) < 0) return;   // never sent
    if (!p.acked) { p.acked = true; p.judged = seq; }   // before this the client was still receiving the full state
    for (int k = 0; k <= 32; k++) {
        if (k && !(mask & 1u << (k - 1))) continue;
        uint16_t s = (uint16_t)(seq - k);
        auto& l = p.log[s & 255];
        if (!l.open || l.seq != s) continue;
        l.open = false;
        for (uint64_t key : l.keys) if (auto it = p.ents.find(key); it != p.ents.end() && (int16_t)(s - it->second.since) >= 0) it->second.confirmed = true;
    }
    for (uint16_t end = (uint16_t)(seq - 32); (int16_t)(end - p.judged) > 0;) {
        auto& l = p.log[++p.judged & 255];
        if (l.seq == p.judged) p.loss += ((l.open ? 1.f : 0.f) - p.loss) * .01f;
    }
}

// =============================================================================== client
namespace {
// Ticks to blend over when a sample follows a silence: at most GAP if the thing stood still until then, longer if it was
// moving all along but had to wait for its turn.
constexpr double GAP = 12, GAP_MOVING = 60;
struct Seg { size_t a = 0, b = 0; float f = 0, dt = 0; bool moving = false; };   // blend a->b; f may exceed 1 (extrapolation); dt seconds from a to b
template <class T> bool segment(const std::vector<T>& s, double t, double extra, Seg& o) {
    if (s.empty() || t < s[0].tick - .05) return false;   // not born yet: stay where STATE put it
    size_t n = s.size();
    if (n == 1) { o = {0, 0, 0, 0, false}; return true; }
    size_t b = 1;
    while (b < n - 1 && s[b].tick <= t) b++;
    size_t a = b - 1;
    double end = s[b].tick, start = std::max<double>(s[a].tick, end - (s[b].moving ? GAP_MOVING : GAP));
    if (end - start > GAP) extra = 0;
    // Past the newest sample: run on a little, and when nothing more comes go back, for then it has come to rest there.
    double over = t - end, u = over <= extra ? t : end + std::max(0., extra - (over - extra) * .5);
    o = {a, b, (float)std::clamp((u - start) / (end - start), 0., 1 + extra / std::max(1., end - start)), (float)((end - start) / TICK_RATE), t >= start && t <= end + extra};
    return true;
}
template <class T> void insertSample(std::vector<T>& s, T v) {
    auto it = s.end();
    while (it != s.begin() && (it - 1)->tick >= v.tick) --it;
    if (it != s.end() && it->tick == v.tick) *it = std::move(v); else s.insert(it, std::move(v));
    if (s.size() > 48) s.erase(s.begin());
}
template <class T> void dropOld(std::vector<T>& s, double t) {
    size_t k = 0; while (k + 2 < s.size() && s[k + 1].tick < t) k++;
    if (k) s.erase(s.begin(), s.begin() + (long)k);
}
Xform blend(const Xform& a, const Xform& b, float f, float maxStep) {
    if (length(b.pos - a.pos) > maxStep) return f < 1 ? a : b;   // teleport
    if (f <= 0) return a;
    return {lerp(a.pos, b.pos, f), QuaternionNormalize(QuaternionSlerp(a.rot, b.rot, f))};
}
void velocities(const Xform& a, const Xform& b, float dt, Vector3& v, Vector3& w) {
    v = w = {};
    if (dt < 1e-4f) return;
    v = (b.pos - a.pos) / dt;
    Quaternion q = QuaternionMultiply(b.rot, QuaternionInvert(a.rot));
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    Vector3 ax{q.x, q.y, q.z}; float s = length(ax);
    if (s > 1e-5f) w = ax * (2 * atan2f(s, q.w) / (s * dt));
}
struct PieceOp {
    Piece p; bool placed = false; size_t keepCuts = 0, keepDents = 0;
    std::vector<CutPlane> cuts; std::vector<Dent> dents;
    std::vector<uint8_t> woundRef; std::vector<Wound> wounds;   // ref 255 = take the next new one
};
struct SoftOp { uint32_t id; float v[3]; };
struct Batch {
    uint32_t tick = 0; double time = 0; bool boot = false;
    std::vector<Actor> actors; std::vector<PieceOp> pieces; std::vector<SoftOp> pieceSoft, weaponSoft; std::vector<WeaponEntity> weapons;
    std::vector<Projectile> projectiles; std::vector<Prop> props; std::vector<Pickup> pickups;
    bool run = false; RunState runState; std::vector<std::pair<int, PlayerSlot>> players;
    std::vector<std::pair<Kind, uint32_t>> gone; std::vector<Event> events;
};
struct ActorSample { uint32_t tick; bool moving; ActorPose p; };
struct BodySample { uint32_t tick; bool moving; Xform x; Vector3 ext{}; };
struct BodyTrack { std::vector<BodySample> s; Vector3 off{}; bool own = false, shown = false; float rate = 0; };
}  // namespace

struct Replica::Impl {
    std::deque<Batch> pending;
    std::unordered_map<uint32_t, Batch> early;                     // arrived before the one they follow
    uint32_t nextSerial = 0; bool numbered = false;
    std::deque<std::pair<uint32_t, Event>> fx;
    std::unordered_map<uint32_t, BodyDef> bodies;                  // known as soon as the message arrives
    std::unordered_map<uint32_t, std::vector<ActorSample>> actors;
    std::unordered_map<uint64_t, BodyTrack> tracks;
    // Clocks, in host ticks. `est`: the tick whose snapshot would arrive right now on average.
    double est = 0, world = 0, own = 0, last = 0, timeOff = 0, calm = 0;
    bool started = false, placedClock = false, boot = false;
    float scale = 1, late = 0, worldDelay = .075f, ownDelay = .025f;
    struct { uint32_t tick = 0; float phase = 0, combo[MAX_PLAYERS]{}; int dir = 0; } vol, volNext;
    bool haveNext = false;
    // Offcuts whose geometry was found while cutting their sibling
    struct Off { uint16_t actor, armor; PartId part; std::vector<CutPlane> cuts; size_t dents; std::shared_ptr<const CpuMesh> flesh, plate; };
    std::vector<Off> offcuts;
    // Bodies are built in small portions before their tick is due, so that a new wave does not cause a hitch
    struct Warm { BodyDef b; PartId part; uint16_t armor; };
    std::deque<Warm> warm; std::deque<std::shared_ptr<const CpuMesh>> warmed;
    double sweep = 0;

    BodyTrack* track(Kind k, uint32_t id) {
        auto it = tracks.find(keyOf(k, id));
        if (it != tracks.end()) return &it->second;
        return tracks.size() < 16384 ? &tracks[keyOf(k, id)] : nullptr;
    }
    void place(Kind k, uint32_t id, uint32_t tick, const Xform& x, Vector3 ext, bool fresh) {
        BodyTrack* t = track(k, id);
        if (!t) return;
        if (fresh) { std::erase_if(t->s, [&](BodySample& s) { return s.tick < tick; }); t->shown = false; t->off = {}; t->rate = 0; }
        insertSample(t->s, {tick, false, x, ext});
    }
};
Replica::Replica() : im(std::make_unique<Impl>()) {}
Replica::~Replica() = default;
bool Replica::ready() const { return im->boot; }
float Replica::delayMs() const { return im->worldDelay * 1000; }

bool Replica::onState(const uint8_t* d, size_t n) {
    ByteReader s(d, n);
    Batch b;
    uint32_t serial; s.u32(serial);
    if (s.ok && s.left() > 4 && !s.p[4] && (!im->numbered || (int32_t)(serial - im->nextSerial) < 0 || im->early.count(serial))) return true;   // the repeat of one we have
    s.u32(b.tick); s.flag(b.boot); s.f64(b.time);
    auto soft = [&](std::vector<SoftOp>& v, int k) { SoftOp o{}; s.var(o.id); for (int q = 0; q < k; q++) { uint8_t u; s.u8(u); o.v[q] = u / 255.f; } v.push_back(o); };
    while (s.ok && s.left()) {
        uint8_t op; s.u8(op);
        switch (op) {
            case OP_ACTOR: { Actor a; io(s, a); ioPos(s, a.pos); s.f32(a.yaw); b.actors.push_back(a); break; }
            case OP_PIECE: {
                PieceOp o; uint8_t flags, sf[3], keep, more;
                s.var(o.p.id); s.u16(o.p.actor); s.num8(o.p.part, PART_COUNT); s.u8(flags); s.def16(o.p.armor, armorDefs().size());
                for (auto& k : sf) s.u8(k);
                o.p.attached = flags & 1; o.placed = flags & 2;
                o.p.armorHp = sf[0] / 255.f; o.p.bloody = sf[1] / 255.f; o.p.bleed = sf[2] / 255.f * BLEED_RANGE;
                if (o.placed) ioXform(s, o.p.x);
                s.u8(keep); s.u8(more); o.keepCuts = keep;
                if (keep + (size_t)more > MAX_CUTS) s.fail();
                for (int k = 0; k < more && s.ok; k++) { CutPlane c{}; io(s, c); o.cuts.push_back(c); }
                s.u8(keep); s.u8(more); o.keepDents = keep;
                if (keep + (size_t)more > MAX_DENTS) s.fail();
                for (int k = 0; k < more && s.ok; k++) { Dent t{}; io(s, t); o.dents.push_back(t); }
                uint8_t w; s.u8(w);
                if (w > MAX_WOUNDS) s.fail();
                for (int k = 0; k < w && s.ok; k++) {
                    uint8_t r; s.u8(r); o.woundRef.push_back(r);
                    if (r == 255) { Wound v; io(s, v); o.wounds.push_back(v); }
                }
                b.pieces.push_back(std::move(o));
                break;
            }
            case OP_PIECE_SOFT: soft(b.pieceSoft, 3); break;
            case OP_WEAPON_SOFT: soft(b.weaponSoft, 2); break;
            case OP_WEAPON: { WeaponEntity e; io(s, e); s.q8(e.durability, 0, 1); s.q8(e.bloody, 0, 1); ioXform(s, e.x); b.weapons.push_back(e); break; }
            case OP_PROJECTILE: { Projectile p; io(s, p); ioXform(s, p.x); ioVec16(s, p.vel, 300); s.f32(p.age); b.projectiles.push_back(p); break; }
            case OP_PROP: { Prop p; io(s, p); ioXform(s, p.x); s.f32(p.t); b.props.push_back(p); break; }
            case OP_PICKUP: { Pickup p; io(s, p); b.pickups.push_back(p); break; }
            case OP_RUN: b.run = true; io(s, b.runState); s.f32(b.runState.phaseTime); break;
            case OP_PLAYER: { uint8_t k; PlayerSlot p; s.num8(k, MAX_PLAYERS); io(s, p); s.f32(p.comboTime); b.players.push_back({k, std::move(p)}); break; }
            case OP_DELETE: { Kind k; uint32_t id; s.num8(k, K_COUNT); s.var(id); b.gone.push_back({k, id}); break; }
            case OP_EVENT: { Event e; io(s, e); b.events.push_back(e); break; }
            default: s.fail();
        }
    }
    if (!s.ok || im->pending.size() > 2000) return false;
    for (auto& a : b.actors) im->bodies[a.id] = a.body;
    if (!b.boot) for (auto& p : b.pieces) if (!p.keepCuts && p.cuts.empty() && p.placed && im->warm.size() < 4096) {
        auto it = im->bodies.find(p.p.actor);
        im->warm.push_back({it != im->bodies.end() ? it->second : BodyDef{}, p.p.part, p.p.armor});
    }
    if (b.boot) { im->numbered = true; im->nextSerial = serial; im->early.clear(); }
    if (serial != im->nextSerial) { if (im->early.size() < 512) im->early[serial] = std::move(b); return true; }
    im->pending.push_back(std::move(b)); im->nextSerial++;
    for (auto it = im->early.find(im->nextSerial); it != im->early.end(); it = im->early.find(im->nextSerial)) {
        im->pending.push_back(std::move(it->second)); im->early.erase(it); im->nextSerial++;
    }
    return true;
}

bool Replica::onSnapshot(const uint8_t* d, size_t n) {
    ByteReader h(d, n);
    uint16_t seq; uint32_t tick; uint8_t ts; bool withRun;
    h.u16(seq); h.u32(tick); h.u8(ts); h.flag(withRun);
    decltype(im->volNext) vol; vol.tick = tick;
    if (withRun) { uint8_t dir; h.f32(vol.phase); h.num8(dir, 3); vol.dir = dir - 1; for (auto& c : vol.combo) h.q8(c, 0, 25.5f); }
    if (!h.ok) return false;
    BitReader r(h.p, h.left());
    std::vector<std::pair<uint32_t, ActorSample>> as; std::vector<std::pair<uint64_t, BodySample>> bs;
    bool understood = true;
    while (r.more()) {
        uint32_t kind, id, moving; r.bits(kind, 3); r.bits(moving, 1); r.var(id);
        if (kind == K_ACTOR) {
            ActorSample a{tick, moving != 0, {}};
            auto it = im->bodies.find(id);
            ioActorHead(r, a.p); ioActorParts(r, a.p, it != im->bodies.end() ? &it->second : nullptr);
            if (it == im->bodies.end()) understood = false; else as.push_back({id, a});
        } else if (kind < K_PICKUP) {
            BodyPose b; ioBodyPose(r, b, (Kind)kind);
            bs.push_back({keyOf((Kind)kind, id), {tick, moving != 0, b.x, b.ext}});
        } else return false;
        r.align();
    }
    if (!r.ok) return false;
    for (auto& [id, a] : as) if (im->actors.count(id) || im->actors.size() < 512) insertSample(im->actors[id], std::move(a));
    for (auto& [k, b] : bs) if (BodyTrack* t = im->track((Kind)(k >> 32), (uint32_t)k)) insertSample(t->s, std::move(b));
    if (withRun && (int32_t)(tick - std::max(im->vol.tick, im->haveNext ? im->volNext.tick : 0u)) > 0) { im->volNext = vol; im->haveNext = true; }
    if (understood && im->boot) {   // otherwise the host must send it again
        int16_t ahead = (int16_t)(seq - ackSeq);
        if (!anyAck || ahead >= 64) { ackSeq = seq; ackMask = 0; anyAck = true; }
        else if (ahead > 0) { ackMask = ahead >= 32 ? (ahead == 32 ? 1u << 31 : 0u) : ackMask << ahead | 1u << (ahead - 1); ackSeq = seq; }
        else if (ahead < 0 && ahead >= -32) ackMask |= 1u << (-ahead - 1);
    }
    // Clock
    if (fabsf(im->scale - ts / 100.f) > .01f) { im->scale = ts / 100.f; im->calm = im->last + .4; }   // our clock ran at the old speed: not jitter
    double err = (double)tick - im->est;
    if (!im->started || fabs(err) > TICK_RATE / 2) { im->est = tick; im->started = true; im->placedClock = false; }
    else {
        im->est += err * (ts ? .1 : 1);
        if (im->last > im->calm) im->late = std::max(im->late, std::min(.12f, (float)(-err / TICK_RATE)));
    }
    return true;
}
bool Replica::onEffects(const uint8_t* d, size_t n) {
    ByteReader s(d, n); uint32_t tick; s.u32(tick);
    std::vector<Event> v;
    while (s.ok && s.left()) { Event e; io(s, e); v.push_back(e); }
    if (!s.ok) return false;
    for (auto& e : v) im->fx.push_back({tick, e});
    while (im->fx.size() > 1024) im->fx.pop_front();
    return true;
}

namespace {
bool samePlanes(const std::vector<CutPlane>& a, const std::vector<CutPlane>& b, size_t n) {
    return a.size() >= n && b.size() >= n && (n == 0 || memcmp(a.data(), b.data(), n * sizeof(CutPlane)) == 0);
}
}  // namespace

// Brings p (new descriptor) up to date, reusing the geometry of `was` or of a piece it was just cut from.
static void updateMeshes(Replica& r, const BodyDef& body, Piece& p, const Piece* was) {
    auto& off = r.im->offcuts;
    auto cutOn = [&](std::shared_ptr<const CpuMesh>& flesh, std::shared_ptr<const CpuMesh>& plate, const Piece& like, size_t at, size_t dents) {
        CutPlane c = like.cuts[at];
        SplitResult f = splitMesh(*flesh, c.n, c.d, SURF_CAP);
        if (f.below.empty()) return false;
        r.meshCuts++;
        Replica::Impl::Off o{like.actor, like.armor, like.part, {like.cuts.begin(), like.cuts.begin() + (long)at + 1}, dents, nullptr, nullptr};
        o.cuts.back() = {Vector3Negate(c.n), -c.d};
        flesh = std::make_shared<CpuMesh>(std::move(f.below));
        if (!f.above.empty()) o.flesh = std::make_shared<CpuMesh>(std::move(f.above));
        if (plate) {
            SplitResult a = splitMesh(*plate, c.n, c.d, SURF_METAL_CAP);
            plate = a.below.empty() ? nullptr : std::make_shared<CpuMesh>(std::move(a.below));
            if (!a.above.empty()) o.plate = std::make_shared<CpuMesh>(std::move(a.above));
        }
        if (o.flesh) off.push_back(std::move(o));
        return true;
    };
    if (was && was->flesh && was->part == p.part && samePlanes(was->cuts, p.cuts, was->cuts.size()) && p.cuts.size() >= was->cuts.size()) {
        size_t nd = was->dents.size();
        bool plateOk = !p.armor || (p.armor == was->armor && p.dents.size() >= nd && commonPrefix(p.dents, was->dents) == nd);
        if (plateOk) {
            p.flesh = was->flesh; p.armorMesh = p.armor ? was->armorMesh : nullptr;
            bool good = true, same = p.cuts.size() == was->cuts.size() && p.dents.size() == nd && (p.armorMesh == was->armorMesh);
            // The offcut may still wear armour that this side lost
            std::shared_ptr<const CpuMesh> plate = p.armorMesh ? p.armorMesh : was->armorMesh;
            Piece like = p; like.armor = was->armor;
            for (size_t k = was->cuts.size(); k < p.cuts.size() && good; k++) good = cutOn(p.flesh, plate, like, k, nd);
            if (p.armor) p.armorMesh = plate;
            if (good) {
                if (p.armorMesh && p.dents.size() > nd) p.armorMesh = applyDents(*p.armorMesh, {p.dents.begin() + (long)nd, p.dents.end()});
                if (!same) p.meshRev++;
                return;
            }
        }
    }
    if (!was) {
        auto matches = [&](const Replica::Impl::Off& o) { return o.actor == p.actor && o.part == p.part && o.cuts.size() == p.cuts.size() && samePlanes(o.cuts, p.cuts, p.cuts.size()) && (!p.armor || (o.armor == p.armor && o.dents == p.dents.size())); };
        auto take = [&] {
            for (auto& o : off) if (matches(o)) { p.flesh = o.flesh; p.armorMesh = p.armor ? o.plate : nullptr; p.meshRev++; return true; }
            return false;
        };
        if (take()) return;
        if (!p.cuts.empty()) for (auto& q : r.st.pieces) {   // the piece it was cut from has not been updated yet
            if (q.actor != p.actor || q.part != p.part || !q.flesh || q.cuts.size() + 1 != p.cuts.size() || !samePlanes(q.cuts, p.cuts, q.cuts.size())) continue;
            if (p.armor && (q.armor != p.armor || q.dents.size() != p.dents.size())) continue;
            p.flesh = q.flesh; p.armorMesh = p.armor ? q.armorMesh : nullptr;
            if (cutOn(p.flesh, p.armorMesh, p, p.cuts.size() - 1, p.dents.size())) { p.meshRev++; return; }
        }
    }
    r.meshRebuilds++;
    rebuildPieceMeshes(body, p);
    if (!p.flesh) p.flesh = was && was->flesh ? was->flesh : buildFlesh(body, p.part);
}

static void applyBatch(Replica& r, Batch& b) {
    GameState& st = r.st; auto& im = *r.im;
    if (b.boot) { st = {}; im.tracks.clear(); im.actors.clear(); }
    im.timeOff = b.time - b.tick / TICK_RATE;
    for (auto& n : b.actors) {
        Actor* a = st.actor(n.id);
        if (!a) { if (st.actors.size() < 1024) st.actors.push_back(n); continue; }
        Actor old = *a; *a = n;
        a->pos = old.pos; a->yaw = old.yaw; a->pitch = old.pitch; a->blade = old.blade; a->draw = old.draw;
        a->hp = old.hp; a->blood = old.blood; a->stamina = old.stamina; a->pain = old.pain; a->poise = old.poise;
    }
    for (auto& o : b.pieces) {
        Piece* cur = st.piece(o.p.id);
        if (!cur && st.pieces.size() >= 8192) continue;
        Piece p = std::move(o.p);
        std::vector<CutPlane> cuts; std::vector<Dent> dents; std::vector<Wound> wounds;
        if (cur) {
            cuts.assign(cur->cuts.begin(), cur->cuts.begin() + (long)std::min(o.keepCuts, cur->cuts.size()));
            dents.assign(cur->dents.begin(), cur->dents.begin() + (long)std::min(o.keepDents, cur->dents.size()));
        }
        cuts.insert(cuts.end(), o.cuts.begin(), o.cuts.end()); dents.insert(dents.end(), o.dents.begin(), o.dents.end());
        size_t nw = 0; bool newWounds = !cur || o.woundRef.size() != cur->wounds.size();
        for (size_t k = 0; k < o.woundRef.size(); k++) {
            uint8_t ref = o.woundRef[k];
            newWounds |= ref != k;
            if (ref == 255) wounds.push_back(o.wounds[nw++]);
            else if (cur && ref < cur->wounds.size()) wounds.push_back(cur->wounds[ref]);
        }
        p.cuts = std::move(cuts); p.dents = std::move(dents); p.wounds = std::move(wounds);
        if (cur) {
            p.meshRev = cur->meshRev; p.woundRev = cur->woundRev + newWounds; p.age = cur->age;
            if (o.placed && !p.attached) im.place(K_PIECE, p.id, b.tick, p.x, {}, true);
            p.x = cur->x; p.prevX = cur->prevX; p.vel = cur->vel; p.angVel = cur->angVel;
        } else { p.prevX = p.x; p.woundRev = 1; if (!p.attached) im.place(K_PIECE, p.id, b.tick, p.x, {}, true); }   // attached ones move with their actor
        const Actor* a = st.actor(p.actor);
        updateMeshes(r, a ? a->body : BodyDef{}, p, cur);
        if (cur) *cur = std::move(p); else st.pieces.push_back(std::move(p));
    }
    im.offcuts.clear();
    for (auto& o : b.pieceSoft) if (Piece* p = st.piece(o.id)) { p->armorHp = o.v[0]; p->bloody = o.v[1]; p->bleed = o.v[2] * BLEED_RANGE; }
    for (auto& n : b.weapons) {
        WeaponEntity* e = st.weapon(n.id);
        im.place(K_WEAPON, n.id, b.tick, n.x, {}, !e);
        n.prevX = n.x; n.flailHead = n.x.apply({0, weaponDef(n.def).length, 0});
        if (!e) { if (st.weapons.size() < 4096) st.weapons.push_back(n); continue; }
        WeaponEntity old = *e; *e = n;
        e->x = old.x; e->prevX = old.prevX; e->vel = old.vel; e->angVel = old.angVel; e->flailHead = old.flailHead;
    }
    for (auto& o : b.weaponSoft) if (auto* e = st.weapon(o.id)) { e->durability = o.v[0]; e->bloody = o.v[1]; }
    for (auto& n : b.projectiles) {
        n.prevX = n.x;
        Projectile* p = GameState::findIn(st.projectiles, n.id);
        im.place(K_PROJECTILE, n.id, b.tick, n.x, {}, !p);
        if (!p) { if (st.projectiles.size() < 4096) st.projectiles.push_back(n); continue; }
        Projectile old = *p; *p = n; p->x = old.x; p->prevX = old.prevX;
    }
    for (auto& n : b.props) {
        n.prevX = n.x;
        Prop* p = GameState::findIn(st.props, n.id);
        im.place(K_PROP, n.id, b.tick, n.x, {n.t, 0, 0}, true);
        if (p) *p = n; else if (st.props.size() < 4096) st.props.push_back(n);
    }
    for (auto& n : b.pickups) {
        if (auto* p = GameState::findIn(st.pickups, n.id)) *p = n; else if (st.pickups.size() < 4096) st.pickups.push_back(n);
    }
    if (b.run) {
        float phase = b.runState.phaseTime;
        for (int k = 0; k < MAX_PLAYERS; k++) b.runState.players[k] = std::move(st.run.players[k]);
        st.run = std::move(b.runState);
        im.vol.phase = phase - (float)(im.vol.dir * ((double)b.tick - im.vol.tick) / TICK_RATE);
    }
    for (auto& [k, p] : b.players) { im.vol.combo[k] = p.comboTime + (float)(((double)b.tick - im.vol.tick) / TICK_RATE); st.run.players[k] = std::move(p); }
    for (auto& [kind, id] : b.gone) {
        auto drop = [&, i = id](auto& v) { std::erase_if(v, [&](auto& e) { return e.id == i; }); };
        switch (kind) {
            case K_ACTOR: drop(st.actors); im.actors.erase(id); im.bodies.erase(id); break;
            case K_PIECE: drop(st.pieces); break;
            case K_WEAPON: drop(st.weapons); break;
            case K_PROJECTILE: drop(st.projectiles); break;
            case K_PROP: drop(st.props); break;
            default: drop(st.pickups);
        }
        if (kind != K_ACTOR) im.tracks.erase(keyOf(kind, id));
    }
    if (b.tick + TICK_RATE > im.world) st.events.insert(st.events.end(), b.events.begin(), b.events.end());
    im.boot |= b.boot;
}

void Replica::advance(double now, int ownSlot) {
    auto& c = *im;
    float dt = c.last > 0 ? (float)std::clamp(now - c.last, 0., .25) : 0;
    c.last = now;
    // Clocks. Delay = snapshot interval + the worst recent lateness, slowly forgotten. 75 ms survives one lost snapshot.
    double adv = dt * TICK_RATE * c.scale;
    c.est += adv;
    c.late *= expf(-dt / 3);
    auto ease = [&](float& d, float want) { d += (want - d) * (1 - expf(-dt * (want > d ? 6.f : 1.f))); };
    ease(c.worldDelay, std::clamp(.045f + c.late * 1.3f, .075f, .25f));
    ease(c.ownDelay, std::clamp(.017f + c.late * .9f, .02f, .12f));
    auto run = [&](double& t, float delay) {
        double target = c.est - delay * TICK_RATE * c.scale;
        if (!c.placedClock || fabs(target - t) > TICK_RATE / 2) { t = target; return; }
        double fix = (target - t) * std::min(1.f, dt * (c.scale > .02f ? 3.f : 8.f));   // (a host that stands still: rest on its last tick)
        t += c.scale > .02f ? adv + std::clamp(fix, -.6 * adv, .6 * dt * TICK_RATE) : fix;
    };
    if (c.started) { run(c.world, c.worldDelay); run(c.own, c.ownDelay); c.placedClock = true; }

    using Clock = std::chrono::steady_clock;
    for (auto t0 = Clock::now(); !c.warm.empty() && Clock::now() - t0 < std::chrono::microseconds(2500); c.warm.pop_front()) {
        auto& w = c.warm.front();
        c.warmed.push_back(buildFlesh(w.b, w.part));
        if (w.armor) c.warmed.push_back(buildArmor(w.b, w.part, w.armor));
    }
    while (c.warmed.size() > 512) c.warmed.pop_front();

    for (auto& p : st.pieces) p.prevX = p.x;
    for (auto& e : st.weapons) e.prevX = e.x;
    for (auto& p : st.projectiles) p.prevX = p.x;
    for (auto& p : st.props) p.prevX = p.x;
    while (!c.pending.empty() && (c.pending.front().boot || (c.started && c.boot && c.pending.front().tick <= c.world + .05))) {
        applyBatch(*this, c.pending.front());
        c.pending.pop_front();
    }
    while (!c.fx.empty() && c.fx.front().first <= c.world) {
        if (c.fx.front().first + TICK_RATE / 2 > c.world) st.events.push_back(c.fx.front().second);
        c.fx.pop_front();
    }
    if (st.events.size() > 4096) st.events.erase(st.events.begin(), st.events.end() - 4096);
    if (!c.started || !c.boot) return;

    st.tick = (uint32_t)std::max(0., c.world);
    st.time = c.world / TICK_RATE + c.timeOff;
    st.timeScale = c.scale;
    if (c.haveNext && c.volNext.tick <= c.world) { c.vol = c.volNext; c.haveNext = false; }
    float since = (float)((c.world - c.vol.tick) / TICK_RATE), gameDt = dt * c.scale;
    st.run.phaseTime = std::max(0.f, c.vol.phase + (float)c.vol.dir * since);
    for (int k = 0; k < MAX_PLAYERS; k++) st.run.players[k].comboTime = std::max(0.f, c.vol.combo[k] - since);

    uint16_t me = ownSlot >= 0 && ownSlot < MAX_PLAYERS ? st.run.players[ownSlot].actor : (uint16_t)0;
    std::unordered_map<uint32_t, Piece*> byId;
    for (auto& p : st.pieces) byId[p.id] = &p;
    std::unordered_map<uint32_t, bool> posed;
    for (auto& a : st.actors) {
        auto it = c.actors.find(a.id);
        if (it == c.actors.end()) continue;
        double t = a.id == me ? c.own : c.world;
        Seg g;
        if (!segment(it->second, t, c.scale < .02f ? 0 : a.alive ? 5 : 2, g)) continue;
        const ActorPose &p = it->second[g.a].p, &q = it->second[g.b].p;
        float u = saturate(g.f);
        float step = 1 + 60 * g.dt;
        a.pos = length(q.pos - p.pos) > step ? (g.f < 1 ? p.pos : q.pos) : lerp(p.pos, q.pos, g.f);
        a.yaw = wrapAngle(p.yaw + wrapAngle(q.yaw - p.yaw) * u); a.pitch = Lerp(p.pitch, q.pitch, u);
        a.blade = Vector2Lerp(p.blade, q.blade, u); a.draw = Lerp(p.draw, q.draw, u);
        a.hp = Lerp(p.hp, q.hp, u); a.blood = Lerp(p.blood, q.blood, u); a.stamina = Lerp(p.stamina, q.stamina, u);
        a.pain = Lerp(p.pain, q.pain, u); a.poise = Lerp(p.poise, q.poise, u);
        for (int k = 0; k < PART_COUNT; k++) {
            auto pi = a.piece[k] ? byId.find(a.piece[k]) : byId.end();
            if (pi == byId.end()) continue;
            bool ha = p.mask >> k & 1, hb = q.mask >> k & 1;
            if (!ha && !hb) continue;
            Piece& pc = *pi->second;
            pc.x = !ha ? q.part[k] : !hb ? p.part[k] : blend(p.part[k], q.part[k], g.f, step);
            if (ha && hb) velocities(p.part[k], q.part[k], g.moving ? g.dt : 0, pc.vel, pc.angVel);
            posed[pc.id] = true;
        }
        dropOld(it->second, std::min(c.world, t) - 4);
    }
    // `own` things run on the faster clock; the offset hides the jump when something changes clock.
    auto body = [&](Kind kind, uint32_t id, bool own, float speed, Xform& x, Xform& prev, Vector3* v, Vector3* w, Vector3* ext) {
        auto it = c.tracks.find(keyOf(kind, id));
        if (it == c.tracks.end()) return;
        BodyTrack& t = it->second; Seg g;
        if (!segment(t.s, own ? c.own : c.world, c.scale < .02f ? 0 : own ? 5 : 3, g)) return;
        const BodySample &a = t.s[g.a], &b = t.s[g.b];
        Xform n = blend(a.x, b.x, g.f, 1 + speed * g.dt);
        if (t.shown && t.own != own) { t.off = x.pos - n.pos; if (length(t.off) > 1.5f) t.off = {}; }
        t.off = t.off * expf(-12 * dt);
        n.pos += t.off;
        x = n;
        if (!t.shown) prev = x;
        t.shown = true; t.own = own;
        Vector3 av, aw; velocities(a.x, b.x, g.moving ? g.dt : 0, av, aw);
        if (v) *v = av;
        if (w) *w = aw;
        if (ext) *ext = lerp(a.ext, b.ext, g.f);
        dropOld(t.s, std::min(c.world, c.own) - 4);
    };
    for (auto& p : st.pieces) {
        if (!p.attached) p.age += gameDt;
        if (!posed.count(p.id)) body(K_PIECE, p.id, false, 60, p.x, p.prevX, &p.vel, &p.angVel, nullptr);
    }
    for (auto& e : st.weapons) {
        Vector3 ball{};
        body(K_WEAPON, e.id, me && e.holder == me, 60, e.x, e.prevX, &e.vel, &e.angVel, &ball);
        if (weaponDef(e.def).cls == WC_FLAIL && length(ball) > 1e-3f) e.flailHead = e.x.pos + ball;
    }
    for (auto& p : st.projectiles) {
        p.age += gameDt;
        if (!p.stuckPiece) { body(K_PROJECTILE, p.id, false, 150, p.x, p.prevX, &p.vel, nullptr, nullptr); continue; }
        if (auto it = byId.find(p.stuckPiece); it != byId.end()) p.x = it->second->x.mul(p.stuckLocal);
    }
    for (auto& p : st.props) {
        body(K_PROP, p.id, false, 60, p.x, p.prevX, nullptr, nullptr, nullptr);
        auto it = c.tracks.find(keyOf(K_PROP, p.id));
        if (it == c.tracks.end() || it->second.s.empty()) continue;
        auto& s = it->second.s;
        if (s.size() > 1) {   // phase: linear through the last two samples; a wrap-around keeps the old speed
            const BodySample &a = s[s.size() - 2], &b = s.back();
            float r = (b.ext.x - a.ext.x) / (float)(b.tick - a.tick);
            if (b.tick - a.tick < 4 * TICK_RATE && (r >= 0 || it->second.rate <= 0)) it->second.rate = r;
        }
        p.t = s.back().ext.x + it->second.rate * (float)std::clamp(c.world - s.back().tick, -60., 60.);
    }
    if (now - c.sweep > 2) {   // forget snapshots of things that no longer exist
        c.sweep = now;
        double old = c.world - 5 * TICK_RATE;
        std::unordered_map<uint64_t, bool> live;
        for (auto& p : st.pieces) live[keyOf(K_PIECE, p.id)] = true;
        for (auto& p : st.weapons) live[keyOf(K_WEAPON, p.id)] = true;
        for (auto& p : st.projectiles) live[keyOf(K_PROJECTILE, p.id)] = true;
        for (auto& p : st.props) live[keyOf(K_PROP, p.id)] = true;
        std::erase_if(c.tracks, [&](auto& kv) { return !live.count(kv.first) && (kv.second.s.empty() || kv.second.s.back().tick < old); });
        std::erase_if(c.actors, [&](auto& kv) { return !st.actor(kv.first) && (kv.second.empty() || kv.second.back().tick < old); });
    }
}
