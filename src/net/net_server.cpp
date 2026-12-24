#include <algorithm>
#include <array>
#include <random>
#include "net/net.h"
#include "net/net_proto.h"
#include "net/net_socket.h"
#include "net/net_state.h"
#ifndef __EMSCRIPTEN__
#include "net/net_upnp.h"
#endif
#include "rogue/items.h"
#include "sim/host.h"

bool NetServer::useUpnp = true;

namespace {
constexpr int PEERS = MAX_PLAYERS + 8;   // room to tell the ones that do not fit why
constexpr double IDLE_AFTER = .5, HELLO_WITHIN = 5;
bool newer(uint32_t a, uint32_t b) { return (int32_t)(a - b) > 0; }
}  // namespace

struct NetServer::Impl {
    struct Peer {
        bool used = false, joined = false, idle = false;
        int slot = -1, strikes = 0;
        double since = 0, lastInput = 0, metaBudget = 0, metaAt = 0;
        uint32_t inputSeq = 0; bool anyInput = false, fresh = false;
        Intent now;
        uint16_t pressed = 0;       // buttons seen since the last frame: a tap between two frames must not vanish
        StateSource::Peer view;
        std::vector<std::vector<uint8_t>> repeat;   // STATE to send once more next frame, in another datagram
    };
    Host& host;
    std::unique_ptr<NetTransport> net;
#ifndef __EMSCRIPTEN__
    std::unique_ptr<UpnpMapping> upnp;
#endif
    std::array<Peer, PEERS> peers;
    StateSource src;
    uint16_t port;
    uint32_t content = netContentHash(), session = std::random_device{}(), lan = 0;
    double nextSnap = 0, nextFull = 0;
    std::vector<uint8_t> buf; std::vector<std::vector<uint8_t>> packets;

    Impl(Host& h, uint16_t p) : host(h), port(p) {
#ifndef __EMSCRIPTEN__
        uint32_t anywhere; parseIp("8.8.8.8", anywhere);
        lan = localIpTowards(anywhere);
        if (!lan) { parseIp("192.168.1.1", anywhere); lan = localIpTowards(anywhere); }
#endif
    }
    int players() const { int n = 0; for (auto& s : host.sim.st.run.players) n += s.connected; return n; }

    void reject(int k, NetRejectCode code) {
        std::vector<uint8_t> b; ByteWriter w(b);
        w.u8(NM_REJECT); w.u8(code);
        net->send(k, true, b);
        net->disconnect(k, code, true);
        peers[(size_t)k] = {};
    }
    void leave(int k) {
        Peer& p = peers[(size_t)k];
        if (p.joined) host.leave(p.slot);
        p = {};
    }
    void strike(int k) { if (++peers[(size_t)k].strikes > 20) { bool joined = peers[(size_t)k].joined; int slot = peers[(size_t)k].slot; if (joined) host.leave(slot); reject(k, NR_BAD_DATA); } }

