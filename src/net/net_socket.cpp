#include "net/net_socket.h"
#include <enet/enet.h>
#include <algorithm>
#include <cstring>
#include <mutex>

namespace {
constexpr intptr_t NONE = -1;
ENetSocket S(intptr_t s) { return (ENetSocket)s; }
bool waitFor(intptr_t s, uint32_t cond, uint32_t ms) {
    enet_uint32 c = cond;
    return enet_socket_wait(S(s), &c, ms) == 0 && (c & cond);
}
uint32_t ipHost(uint32_t ip) { return ENET_NET_TO_HOST_32(ip); }
}  // namespace

bool netInit() {
    static std::once_flag once; static bool good = false;
    std::call_once(once, [] { good = enet_initialize() == 0; });   // lives until the process ends
    return good;
}
std::string NetAddr::ipText() const {
    uint32_t h = ipHost(ip);
    return std::to_string(h >> 24) + "." + std::to_string(h >> 16 & 255) + "." + std::to_string(h >> 8 & 255) + "." + std::to_string(h & 255);
}
std::string NetAddr::text() const { return ipText() + ":" + std::to_string(port); }

bool parseIp(const std::string& t, uint32_t& ip) {
    uint32_t v = 0; size_t k = 0;
    for (int part = 0; part < 4; part++) {
        uint32_t n = 0; int digits = 0;
        while (k < t.size() && t[k] >= '0' && t[k] <= '9' && digits < 4) { n = n * 10 + (uint32_t)(t[k++] - '0'); digits++; }
        if (!digits || digits > 3 || n > 255) return false;
        v = v << 8 | n;
        if (part < 3 && (k >= t.size() || t[k++] != '.')) return false;
    }
    if (k != t.size()) return false;
    ip = ENET_HOST_TO_NET_32(v);
    return true;
}
bool resolveHost(const std::string& h, uint32_t& ip) {
    if (parseIp(h, ip)) return true;
    ENetAddress a{};
    if (!netInit() || h.empty() || h.size() > 253 || enet_address_set_host(&a, h.c_str()) != 0) return false;
    ip = a.host;
    return true;
}
bool isPrivateIp(uint32_t n) {
    uint32_t h = ipHost(n);
    return h >> 24 == 10 || h >> 24 == 127 || h >> 24 == 0 || h >> 20 == (172 << 4 | 1) || h >> 16 == (192 << 8 | 168) ||
           h >> 16 == (169 << 8 | 254) || h >> 22 == (100u << 2 | 1);
}
// Connecting a UDP socket sends nothing but makes the OS choose the route, and with it our address.
uint32_t localIpTowards(uint32_t ip) {
    if (!netInit()) return 0;
    ENetSocket s = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (s == ENET_SOCKET_NULL) return 0;
    ENetAddress to{}, me{};
    to.host = ip; to.port = 9;
    uint32_t r = 0;
    if (enet_socket_connect(s, &to) == 0 && enet_socket_get_address(s, &me) == 0) r = me.host;
    enet_socket_destroy(s);
    return r;
}

