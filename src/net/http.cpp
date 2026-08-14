#include "net/http.h"

#include <cstdlib>
#include <cstring>

#include <orbis/Sysmodule.h>

#include "core/log.h"
#include "net/orbis_http.h"

namespace net {
namespace {

constexpr size_t kNetPoolSize = 16 * 1024;
constexpr size_t kSslPoolSize = 256 * 1024;
constexpr size_t kHttpPoolSize = 256 * 1024;
constexpr size_t kChunkSize = 32 * 1024;
constexpr size_t kMaxBodyBytes = 48u * 1024u * 1024u;

// IPTV portals and DLNA servers frequently present self-signed certificates;
// accept them rather than failing the request.
int32_t acceptAnyCertificate(int32_t, uint32_t, void* const[], int32_t, void*) { return 1; }

struct RequestScope {
    int32_t tpl = 0;
    int32_t conn = 0;
    int32_t req = 0;
    ~RequestScope() {
        if (req > 0) sceHttpDeleteRequest(req);
        if (conn > 0) sceHttpDeleteConnection(conn);
        if (tpl > 0) sceHttpDeleteTemplate(tpl);
    }
};

}  // namespace

HttpClient& HttpClient::instance() {
    static HttpClient client;
    return client;
}

bool HttpClient::init() {
    if (httpCtx_ > 0) return true;

    if (sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET) < 0 ||
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_HTTP) < 0 ||
        sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SSL) < 0) {
        LOGE("http: failed to load net/http/ssl modules");
        return false;
    }

    sceNetInit();
    if (netMemId_ <= 0) {
        const int32_t pool = sceNetPoolCreate("rediptv", kNetPoolSize, 0);
        if (pool < 0) {
            LOGE("http: sceNetPoolCreate failed 0x%08X", pool);
            return false;
        }
        netMemId_ = pool;
    }

    if (sslCtx_ <= 0) {
        const int32_t ssl = sceSslInit(kSslPoolSize);
        if (ssl < 0) {
            LOGE("http: sceSslInit failed 0x%08X", ssl);
            return false;
        }
        sslCtx_ = ssl;
    }

    const int32_t http = sceHttpInit(netMemId_, sslCtx_, kHttpPoolSize);
    if (http < 0) {
        LOGE("http: sceHttpInit failed 0x%08X", http);
        return false;
    }
    httpCtx_ = http;
    LOGI("http: initialised (ctx=%d)", httpCtx_);
    return true;
}

void HttpClient::shutdown() {
    if (httpCtx_ > 0) sceHttpTerm(httpCtx_);
    if (sslCtx_ > 0) sceSslTerm(sslCtx_);
    if (netMemId_ > 0) sceNetPoolDestroy(netMemId_);
    httpCtx_ = sslCtx_ = netMemId_ = 0;
}

HttpResponse HttpClient::get(const std::string& url, const HttpHeaders& headers, int timeoutMs) {
    return request(ORBIS_HTTP_METHOD_GET, url, nullptr, std::string(), headers, timeoutMs, nullptr);
}

HttpResponse HttpClient::post(const std::string& url, const std::string& body,
                              const std::string& contentType, const HttpHeaders& headers,
                              int timeoutMs) {
    return request(ORBIS_HTTP_METHOD_POST, url, &body, contentType, headers, timeoutMs, nullptr);
}

HttpResponse HttpClient::download(const std::string& url,
                                  const std::function<bool(const uint8_t*, size_t)>& sink,
                                  const HttpHeaders& headers, int timeoutMs) {
    return request(ORBIS_HTTP_METHOD_GET, url, nullptr, std::string(), headers, timeoutMs, &sink);
}

HttpResponse HttpClient::request(int method, const std::string& url, const std::string* body,
                                 const std::string& contentType, const HttpHeaders& headers,
                                 int timeoutMs,
                                 const std::function<bool(const uint8_t*, size_t)>* sink) {
    HttpResponse response;
    if (!init()) {
        response.error = "network stack unavailable";
        return response;
    }

    RequestScope scope;
    scope.tpl = sceHttpCreateTemplate(httpCtx_, userAgent_.c_str(), ORBIS_HTTP_VER_1_1, 1);
    if (scope.tpl < 0) {
        response.error = "sceHttpCreateTemplate failed";
        return response;
    }

    const uint32_t timeoutUs = static_cast<uint32_t>(timeoutMs) * 1000u;
    sceHttpSetConnectTimeOut(scope.tpl, timeoutUs);
    sceHttpSetSendTimeOut(scope.tpl, timeoutUs);
    sceHttpSetRecvTimeOut(scope.tpl, timeoutUs);
    sceHttpSetResolveTimeOut(scope.tpl, timeoutUs);
    sceHttpSetAutoRedirect(scope.tpl, 1);
    sceHttpsSetSslCallback(scope.tpl, acceptAnyCertificate, nullptr);
    sceHttpsDisableOption(scope.tpl, kOrbisHttpsFlagServerVerify);
    sceHttpsDisableOption(scope.tpl, kOrbisHttpsFlagServerNameCheck);

    scope.conn = sceHttpCreateConnectionWithURL(scope.tpl, url.c_str(), 0);
    if (scope.conn < 0) {
        response.error = "connection failed";
        return response;
    }

    const uint64_t contentLength = body != nullptr ? body->size() : 0;
    scope.req = sceHttpCreateRequestWithURL(scope.conn, method, url.c_str(), contentLength);
    if (scope.req < 0) {
        response.error = "request creation failed";
        return response;
    }

    if (!contentType.empty()) {
        sceHttpAddRequestHeader(scope.req, "Content-Type", contentType.c_str(),
                                kOrbisHttpHeaderOverwrite);
    }
    for (const auto& header : headers) {
        sceHttpAddRequestHeader(scope.req, header.first.c_str(), header.second.c_str(),
                                kOrbisHttpHeaderOverwrite);
    }

    const int32_t sent =
        sceHttpSendRequest(scope.req, body != nullptr ? body->data() : nullptr,
                           body != nullptr ? body->size() : 0);
    if (sent < 0) {
        response.error = "send failed";
        LOGW("http: send failed for %s (0x%08X)", url.c_str(), sent);
        return response;
    }

    int32_t status = 0;
    if (sceHttpGetStatusCode(scope.req, &status) >= 0) response.status = status;

    std::vector<uint8_t> chunk(kChunkSize);
    while (true) {
        const int32_t read = sceHttpReadData(scope.req, chunk.data(),
                                             static_cast<uint32_t>(chunk.size()));
        if (read < 0) {
            response.error = "read failed";
            break;
        }
        if (read == 0) break;
        if (sink != nullptr) {
            if (!(*sink)(chunk.data(), static_cast<size_t>(read))) break;
        } else {
            if (response.body.size() + static_cast<size_t>(read) > kMaxBodyBytes) {
                response.error = "response too large";
                break;
            }
            response.body.append(reinterpret_cast<const char*>(chunk.data()),
                                 static_cast<size_t>(read));
        }
    }
    return response;
}

}  // namespace net
