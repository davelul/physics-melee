#include "net/net_upnp.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include "net/net_socket.h"

namespace {
using Clock = std::chrono::steady_clock;
constexpr size_t MAX_REPLY = 256 * 1024;
std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return s; }
std::string between(const std::string& s, const std::string& a, const std::string& b, size_t from = 0) {
    size_t p = s.find(a, from); if (p == std::string::npos) return "";
    p += a.size(); size_t e = s.find(b, p);
    return e == std::string::npos ? "" : s.substr(p, e - p);
}
std::string trim(std::string s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
struct Url { NetAddr at; std::string path; };
bool parseUrl(const std::string& u, Url& o) {   // http://a.b.c.d[:port]/path only
    if (lower(u.substr(0, 7)) != "http://" || u.size() > 512) return false;
    size_t slash = u.find('/', 7);
    std::string host = u.substr(7, slash == std::string::npos ? std::string::npos : slash - 7);
    o.path = slash == std::string::npos ? "/" : u.substr(slash);
    int port = 80;
    if (size_t c = host.find(':'); c != std::string::npos) {
        port = 0;
        for (size_t k = c + 1; k < host.size(); k++) { if (host[k] < '0' || host[k] > '9' || port > 65535) return false; port = port * 10 + (host[k] - '0'); }
        host.resize(c);
    }
    if (port < 1 || port > 65535 || !parseIp(host, o.at.ip)) return false;
    o.at.port = (uint16_t)port;
    return std::none_of(o.path.begin(), o.path.end(), [](char c) { return (unsigned char)c <= 32; });
}
std::string unchunk(const std::string& b) {
    std::string o; size_t p = 0;
    while (p < b.size()) {
        size_t n = 0; int digits = 0;
        for (; p < b.size() && digits < 6; p++, digits++) {
            char c = b[p]; int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (v < 0) break;
            n = n * 16 + (size_t)v;
        }
        p = b.find("\r\n", p);
        if (!digits || !n || p == std::string::npos) break;
        p += 2; o += b.substr(p, n); p += n + 2;
    }
    return o;
}
}  // namespace

struct UpnpMapping::Impl {
    uint16_t port; std::string ssdpHost; uint16_t ssdpPort;
    std::atomic<bool> stop{false}, mapped{false};
    mutable std::mutex mx; std::condition_variable cv; std::string external;
    std::thread th;
    Url control; std::string service, myIp;

    bool http(const NetAddr& to, const std::string& request, int& status, std::string& body, int ms, bool evenIfStopping) {
        auto until = Clock::now() + std::chrono::milliseconds(ms);
        auto left = [&] { return (int)std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count(); };
        TcpSocket s;
        if (!s.connect(to, (uint32_t)std::min(ms, 1000)) || !s.sendAll(request, 500)) return false;
        std::string all; char b[2048]; size_t head = std::string::npos, want = std::string::npos; bool chunked = false;
        while (left() > 0 && all.size() < MAX_REPLY && (evenIfStopping || !stop)) {
            int n = s.recv(b, sizeof b, (uint32_t)std::min(100, std::max(1, left())));
            if (n == 0) break;
            if (n < 0) continue;
            all.append(b, (size_t)n);
            if (head == std::string::npos && (head = all.find("\r\n\r\n")) != std::string::npos) {
                std::string h = lower(all.substr(0, head + 2));
                chunked = h.find("transfer-encoding: chunked") != std::string::npos;
                std::string len = trim(between(h, "content-length:", "\r\n"));
                if (!chunked && !len.empty() && len.size() < 8 && std::all_of(len.begin(), len.end(), [](char c) { return c >= '0' && c <= '9'; })) want = (size_t)std::stoul(len);
            }
            if (head != std::string::npos && ((want != std::string::npos && all.size() >= head + 4 + want) || (chunked && all.find("\r\n0\r\n\r\n", head) != std::string::npos))) break;
        }
        if (head == std::string::npos || all.compare(0, 5, "HTTP/") != 0) return false;
        size_t sp = all.find(' ');
        status = 0;
        for (size_t k = sp + 1; k < sp + 4 && k < all.size(); k++) if (all[k] >= '0' && all[k] <= '9') status = status * 10 + (all[k] - '0');
        body = all.substr(head + 4);
        if (chunked) body = unchunk(body);
        return true;
    }
    bool soap(const std::string& action, const std::string& args, std::string& body, bool closing = false) {
        std::string x = "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
            "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action + " xmlns:u=\"" + service + "\">" + args + "</u:" + action + "></s:Body></s:Envelope>\r\n";
        std::string r = "POST " + control.path + " HTTP/1.1\r\nHost: " + control.at.text() + "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
            "SOAPAction: \"" + service + "#" + action + "\"\r\nConnection: close\r\nContent-Length: " + std::to_string(x.size()) + "\r\n\r\n" + x;
        int status = 0;
        return http(control.at, r, status, body, closing ? 1200 : 4000, closing) && status == 200;
    }
    std::string portArgs() const { return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(port) + "</NewExternalPort><NewProtocol>UDP</NewProtocol>"; }

