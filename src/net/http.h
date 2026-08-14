#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace net {

struct HttpResponse {
    int status = 0;
    std::string body;
    std::string error;
    bool ok() const { return status >= 200 && status < 300; }
};

using HttpHeaders = std::vector<std::pair<std::string, std::string>>;

// Thin wrapper around libSceHttp. Handles both http:// and https:// (certificate
// verification is disabled because IPTV portals routinely use self-signed or
// expired certificates and the console has no way to update its CA bundle).
class HttpClient {
public:
    static HttpClient& instance();

    bool init();
    void shutdown();
    bool ready() const { return httpCtx_ > 0; }

    HttpResponse get(const std::string& url, const HttpHeaders& headers = {},
                     int timeoutMs = 15000);
    HttpResponse post(const std::string& url, const std::string& body,
                      const std::string& contentType, const HttpHeaders& headers = {},
                      int timeoutMs = 15000);

    // Streams a response body through `sink`; returning false from the sink
    // aborts the transfer. Useful for large playlists and artwork.
    HttpResponse download(const std::string& url,
                          const std::function<bool(const uint8_t*, size_t)>& sink,
                          const HttpHeaders& headers = {}, int timeoutMs = 20000);

    void setUserAgent(const std::string& userAgent) { userAgent_ = userAgent; }

private:
    HttpClient() = default;

    HttpResponse request(int method, const std::string& url, const std::string* body,
                         const std::string& contentType, const HttpHeaders& headers, int timeoutMs,
                         const std::function<bool(const uint8_t*, size_t)>* sink);

    int netMemId_ = 0;
    int sslCtx_ = 0;
    int httpCtx_ = 0;
    std::string userAgent_ = "Red-IPTV/1.0 (PlayStation 4)";
};

}  // namespace net
