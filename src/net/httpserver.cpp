#include "net/httpserver.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "core/log.h"
#include "core/util.h"

namespace net {
namespace {

constexpr size_t kMaxRequestBytes = 256 * 1024;

void setTimeout(int fd, int seconds) {
    timeval tv{};
    tv.tv_sec = seconds;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

bool sendAll(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = write(fd, data.data() + sent, data.size() - sent);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

const char* statusText(int status) {
    switch (status) {
        case 200: return "OK";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        default: return "OK";
    }
}

}  // namespace

std::string localIpAddress() {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return std::string();

    sockaddr_in probe{};
    probe.sin_family = AF_INET;
    probe.sin_port = htons(53);
    probe.sin_addr.s_addr = inet_addr("8.8.8.8");

    std::string address;
    if (connect(fd, reinterpret_cast<sockaddr*>(&probe), sizeof(probe)) == 0) {
        sockaddr_in local{};
        socklen_t len = sizeof(local);
        if (getsockname(fd, reinterpret_cast<sockaddr*>(&local), &len) == 0) {
            char buffer[INET_ADDRSTRLEN] = {};
            if (inet_ntop(AF_INET, &local.sin_addr, buffer, sizeof(buffer)) != nullptr) {
                address = buffer;
            }
        }
    }
    close(fd);
    return address;
}

HttpServer::~HttpServer() { stop(); }

bool HttpServer::start(int port, Handler handler) {
    if (running_.load()) return true;

    listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (listenFd_ < 0) {
        LOGE("httpserver: socket failed: %s", strerror(errno));
        return false;
    }

    int reuse = 1;
    setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (bind(listenFd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        LOGE("httpserver: bind :%d failed: %s", port, strerror(errno));
        close(listenFd_);
        listenFd_ = -1;
        return false;
    }
    if (listen(listenFd_, 8) != 0) {
        LOGE("httpserver: listen failed: %s", strerror(errno));
        close(listenFd_);
        listenFd_ = -1;
        return false;
    }

    port_ = port;
    handler_ = std::move(handler);
    running_.store(true);
    thread_ = std::thread([this] { serve(); });
    LOGI("httpserver: listening on :%d", port);
    return true;
}

void HttpServer::stop() {
    if (!running_.exchange(false)) return;
    // The accept loop polls running_, so let it finish before the listening
    // socket goes away — closing it underneath a blocked accept() is a race.
    if (thread_.joinable()) thread_.join();
    if (listenFd_ >= 0) {
        shutdown(listenFd_, SHUT_RDWR);
        close(listenFd_);
        listenFd_ = -1;
    }
}

void HttpServer::serve() {
    while (running_.load()) {
        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(listenFd_, &readable);
        timeval wait{};
        wait.tv_usec = 500000;
        if (select(listenFd_ + 1, &readable, nullptr, nullptr, &wait) <= 0) continue;

        sockaddr_in client{};
        socklen_t len = sizeof(client);
        const int fd = accept(listenFd_, reinterpret_cast<sockaddr*>(&client), &len);
        if (fd < 0) continue;
        setTimeout(fd, 5);
        handleClient(fd);
        close(fd);
    }
}

void HttpServer::handleClient(int client) {
    std::string raw;
    char buffer[4096];
    size_t headerEnd = std::string::npos;

    while (raw.size() < kMaxRequestBytes) {
        const ssize_t n = read(client, buffer, sizeof(buffer));
        if (n <= 0) break;
        raw.append(buffer, static_cast<size_t>(n));
        headerEnd = raw.find("\r\n\r\n");
        if (headerEnd != std::string::npos) break;
    }
    if (headerEnd == std::string::npos) return;

    ServerRequest request;
    const std::vector<std::string> lines = core::split(raw.substr(0, headerEnd), '\n');
    if (lines.empty()) return;

    const std::vector<std::string> requestLine = core::split(core::trim(lines[0]), ' ');
    if (requestLine.size() < 2) return;
    request.method = requestLine[0];
    request.path = requestLine[1];

    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string line = core::trim(lines[i]);
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        request.headers[core::toLower(core::trim(line.substr(0, colon)))] =
            core::trim(line.substr(colon + 1));
    }

    size_t contentLength = 0;
    const std::string lengthHeader = request.header("content-length");
    if (!lengthHeader.empty()) contentLength = strtoul(lengthHeader.c_str(), nullptr, 10);

    request.body = raw.substr(headerEnd + 4);
    while (request.body.size() < contentLength && request.body.size() < kMaxRequestBytes) {
        const ssize_t n = read(client, buffer, sizeof(buffer));
        if (n <= 0) break;
        request.body.append(buffer, static_cast<size_t>(n));
    }

    ServerResponse response;
    if (handler_) {
        response = handler_(request);
    } else {
        response.status = 500;
    }

    char head[512];
    snprintf(head, sizeof(head),
             "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: "
             "close\r\nServer: Red-IPTV/1.0 UPnP/1.0\r\n",
             response.status, statusText(response.status), response.contentType.c_str(),
             response.body.size());

    std::string out(head);
    for (const auto& header : response.headers) {
        out += header.first + ": " + header.second + "\r\n";
    }
    out += "\r\n";
    out += response.body;
    sendAll(client, out);
}

}  // namespace net
