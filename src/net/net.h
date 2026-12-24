#pragma once
// ENet transport + replication. This header is free of socket headers.
//   net_socket  sockets and ENet, no raylib types       net_state   GameState <-> packets, no sockets
//   net_server / net_client / net_discover              net_upnp    opens the router's port in the background
#include <memory>
#include <string>
#include <vector>
#include "core/state.h"
class Host;

constexpr uint16_t DEFAULT_PORT = 27777;

class NetServer {   // lives next to Host; remote players take free slots
public:
    static std::unique_ptr<NetServer> open(Host& host, uint16_t port, std::string* error);
    ~NetServer();                // tells the clients, frees their slots, closes the router port
    void poll();                 // receive inputs/meta -> host
    void send();                 // call after ticks: snapshot (~30 Hz) + reliable events since last call
    std::string describe() const; // local IPs and player count for the lobby UI
    int clients() const;         // remote players that have joined
#ifdef __EMSCRIPTEN__
    std::string room() const;    // room code, empty until friends can use it
#endif
    static bool useUpnp;         // default true; tests turn it off
    struct Impl; std::unique_ptr<Impl> im;
};
class NetClient {
public:
    // hostname: "192.168.1.20", "navn.no" or either with ":port". Names are looked up in the background.
    static std::unique_ptr<NetClient> connect(const std::string& hostname, uint16_t port, const std::string& name, std::string* error);
    ~NetClient();
    enum Status { CONNECTING, CONNECTED, FAILED, LOST };
    Status status() const;       // CONNECTED once the whole game state has arrived
    std::string error() const;   // Norwegian, set when FAILED or LOST
    void poll(float dt);         // receive + interpolate into state()
    void input(const Intent& in);
    void meta(const MetaCommand& c);
    int slot() const;            // which player am I (0 until connected)
    GameState& state();
    float ping() const;          // round trip, ms
    struct Impl; std::unique_ptr<Impl> im;
};

struct LanGame {
    std::string name;            // the host's player name
    std::string address;         // "192.168.1.20:27777", ready for NetClient::connect
    int players = 0, maxPlayers = MAX_PLAYERS, wave = 0;
    bool compatible = true;      // same version and content
    float ping = 0;              // ms
};
class NetDiscover {              // finds games on the local network for the join screen
public:
    NetDiscover(); ~NetDiscover();
    void start(uint16_t port = DEFAULT_PORT);
    void stop();
    std::vector<LanGame> poll(); // call every frame; the games seen during the last seconds
    struct Impl; std::unique_ptr<Impl> im;
};