    void hello(int k, ByteReader& r) {
        Peer& p = peers[(size_t)k];
        if (p.joined) return strike(k);
        uint32_t magic, hash; uint16_t proto; char name[24]{};
        r.u32(magic); r.u16(proto);
        if (!r.ok || magic != NET_MAGIC) return reject(k, NR_BAD_DATA);
        if (proto != NET_PROTOCOL) return reject(k, NR_VERSION);   // the rest of the message may look different
        r.u32(hash); r.str(name);
        if (!r.ok) return reject(k, NR_BAD_DATA);
        if (hash != content) return reject(k, NR_CONTENT);
        int slot = -1;
        for (int s = MAX_PLAYERS - 1; s >= 0; s--) if (!host.sim.st.run.players[s].connected) slot = s;
        if (slot < 0) return reject(k, NR_FULL);
        size_t a = 0; while (name[a] == ' ') a++;
        std::string nm = name + a;
        if (nm.empty()) nm = "Spiller " + std::to_string(slot + 1);
        p.joined = true; p.slot = slot; p.lastInput = netNow(); p.idle = true; p.metaBudget = 20; p.metaAt = p.lastInput;
        host.join(slot, nm.c_str());
        std::vector<uint8_t> b; ByteWriter w(b);
        w.u8(NM_WELCOME); w.u8((uint8_t)slot);
        net->send(k, true, b);
        // Everyone must be at the same point in the stream before the newcomer gets a copy of it.
        if (src.changes(host.sim.st, netNow(), true, buf)) broadcast(true, k);
        src.full(host.sim.st, netNow(), buf);
        net->send(k, true, buf);
    }
    void input(int k, ByteReader& r) {
        Peer& p = peers[(size_t)k];
        uint8_t flags, n; uint16_t ack; uint32_t mask, seq;
        r.u8(flags); r.u16(ack); r.u32(mask); r.u32(seq); r.u8(n);
        if (!r.ok || n == 0 || n > 8) return strike(k);
        Intent list[8];
        for (int q = 0; q < n; q++) ioIntent(r, list[q]);   // newest first
        if (!r.ok) return strike(k);
        if (flags & 1) StateSource::acknowledge(p.view, ack, mask);
        for (int q = n - 1; q >= 0; q--) {
            uint32_t s = seq - (uint32_t)q;
            if (p.anyInput && !newer(s, p.inputSeq)) continue;
            p.anyInput = true; p.inputSeq = s; p.now = list[q]; p.pressed |= list[q].buttons; p.fresh = true;
        }
        p.lastInput = netNow(); p.idle = false;
    }
    void meta(int k, ByteReader& r) {
        Peer& p = peers[(size_t)k];
        MetaCommand m; ioMeta(r, m);
        if (!r.ok) return strike(k);
        double t = netNow();
        p.metaBudget = std::min(20., p.metaBudget + (t - p.metaAt) * 15); p.metaAt = t;
        if (p.metaBudget < 1) return;
        p.metaBudget -= 1;
        auto& me = host.sim.st.run.players[p.slot];
        if (m.type == MC_NONE || m.a < -1 || m.b < -1) return;
        if (m.type == MC_SET_WEAPON && (size_t)m.a >= weaponDefs().size()) return;
        if (m.type == MC_SET_CLASS && (size_t)m.a >= classDefs().size()) return;
        if (m.type == MC_TAKE_OFFER && (size_t)m.a >= me.offers.size()) return;
        host.meta(p.slot, m);
    }
    void on(NetTransport::Event& e) {
        if (e.peer < 0 || e.peer >= PEERS) return;
        Peer& p = peers[(size_t)e.peer];
        if (e.kind == NetTransport::Event::CONNECT) { leave(e.peer); p.used = true; p.since = netNow(); return; }
        if (e.kind == NetTransport::Event::DISCONNECT) { leave(e.peer); return; }
        if (!p.used || e.bytes.empty()) return;
        ByteReader r(e.bytes.data() + 1, e.bytes.size() - 1);
        uint8_t type = e.bytes[0];
        if (type == NM_HELLO) hello(e.peer, r);
        else if (!p.joined) reject(e.peer, NR_BAD_DATA);
        else if (type == NM_INPUT) input(e.peer, r);
        else if (type == NM_META) meta(e.peer, r);
        else if (type == NM_LEAVE) { net->disconnect(e.peer, NR_LEFT, false); leave(e.peer); }
        else strike(e.peer);
    }
    bool lanQuestion(const uint8_t* d, size_t n, std::vector<uint8_t>& reply) {
        if (n != LAN_PACKET) return false;
        ByteReader r(d, n); uint32_t magic, nonce;
        r.u32(magic); r.u32(nonce);
        if (magic != LAN_ASK) return false;
        char name[24]{};
        auto& st = host.sim.st;
        strncpy(name, st.run.players[0].name, sizeof name - 1);
        ByteWriter w(reply);
        w.u32(LAN_ANSWER); w.u32(nonce); w.u32(session); w.u16(NET_PROTOCOL); w.u32(content);
        w.u8((uint8_t)players()); w.u8(MAX_PLAYERS); w.u16((uint16_t)std::clamp(st.run.wave, 0, 65535)); w.str(name);
        reply.resize(LAN_PACKET);
        return true;
    }
    void broadcast(bool sure, int except = -1) {
        for (int k = 0; k < PEERS; k++) if (auto& p = peers[(size_t)k]; p.joined && k != except) {
            net->send(k, sure, buf);
            size_t bytes = buf.size();
            if (sure && p.view.loss > .004f && bytes <= 1100) { p.repeat.push_back(buf); bytes *= 2; }
            p.view.debt = std::min<size_t>(p.view.debt + bytes, 4000);
        }
    }
};

