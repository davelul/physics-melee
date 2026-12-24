// NetTransport for the browser version: WebRTC data channels, see src/web/nett.js. Rooms have a code instead of an address.
// Reliable channel: [kind] payload, long packets in pieces.  Unreliable channel: [kind] payload.
#include <emscripten.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <deque>
#include "net/net_proto.h"
#include "net/net_socket.h"

// clang-format off
EM_JS(int, jsOpen, (int host, const char* code, int max), { return Module['RSNett'].open(!!host, UTF8ToString(code), max); })
EM_JS(int, jsSend, (int id, int peer, int ch, const uint8_t* d, int n), { return Module['RSNett'].send(id, peer, ch, d, n); })
EM_JS(void, jsHangup, (int id, int peer, int slowly), { Module['RSNett'].hangup(id, peer, !!slowly); })
EM_JS(void, jsClose, (int id), { Module['RSNett'].close(id); })
EM_JS(int, jsIsOpen, (int id), { return Module['RSNett'].isOpen(id) ? 1 : 0; })
EM_JS(void, jsText, (int id, int which, char* out, int cap), { stringToUTF8(which ? Module['RSNett'].problem(id) : Module['RSNett'].code(id), out, cap); })
// clang-format on

namespace {
enum Frame : uint8_t { F_LAST, F_MORE, F_BYE, F_PING, F_PONG };
constexpr size_t PIECE = 16 * 1024 - 1;       // what every browser takes in one message
constexpr double PING_EVERY = .5, SILENT = 12;
struct Raw { int kind, peer, channel; std::vector<uint8_t> bytes; };
struct Inbox { int id; std::deque<Raw> q; };
std::vector<Inbox*> inboxes;
std::vector<uint8_t> incoming;
}  // namespace
extern "C" {
EMSCRIPTEN_KEEPALIVE uint8_t* rs_nett_buffer(int n) { incoming.resize((size_t)n); return incoming.data(); }
EMSCRIPTEN_KEEPALIVE void rs_nett_event(int id, int kind, int peer, int channel, int n) {
    for (auto* b : inboxes) if (b->id == id && b->q.size() < 20000) b->q.push_back({kind, peer, channel, {incoming.begin(), incoming.begin() + n}});
}
}

struct NetTransport::Impl {
    struct Link { bool up = false; float rtt = 0; double heard = 0, pinged = 0; std::vector<uint8_t> part; };
    Inbox box{0, {}};
    std::vector<Link> links;
    size_t maxPacket = 0;
    bool closed = false;
    std::vector<uint8_t> tmp;

    void open(bool host, const std::string& code, int peers) {
        links.assign((size_t)peers, {});
        box.id = jsOpen(host, code.c_str(), peers); inboxes.push_back(&box);
    }
    ~Impl() { shut(); }
    void shut() { if (box.id) jsClose(box.id); box.id = 0; std::erase(inboxes, &box); }
    bool frame(int peer, int ch, Frame f, const void* d, size_t n) {
        tmp.resize(n + 1); tmp[0] = f; if (n) memcpy(tmp.data() + 1, d, n);
        return jsSend(box.id, peer, ch, tmp.data(), (int)tmp.size());
    }
    void bye(int peer, uint32_t data) { frame(peer, 0, F_BYE, &data, 4); }
    std::string text(int which) const { char b[64]{}; if (box.id) jsText(box.id, which, b, sizeof b); return b; }
};

std::unique_ptr<NetTransport> NetTransport::listen(uint16_t, int maxPeers, size_t maxPacket) {
    auto t = std::make_unique<NetTransport>();
    t->im = std::make_unique<Impl>(); t->im->maxPacket = maxPacket; t->im->open(true, "", maxPeers);
    return t;
}
std::unique_ptr<NetTransport> NetTransport::client(size_t maxPacket) {
    auto t = std::make_unique<NetTransport>();
    t->im = std::make_unique<Impl>(); t->im->maxPacket = maxPacket;
    return t;
}
NetTransport::~NetTransport() = default;
bool NetTransport::connectRoom(const std::string& code) { im->open(false, code, 1); return im->box.id != 0; }
std::string NetTransport::room() const { return im->text(0); }
bool NetTransport::roomOpen() const { return im->box.id && jsIsOpen(im->box.id); }
std::string NetTransport::problem() const {
    std::string p = im->text(1);
    if (p == "tomt") return "Fant ikke rommet. Sjekk koden, og at den som lagde det, fortsatt har spillet åpent.";
    if (p == "vei") return "Fant rommet, men nettleserne fikk ikke kontakt med hverandre. En streng brannmur kan være i veien; prøv et annet nett.";
    if (p == "megler") return "Får ikke tak i tjenesten som kobler spillere sammen. Sjekk nettet ditt og prøv igjen.";
    return "";
}

