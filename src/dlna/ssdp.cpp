#include "dlna/ssdp.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <set>

#include "core/log.h"
#include "core/util.h"
#include "net/httpserver.h"

namespace dlna {
namespace {

constexpr char kMulticastAddress[] = "239.255.255.250";
constexpr uint16_t kSsdpPort = 1900;

// <netinet/in.h> in the toolchain carries the Linux IP_* option numbers, but the
// console's socket layer is FreeBSD derived: passing 33/35 makes every multicast
// option fail with ENOPROTOOPT, so SSDP never joins 239.255.255.250 and the
// renderer stays invisible to controllers. Use the BSD/Orbis values instead.
constexpr int kIpMulticastIf = 9;
constexpr int kIpMulticastTtl = 10;
constexpr int kIpMulticastLoop = 11;
constexpr int kIpAddMembership = 12;

const char* const kAdvertisedTargets[] = {
    "upnp:rootdevice",
    "urn:schemas-upnp-org:device:MediaRenderer:1",
    "urn:schemas-upnp-org:service:AVTransport:1",
    "urn:schemas-upnp-org:service:RenderingControl:1",
    "urn:schemas-upnp-org:service:ConnectionManager:1",
};

std::string headerValue(const std::string& message, const std::string& name) {
    const std::string lower = core::toLower(message);
    const std::string needle = core::toLower(name) + ":";
    size_t pos = lower.find("\n" + needle);
    if (pos == std::string::npos) {
        if (core::startsWith(lower, needle)) {
            pos = 0;
        } else {
            return std::string();
        }
    } else {
        pos += 1;
    }
    const size_t valueStart = pos + needle.size();
    const size_t lineEnd = message.find('\n', valueStart);
    return core::trim(message.substr(valueStart, lineEnd == std::string::npos
                                                     ? std::string::npos
                                                     : lineEnd - valueStart));
}

sockaddr_in multicastAddress() {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(kSsdpPort);
    addr.sin_addr.s_addr = inet_addr(kMulticastAddress);
    return addr;
}

}  // namespace

std::vector<SsdpDevice> ssdpSearch(const std::string& searchTarget, int timeoutMs) {
    std::vector<SsdpDevice> devices;
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        LOGE("ssdp: socket failed: %s", strerror(errno));
        return devices;
    }

    const unsigned char ttl = 4;
    if (setsockopt(fd, IPPROTO_IP, kIpMulticastTtl, &ttl, sizeof(ttl)) != 0) {
        LOGW("ssdp: multicast ttl failed: %s", strerror(errno));
    }
    const in_addr iface{inet_addr(net::localIpAddress().c_str())};
    if (iface.s_addr != INADDR_NONE) {
        setsockopt(fd, IPPROTO_IP, kIpMulticastIf, &iface, sizeof(iface));
    }
    timeval tv{};
    tv.tv_sec = 1;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    char request[512];
    const int mx = timeoutMs > 3000 ? 3 : 2;
    snprintf(request, sizeof(request),
             "M-SEARCH * HTTP/1.1\r\nHOST: %s:%u\r\nMAN: \"ssdp:discover\"\r\nMX: %d\r\nST: "
             "%s\r\nUSER-AGENT: PlayStation4/1.0 UPnP/1.0 Red-IPTV/1.0\r\n\r\n",
             kMulticastAddress, kSsdpPort, mx, searchTarget.c_str());

    const sockaddr_in target = multicastAddress();
    for (int attempt = 0; attempt < 2; ++attempt) {
        sendto(fd, request, strlen(request), 0, reinterpret_cast<const sockaddr*>(&target),
               sizeof(target));
    }

    std::set<std::string> seen;
    const uint64_t deadline = core::monotonicMs() + static_cast<uint64_t>(timeoutMs);
    char buffer[2048];
    while (core::monotonicMs() < deadline) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(fd, &readable);
        timeval wait{};
        wait.tv_usec = 250000;
        if (select(fd + 1, &readable, nullptr, nullptr, &wait) <= 0) continue;

