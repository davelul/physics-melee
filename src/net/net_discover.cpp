#include <algorithm>
#include <random>
#include "net/net.h"
#include "net/net_proto.h"
#include "net/net_socket.h"
#include "net/net_state.h"

struct NetDiscover::Impl {
    struct Seen { LanGame g; uint32_t session; bool loopback; double at; };
    UdpSocket sock; uint16_t port = 0; uint32_t nonce = 0, content = 0; double asked = -10;
    std::vector<Seen> seen;
};
NetDiscover::NetDiscover() : im(std::make_unique<Impl>()) {}
NetDiscover::~NetDiscover() = default;
void NetDiscover::start(uint16_t port) {
    stop();
    im->port = port; im->content = netContentHash(); im->nonce = std::random_device{}();
    im->sock.open(0, true);
}
void NetDiscover::stop() { im->sock.close(); im->seen.clear(); im->asked = -10; }
std::vector<LanGame> NetDiscover::poll() {
    double now = netNow();
    if (!im->sock.isOpen()) return {};
    if (now - im->asked > 1) {
        im->asked = now;
        std::vector<uint8_t> q; ByteWriter w(q); w.u32(LAN_ASK); w.u32(++im->nonce); q.resize(LAN_PACKET);
        // The host answers on the game port. Windows sends the global broadcast out of one adapter only, hence the /24 too.
        uint32_t all, self, probe; parseIp("255.255.255.255", all); parseIp("127.0.0.1", self);
        std::vector<uint32_t> to{all, self};
        for (const char* a : {"8.8.8.8", "192.168.1.1", "10.0.0.1"}) {
            parseIp(a, probe);
            if (uint32_t me = localIpTowards(probe)) { uint8_t b[4]; memcpy(b, &me, 4); b[3] = 255; memcpy(&me, b, 4); if (std::find(to.begin(), to.end(), me) == to.end()) to.push_back(me); }
        }
        for (uint32_t ip : to) im->sock.send({ip, im->port}, q.data(), q.size());
    }
    uint8_t b[256]; NetAddr from; int n;
    for (int k = 0; k < 64 && (n = im->sock.recv(from, b, sizeof b)) > 0; k++) {
        if (n != (int)LAN_PACKET) continue;
        ByteReader r(b, (size_t)n);
        uint32_t magic, nonce, session, content; uint16_t proto, wave; uint8_t players, cap; char name[24];
        r.u32(magic); r.u32(nonce); r.u32(session); r.u16(proto); r.u32(content); r.u8(players); r.u8(cap); r.u16(wave); r.str(name);
        if (!r.ok || magic != LAN_ANSWER || nonce != im->nonce) continue;
        Impl::Seen s;
        s.session = session; s.at = now; s.loopback = from.ipText().rfind("127.", 0) == 0;
        s.g = {name, from.text(), players, cap, wave, proto == NET_PROTOCOL && content == im->content, (float)((now - im->asked) * 1000)};
        auto it = std::find_if(im->seen.begin(), im->seen.end(), [&](auto& o) { return o.session == session; });
        if (it == im->seen.end()) { if (im->seen.size() < 32) im->seen.push_back(s); }
        else if (!s.loopback || it->loopback || now - it->at > 2) *it = s;   // one line per game, with the address others can use
    }
    std::erase_if(im->seen, [&](auto& s) { return now - s.at > 3.5; });
    std::vector<LanGame> out;
    for (auto& s : im->seen) out.push_back(s.g);
    return out;
}
