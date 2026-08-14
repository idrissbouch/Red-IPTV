#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace dlna {

struct SsdpDevice {
    std::string usn;
    std::string location;
    std::string server;
    std::string searchTarget;
    std::string address;
};

// Sends an M-SEARCH to 239.255.255.250:1900 and collects unicast replies until
// `timeoutMs` elapses. Duplicate USNs are filtered out.
std::vector<SsdpDevice> ssdpSearch(const std::string& searchTarget, int timeoutMs = 3000);

// Announces the console as a UPnP MediaRenderer and answers M-SEARCH requests
// so that phones, TVs and PCs can discover it as a cast target.
class SsdpResponder {
public:
    ~SsdpResponder();

    bool start(const std::string& uuid, const std::string& descriptionUrl, int cacheSeconds = 1800);
    void stop();
    bool running() const { return running_.load(); }

private:
    void loop();
    void sendAlive();
    void sendByeBye();
    void respond(const std::string& request, const void* addr, size_t addrLen);

    std::string uuid_;
    std::string descriptionUrl_;
    int cacheSeconds_ = 1800;
    int socket_ = -1;
    std::thread thread_;
    std::atomic<bool> running_{false};
};

}  // namespace dlna
