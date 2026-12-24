#pragma once
// Private to the combat files: anatomy damage model shared by weapon sweeps, projectiles and vitals.
// Unit system: energies in joule, tissue resistance in J per cm^2 of cut surface, bleeding in litres per second.
#include <unordered_map>
#include "sim/combat.h"

// One plane through a piece, rasterised: which tissue is where, and which of it has been cut so far.
struct CutSite {
    Vector3 o, u, v, n;             // part-local; v = blade travel, u = along the edge, n = cross(u, v)
    float cell = 0.005f, u0 = 0, v0 = 0;
    int nu = 0, nv = 0;
    std::vector<uint8_t> mat, cut;  // mat = Mat of the cell centre, M_NONE outside
    float total[MAT_COUNT]{}, done[MAT_COUNT]{};   // cm^2
    float sumAll = 0, sumCut = 0;
    Vector3 sumN{}, sumC{}; float sumW = 0;        // area-weighted true surface swept by the blade
    uint32_t id = 0, used = 0;
    bool hasWound = false; Wound wound;            // the gash hurtSlice() keeps up to date
    float boneAll() const { return total[M_BONE] + total[M_MARROW]; }
    float boneCut() const { return done[M_BONE] + done[M_MARROW]; }
};

// Everything that is wrong with one piece.
struct PieceInj {
    float muscle = 0, tendon = 0;   // fraction cut
    float bone = 0;                 // 0 sound .. 1 broken
    float open = 0, artery = 0, internal = 0;   // litres/s
    float heart = 0, lung = 0, brain = 0, spine = 0, organ = 0;   // 0..1 destroyed
    float dent = 0;                 // summed armour dent depth, metres
    int arrows = 0;
    uint32_t spilled = 0;           // bit per Mat already sent as EV_ORGAN_SPILL
    std::vector<CutSite> sites;
    // bounds of the current flesh, part-local
    uint32_t meshRev = 0; bool bounds = false; Vector3 lo{}, hi{}, mid{}; float radius = 0, mass = 1;
};
struct ActorInj {
    float shock = 0;                // 0..1 systemic trauma, 1 = dead
    float dying = 0; bool isDying = false; uint8_t cause = DC_BLOOD;
    float burn = 0, poison = 0, stun = 0, frozen = 0, blind = 0, burnTick = 0;
    float painCd = 0, twitch = 0, lastBlood = 1, legDown = 0;
    bool dead = false, down = false;
    uint16_t disabled = 0, lost = 0;
};
struct Track {
    enum Mode : uint8_t { CUT, STUCK, STAB, STAB_STUCK, GHOST } mode = CUT;
    uint32_t weapon = 0, piece = 0;
    int zone = 0;
    float t = 0, idle = 0;
    // cutting
    uint32_t site = 0;              // CutSite::id
    std::vector<int> cells;         // cut by this track
    Vector3 dir{}, edge{};          // in-plane travel and edge direction, part-local
    // stabbing: entry point and deepest tip. dir = way in
    Vector3 entry{}; float depth = 0; bool through = false;
    Vector3 anchorP{}, anchorW{};   // where the blade is held by the flesh: piece-local / weapon-local
    bool hasWound = false; Wound wound;
    bool soft = false;              // the blade only leans on the body; a real swing may still bite
    bool bone = false;
    bool haft = false;              // ghost left by the shaft: the head may still strike
    float spent = 0;
};
struct CombatState {
    std::vector<Track> tracks;
    std::unordered_map<uint32_t, PieceInj> inj;
    std::unordered_map<uint16_t, ActorInj> act;
    std::unordered_map<uint16_t, std::vector<StrikeZone>> zones;   // table zones plus the bare shaft
    std::unordered_map<uint32_t, Vector3> flail;   // previous ball position
    std::unordered_map<uint16_t, std::shared_ptr<const CpuMesh>> shieldMesh;
    float slow = 0, slowCd = 0;
    uint32_t clock = 0;
    int budget = 0;                 // cut sites that may still be rasterised this tick
    Rng rng{77};
};
CombatState& combatOf(SimWorld& w);

// ---- tuning ----------------------------------------------------------------------------------------------------
float tissueCost(Mat m);                          // J/cm^2
float toughness(const Actor& a);                  // multiplies every resistance of this body
inline bool isLimb(PartId p) { return p >= P_UARM_L; }
inline bool isLeg(PartId p) { return p >= P_THIGH_L; }

