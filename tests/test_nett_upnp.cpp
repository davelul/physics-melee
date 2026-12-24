// A fake home router on loopback: the port must be opened, the public address reported and the port closed again.
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include "net/net_socket.h"
#include "net/net_upnp.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

struct Router {
    UdpSocket ssdp; TcpSocket http; std::atomic<bool> stop{false}; std::thread th;
    std::mutex mx; std::string log; bool onlyPermanent, chunked, garbage; int mapped = 0, removed = 0;
    uint32_t lo = 0;
    Router(bool permanent, bool chunk, bool junk) : onlyPermanent(permanent), chunked(chunk), garbage(junk) {
        netInit(); parseIp("127.0.0.1", lo);
        ssdp.open(0, false, lo); http.listen(0, lo);
        th = std::thread([this] { run(); });
    }
    ~Router() { stop = true; th.join(); }
    void answer(TcpSocket& c, const char* status, const std::string& body) {
        std::string r = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: text/xml\r\n";
        if (chunked) { char n[16]; snprintf(n, sizeof n, "%zx", body.size()); r += "Transfer-Encoding: chunked\r\n\r\n" + std::string(n) + "\r\n" + body + "\r\n0\r\n\r\n"; }
        else r += "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
        c.sendAll(r, 500);
    }
    void run() {
        while (!stop) {
            char b[4096]; NetAddr from; int n = ssdp.recv(from, b, sizeof b, 5);
            if (n > 0) {
                std::string r = garbage ? std::string("HTTP/1.1 200 OK\r\nLOCATION: http://8.8.8.8:80/x.xml\r\n\r\n")
                                        : "HTTP/1.1 200 OK\r\nST: x\r\nLocation: http://127.0.0.1:" + std::to_string(http.port()) + "/igd/desc.xml\r\n\r\n";
                ssdp.send(from, r.data(), r.size());
            }
            TcpSocket c;
            if (!http.accept(c, 5)) continue;
            std::string q;
            for (int k = 0; k < 40; k++) {
                int m = c.recv(b, sizeof b, 50); if (m <= 0) { if (m == 0) break; continue; }
                q.append(b, (size_t)m);
                size_t h = q.find("\r\n\r\n"), l = q.find("Content-Length: ");
                if (h != std::string::npos && (l == std::string::npos || q.size() >= h + 4 + (size_t)atoi(q.c_str() + l + 16))) break;
            }
            if (q.rfind("GET /igd/desc.xml", 0) == 0)
                answer(c, "200 OK", "<root><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType><controlURL>/no</controlURL></service></serviceList>"
                    "<deviceList><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><controlURL>ctl</controlURL></service></serviceList></device></deviceList></device></root>");
            else if (q.rfind("POST /igd/ctl", 0) != 0) answer(c, "404 Not Found", "");
            else if (q.find("#AddPortMapping\"") != std::string::npos) {
                if (onlyPermanent && q.find("<NewLeaseDuration>0<") == std::string::npos) answer(c, "500 Internal Server Error", "<errorCode>725</errorCode>");
                else { std::scoped_lock l(mx); mapped++; log = q; answer(c, "200 OK", "<ok/>"); }
            } else if (q.find("#GetExternalIPAddress\"") != std::string::npos) answer(c, "200 OK", "<a><NewExternalIPAddress>84.208.1.2</NewExternalIPAddress></a>");
            else if (q.find("#DeletePortMapping\"") != std::string::npos) { std::scoped_lock l(mx); removed++; answer(c, "200 OK", "<ok/>"); }
        }
    }
};
int main() {
    for (int mode = 0; mode < 2; mode++) {
        Router r(mode == 1, mode == 1, false);
        {
            UpnpMapping m(27777, "127.0.0.1", r.ssdp.port());
            for (int k = 0; k < 400 && m.externalIp().empty(); k++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            CHECK(m.mapped() && m.externalIp() == "84.208.1.2");
        }
        std::scoped_lock l(r.mx);
        CHECK(r.mapped == 1 && r.removed == 1);
        CHECK(r.log.find("<NewInternalPort>27777<") != std::string::npos && r.log.find("<NewProtocol>UDP<") != std::string::npos && r.log.find("<NewInternalClient>127.0.0.1<") != std::string::npos);
    }
    {   // a router that points somewhere else is ignored, and closing right away does not hang
        Router r(false, false, true);
        auto t0 = std::chrono::steady_clock::now();
        { UpnpMapping m(27777, "127.0.0.1", r.ssdp.port()); std::this_thread::sleep_for(std::chrono::milliseconds(300)); CHECK(!m.mapped()); }
        CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(2));
        CHECK(r.mapped == 0);
    }
    uint32_t ip = 0;
    CHECK(!parseIp("1.2.3", ip) && !parseIp("1.2.3.256", ip) && !parseIp("1.2.3.4.5", ip) && !parseIp("", ip) && parseIp("192.168.0.7", ip) && isPrivateIp(ip));
    CHECK(parseIp("84.208.1.2", ip) && !isPrivateIp(ip) && parseIp("100.64.3.1", ip) && isPrivateIp(ip) && parseIp("172.31.0.1", ip) && isPrivateIp(ip) && parseIp("172.32.0.1", ip) && !isPrivateIp(ip));
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
