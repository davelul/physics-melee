#pragma once
// Sockets without enet.h/windows.h/raylib types in the interface, so anyone may include this.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct NetAddr {
    uint32_t ip = 0;     // network byte order, as ENet keeps it
    uint16_t port = 0;   // host byte order
    bool operator==(const NetAddr&) const = default;
    std::string ipText() const;
    std::string text() const;
};
bool netInit();                                                   // once per process, thread safe
bool resolveHost(const std::string& host, uint32_t& ip);          // may block on DNS
bool parseIp(const std::string& host, uint32_t& ip);              // dotted quad only, never blocks
bool isPrivateIp(uint32_t ip);                                    // RFC1918, CGNAT, loopback, link-local
uint32_t localIpTowards(uint32_t ip);                             // our address on the route to ip, 0 = no network

// ENet host. Channel 0 is reliable and ordered, channel 1 unreliable: packets may be lost or overtake
// each other, but never arrive twice. (ENet's sequenced mode throws overtaken packets away, which here would be a loss.)
class NetTransport {
public:
    struct Event { enum Kind { CONNECT, DISCONNECT, PACKET } kind; int peer; uint32_t data; std::vector<uint8_t> bytes; int channel; };
    static std::unique_ptr<NetTransport> listen(uint16_t port, int maxPeers, size_t maxPacket);
    static std::unique_ptr<NetTransport> client(size_t maxPacket);
    ~NetTransport();
    bool connect(const NetAddr& to, uint32_t data);               // peer index 0
    void service(const std::function<void(Event&)>& on);          // never blocks
    void send(int peer, bool reliable, const std::vector<uint8_t>& d);
    void flush();
    void disconnect(int peer, uint32_t data, bool afterQueued);   // afterQueued: deliver pending reliable data first
    // Disconnects everyone without waiting for answers; `farewell` goes out four times since any of it may be lost.
    void close(uint32_t data, const std::vector<uint8_t>& farewell);
    float rtt(int peer) const;                                    // ms
    std::string peerText(int peer) const;
#ifdef __EMSCRIPTEN__                                             // net_web.cpp: WebRTC, a room code takes the place of an address
    bool connectRoom(const std::string& code);
    std::string room() const;                                     // the code friends type to get in
    bool roomOpen() const;                                        // friends can find it right now
    std::string problem() const;                                  // Norwegian; why connecting does not work, or empty
#endif
    // Datagrams that are not ENet's (LAN discovery). Return true if consumed; put a reply in `reply` to answer.
    std::function<bool(const uint8_t* d, size_t n, std::vector<uint8_t>& reply)> onRaw;
    struct Impl; std::unique_ptr<Impl> im;
};

class UdpSocket {
public:
    UdpSocket() = default; ~UdpSocket(); UdpSocket(const UdpSocket&) = delete; UdpSocket& operator=(const UdpSocket&) = delete;
    bool open(uint16_t port = 0, bool broadcast = false, uint32_t bindIp = 0);
    void close();
    bool isOpen() const { return s != -1; }
    uint16_t port() const;
    bool send(const NetAddr& to, const void* d, size_t n);
    int recv(NetAddr& from, void* d, size_t cap, uint32_t waitMs = 0);   // bytes, or -1 when nothing arrived
private:
    intptr_t s = -1;
};
class TcpSocket {
public:
    TcpSocket() = default; ~TcpSocket(); TcpSocket(const TcpSocket&) = delete; TcpSocket& operator=(const TcpSocket&) = delete;
    bool connect(const NetAddr& to, uint32_t timeoutMs);
    bool listen(uint16_t port, uint32_t bindIp = 0);
    bool accept(TcpSocket& out, uint32_t waitMs);
    bool sendAll(const std::string& d, uint32_t timeoutMs);
    int recv(char* d, size_t cap, uint32_t waitMs);                      // 0 = closed, -1 = timeout or error
    void close();
    uint16_t port() const;
private:
    intptr_t s = -1;
};

// Test tool: a UDP proxy with loss and latency between clients and a server on this machine.
class LossyRelay {
public:
    LossyRelay(uint16_t serverPort, float loss, float delayMs, float jitterMs, uint32_t seed);
    ~LossyRelay();
    uint16_t port() const;
    void pump(double nowMs);
    uint64_t bytesToClient(size_t n) const;     // including 28 bytes IP/UDP header per datagram; clients in order of contact
    float loss, delay, jitter;
    struct Impl; std::unique_ptr<Impl> im;
};