// ------------------------------------------------------------------------------- ENet
struct NetTransport::Impl {
    ENetHost* h = nullptr;
    NetTransport* self = nullptr;
    std::vector<uint8_t> reply;
    static int ENET_CALLBACK intercept(ENetHost* host, ENetEvent*);
    ENetPeer* peer(int k) const { return h && k >= 0 && (size_t)k < h->peerCount ? &h->peers[k] : nullptr; }
};
namespace {
// ENet's intercept callback carries no user pointer; every transport lives and is serviced on the game thread.
std::vector<NetTransport::Impl*>& registry() { static std::vector<NetTransport::Impl*> r; return r; }
std::unique_ptr<NetTransport> make(ENetHost* h, size_t maxPacket, NetTransport::Impl*& out) {
    if (!h) return nullptr;
    h->maximumPacketSize = maxPacket;
    h->maximumWaitingData = maxPacket * 4;
    auto t = std::make_unique<NetTransport>();
    t->im = std::make_unique<NetTransport::Impl>();
    t->im->h = h; t->im->self = t.get();
    registry().push_back(t->im.get());
    h->intercept = &NetTransport::Impl::intercept;
    out = t->im.get();
    return t;
}
void tune(ENetPeer* p) {
    enet_peer_timeout(p, 32, 6000, 12000);
    // ENet's own throttle would randomly drop snapshots on jittery links. The replication budget limits traffic instead.
    enet_peer_throttle_configure(p, 5000, ENET_PEER_PACKET_THROTTLE_SCALE, 0);
}
}  // namespace
int ENET_CALLBACK NetTransport::Impl::intercept(ENetHost* host, ENetEvent*) {
    for (auto* im : registry()) {
        if (im->h != host || !im->self->onRaw) continue;
        im->reply.clear();
        if (!im->self->onRaw(host->receivedData, host->receivedDataLength, im->reply)) return 0;
        if (!im->reply.empty()) {
            ENetBuffer b; b.data = im->reply.data(); b.dataLength = im->reply.size();
            enet_socket_send(host->socket, &host->receivedAddress, &b, 1);
        }
        return 1;
    }
    return 0;
}
std::unique_ptr<NetTransport> NetTransport::listen(uint16_t port, int peers, size_t maxPacket) {
    if (!netInit()) return nullptr;
    ENetAddress a{}; a.host = ENET_HOST_ANY; a.port = port;
    Impl* im;
    auto t = make(enet_host_create(&a, (size_t)peers, 2, 0, 0), maxPacket, im);
    return t;
}
std::unique_ptr<NetTransport> NetTransport::client(size_t maxPacket) {
    if (!netInit()) return nullptr;
    Impl* im;
    return make(enet_host_create(nullptr, 1, 2, 0, 0), maxPacket, im);
}
NetTransport::~NetTransport() {
    if (!im) return;
    std::erase(registry(), im.get());
    if (im->h) enet_host_destroy(im->h);
}
bool NetTransport::connect(const NetAddr& to, uint32_t data) {
    ENetAddress a{}; a.host = to.ip; a.port = to.port;
    ENetPeer* p = enet_host_connect(im->h, &a, 2, data);
    if (p) enet_peer_timeout(p, 32, 6000, 12000);   // the rest of tune() must wait: the handshake compares throttle settings
    return p != nullptr;
}
void NetTransport::service(const std::function<void(Event&)>& on) {
    ENetEvent ev;
    for (int n = 0; n < 4096 && enet_host_service(im->h, &ev, 0) > 0; n++) {
        Event e{Event::CONNECT, (int)(ev.peer - im->h->peers), ev.data, {}, ev.channelID};
        if (ev.type == ENET_EVENT_TYPE_CONNECT) tune(ev.peer);
        else if (ev.type == ENET_EVENT_TYPE_DISCONNECT) e.kind = Event::DISCONNECT;
        else if (ev.type == ENET_EVENT_TYPE_RECEIVE) {
            e.kind = Event::PACKET;
            e.bytes.assign(ev.packet->data, ev.packet->data + ev.packet->dataLength);
            enet_packet_destroy(ev.packet);
        } else break;
        on(e);
    }
}
void NetTransport::send(int peer, bool reliable, const std::vector<uint8_t>& d) {
    ENetPeer* p = im->peer(peer);
    if (!p || p->state != ENET_PEER_STATE_CONNECTED || d.empty()) return;
    ENetPacket* k = enet_packet_create(d.data(), d.size(), reliable ? ENET_PACKET_FLAG_RELIABLE : ENET_PACKET_FLAG_UNSEQUENCED);
    size_t limit = im->h->maximumPacketSize;       // meant for what strangers send us, but ENet applies it to our packets too
    im->h->maximumPacketSize = 32u << 20;
    if (k && enet_peer_send(p, reliable ? 0 : 1, k) < 0) enet_packet_destroy(k);
    im->h->maximumPacketSize = limit;
}
void NetTransport::flush() { enet_host_flush(im->h); }
void NetTransport::disconnect(int peer, uint32_t data, bool later) {
    if (ENetPeer* p = im->peer(peer)) later ? enet_peer_disconnect_later(p, data) : enet_peer_disconnect(p, data);
}
void NetTransport::close(uint32_t data, const std::vector<uint8_t>& farewell) {
    for (int r = 0; r < 4; r++) { for (size_t k = 0; k < im->h->peerCount; k++) send((int)k, false, farewell); flush(); }
    for (size_t k = 0; k < im->h->peerCount; k++)
        if (im->h->peers[k].state != ENET_PEER_STATE_DISCONNECTED) enet_peer_disconnect_now(&im->h->peers[k], data);
    enet_host_flush(im->h);
}
float NetTransport::rtt(int peer) const { ENetPeer* p = im->peer(peer); return p ? (float)p->roundTripTime : 0; }
std::string NetTransport::peerText(int peer) const {
    ENetPeer* p = im->peer(peer);
    return p ? NetAddr{p->address.host, p->address.port}.text() : "";
}

