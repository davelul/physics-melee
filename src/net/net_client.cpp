#include <algorithm>
#include <deque>
#ifndef __EMSCRIPTEN__
#include <future>
#include <thread>
#endif
#include "net/net.h"
#include "net/net_proto.h"
#include "net/net_socket.h"
#include "net/net_state.h"

struct NetClient::Impl {
    std::unique_ptr<NetTransport> net;
    Replica rep;
    Status status = CONNECTING;
    std::string error, name, where;
    NetAddr to;
#ifndef __EMSCRIPTEN__
    std::future<uint32_t> lookup;       // 0 = not found
#endif
    int slot = 0;
    double begun = netNow(), lastSend = 0, lastIntent = 0;
    Intent intent; uint16_t pressed = 0;
    std::deque<Intent> history;         // newest first
    uint32_t seq = 0;
    std::vector<uint8_t> buf;

    void fail(const std::string& why) {
        if (status == FAILED || status == LOST) return;
        status = status == CONNECTED ? LOST : FAILED;
        error = why;
    }
#ifdef __EMSCRIPTEN__
    static constexpr double PATIENCE = 35;      // the broker, then finding a way through two routers
    std::string noContact() const { std::string p = net->problem(); return p.empty() ? "Fikk ikke kontakt med rom " + where + ". Prøv igjen." : p; }
#else
    static constexpr double PATIENCE = 8;
    std::string noContact() const { return "Fikk ikke kontakt med " + where + ". Er spillet åpnet der, og slipper brannmur og ruter det gjennom?"; }
    void dial() {
        if (!net->connect(to, NET_MAGIC)) fail("Klarte ikke å starte tilkoblingen.");
    }
#endif
    void on(NetTransport::Event& e) {
        if (status == FAILED || status == LOST) return;
        if (e.kind == NetTransport::Event::CONNECT) {
            buf.clear(); ByteWriter w(buf);
            char nm[24]{}; strncpy(nm, name.c_str(), sizeof nm - 1); sanitizeText(nm, sizeof nm);
            w.u8(NM_HELLO); w.u32(NET_MAGIC); w.u16(NET_PROTOCOL); w.u32(netContentHash()); w.str(nm);
            net->send(0, true, buf);
        } else if (e.kind == NetTransport::Event::DISCONNECT) {
            if (e.data > NR_NONE && e.data < NR_COUNT) fail(netRejectText((uint8_t)e.data));
            else if (status == CONNECTED) fail("Mistet forbindelsen til verten.");
            else fail(noContact());
        } else if (!e.bytes.empty()) {
            const uint8_t* d = e.bytes.data() + 1; size_t n = e.bytes.size() - 1;
            bool ok = true;
            switch (e.bytes[0]) {
                case NM_WELCOME: ok = n >= 1 && d[0] < MAX_PLAYERS; if (ok) slot = d[0]; break;
                case NM_REJECT: fail(netRejectText(n ? d[0] : 0)); break;
                case NM_STATE: ok = rep.onState(d, n); break;
                case NM_SNAP: rep.onSnapshot(d, n); break;     // a bad one is simply lost
                case NM_FX: rep.onEffects(d, n); break;
                default: break;
            }
            if (!ok) { fail(netRejectText(NR_BAD_DATA)); net->disconnect(0, NR_BAD_DATA, false); }
        }
    }
    void sendInput(double now) {
        if (now - lastSend < INPUT_PERIOD * .95) return;
        lastSend = std::max(lastSend + INPUT_PERIOD, now - INPUT_PERIOD);
        if (now - lastIntent > .3) { Intent still; still.yaw = intent.yaw; still.pitch = intent.pitch; intent = still; pressed = 0; }
        Intent in = intent; in.buttons |= pressed; pressed = 0;
        history.push_front(in); seq++;
        if (history.size() > INPUT_REPEAT) history.pop_back();
        buf.clear(); ByteWriter w(buf);
        w.u8(NM_INPUT); w.u8(rep.anyAck ? 1 : 0); w.u16(rep.ackSeq); w.u32(rep.ackMask); w.u32(seq); w.u8((uint8_t)history.size());
        for (auto& h : history) { Intent c = h; ioIntent(w, c); }
        net->send(0, false, buf);
    }
};

