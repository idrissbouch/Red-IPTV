#pragma once

// The OpenOrbis SDK ships `orbis/Http.h` and `orbis/Ssl.h` with untyped
// placeholder prototypes (`void sceHttpSetRecvTimeOut();`), which cannot be
// called from C++. The declarations below mirror the documented libSceHttp /
// libSceSsl / libSceNet entry points so the linker resolves the same symbols
// with usable signatures. Do not include <orbis/Http.h> alongside this header.

#include <stddef.h>
#include <stdint.h>

extern "C" {

enum {
    ORBIS_HTTP_METHOD_GET = 0,
    ORBIS_HTTP_METHOD_POST = 1,
    ORBIS_HTTP_METHOD_HEAD = 2,
};

enum { ORBIS_HTTP_VER_1_0 = 1, ORBIS_HTTP_VER_1_1 = 2 };

enum {
    ORBIS_HTTP_CONTENT_LEN_EXIST = 0,
    ORBIS_HTTP_CONTENT_LEN_NOT_FOUND = 1,
    ORBIS_HTTP_CONTENT_LEN_CHUNK_ENC = 2,
};

typedef int32_t (*OrbisHttpsCallbackFn)(int32_t libsslCtxId, uint32_t verifyErr,
                                        void* const sslCert[], int32_t certNum, void* userArg);

int32_t sceNetInit(void);
int32_t sceNetTerm(void);
int32_t sceNetPoolCreate(const char* name, int32_t size, int32_t flags);
int32_t sceNetPoolDestroy(int32_t memId);

int32_t sceSslInit(size_t poolSize);
int32_t sceSslTerm(int32_t sslCtxId);

int32_t sceHttpInit(int32_t netMemId, int32_t sslCtxId, size_t poolSize);
int32_t sceHttpTerm(int32_t httpCtxId);
int32_t sceHttpCreateTemplate(int32_t httpCtxId, const char* userAgent, int32_t httpVer,
                              int32_t autoProxyConf);
int32_t sceHttpDeleteTemplate(int32_t templateId);
int32_t sceHttpCreateConnectionWithURL(int32_t templateId, const char* url, int32_t keepAlive);
int32_t sceHttpDeleteConnection(int32_t connId);
int32_t sceHttpCreateRequestWithURL(int32_t connId, int32_t method, const char* url,
                                    uint64_t contentLength);
int32_t sceHttpDeleteRequest(int32_t reqId);
int32_t sceHttpSendRequest(int32_t reqId, const void* postData, size_t size);
int32_t sceHttpReadData(int32_t reqId, void* data, uint32_t size);
int32_t sceHttpGetStatusCode(int32_t reqId, int32_t* statusCode);
int32_t sceHttpGetResponseContentLength(int32_t reqId, int32_t* type, uint64_t* length);
int32_t sceHttpGetAllResponseHeaders(int32_t reqId, char** header, size_t* headerSize);
int32_t sceHttpAddRequestHeader(int32_t id, const char* name, const char* value, int32_t mode);
int32_t sceHttpSetConnectTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpSetSendTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpSetRecvTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpSetResolveTimeOut(int32_t id, uint32_t usec);
int32_t sceHttpSetAutoRedirect(int32_t id, int32_t enable);
int32_t sceHttpsSetSslCallback(int32_t id, OrbisHttpsCallbackFn callback, void* userArg);
int32_t sceHttpsDisableOption(int32_t id, uint32_t option);

}  // extern "C"

// Header overwrite mode for sceHttpAddRequestHeader.
constexpr int32_t kOrbisHttpHeaderOverwrite = 0;
// Certificate verification flags for sceHttpsDisableOption.
constexpr uint32_t kOrbisHttpsFlagServerVerify = 0x01;
constexpr uint32_t kOrbisHttpsFlagServerNameCheck = 0x04;