// ------------------------------------------------------------------------------- plain sockets
UdpSocket::~UdpSocket() { close(); }
bool UdpSocket::open(uint16_t port, bool broadcast, uint32_t bindIp) {
    close();
    if (!netInit()) return false;
    ENetSocket k = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
    if (k == ENET_SOCKET_NULL) return false;
    s = (intptr_t)k;
    enet_socket_set_option(k, ENET_SOCKOPT_NONBLOCK, 1);
    enet_socket_set_option(k, ENET_SOCKOPT_RCVBUF, 256 * 1024);
    if (broadcast) enet_socket_set_option(k, ENET_SOCKOPT_BROADCAST, 1);
    ENetAddress a{}; a.host = bindIp ? bindIp : ENET_HOST_ANY; a.port = port;
    if (enet_socket_bind(k, &a) < 0) { close(); return false; }
    return true;
}
void UdpSocket::close() { if (s != NONE) enet_socket_destroy(S(s)); s = NONE; }
static uint16_t portOf(intptr_t s) { ENetAddress a{}; return s != NONE && enet_socket_get_address(S(s), &a) == 0 ? a.port : 0; }
uint16_t UdpSocket::port() const { return portOf(s); }
bool UdpSocket::send(const NetAddr& to, const void* d, size_t n) {
    if (s == NONE) return false;
    ENetAddress a{}; a.host = to.ip; a.port = to.port;
    ENetBuffer b; b.data = const_cast<void*>(d); b.dataLength = n;
    return enet_socket_send(S(s), &a, &b, 1) == (int)n;
}
int UdpSocket::recv(NetAddr& from, void* d, size_t cap, uint32_t ms) {
    if (s == NONE || (ms && !waitFor(s, ENET_SOCKET_WAIT_RECEIVE, ms))) return -1;
    ENetAddress a{};
    ENetBuffer b; b.data = d; b.dataLength = cap;
    int n = enet_socket_receive(S(s), &a, &b, 1);
    if (n <= 0) return -1;
    from = {a.host, a.port};
    return n;
}
TcpSocket::~TcpSocket() { close(); }
void TcpSocket::close() { if (s != NONE) enet_socket_destroy(S(s)); s = NONE; }
uint16_t TcpSocket::port() const { return portOf(s); }
bool TcpSocket::connect(const NetAddr& to, uint32_t ms) {
    close();
    if (!netInit()) return false;
    ENetSocket k = enet_socket_create(ENET_SOCKET_TYPE_STREAM);
    if (k == ENET_SOCKET_NULL) return false;
    s = (intptr_t)k;
    enet_socket_set_option(k, ENET_SOCKOPT_NONBLOCK, 1);
    ENetAddress a{}; a.host = to.ip; a.port = to.port;
    enet_socket_connect(k, &a);   // "in progress" is reported as an error on Windows; writability decides
    int err = 0;
    if (!waitFor(s, ENET_SOCKET_WAIT_SEND, ms) || enet_socket_get_option(k, ENET_SOCKOPT_ERROR, &err) < 0 || err) { close(); return false; }
    return true;
}
bool TcpSocket::listen(uint16_t port, uint32_t bindIp) {
    close();
    if (!netInit()) return false;
    ENetSocket k = enet_socket_create(ENET_SOCKET_TYPE_STREAM);
    if (k == ENET_SOCKET_NULL) return false;
    s = (intptr_t)k;
    ENetAddress a{}; a.host = bindIp ? bindIp : ENET_HOST_ANY; a.port = port;
    if (enet_socket_bind(k, &a) < 0 || enet_socket_listen(k, 4) < 0) { close(); return false; }
    return true;
}
bool TcpSocket::accept(TcpSocket& out, uint32_t ms) {
    if (s == NONE || !waitFor(s, ENET_SOCKET_WAIT_RECEIVE, ms)) return false;
    ENetSocket k = enet_socket_accept(S(s), nullptr);
    if (k == ENET_SOCKET_NULL) return false;
    out.close(); out.s = (intptr_t)k;
    enet_socket_set_option(k, ENET_SOCKOPT_NONBLOCK, 1);
    return true;
}
bool TcpSocket::sendAll(const std::string& d, uint32_t ms) {
    size_t at = 0;
    while (s != NONE && at < d.size()) {
        if (!waitFor(s, ENET_SOCKET_WAIT_SEND, ms)) return false;
        ENetBuffer b; b.data = const_cast<char*>(d.data() + at); b.dataLength = std::min<size_t>(d.size() - at, 1400);
        int n = enet_socket_send(S(s), nullptr, &b, 1);
        if (n < 0) return false;
        at += (size_t)n;
    }
    return s != NONE;
}
int TcpSocket::recv(char* d, size_t cap, uint32_t ms) {
    if (s == NONE || !waitFor(s, ENET_SOCKET_WAIT_RECEIVE, ms)) return -1;
    ENetBuffer b; b.data = d; b.dataLength = cap;
    int n = enet_socket_receive(S(s), nullptr, &b, 1);
    return n > 0 ? n : n == 0 ? 0 : -1;   // readable without data means the other side closed
}

