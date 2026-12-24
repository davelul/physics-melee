// Online co-op over real UDP on loopback, through a relay with loss and latency: two clients (one joins late) follow a
// fight with a dozen fighters and must end up with the host's exact state. Runs in real time, about 16 s.
#include <array>
#include <cstdio>
#include <map>
#include <thread>
#include "net/net.h"
#include "net/net_proto.h"
#include "net/net_socket.h"
#include "net/net_state.h"
#include "sim/host.h"

static int fails = 0;
#define CHECK(c, ...) do { if (!(c) && fails++ < 30) { printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static Intent bot(const GameState& st, int slot, float t) {
    const Actor* me = st.actor(st.run.players[slot].actor), *e = nullptr;
    Intent in;
    if (!me) return in;
    for (auto& a : st.actors) if (a.alive && a.team != me->team && (!e || length(a.pos - me->pos) < length(e->pos - me->pos))) e = &a;
    if (e) { Vector3 d = e->pos - me->pos; in.yaw = atan2f(d.x, d.z); in.move.y = length(d) > 1.2f; }
    in.blade = {std::clamp(1.6f * sinf(t * 7 + slot), -1.f, 1.f), .3f * sinf(t * 2.4f)};
    return in;
}
static std::unique_ptr<NetServer> openServer(Host& h, uint16_t& port) {
    std::string err;
    for (port = 27871; port < 27950; port++) if (auto s = NetServer::open(h, port, &err)) return s;
    printf("%s\n", err.c_str());
    return nullptr;
}
// The skeleton arena lets bodies fall out of the world; positions are only replicated within 130 m.
static bool outside(Vector3 p) { return p.y < -20 || length(p) > 100; }
static void compare(const char* who, GameState& h, GameState& c, float tol) {
    CHECK(h.actors.size() == c.actors.size(), "%s %zu/%zu", who, h.actors.size(), c.actors.size());
    CHECK(h.pieces.size() == c.pieces.size(), "%s %zu/%zu", who, h.pieces.size(), c.pieces.size());
    CHECK(h.weapons.size() == c.weapons.size(), "%s %zu/%zu", who, h.weapons.size(), c.weapons.size());
    float worst = 0, worstVol = 0; size_t cuts = 0;
    for (auto& a : h.pieces) {
        Piece* b = c.piece(a.id);
        if (!b) { CHECK(false, "%s missing piece %u", who, a.id); continue; }
        CHECK(a.actor == b->actor && a.part == b->part && a.attached == b->attached && a.armor == b->armor, "%s piece %u", who, a.id);
        bool same = a.cuts.size() == b->cuts.size() && (a.cuts.empty() || !memcmp(a.cuts.data(), b->cuts.data(), a.cuts.size() * sizeof(CutPlane)));
        CHECK(same, "%s cuts of %u: %zu/%zu", who, a.id, a.cuts.size(), b->cuts.size());
        CHECK(a.wounds.size() == b->wounds.size() && a.dents.size() == b->dents.size(), "%s wounds of %u", who, a.id);
        for (size_t k = 0; k < std::min(a.wounds.size(), b->wounds.size()); k++) CHECK(length(a.wounds[k].tip - b->wounds[k].tip) < 1e-3f && a.wounds[k].kind == b->wounds[k].kind, "%s wound %zu", who, k);
        cuts += a.cuts.size();
        if (outside(a.x.pos)) continue;
        float va = a.flesh->volume(), vb = b->flesh ? b->flesh->volume() : 0;
        worstVol = std::max(worstVol, fabsf(va - vb) / std::max(va, 1e-4f));
        worst = std::max(worst, length(a.x.pos - b->x.pos));
        CHECK(fabsf(dot({a.x.rot.x, a.x.rot.y, a.x.rot.z}, {b->x.rot.x, b->x.rot.y, b->x.rot.z}) + a.x.rot.w * b->x.rot.w) > .9999f, "%s rotation of %u, y %f", who, a.id, a.x.pos.y);
    }
    for (auto& a : h.actors) {
        Actor* b = c.actor(a.id);
        if (!b) { CHECK(false, "%s missing actor", who); continue; }
        CHECK(a.alive == b->alive && a.status == b->status && a.disabledParts == b->disabledParts && !strcmp(a.name, b->name) && a.player == b->player, "%s actor %u", who, a.id);
        CHECK(!memcmp(a.piece, b->piece, sizeof a.piece) && !memcmp(a.weapon, b->weapon, sizeof a.weapon), "%s limbs of %u", who, a.id);
        CHECK(fabsf(a.hp - b->hp) < .02f && (outside(a.pos) || length(a.pos - b->pos) < tol), "%s vitals of %u: hp %f %f, y %f %f", who, a.id, a.hp, b->hp, a.pos.y, b->pos.y);
    }
    for (auto& a : h.weapons) {
        WeaponEntity* b = c.weapon(a.id);
        CHECK(b && a.holder == b->holder && a.def == b->def && (outside(a.x.pos) || length(a.x.pos - b->x.pos) < tol), "%s weapon %u y %f", who, a.id, a.x.pos.y);
    }
    CHECK(h.run.wave == c.run.wave && h.run.phase == c.run.phase && h.run.arena == c.run.arena, "%s run", who);
    for (int k = 0; k < MAX_PLAYERS; k++) CHECK(!strcmp(h.run.players[k].name, c.run.players[k].name) && h.run.players[k].actor == c.run.players[k].actor, "%s slot %d", who, k);
    CHECK(worst < tol, "%s worst position error %f", who, worst);
    CHECK(worstVol < 1e-3f, "%s worst volume error %f", who, worstVol);
    printf("%s: %zu pieces, %zu cuts equal; worst position %.1f mm, volume %.4f %%\n", who, h.pieces.size(), cuts, worst * 1000, worstVol * 100);
}