        sockaddr_in from{};
        socklen_t fromLen = sizeof(from);
        const ssize_t n = recvfrom(fd, buffer, sizeof(buffer) - 1, 0,
                                   reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n <= 0) continue;
        buffer[n] = '\0';

        const std::string message(buffer, static_cast<size_t>(n));
        SsdpDevice device;
        device.location = headerValue(message, "LOCATION");
        device.usn = headerValue(message, "USN");
        device.server = headerValue(message, "SERVER");
        device.searchTarget = headerValue(message, "ST");
        if (device.location.empty()) continue;

        char address[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &from.sin_addr, address, sizeof(address));
        device.address = address;

        const std::string key = device.usn.empty() ? device.location : device.usn;
        if (!seen.insert(key).second) continue;
        devices.push_back(device);
    }

    close(fd);
    LOGI("ssdp: discovered %zu device(s) for %s", devices.size(), searchTarget.c_str());
    return devices;
}

SsdpResponder::~SsdpResponder() { stop(); }

bool SsdpResponder::start(const std::string& uuid, const std::string& descriptionUrl,
                          int cacheSeconds) {
    if (running_.load()) return true;

    uuid_ = uuid;
    descriptionUrl_ = descriptionUrl;
    cacheSeconds_ = cacheSeconds;

    socket_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_ < 0) {
        LOGE("ssdp: responder socket failed: %s", strerror(errno));
        return false;
    }

    const int reuse = 1;
    setsockopt(socket_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    const unsigned char ttl = 4;
    setsockopt(socket_, IPPROTO_IP, kIpMulticastTtl, &ttl, sizeof(ttl));
    const unsigned char loopback = 0;
    setsockopt(socket_, IPPROTO_IP, kIpMulticastLoop, &loopback, sizeof(loopback));

    const in_addr localIface{inet_addr(net::localIpAddress().c_str())};
    if (localIface.s_addr != INADDR_NONE) {
        setsockopt(socket_, IPPROTO_IP, kIpMulticastIf, &localIface, sizeof(localIface));
    }

    sockaddr_in bindAddr{};
    bindAddr.sin_family = AF_INET;
    bindAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    bindAddr.sin_port = htons(kSsdpPort);
    if (bind(socket_, reinterpret_cast<sockaddr*>(&bindAddr), sizeof(bindAddr)) != 0) {
        LOGW("ssdp: bind :1900 failed (%s); renderer will only reply to unicast", strerror(errno));
    }

    // Some firmwares refuse a join on the wildcard interface, so fall back to
    // the console's own address.
    ip_mreq mreq{};
    mreq.imr_multiaddr.s_addr = inet_addr(kMulticastAddress);
    mreq.imr_interface.s_addr = htonl(INADDR_ANY);
    if (setsockopt(socket_, IPPROTO_IP, kIpAddMembership, &mreq, sizeof(mreq)) != 0) {
        mreq.imr_interface = localIface;
        if (localIface.s_addr == INADDR_NONE ||
            setsockopt(socket_, IPPROTO_IP, kIpAddMembership, &mreq, sizeof(mreq)) != 0) {
            LOGW("ssdp: multicast join failed: %s", strerror(errno));
        } else {
            LOGI("ssdp: joined %s on %s", kMulticastAddress, net::localIpAddress().c_str());
        }
    } else {
        LOGI("ssdp: joined %s", kMulticastAddress);
    }

    timeval tv{};
    tv.tv_sec = 1;
    setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    running_.store(true);
    thread_ = std::thread([this] { loop(); });
    LOGI("ssdp: responder advertising %s", descriptionUrl_.c_str());
    return true;
}

void SsdpResponder::stop() {
    if (!running_.exchange(false)) return;
    if (thread_.joinable()) thread_.join();
    sendByeBye();
    if (socket_ >= 0) {
        close(socket_);
        socket_ = -1;
    }
}