// ------------------------------------------------------------------------------- test relay
struct LossyRelay::Impl {
    struct Client { NetAddr addr; std::unique_ptr<UdpSocket> up; uint64_t bytes = 0; };
    struct Held { double at; size_t client; bool toClient; std::vector<uint8_t> d; };
    UdpSocket front; NetAddr server; std::vector<Client> cl; std::vector<Held> q; uint32_t rng;
    float f() { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f; }
};
LossyRelay::LossyRelay(uint16_t sp, float l, float d, float j, uint32_t seed) : loss(l), delay(d), jitter(j), im(new Impl) {
    im->rng = seed;
    netInit();
    uint32_t lo; parseIp("127.0.0.1", lo);
    im->server = {lo, sp};
    im->front.open(0, false, lo);
}
LossyRelay::~LossyRelay() = default;
uint16_t LossyRelay::port() const { return im->front.port(); }
uint64_t LossyRelay::bytesToClient(size_t n) const { return n < im->cl.size() ? im->cl[n].bytes : 0; }
void LossyRelay::pump(double now) {
    uint8_t buf[2048]; NetAddr from; int n;
    auto hold = [&](size_t c, bool toClient) {
        if (toClient) im->cl[c].bytes += (uint64_t)n + 28;
        if (im->f() < loss) return;
        im->q.push_back({now + delay + jitter * im->f(), c, toClient, {buf, buf + n}});
    };
    while ((n = im->front.recv(from, buf, sizeof buf)) > 0) {
        size_t c = 0;
        while (c < im->cl.size() && !(im->cl[c].addr == from)) c++;
        if (c == im->cl.size()) {
            if (c >= 16) continue;
            im->cl.push_back({from, std::make_unique<UdpSocket>()});
            im->cl[c].up->open(0, false, im->server.ip);
        }
        hold(c, false);
    }
    for (size_t c = 0; c < im->cl.size(); c++) while ((n = im->cl[c].up->recv(from, buf, sizeof buf)) > 0) hold(c, true);
    for (size_t k = 0; k < im->q.size();) {
        auto& h = im->q[k];
        if (h.at > now) { k++; continue; }
        if (h.toClient) im->front.send(im->cl[h.client].addr, h.d.data(), h.d.size());
        else im->cl[h.client].up->send(im->server, h.d.data(), h.d.size());
        im->q.erase(im->q.begin() + (long)k);
    }
}