// ---- helpers (damage.cpp) --------------------------------------------------------------------------------------
PieceInj& injOf(CombatState& c, const Piece& p);  // with up-to-date bounds
// First point where a local path enters flesh (or comes within `skin` of it). Returns t in 0..1 or 2 for a miss.
float traceFlesh(const BodyDef& b, const Piece& p, const PieceInj& in, Vector3 a, Vector3 z, float skin);
// Rasterises a new plane, or returns an earlier cut that runs along nearly the same one.
CutSite* makeSite(CombatState& c, const BodyDef& b, const Piece& p, PieceInj& in, Vector3 at, Vector3 edge, Vector3 travel);
CutSite* findSite(PieceInj& in, uint32_t id);
float pieceSdf(const BodyDef& b, const Piece& p, Vector3 q);
Vector3 skinNormal(const BodyDef& b, const Piece& p, Vector3 q);
const BodyDef& bodyOf(SimWorld& w, const Piece& p);
Vector3 organCentre(const BodyDef& b, PartId part, Mat m);   // part-local; zero when the anatomy has none
struct SweepResult {
    float work = 0, tStop = 1;      // joule used; fraction of the motion completed
    bool stopped = false;
    float cm2[MAT_COUNT]{}; float area = 0;
    Vector3 centre{};               // of the new cut surface
    Vector3 firstBone{}; bool bone = false;
    Vector3 organ[MAT_COUNT]{};     // centroid per tissue
};
// Moves the edge a0b0 -> a1b1 (part-local) through the raster until energy runs out.
SweepResult sweepSite(CutSite& s, Vector3 a0, Vector3 b0, Vector3 a1, Vector3 b1, float tMax, float energy, float costMul, std::vector<int>* cells);
// The gash these raster cells add up to; cells = null takes everything cut so far.
Wound gashOf(const CutSite& s, const std::vector<int>* cells, Vector3 edge, Vector3 dir);
void hurtTissue(CombatState& c, SimWorld& w, uint32_t piece, const CutSite* s, const float cm2[MAT_COUNT], float depth);
bool siteReady(const CutSite& s, PartId part, bool finished);
// Splits along the surface the blade really swept, nudging the plane when only a sliver would come off.
uint32_t sever(CombatState& c, SimWorld& w, uint32_t piece, CutSite s, Vector3 worldVel, bool brutal);
uint32_t splitNear(SimWorld& w, uint32_t piece, Vector3 n, float d);
void spill(CombatState& c, SimWorld& w, uint32_t piece, Mat organ, Vector3 localPos, Vector3 worldDir);

struct ArmorHit { bool covered = false, defeated = true; float absorbed = 0, passed = 0; Vector3 pos{}; };
enum StrikeKind { SK_CUT, SK_STAB, SK_BLUNT };
// Tests the plate or mail in front of this spot and wears it down. passed = energy that reaches the body:
// the blade's own when defeated, otherwise as a dull blow. `span` = metres of armour engaged.
ArmorHit strikeArmor(CombatState& c, SimWorld& w, uint32_t piece, Vector3 localPos, Vector3 localDir, StrikeKind k, float energy, float span, float sharp, float radius, uint32_t weapon);
// Trauma after armour.
void bluntTrauma(CombatState& c, SimWorld& w, uint32_t piece, Vector3 pos, Vector3 dir, float energy, float radius, uint32_t weapon, bool showWound);
struct StabResult { float depth = 0; bool bone = false, exited = false; Vector3 bonePos{}; };
// Drives a point through flesh from a part-local position until energy or maxLen runs out.
StabResult stabTissue(CombatState& c, SimWorld& w, uint32_t piece, Vector3 from, Vector3 dir, float maxLen, float width, float& energy, float costMul);
void putWound(SimWorld& w, uint32_t piece, const Wound& now, const Wound* before);   // replaces `before` when it is still there
void bodyImpulse(SimWorld& w, uint32_t piece, Vector3 pos, Vector3 imp);
void shatterFrozen(CombatState& c, SimWorld& w, uint32_t piece, Vector3 localPos);
void credit(SimWorld& w, uint16_t victim, uint16_t attacker);
void stagger(CombatState& c, SimWorld& w, uint16_t actor, PartId part, float energy, float poiseMul);
void hurtActor(CombatState& c, SimWorld& w, uint16_t victim, float shock, float pain);
void requestSlowmo(CombatState& c);
void projectilesStep(CombatState& c, SimWorld& w, float dt);
