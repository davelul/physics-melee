#pragma once
// Asks the home router (UPnP IGD) to forward our UDP port while a game is open. Best effort in its own thread: when the
// router says no, nothing else happens. Only talks to private addresses on the local network.
#include <cstdint>
#include <memory>
#include <string>

class UpnpMapping {
public:
    explicit UpnpMapping(uint16_t port, const std::string& ssdpHost = "239.255.255.250", uint16_t ssdpPort = 1900);
    ~UpnpMapping();                      // removes the mapping; at most about 1.5 s
    bool mapped() const;
    std::string externalIp() const;      // empty until mapped, or when the router itself has no public address
    struct Impl; std::unique_ptr<Impl> im;
};
