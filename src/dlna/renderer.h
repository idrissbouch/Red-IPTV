#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

#include "dlna/ssdp.h"
#include "net/httpserver.h"

namespace dlna {

enum class TransportState { Stopped, Playing, PausedPlayback, Transitioning, NoMediaPresent };

// A media item pushed to the console by a control point ("cast to PS4").
struct CastRequest {
    std::string url;
    std::string title;
    std::string mimeType;
    std::string thumbnail;
    bool playImmediately = true;
};

enum class RemoteCommand { Play, Pause, Stop, Seek, Next, Previous, SetVolume, SetMute };

struct RemoteEvent {
    RemoteCommand command = RemoteCommand::Play;
    int64_t argumentMs = 0;   // Seek target
    int volumePercent = 100;  // SetVolume
    bool mute = false;        // SetMute
};

// UPnP AV MediaRenderer implementation: SSDP advertisement plus an HTTP server
// exposing the device description, AVTransport, RenderingControl and
// ConnectionManager services. Playback itself is performed by the app, which
// polls `takeCast`/`takeEvent` and reports progress through `setStatus`.
class MediaRenderer {
public:
    ~MediaRenderer();

    bool start(const std::string& friendlyName, const std::string& uuid, int port);
    void stop();
    bool running() const { return server_.running(); }

    std::string friendlyName() const;
    std::string descriptionUrl() const { return descriptionUrl_; }

    bool takeCast(CastRequest* out);
    bool takeEvent(RemoteEvent* out);

    void setStatus(TransportState state, int64_t positionMs, int64_t durationMs);
    void setVolume(int percent, bool muted);
    TransportState state() const;

private:
    net::ServerResponse handle(const net::ServerRequest& request);
    net::ServerResponse handleControl(const net::ServerRequest& request);
    std::string deviceDescription() const;

    net::HttpServer server_;
    SsdpResponder responder_;
    std::string friendlyName_ = "Red-IPTV (PS4)";
    std::string uuid_;
    std::string descriptionUrl_;
    std::string baseUrl_;

    mutable std::mutex mutex_;
    std::deque<CastRequest> casts_;
    std::deque<RemoteEvent> events_;
    TransportState state_ = TransportState::NoMediaPresent;
    int64_t positionMs_ = 0;
    int64_t durationMs_ = 0;
    int volumePercent_ = 100;
    bool muted_ = false;
    std::string currentUri_;
    std::string currentMetadata_;
    std::string currentTitle_;
};

}  // namespace dlna