    bool describe(const std::string& location, uint32_t answeredFrom) {
        Url u; int status = 0; std::string xml;
        if (!parseUrl(location, u) || u.at.ip != answeredFrom || !isPrivateIp(u.at.ip)) return false;
        if (!http(u.at, "GET " + u.path + " HTTP/1.1\r\nHost: " + u.at.text() + "\r\nConnection: close\r\n\r\n", status, xml, 3000, false) || status != 200) return false;
        for (size_t p = 0; (p = xml.find("<service>", p)) != std::string::npos; p++) {
            std::string sv = xml.substr(p, std::min<size_t>(xml.find("</service>", p), xml.size()) - p);
            std::string type = trim(between(sv, "<serviceType>", "</serviceType>")), url = trim(between(sv, "<controlURL>", "</controlURL>"));
            if (type != "urn:schemas-upnp-org:service:WANIPConnection:1" && type != "urn:schemas-upnp-org:service:WANIPConnection:2" &&
                type != "urn:schemas-upnp-org:service:WANPPPConnection:1") continue;
            if (url.empty()) continue;
            if (lower(url.substr(0, 7)) != "http://") {
                std::string base = "http://" + u.at.text();
                url = url[0] == '/' ? base + url : base + u.path.substr(0, u.path.rfind('/') + 1) + url;
            }
            Url c;
            if (!parseUrl(url, c) || c.at.ip != u.at.ip) continue;
            control = c; service = type;
            return true;
        }
        return false;
    }
    bool discover() {
        UdpSocket s; NetAddr to; to.port = ssdpPort;
        if (!parseIp(ssdpHost, to.ip) || !s.open()) return false;
        std::vector<std::string> tried;
        for (int round = 0; round < 3 && !stop; round++) {
            for (const char* st : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
                std::string q = "M-SEARCH * HTTP/1.1\r\nHOST: " + to.text() + "\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: " + st + "\r\n\r\n";
                s.send(to, q.data(), q.size());
            }
            for (auto end = Clock::now() + std::chrono::milliseconds(1500); Clock::now() < end && !stop;) {
                char b[2048]; NetAddr from; int n = s.recv(from, b, sizeof b, 100);
                if (n <= 0) continue;
                std::string r(b, (size_t)n), low = lower(r);
                size_t p = low.find("\r\nlocation:");
                if (p == std::string::npos) continue;
                std::string loc = trim(r.substr(p + 11, r.find("\r\n", p + 2) - p - 11));
                if (tried.size() > 8 || std::find(tried.begin(), tried.end(), loc) != tried.end()) continue;
                tried.push_back(loc);
                if (describe(loc, from.ip)) return true;
            }
        }
        return false;
    }
    bool add() {
        std::string body;
        for (const char* lease : {"7200", "0"}) {   // some routers only know permanent mappings
            if (stop) return false;
            if (soap("AddPortMapping", portArgs() + "<NewInternalPort>" + std::to_string(port) + "</NewInternalPort><NewInternalClient>" + myIp +
                     "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>ROEDSNITT</NewPortMappingDescription><NewLeaseDuration>" + lease + "</NewLeaseDuration>", body)) return true;
        }
        return false;
    }
    void run() {
        if (!discover()) return;
        uint32_t me = localIpTowards(control.at.ip), ip;
        if (!me) return;
        myIp = NetAddr{me, 0}.ipText();
        if (!add()) return;
        mapped = true;
        std::string body;
        if (soap("GetExternalIPAddress", "", body)) {
            std::string e = trim(between(body, "<NewExternalIPAddress>", "</NewExternalIPAddress>"));
            if (parseIp(e, ip) && !isPrivateIp(ip)) { std::scoped_lock l(mx); external = e; }
        }
        std::unique_lock l(mx);
        while (!stop) {
            if (cv.wait_for(l, std::chrono::minutes(50), [&] { return stop.load(); })) break;
            l.unlock(); add(); l.lock();
        }
        l.unlock();
        soap("DeletePortMapping", portArgs(), body, true);
    }
};
UpnpMapping::UpnpMapping(uint16_t port, const std::string& host, uint16_t sp) : im(std::make_unique<Impl>()) {
    im->port = port; im->ssdpHost = host; im->ssdpPort = sp;
    im->th = std::thread([p = im.get()] { p->run(); });
}
UpnpMapping::~UpnpMapping() {
    { std::scoped_lock l(im->mx); im->stop = true; }
    im->cv.notify_all();
    im->th.join();
}
bool UpnpMapping::mapped() const { return im->mapped; }
std::string UpnpMapping::externalIp() const { std::scoped_lock l(im->mx); return im->external; }
