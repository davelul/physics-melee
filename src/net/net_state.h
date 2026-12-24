#pragma once
// GameState <-> packets. No sockets here, so tests can feed it anything.
//
// STATE  reliable, ordered: a batch of structural changes and one-shot events that belong to one host tick.
// SNAP   unreliable, 30 Hz (60 Hz for the receiver's own fighter): quantised transforms. A record is left out when the
//        client has acknowledged the very same bytes, so everything at rest costs nothing.
// STATE batches are numbered; on a lossy line each is repeated once, unreliably, one frame later (NetServer). A lost one
// would otherwise hold up every cut for the 0.3 s it takes ENet to notice.
// FX     unreliable cosmetic events.
//
// To replicate a new field: add one line to the struct's io() function in net_state.cpp. Host and client both use it, and
// changes are found by comparing the encoded bytes. Only fields that change continuously belong in the snapshot records.
#include <array>
#include <deque>
#include <unordered_map>
#include <vector>
#include "core/state.h"
#include "net/serial.h"

constexpr uint16_t NET_PROTOCOL = 1;
constexpr double TICK_RATE = 120;
enum NetMsg : uint8_t { NM_HELLO = 1, NM_META, NM_INPUT, NM_WELCOME, NM_REJECT, NM_STATE, NM_SNAP, NM_FX, NM_LEAVE };
enum NetRejectCode : uint8_t { NR_NONE, NR_FULL, NR_VERSION, NR_CONTENT, NR_CLOSED, NR_KICKED, NR_LEFT, NR_BAD_DATA, NR_COUNT };
const char* netRejectText(uint8_t code);     // Norwegian

uint32_t netContentHash();                   // tables that must be equal on both ends

void ioIntent(ByteWriter& s, Intent& v);
void ioIntent(ByteReader& s, Intent& v);     // the result is always inside legal limits
void ioMeta(ByteWriter& s, MetaCommand& v);
void ioMeta(ByteReader& s, MetaCommand& v);

using WoundBlob = std::array<uint8_t, 25>;

// ------------------------------------------------------------------------------- host
class StateSource {
public:
    // What a client is known to have after all STATE messages so far.
    struct PieceShadow {
        uint16_t actor = 0, armor = 0; bool attached = false; uint32_t meshRev = 0, woundRev = 0, gen = 0;
        std::vector<CutPlane> cuts; std::vector<Dent> dents; std::vector<WoundBlob> wounds;
        uint8_t soft[3]{}; double softAt = -1e9, woundAt = -1e9;
    };
    struct Blob { std::vector<uint8_t> b; uint32_t gen = 0; uint8_t soft[2]{}; double softAt = -1e9; };
    struct Shadow {
        std::unordered_map<uint32_t, PieceShadow> pieces;
        std::unordered_map<uint32_t, Blob> actors, weapons, projectiles, props, pickups;
        Blob run, player[MAX_PLAYERS];
        uint32_t gen = 0;
    };
    // Per client: what was sent and acknowledged in snapshots.
    struct Peer {
        struct Ent { uint32_t hash = 0, soft = 0; uint16_t since = 0;   // since: first packet with these bytes
                     bool confirmed = false, sent = false, rested = false; std::array<int32_t, 6> q{}; double at = -1e9; float prio = 0; uint32_t gen = 0; };
        std::unordered_map<uint64_t, Ent> ents;
        struct Sent { uint16_t seq = 0; bool open = false; std::vector<uint64_t> keys; };
        std::array<Sent, 256> log;
        uint16_t seq = 0;
        uint32_t gen = 0, fullCount = 0;
        bool acked = false; uint16_t judged = 0; float loss = 0;   // share of snapshot packets that vanished
        size_t debt = 0;            // bytes sent as STATE that the snapshots have not made room for yet
    };

    void collect(const GameState& st);                                 // once per frame, before the app clears st.events
    bool changes(const GameState& st, double now, bool force, std::vector<uint8_t>& out);   // STATE for everyone
    void discard() { reliable.clear(); fx.clear(); }                    // nobody is listening
    bool effects(std::vector<uint8_t>& out);                           // FX for everyone
    void full(const GameState& st, double now, std::vector<uint8_t>& out);                   // STATE for a newcomer; call changes(force) first
    void record(const GameState& st);                                  // encode all snapshot records once
    void snapshot(Peer& p, const GameState& st, uint16_t ownActor, bool ownOnly, double now, double rtt, std::vector<std::vector<uint8_t>>& packets);
    static void acknowledge(Peer& p, uint16_t seq, uint32_t mask);
    uint32_t tick() const { return netTick; }

private:
    struct Rec { uint64_t key; uint32_t hash, soft, at; uint16_t len, owner; float weight; bool must; std::array<int32_t, 6> q; };   // q: coarse pose, to see how far it moved
    void encode(Shadow& sh, const GameState& st, double now, bool force, ByteWriter& w);
    void header(const GameState& st, ByteWriter& w, bool bootstrap);
    Shadow shared;
    std::vector<Event> reliable, fx;
    std::vector<Rec> recs; std::vector<uint8_t> recBytes; std::vector<std::pair<float, uint32_t>> order;
    std::unordered_map<uint32_t, uint32_t> pieceAt;
    uint32_t serial = 0;
    uint32_t netTick = 0, lastTick = 0, recordTick = 0; int still = 0;   // still: records in a row without a tick
    float lastPhase = 0; int8_t phaseDir = 0;
};

// ------------------------------------------------------------------------------- client
// Two clocks. The world is shown 75-250 ms behind the newest snapshot (adapts to jitter), interpolated, and STATE batches
// are applied when that clock reaches their tick, so a limb comes off exactly where it was cut. The player's own fighter
// and held weapon run on a second clock only 20-120 ms behind, fed by 60 Hz snapshots and a short extrapolation: the blade
// answers sooner, at the price that it is shown slightly ahead of the enemies it meets. The blade is not predicted
// locally, since only the host's physics knows what it hits. Something that changes clock (a dropped sword) glides over.
class Replica {
public:
    Replica();
    ~Replica();
    GameState st;
    // All take the bytes after the message type. False = malformed; nothing of the message is used then.
    bool onState(const uint8_t* d, size_t n);
    bool onSnapshot(const uint8_t* d, size_t n);
    bool onEffects(const uint8_t* d, size_t n);
    void advance(double nowSeconds, int ownSlot);      // move the clocks, apply what is due, interpolate
    bool ready() const;                                // the full state has arrived
    uint16_t ackSeq = 0; uint32_t ackMask = 0; bool anyAck = false;
    float delayMs() const;                             // current interpolation delay
    int meshCuts = 0, meshRebuilds = 0;                // statistics
    struct Impl; std::unique_ptr<Impl> im;
};