void SsdpResponder::loop() {
    sendAlive();
    uint64_t nextAlive = core::monotonicMs() + static_cast<uint64_t>(cacheSeconds_) * 500;

    char buffer[2048];
    while (running_.load()) {
        // select() rather than a bare blocking read: if SO_RCVTIMEO is not
        // honoured, recvfrom would park here and stop() could never join.
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(socket_, &readable);
        timeval wait{};
        wait.tv_usec = 500000;
        if (select(socket_ + 1, &readable, nullptr, nullptr, &wait) <= 0) {
            if (core::monotonicMs() >= nextAlive) {
                sendAlive();
                nextAlive = core::monotonicMs() + static_cast<uint64_t>(cacheSeconds_) * 500;
            }
            continue;
        }

        sockaddr_in from{};
        socklen_t fromLen = sizeof(from);
        const ssize_t n = recvfrom(socket_, buffer, sizeof(buffer) - 1, 0,
                                   reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n > 0) {
            buffer[n] = '\0';
            respond(std::string(buffer, static_cast<size_t>(n)), &from, fromLen);
        }
        if (core::monotonicMs() >= nextAlive) {
            sendAlive();
            nextAlive = core::monotonicMs() + static_cast<uint64_t>(cacheSeconds_) * 500;
        }
    }
}

void SsdpResponder::sendAlive() {
    const sockaddr_in target = multicastAddress();
    for (const char* nt : kAdvertisedTargets) {
        const std::string usn = std::string("uuid:") + uuid_ +
                                (strcmp(nt, "upnp:rootdevice") == 0 ? "::upnp:rootdevice"
                                                                    : std::string("::") + nt);
        char message[1024];
        snprintf(message, sizeof(message),
                 "NOTIFY * HTTP/1.1\r\nHOST: %s:%u\r\nCACHE-CONTROL: max-age=%d\r\nLOCATION: "
                 "%s\r\nNT: %s\r\nNTS: ssdp:alive\r\nSERVER: PlayStation4/1.0 UPnP/1.0 "
                 "Red-IPTV/1.0\r\nUSN: %s\r\n\r\n",
                 kMulticastAddress, kSsdpPort, cacheSeconds_, descriptionUrl_.c_str(), nt,
                 usn.c_str());
        sendto(socket_, message, strlen(message), 0, reinterpret_cast<const sockaddr*>(&target),
               sizeof(target));
    }
}

void SsdpResponder::sendByeBye() {
    if (socket_ < 0) return;
    const sockaddr_in target = multicastAddress();
    for (const char* nt : kAdvertisedTargets) {
        char message[512];
        snprintf(message, sizeof(message),
                 "NOTIFY * HTTP/1.1\r\nHOST: %s:%u\r\nNT: %s\r\nNTS: ssdp:byebye\r\nUSN: "
                 "uuid:%s::%s\r\n\r\n",
                 kMulticastAddress, kSsdpPort, nt, uuid_.c_str(), nt);
        sendto(socket_, message, strlen(message), 0, reinterpret_cast<const sockaddr*>(&target),
               sizeof(target));
    }
}

void SsdpResponder::respond(const std::string& request, const void* addr, size_t addrLen) {
    if (!core::startsWith(request, "M-SEARCH")) return;

    const std::string st = headerValue(request, "ST");
    bool matches = st == "ssdp:all" || st.empty();
    for (const char* nt : kAdvertisedTargets) {
        if (st == nt) matches = true;
    }
    if (st == std::string("uuid:") + uuid_) matches = true;
    if (!matches) return;

    const std::string target = st == "ssdp:all" ? "urn:schemas-upnp-org:device:MediaRenderer:1" : st;
    const std::string usn =
        target == "upnp:rootdevice" ? std::string("uuid:") + uuid_ + "::upnp:rootdevice"
                                    : std::string("uuid:") + uuid_ + "::" + target;

    char message[1024];
    snprintf(message, sizeof(message),
             "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=%d\r\nEXT:\r\nLOCATION: %s\r\nSERVER: "
             "PlayStation4/1.0 UPnP/1.0 Red-IPTV/1.0\r\nST: %s\r\nUSN: %s\r\n\r\n",
             cacheSeconds_, descriptionUrl_.c_str(), target.c_str(), usn.c_str());
    sendto(socket_, message, strlen(message), 0, static_cast<const sockaddr*>(addr),
           static_cast<socklen_t>(addrLen));
}

}  // namespace dlna
