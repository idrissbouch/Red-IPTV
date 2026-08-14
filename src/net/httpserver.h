#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <string>
#include <thread>

namespace net {

struct ServerRequest {
    std::string method;
    std::string path;
    std::map<std::string, std::string> headers;  // lower-cased keys
    std::string body;

    std::string header(const std::string& name) const {
        const auto it = headers.find(name);
        return it == headers.end() ? std::string() : it->second;
    }
};

struct ServerResponse {
    int status = 200;
    std::string contentType = "text/xml; charset=\"utf-8\"";
    std::string body;
    std::map<std::string, std::string> headers;
};

// Single-threaded blocking HTTP/1.1 server used by the DLNA MediaRenderer to
// serve its device description and answer SOAP control requests.
class HttpServer {
public:
    using Handler = std::function<ServerResponse(const ServerRequest&)>;

    ~HttpServer();

    bool start(int port, Handler handler);
    void stop();
    bool running() const { return running_.load(); }
    int port() const { return port_; }

private:
    void serve();
    void handleClient(int client);

    Handler handler_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    int listenFd_ = -1;
    int port_ = 0;
};

// Local address of the console on the LAN, or an empty string when offline.
std::string localIpAddress();

}  // namespace net