int main() {
    NetServer::useUpnp = false;
    Host host(7); host.join(0, "Vert");
    uint16_t port = 0;
    auto server = openServer(host, port);
    if (!server) return 1;
    LossyRelay relay(port, .04f, 25, 15, 99);
    auto dial = [&](const char* name) { std::string e; return NetClient::connect("127.0.0.1", relay.port(), name, &e); };
    std::array<std::unique_ptr<NetClient>, 2> cl{dial("Åse"), nullptr};
    std::map<uint32_t, std::map<uint32_t, Vector3>> past;    // tick -> piece -> position
    std::map<uint32_t, float> deadFor; Rng rng(3);
    double t0 = netNow(), hostMs = 0, clientMs = 0, worstClient = 0, joined = 0; int frames = 0; uint32_t splits = 0, cSplits = 0;
    double err = 0, errMax = 0, stepErr = 0; long nErr = 0; float ownAge = 0; int nOwn = 0;
    const int FRAMES = 60 * 14; uint64_t bytes5 = 0; double at5 = 0;
    GameState& st = host.state(); float acc = 0; uint32_t shown = 0; int backwards = 0;
    for (int f = 0; f < FRAMES; f++) {
        while (netNow() < t0 + f / 60.0) { relay.pump(netNow() * 1000); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
        double t = f / 60.0;
        if (f == 60 * 6) cl[1] = dial("Bjørn med altfor langt navn og æøå");
        if (f == 60 * 5) { bytes5 = relay.bytesToClient(0); at5 = netNow(); }
        server->poll();
        host.input(0, bot(st, 0, (float)t));
        double h0 = netNow();
        st.timeScale = t > 8 && t < 9.5 ? .25f : 1;       // slow motion on a spectacular cut
        for (acc += 2 * st.timeScale; acc >= 1; acc -= 1) {
            // keep a dozen fighters going, and give wounds and dents something to do
            int foes = 0; for (auto& a : st.actors) foes += a.alive && a.team == TEAM_ENEMIES;
            if (foes < 10 && st.actors.size() < 24) {
                float a = rng.range(0, 6.28f);
                uint16_t plate[PART_COUNT]; for (auto& x : plate) x = (uint16_t)rng.i((int)armorDefs().size());
                uint16_t id = host.sim.spawnActor({AK_PEASANT, rng.next(), rng.range(1.6f, 2), rng.range(.9f, 1.3f), 0}, TEAM_ENEMIES, {sinf(a) * 6, .05f, cosf(a) * 6}, a + PI, plate);
                host.sim.equip(id, host.sim.spawnWeapon(2, {}), 0);
            }
            std::vector<uint16_t> gone;
            for (auto& a : st.actors) { if (a.player >= 0 && a.alive) a.blood = 1; if (!a.alive && (deadFor[a.id] += SIM_DT) > 3) gone.push_back(a.id); }
            for (auto id : gone) host.sim.removeActor(id);
            if (rng.chance(.1f)) { Piece& p = st.pieces[(size_t)rng.i((int)st.pieces.size())]; Wound w; w.kind = Wound::STAB; w.tip = rng.unit() * .1f; w.dir = rng.unit(); w.edge = rng.unit(); w.depth = .04f; host.sim.addWound(p.id, w); }
            if (rng.chance(.05f)) { Piece& p = st.pieces[(size_t)rng.i((int)st.pieces.size())]; if (p.armorMesh) host.sim.addDent(p.id, {{0, .1f, 0}, {0, -1, 0}, .05f, .01f}); }
            host.tick();
            auto& row = past[st.tick]; for (auto& p : st.pieces) row[p.id] = p.x.pos;
        }
        hostMs += netNow() - h0;
        while (past.size() > 120) past.erase(past.begin());
        for (auto& e : st.events) splits += e.type == EV_SPLIT;
        double s0 = netNow(); server->send(); double serverCost = netNow() - s0;
        static double serverMs = 0; serverMs += serverCost;
        if (f == FRAMES - 1) printf("server %.3f ms per frame, sim %.3f ms\n", serverMs * 1000 / FRAMES, hostMs * 1000 / FRAMES);
        st.events.clear();
        relay.pump(netNow() * 1000);
        for (int k = 0; k < 2; k++) {
            if (!cl[(size_t)k]) continue;
            NetClient& c = *cl[(size_t)k];
            double c0 = netNow(); c.poll(1 / 60.f); double cost = netNow() - c0;
            if (c.status() != NetClient::CONNECTED) { CHECK(c.status() == NetClient::CONNECTING, "%s", c.error().c_str()); continue; }
            GameState& cs = c.state();
            c.input(bot(cs, c.slot(), (float)t));
            if (k == 0) for (auto& e : cs.events) cSplits += e.type == EV_SPLIT;
            if (k == 1 && !joined) { joined = t; printf("late joiner in after %.2f s, slot %d, %zu pieces\n", t - 6, c.slot(), cs.pieces.size()); }
            cs.events.clear();
            if (k || f < 60 * 3) continue;
            clientMs += cost; worstClient = std::max(worstClient, cost); frames++;
            backwards += cs.tick < shown; shown = cs.tick;
            auto row = past.find(cs.tick);
            uint16_t me = cs.run.players[c.slot()].actor;
            if (row != past.end()) for (auto& p : cs.pieces) {
                auto it = row->second.find(p.id);
                if (it == row->second.end() || !p.attached || p.actor == me || outside(it->second)) continue;
                double e = length(it->second - p.x.pos); err += e; errMax = std::max(errMax, e); nErr++;
                stepErr = std::max(stepErr, (double)length(p.x.pos - p.prevX.pos));
            }
            if (Actor* a = cs.actor(me)) if (Piece* p = cs.piece(a->piece[P_CHEST])) {   // which host tick does our own body show?
                float best = 1e9f; uint32_t at = 0;
                for (auto& [tick, r] : past) if (auto it = r.find(p->id); it != r.end()) if (float d = length(it->second - p->x.pos); d < best) best = d, at = tick;
                if (best < .02f && length(p->vel) > .5f) { ownAge += (float)(st.tick - at) / 120; nOwn++; }
            }
        }
    }
    double secs = netNow() - at5, kbs = (double)(relay.bytesToClient(0) - bytes5) / secs / 1024;
    printf("fight: %u splits on the host, %u seen by client 1; client %.2f ms/frame (worst %.1f)\n", splits, cSplits, clientMs * 1000 / frames, worstClient * 1000);
    printf("bandwidth to client 1: %.1f KB/s on the wire; ping %.0f ms\n", kbs, cl[0]->ping());
    printf("others: mean error against the host at the shown tick %.1f mm, worst %.0f mm, largest step per frame %.0f mm; own body shown %.0f ms old\n", err / (double)nErr * 1000, errMax * 1000, stepErr * 1000, nOwn ? ownAge / (float)nOwn * 1000 : -1.f);
    CHECK(kbs < 60, "%.1f", kbs);
    CHECK(err / (double)nErr < .03 && errMax < 5, "mean %f, worst %f", err / (double)nErr, errMax);
    CHECK(cSplits + 6 >= splits && splits > 5, "%u of %u", cSplits, splits);
    CHECK(!backwards, "time ran backwards %d times", backwards);
    CHECK(joined > 0, "late joiner never got in");

    // The host stops ticking: everything must settle on exactly the same state.
    auto idle = [&](double s) {
        for (double end = netNow() + s; netNow() < end;) {
            relay.pump(netNow() * 1000); server->poll(); server->send(); st.events.clear();
            for (auto& c : cl) if (c) { c->poll(1 / 60.f); c->state().events.clear(); }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    };
    idle(1.5);
    compare("client 1", st, cl[0]->state(), .004f);
    compare("client 2", st, cl[1]->state(), .004f);
    CHECK(!strcmp(st.run.players[1].name, "Åse"), "%s", st.run.players[1].name);
    printf("%s | %s\n", server->describe().c_str(), st.run.players[2].name);

    // Full game: slot 3 is the last one, the next is refused.
    auto c3 = dial("Tre"), c4 = std::unique_ptr<NetClient>();
    for (double end = netNow() + 5; netNow() < end && c3->status() == NetClient::CONNECTING;) { c3->poll(0); idle(.004); }
    CHECK(c3->status() == NetClient::CONNECTED && c3->slot() == 3, "%s", c3->error().c_str());
    c4 = dial("Fire");
    for (double end = netNow() + 5; netNow() < end && c4->status() == NetClient::CONNECTING;) { c4->poll(0); c3->poll(0); idle(.004); }
    CHECK(c4->status() == NetClient::FAILED, "status %d", c4->status());
    printf("fifth player: %s\n", c4->error().c_str());
    c4.reset();
    CHECK(server->clients() == 3, "%d", server->clients());
    c3.reset(); idle(.3);
    CHECK(server->clients() == 2 && !st.run.players[3].connected, "%d", server->clients());

    // Garbage: raw datagrams, a stranger's junk, and a joined client that turns bad.
    UdpSocket raw; raw.open();
    uint32_t lo; parseIp("127.0.0.1", lo);
    for (int k = 0; k < 3000; k++) { uint8_t b[600]; size_t n = 1 + (size_t)rng.i(599); for (size_t q = 0; q < n; q++) b[q] = (uint8_t)rng.next(); raw.send({lo, port}, b, n); if (k % 100 == 0) idle(.002); }
    for (int bad = 0; bad < 2; bad++) {
        auto t = NetTransport::client(1 << 20); t->connect({lo, port}, NET_MAGIC);
        bool open = false, refused = false;
        std::vector<uint8_t> hello; ByteWriter w(hello);
        w.u8(NM_HELLO); w.u32(NET_MAGIC); w.u16(NET_PROTOCOL); w.u32(netContentHash()); w.str("Trøbbel");
        for (int k = 0; k < 200; k++) {
            t->service([&](NetTransport::Event& e) { if (e.kind == NetTransport::Event::CONNECT) { open = true; if (bad) t->send(0, true, hello); } if (e.kind == NetTransport::Event::DISCONNECT) refused = true; });
            if (open && k > 40) for (int q = 0; q < 5; q++) { std::vector<uint8_t> j((size_t)rng.i(300) + 1); for (auto& b : j) b = (uint8_t)rng.next(); j[0] = (uint8_t)(rng.i(4)); t->send(0, rng.chance(.5f), j); }
            t->flush(); idle(.004);
        }
        CHECK(open && refused, "bad client %d: open %d refused %d", bad, open, refused);
    }
    CHECK(server->clients() == 2, "%d", server->clients());
    idle(.3);
    compare("client 1 after garbage", st, cl[0]->state(), .004f);

    // LAN discovery finds this game (broadcast includes loopback)
    NetDiscover find; find.start(port); bool found = false;
    for (int k = 0; k < 100 && !found; k++) { idle(.01); for (auto& g : find.poll()) { found = g.name == "Vert" && g.players == 3 && g.compatible; if (found) printf("LAN: %s på %s %d/%d\n", g.name.c_str(), g.address.c_str(), g.players, g.maxPlayers); } }
    CHECK(found, "discovery");

    server.reset();
    CHECK(!st.run.players[1].connected && st.run.players[0].connected, "slots after close");
    for (int k = 0; k < 100; k++) { relay.pump(netNow() * 1000); for (auto& c : cl) c->poll(0); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    printf("after closing: %s\n", cl[0]->error().c_str());
    CHECK(cl[0]->status() == NetClient::LOST || cl[1]->status() == NetClient::LOST, "close was not noticed");
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