#ifdef __EMSCRIPTEN__
std::unique_ptr<NetClient> NetClient::connect(const std::string& room, uint16_t, const std::string& name, std::string* error) {
    std::string code;
    for (char ch : room) { if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32); if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) code += ch; }
    if (code.size() != 5) { if (error) *error = "En romkode har fem tegn. Den står i forrommet hos den som lagde rommet."; return nullptr; }
    auto c = std::make_unique<NetClient>();
    c->im = std::make_unique<Impl>();
    auto& im = *c->im;
    im.name = name; im.where = code; im.net = NetTransport::client(8 << 20);
    im.net->connectRoom(code);
    return c;
}
#else
std::unique_ptr<NetClient> NetClient::connect(const std::string& hostname, uint16_t port, const std::string& name, std::string* error) {
    std::string h = hostname;
    h.erase(0, h.find_first_not_of(" \t") == std::string::npos ? h.size() : h.find_first_not_of(" \t"));
    while (!h.empty() && (h.back() == ' ' || h.back() == '\t' || h.back() == '\n' || h.back() == '\r')) h.pop_back();
    if (size_t c = h.rfind(':'); c != std::string::npos) {
        int p = 0; bool good = c + 1 < h.size() && h.size() - c <= 6;
        for (size_t k = c + 1; k < h.size() && good; k++) { good = h[k] >= '0' && h[k] <= '9'; p = p * 10 + (h[k] - '0'); }
        if (!good || p < 1 || p > 65535) { if (error) *error = "Ugyldig portnummer i «" + h + "»."; return nullptr; }
        port = (uint16_t)p; h.resize(c);
    }
    if (h.empty()) { if (error) *error = "Skriv inn adressen til verten."; return nullptr; }
    auto c = std::make_unique<NetClient>();
    c->im = std::make_unique<Impl>();
    auto& im = *c->im;
    im.name = name; im.where = h + ":" + std::to_string(port); im.to.port = port;
    im.net = netInit() ? NetTransport::client(8 << 20) : nullptr;
    if (!im.net) { if (error) *error = "Klarte ikke å åpne nettverket på denne maskinen."; return nullptr; }
    if (parseIp(h, im.to.ip)) im.dial();
    else {   // detached: a slow name server must not hold up the menu when the player gives up
        std::promise<uint32_t> done; im.lookup = done.get_future();
        std::thread([h, done = std::move(done)]() mutable { uint32_t ip = 0; if (!resolveHost(h, ip)) ip = 0; done.set_value(ip); }).detach();
    }
    if (im.status == FAILED) { if (error) *error = im.error; return nullptr; }
    return c;
}
#endif
NetClient::~NetClient() { if (im && im->net) im->net->close(NR_LEFT, {NM_LEAVE}); }
NetClient::Status NetClient::status() const { return im->status; }
std::string NetClient::error() const { return im->error; }
void NetClient::poll(float) {   // the network runs on real time; a clamped or fixed frame time would drift
    double now = netNow();
#ifndef __EMSCRIPTEN__
    if (im->lookup.valid() && im->lookup.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        im->to.ip = im->lookup.get();
        if (im->to.ip) { im->begun = now; im->dial(); } else im->fail("Fant ikke maskinen «" + im->where.substr(0, im->where.rfind(':')) + "».");
    }
#endif
    im->net->service([&](NetTransport::Event& e) { im->on(e); });
    if (im->status == CONNECTING && now - im->begun > Impl::PATIENCE)
        im->fail(im->noContact());
    im->rep.advance(now, im->slot);
    if (im->status == CONNECTING && im->rep.ready()) im->status = CONNECTED;
    if (im->status != CONNECTED) return;
    // The crosshair follows the hand at once; the blade itself follows the host's physics.
    if (Actor* a = im->rep.st.actor(im->rep.st.run.players[im->slot].actor); a && a->alive) { a->blade = im->intent.blade; a->pitch = im->intent.pitch; }
    im->sendInput(now);
    im->net->flush();
}
void NetClient::input(const Intent& in) { im->intent = in; im->pressed |= in.buttons; im->lastIntent = netNow(); }
void NetClient::meta(const MetaCommand& c) {
    if (im->status != CONNECTED) return;
    im->buf.clear(); ByteWriter w(im->buf); MetaCommand m = c;
    w.u8(NM_META); ioMeta(w, m);
    im->net->send(0, true, im->buf);
    im->net->flush();
}
int NetClient::slot() const { return im->slot; }
GameState& NetClient::state() { return im->rep.st; }
float NetClient::ping() const { return im->net->rtt(0); }