std::unique_ptr<NetServer> NetServer::open(Host& host, uint16_t port, std::string* error) {
    auto s = std::make_unique<NetServer>();
    s->im = std::make_unique<Impl>(host, port);
    auto& im = *s->im;
#ifdef __EMSCRIPTEN__
    im.net = NetTransport::listen(port, PEERS, 4096);
#else
    im.net = netInit() ? NetTransport::listen(port, PEERS, 4096) : nullptr;
#endif
    if (!im.net) {
        if (error) *error = "Klarte ikke å åpne port " + std::to_string(port) + ". Kjører det allerede et spill på denne maskinen?";
        return nullptr;
    }
    im.net->onRaw = [&im](const uint8_t* d, size_t n, std::vector<uint8_t>& r) { return im.lanQuestion(d, n, r); };
#ifndef __EMSCRIPTEN__
    if (useUpnp) im.upnp = std::make_unique<UpnpMapping>(port);
#endif
    return s;
}
NetServer::~NetServer() {
    if (!im || !im->net) return;
    im->net->close(NR_CLOSED, {NM_REJECT, NR_CLOSED});
    for (int k = 0; k < PEERS; k++) im->leave(k);
}
void NetServer::poll() {
    im->net->service([&](NetTransport::Event& e) { im->on(e); });
    double now = netNow();
    for (int k = 0; k < PEERS; k++) {
        auto& p = im->peers[(size_t)k];
        if (p.used && !p.joined && now - p.since > HELLO_WITHIN) { im->reject(k, NR_BAD_DATA); continue; }
        if (!p.joined) continue;
        if (!p.idle && now - p.lastInput > IDLE_AFTER) {   // stand still, keep looking the same way
            Intent still; still.yaw = p.now.yaw; still.pitch = p.now.pitch;
            p.now = still; p.pressed = 0; p.idle = true; p.fresh = true;
        }
        if (!p.fresh && !p.pressed) continue;
        Intent in = p.now; in.buttons |= p.pressed;
        im->host.input(p.slot, in);
        p.fresh = p.pressed != 0;     // next frame: the buttons as they really are
        p.pressed = 0;
    }
}
void NetServer::send() {
    double now = netNow();
    auto& st = im->host.sim.st;
    im->src.collect(st);
    if (!clients()) { im->src.discard(); im->net->flush(); return; }   // the first client gets a full copy when it joins
    for (int k = 0; k < PEERS; k++) { auto& r = im->peers[(size_t)k].repeat; for (auto& d : r) im->net->send(k, false, d); r.clear(); }
    if (im->src.changes(st, now, false, im->buf)) im->broadcast(true);
    if (im->src.effects(im->buf)) im->broadcast(false);
    if (now >= im->nextSnap) {
        im->nextSnap = std::max(im->nextSnap + 1 / 60., now - 1 / 60.);
        bool full = now >= im->nextFull;
        if (full) im->nextFull = std::max(im->nextFull + 1 / 30., now - 1 / 30.);
        im->src.record(st);
        for (int k = 0; k < PEERS; k++) {
            auto& p = im->peers[(size_t)k];
            if (!p.joined) continue;
            im->src.snapshot(p.view, st, st.run.players[p.slot].actor, !full, now, im->net->rtt(k) / 1000, im->packets);
            for (auto& d : im->packets) im->net->send(k, false, d);
        }
    }
    im->net->flush();
}
int NetServer::clients() const { int n = 0; for (auto& p : im->peers) n += p.joined; return n; }
#ifdef __EMSCRIPTEN__
std::string NetServer::room() const { return im->net->roomOpen() ? im->net->room() : ""; }
std::string NetServer::describe() const {
    std::string p = im->net->problem(), s = im->net->roomOpen() ? "Romkode: " + im->net->room() : p.empty() ? "Åpner rommet ..." : p + " Prøver på nytt.";
    return s + " · spillere " + std::to_string(im->players()) + "/" + std::to_string(MAX_PLAYERS);
}
#else
std::string NetServer::describe() const {
    std::string port = ":" + std::to_string(im->port), s;
    s = im->lan ? "LAN: " + NetAddr{im->lan, im->port}.text() : "Ingen nettverksforbindelse – port " + std::to_string(im->port);
    if (im->upnp) {
        std::string ip = im->upnp->externalIp();
        if (!ip.empty()) s += " · Internett: " + ip + port;
    }
    return s + " · spillere " + std::to_string(im->players()) + "/" + std::to_string(MAX_PLAYERS);
}
#endif
