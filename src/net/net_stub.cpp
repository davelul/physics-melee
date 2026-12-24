#include "net/net.h"
// SKELETON: replaced by net_socket.cpp / net_state.cpp
struct NetServer::Impl {}; struct NetClient::Impl { GameState st; };
std::unique_ptr<NetServer> NetServer::open(Host&, uint16_t, std::string* e) { if (e) *e = "ikke laget"; return nullptr; }
NetServer::~NetServer() = default; void NetServer::poll() {} void NetServer::send() {} std::string NetServer::describe() const { return ""; }
std::unique_ptr<NetClient> NetClient::connect(const std::string&, uint16_t, const std::string&, std::string* e) { if (e) *e = "ikke laget"; return nullptr; }
NetClient::~NetClient() = default; NetClient::Status NetClient::status() const { return FAILED; } void NetClient::poll(float) {}
void NetClient::input(const Intent&) {} void NetClient::meta(const MetaCommand&) {} int NetClient::slot() const { return 0; }
GameState& NetClient::state() { return im->st; } float NetClient::ping() const { return 0; }