void NetTransport::service(const std::function<void(Event&)>& on) {
    const double now = netNow();
    auto lose = [&](int k, uint32_t data) { im->links[(size_t)k] = {}; Event e{Event::DISCONNECT, k, data, {}, 0}; on(e); };
    while (im->box.id && !im->box.q.empty()) {
        Raw r = std::move(im->box.q.front()); im->box.q.pop_front();
        if (r.peer < 0 || r.peer >= (int)im->links.size()) continue;
        auto& l = im->links[(size_t)r.peer];
        if (r.kind == 0) { l = {}; l.up = true; l.heard = now; Event e{Event::CONNECT, r.peer, 0, {}, 0}; on(e); continue; }
        if (r.kind == 1) { lose(r.peer, 0); continue; }
        if (!l.up || r.bytes.empty()) continue;
        l.heard = now;
        const uint8_t f = r.bytes[0], *d = r.bytes.data() + 1; const size_t n = r.bytes.size() - 1;
        if (f == F_PING && n == 8) im->frame(r.peer, 1, F_PONG, d, n);
        else if (f == F_PONG && n == 8) { double t; memcpy(&t, d, 8); float ms = (float)std::clamp((now - t) * 1000, 0., 5000.); l.rtt = l.rtt > 0 ? l.rtt + (ms - l.rtt) * .25f : ms; }
        else if (f == F_BYE && n == 4) { uint32_t why; memcpy(&why, d, 4); jsHangup(im->box.id, r.peer, false); lose(r.peer, why); }
        else if (f == F_MORE || f == F_LAST) {
            if (l.part.size() + n > im->maxPacket) { jsHangup(im->box.id, r.peer, false); lose(r.peer, 0); continue; }
            if (r.channel == 0) { l.part.insert(l.part.end(), d, d + n); if (f == F_MORE) continue; }
            Event e{Event::PACKET, r.peer, 0, {}, r.channel};
            if (r.channel == 0) e.bytes.swap(l.part); else e.bytes.assign(d, d + n);
            on(e);
        }
    }
    for (int k = 0; k < (int)im->links.size() && im->box.id; k++) {
        auto& l = im->links[(size_t)k];
        if (!l.up) continue;
        if (now - l.pinged > PING_EVERY) { l.pinged = now; im->frame(k, 1, F_PING, &now, 8); }
        if (now - l.heard > SILENT) { jsHangup(im->box.id, k, false); lose(k, 0); }
    }
}
void NetTransport::send(int peer, bool reliable, const std::vector<uint8_t>& d) {
    if (peer < 0 || peer >= (int)im->links.size() || !im->links[(size_t)peer].up) return;
    if (!reliable) { im->frame(peer, 1, F_LAST, d.data(), d.size()); return; }
    size_t o = 0;
    do { size_t n = std::min(PIECE, d.size() - o); im->frame(peer, 0, o + n < d.size() ? F_MORE : F_LAST, d.data() + o, n); o += n; } while (o < d.size());
}
void NetTransport::flush() {}
void NetTransport::disconnect(int peer, uint32_t data, bool) {
    if (peer < 0 || peer >= (int)im->links.size()) return;
    im->bye(peer, data); jsHangup(im->box.id, peer, true); im->links[(size_t)peer] = {};
}
void NetTransport::close(uint32_t data, const std::vector<uint8_t>& farewell) {
    for (int k = 0; k < (int)im->links.size() && im->box.id; k++) if (im->links[(size_t)k].up) { send(k, true, farewell); im->bye(k, data); }
    im->shut();
}
float NetTransport::rtt(int peer) const { return peer >= 0 && peer < (int)im->links.size() ? im->links[(size_t)peer].rtt : 0; }
std::string NetTransport::peerText(int peer) const { return "gjest " + std::to_string(peer + 1); }
