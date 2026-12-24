#pragma once
// ENet transport + replication. Implementation files that include enet.h must not include raylib types;
// keep the socket code in net_socket.cpp and the state encoding in net_state.cpp.
#include <memory>
#include <string>
#include "core/state.h"
class Host;

constexpr uint16_t DEFAULT_PORT = 27777;

class NetServer {   // lives next to Host; remote players take free slots
public:
    static std::unique_ptr<NetServer> open(Host& host, uint16_t port, std::string* error);
    ~NetServer();
    void poll();                 // receive inputs/meta -> host
    void send();                 // call after ticks: snapshot (~30 Hz) + reliable events since last call
    std::string describe() const; // local IPs and player count for the lobby UI
    struct Impl; std::unique_ptr<Impl> im;
};
class NetClient {
public:
    static std::unique_ptr<NetClient> connect(const std::string& hostname, uint16_t port, const std::string& name, std::string* error);
    ~NetClient();
    enum Status { CONNECTING, CONNECTED, FAILED, LOST };
    Status status() const;
    void poll(float dt);         // receive + interpolate into state()
    void input(const Intent& in);
    void meta(const MetaCommand& c);
    int slot() const;            // which player am I
    GameState& state();
    float ping() const;
    struct Impl; std::unique_ptr<Impl> im;
};
