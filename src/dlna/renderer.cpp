#include "dlna/renderer.h"

#include <cstdio>
#include <cstdlib>

#include "core/log.h"
#include "core/util.h"
#include "core/xml.h"
#include "dlna/mediaserver.h"

namespace dlna {
namespace {

const char* stateName(TransportState state) {
    switch (state) {
        case TransportState::Playing: return "PLAYING";
        case TransportState::PausedPlayback: return "PAUSED_PLAYBACK";
        case TransportState::Transitioning: return "TRANSITIONING";
        case TransportState::Stopped: return "STOPPED";
        case TransportState::NoMediaPresent: default: return "NO_MEDIA_PRESENT";
    }
}

std::string toHms(int64_t milliseconds) {
    if (milliseconds < 0) milliseconds = 0;
    const int64_t total = milliseconds / 1000;
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%lld:%02lld:%02lld", static_cast<long long>(total / 3600),
             static_cast<long long>((total / 60) % 60), static_cast<long long>(total % 60));
    return buffer;
}

int64_t fromHms(const std::string& text) {
    const std::vector<std::string> parts = core::split(text, ':');
    if (parts.empty()) return 0;
    double seconds = 0;
    for (const std::string& part : parts) seconds = seconds * 60 + atof(part.c_str());
    return static_cast<int64_t>(seconds * 1000);
}

std::string soapResponse(const std::string& action, const std::string& serviceType,
                         const std::string& body) {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
           "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
           action + "Response xmlns:u=\"" + serviceType + "\">" + body + "</u:" + action +
           "Response></s:Body></s:Envelope>";
}

std::string soapFault(int code, const std::string& description) {
    return "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
           "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
           "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><s:Fault>"
           "<faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail>"
           "<UPnPError xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>" +
           std::to_string(code) + "</errorCode><errorDescription>" + core::xmlEscape(description) +
           "</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>";
}

// Minimal AVTransport SCPD; control points only need the action list to drive
// basic playback.
const char kAvTransportScpd[] =
    "<?xml version=\"1.0\"?><scpd xmlns=\"urn:schemas-upnp-org:service-1-0\"><specVersion>"
    "<major>1</major><minor>0</minor></specVersion><actionList>"
    "<action><name>SetAVTransportURI</name><argumentList>"
    "<argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>"
    "<argument><name>CurrentURI</name><direction>in</direction><relatedStateVariable>AVTransportURI</relatedStateVariable></argument>"
    "<argument><name>CurrentURIMetaData</name><direction>in</direction><relatedStateVariable>AVTransportURIMetaData</relatedStateVariable></argument>"
    "</argumentList></action>"
    "<action><name>Play</name><argumentList>"
    "<argument><name>InstanceID</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_InstanceID</relatedStateVariable></argument>"
    "<argument><name>Speed</name><direction>in</direction><relatedStateVariable>TransportPlaySpeed</relatedStateVariable></argument>"
    "</argumentList></action>"
    "<action><name>Pause</name></action><action><name>Stop</name></action>"
    "<action><name>Seek</name></action><action><name>GetTransportInfo</name></action>"
    "<action><name>GetPositionInfo</name></action><action><name>GetMediaInfo</name></action>"
    "<action><name>GetDeviceCapabilities</name></action>"
    "<action><name>GetTransportSettings</name></action></actionList>"
    "<serviceStateTable>"
    "<stateVariable sendEvents=\"yes\"><name>TransportState</name><dataType>string</dataType></stateVariable>"
    "<stateVariable sendEvents=\"no\"><name>AVTransportURI</name><dataType>string</dataType></stateVariable>"
    "<stateVariable sendEvents=\"no\"><name>AVTransportURIMetaData</name><dataType>string</dataType></stateVariable>"
    "<stateVariable sendEvents=\"no\"><name>A_ARG_TYPE_InstanceID</name><dataType>ui4</dataType></stateVariable>"
    "<stateVariable sendEvents=\"no\"><name>TransportPlaySpeed</name><dataType>string</dataType></stateVariable>"
    "</serviceStateTable></scpd>";

const char kRenderingControlScpd[] =
    "<?xml version=\"1.0\"?><scpd xmlns=\"urn:schemas-upnp-org:service-1-0\"><specVersion>"
    "<major>1</major><minor>0</minor></specVersion><actionList>"
    "<action><name>GetVolume</name></action><action><name>SetVolume</name></action>"
    "<action><name>GetMute</name></action><action><name>SetMute</name></action>"
    "</actionList><serviceStateTable>"
    "<stateVariable sendEvents=\"no\"><name>Volume</name><dataType>ui2</dataType></stateVariable>"
    "<stateVariable sendEvents=\"no\"><name>Mute</name><dataType>boolean</dataType></stateVariable>"
    "</serviceStateTable></scpd>";

const char kConnectionManagerScpd[] =
    "<?xml version=\"1.0\"?><scpd xmlns=\"urn:schemas-upnp-org:service-1-0\"><specVersion>"
    "<major>1</major><minor>0</minor></specVersion><actionList>"
    "<action><name>GetProtocolInfo</name></action>"
    "<action><name>GetCurrentConnectionIDs</name></action>"
    "<action><name>GetCurrentConnectionInfo</name></action>"
    "</actionList><serviceStateTable>"
    "<stateVariable sendEvents=\"yes\"><name>SourceProtocolInfo</name><dataType>string</dataType></stateVariable>"
    "<stateVariable sendEvents=\"yes\"><name>SinkProtocolInfo</name><dataType>string</dataType></stateVariable>"
    "</serviceStateTable></scpd>";

const char kSinkProtocolInfo[] =
    "http-get:*:video/mp4:*,http-get:*:video/mpeg:*,http-get:*:video/x-matroska:*,"
    "http-get:*:video/avi:*,http-get:*:video/x-msvideo:*,http-get:*:video/quicktime:*,"
    "http-get:*:video/x-flv:*,http-get:*:video/mp2t:*,http-get:*:application/x-mpegURL:*,"
    "http-get:*:application/vnd.apple.mpegurl:*,http-get:*:audio/mpeg:*,http-get:*:audio/mp4:*,"
    "http-get:*:audio/x-wav:*,http-get:*:audio/flac:*,http-get:*:image/jpeg:*,http-get:*:image/png:*";

}  // namespace

MediaRenderer::~MediaRenderer() { stop(); }

bool MediaRenderer::start(const std::string& friendlyName, const std::string& uuid, int port) {
    if (server_.running()) return true;

    friendlyName_ = friendlyName.empty() ? "Red-IPTV (PS4)" : friendlyName;
    uuid_ = uuid;

    const std::string address = net::localIpAddress();
    if (address.empty()) {
        LOGW("renderer: no LAN address, cast target not started");
        return false;
    }

    if (!server_.start(port, [this](const net::ServerRequest& request) { return handle(request); })) {
        return false;
    }

    baseUrl_ = "http://" + address + ":" + std::to_string(port);
    descriptionUrl_ = baseUrl_ + "/description.xml";
    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_ = TransportState::NoMediaPresent;
    }
    responder_.start(uuid_, descriptionUrl_);
    LOGI("renderer: '%s' available at %s", friendlyName_.c_str(), descriptionUrl_.c_str());
    return true;
}

void MediaRenderer::stop() {
    responder_.stop();
    server_.stop();
}

std::string MediaRenderer::friendlyName() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return friendlyName_;
}

bool MediaRenderer::takeCast(CastRequest* out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (casts_.empty() || out == nullptr) return false;
    *out = casts_.front();
    casts_.pop_front();
    return true;
}

bool MediaRenderer::takeEvent(RemoteEvent* out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (events_.empty() || out == nullptr) return false;
    *out = events_.front();
    events_.pop_front();
    return true;
}

void MediaRenderer::setStatus(TransportState state, int64_t positionMs, int64_t durationMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = state;
    positionMs_ = positionMs;
    durationMs_ = durationMs;
}

void MediaRenderer::setVolume(int percent, bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    volumePercent_ = percent;
    muted_ = muted;
}

TransportState MediaRenderer::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

std::string MediaRenderer::deviceDescription() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::string(
               "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
               "<root xmlns=\"urn:schemas-upnp-org:device-1-0\" "
               "xmlns:dlna=\"urn:schemas-dlna-org:device-1-0\"><specVersion><major>1</major>"
               "<minor>0</minor></specVersion><device>"
               "<deviceType>urn:schemas-upnp-org:device:MediaRenderer:1</deviceType>"
               "<friendlyName>") +
           core::xmlEscape(friendlyName_) +
           "</friendlyName><manufacturer>IDrissx</manufacturer>"
           "<manufacturerURL>https://github.com/idrissbouch</manufacturerURL>"
           "<modelDescription>Red-IPTV media hub for PlayStation 4</modelDescription>"
           "<modelName>Red-IPTV</modelName><modelNumber>1.0</modelNumber>"
           "<dlna:X_DLNADOC xmlns:dlna=\"urn:schemas-dlna-org:device-1-0\">DMR-1.50</dlna:X_DLNADOC>"
           "<UDN>uuid:" +
           uuid_ +
           "</UDN><serviceList>"
           "<service><serviceType>urn:schemas-upnp-org:service:AVTransport:1</serviceType>"
           "<serviceId>urn:upnp-org:serviceId:AVTransport</serviceId>"
           "<SCPDURL>/AVTransport.xml</SCPDURL><controlURL>/control/AVTransport</controlURL>"
           "<eventSubURL>/event/AVTransport</eventSubURL></service>"
           "<service><serviceType>urn:schemas-upnp-org:service:RenderingControl:1</serviceType>"
           "<serviceId>urn:upnp-org:serviceId:RenderingControl</serviceId>"
           "<SCPDURL>/RenderingControl.xml</SCPDURL>"
           "<controlURL>/control/RenderingControl</controlURL>"
           "<eventSubURL>/event/RenderingControl</eventSubURL></service>"
           "<service><serviceType>urn:schemas-upnp-org:service:ConnectionManager:1</serviceType>"
           "<serviceId>urn:upnp-org:serviceId:ConnectionManager</serviceId>"
           "<SCPDURL>/ConnectionManager.xml</SCPDURL>"
           "<controlURL>/control/ConnectionManager</controlURL>"
           "<eventSubURL>/event/ConnectionManager</eventSubURL></service>"
           "</serviceList></device></root>";
}

net::ServerResponse MediaRenderer::handle(const net::ServerRequest& request) {
    net::ServerResponse response;
    const std::string path = request.path.substr(0, request.path.find('?'));

    if (request.method == "SUBSCRIBE" || request.method == "UNSUBSCRIBE") {
        // Eventing is not implemented; accept the subscription so control points
        // fall back to polling instead of treating the renderer as broken.
        response.status = 200;
        response.headers["SID"] = "uuid:" + uuid_ + "-event";
        response.headers["TIMEOUT"] = "Second-1800";
        return response;
    }

    if (path == "/description.xml" || path == "/") {
        response.body = deviceDescription();
        return response;
    }
    if (path == "/AVTransport.xml") {
        response.body = kAvTransportScpd;
        return response;
    }
    if (path == "/RenderingControl.xml") {
        response.body = kRenderingControlScpd;
        return response;
    }
    if (path == "/ConnectionManager.xml") {
        response.body = kConnectionManagerScpd;
        return response;
    }
    if (core::startsWith(path, "/control/")) return handleControl(request);

    response.status = 404;
    response.contentType = "text/plain";
    response.body = "Not found";
    return response;
}

net::ServerResponse MediaRenderer::handleControl(const net::ServerRequest& request) {
    net::ServerResponse response;

    core::XmlNode envelope;
    if (!core::xmlParse(request.body, &envelope)) {
        response.status = 400;
        response.body = soapFault(402, "Invalid Args");
        return response;
    }

    const core::XmlNode* body = envelope.find("Body");
    if (body == nullptr || body->children.empty()) {
        response.status = 400;
        response.body = soapFault(401, "Invalid Action");
        return response;
    }

    const core::XmlNode& action = body->children.front();
    const std::string name = action.name;
    const bool rendering = request.path.find("RenderingControl") != std::string::npos;
    const bool connection = request.path.find("ConnectionManager") != std::string::npos;
    const std::string serviceType =
        rendering ? "urn:schemas-upnp-org:service:RenderingControl:1"
                  : connection ? "urn:schemas-upnp-org:service:ConnectionManager:1"
                               : "urn:schemas-upnp-org:service:AVTransport:1";

    std::lock_guard<std::mutex> lock(mutex_);

    if (name == "SetAVTransportURI" || name == "SetNextAVTransportURI") {
        CastRequest cast;
        cast.url = action.childText("CurrentURI");
        if (cast.url.empty()) cast.url = action.childText("NextURI");
        const std::string metadata = action.childText("CurrentURIMetaData");
        const std::vector<DidlItem> items = parseDidl(metadata);
        if (!items.empty()) {
            cast.title = items.front().title;
            cast.mimeType = items.front().mimeType;
            cast.thumbnail = items.front().thumbnail;
        }
        if (cast.title.empty()) cast.title = core::fileName(cast.url);
        if (cast.url.empty()) {
            response.status = 500;
            response.body = soapFault(714, "Illegal MIME-type");
            return response;
        }
        currentUri_ = cast.url;
        currentMetadata_ = metadata;
        currentTitle_ = cast.title;
        state_ = TransportState::Transitioning;
        casts_.push_back(cast);
        LOGI("renderer: cast request '%s'", cast.title.c_str());
        response.body = soapResponse(name, serviceType, std::string());
        return response;
    }

    if (name == "Play" || name == "Pause" || name == "Stop") {
        RemoteEvent event;
        event.command = name == "Play" ? RemoteCommand::Play
                                       : name == "Pause" ? RemoteCommand::Pause : RemoteCommand::Stop;
        events_.push_back(event);
        response.body = soapResponse(name, serviceType, std::string());
        return response;
    }

    if (name == "Next" || name == "Previous") {
        RemoteEvent event;
        event.command = name == "Next" ? RemoteCommand::Next : RemoteCommand::Previous;
        events_.push_back(event);
        response.body = soapResponse(name, serviceType, std::string());
        return response;
    }

    if (name == "Seek") {
        RemoteEvent event;
        event.command = RemoteCommand::Seek;
        event.argumentMs = fromHms(action.childText("Target"));
        events_.push_back(event);
        response.body = soapResponse(name, serviceType, std::string());
        return response;
    }

    if (name == "GetTransportInfo") {
        response.body = soapResponse(
            name, serviceType,
            std::string("<CurrentTransportState>") + stateName(state_) +
                "</CurrentTransportState><CurrentTransportStatus>OK</CurrentTransportStatus>"
                "<CurrentSpeed>1</CurrentSpeed>");
        return response;
    }

    if (name == "GetPositionInfo") {
        response.body = soapResponse(
            name, serviceType,
            "<Track>1</Track><TrackDuration>" + toHms(durationMs_) + "</TrackDuration>" +
                "<TrackMetaData>" + core::xmlEscape(currentMetadata_) + "</TrackMetaData>" +
                "<TrackURI>" + core::xmlEscape(currentUri_) + "</TrackURI><RelTime>" +
                toHms(positionMs_) + "</RelTime><AbsTime>" + toHms(positionMs_) +
                "</AbsTime><RelCount>2147483647</RelCount><AbsCount>2147483647</AbsCount>");
        return response;
    }

    if (name == "GetMediaInfo") {
        response.body = soapResponse(
            name, serviceType,
            "<NrTracks>1</NrTracks><MediaDuration>" + toHms(durationMs_) + "</MediaDuration>" +
                "<CurrentURI>" + core::xmlEscape(currentUri_) + "</CurrentURI>" +
                "<CurrentURIMetaData>" + core::xmlEscape(currentMetadata_) +
                "</CurrentURIMetaData><NextURI></NextURI><NextURIMetaData></NextURIMetaData>"
                "<PlayMedium>NETWORK</PlayMedium><RecordMedium>NOT_IMPLEMENTED</RecordMedium>"
                "<WriteStatus>NOT_IMPLEMENTED</WriteStatus>");
        return response;
    }

    if (name == "GetDeviceCapabilities") {
        response.body = soapResponse(name, serviceType,
                                     "<PlayMedia>NETWORK,HDD</PlayMedia><RecMedia>NOT_IMPLEMENTED</"
                                     "RecMedia><RecQualityModes>NOT_IMPLEMENTED</RecQualityModes>");
        return response;
    }

    if (name == "GetTransportSettings") {
        response.body = soapResponse(
            name, serviceType,
            "<PlayMode>NORMAL</PlayMode><RecQualityMode>NOT_IMPLEMENTED</RecQualityMode>");
        return response;
    }

    if (name == "GetVolume") {
        response.body =
            soapResponse(name, serviceType,
                         "<CurrentVolume>" + std::to_string(volumePercent_) + "</CurrentVolume>");
        return response;
    }

    if (name == "SetVolume") {
        RemoteEvent event;
        event.command = RemoteCommand::SetVolume;
        event.volumePercent = atoi(action.childText("DesiredVolume").c_str());
        volumePercent_ = event.volumePercent;
        events_.push_back(event);
        response.body = soapResponse(name, serviceType, std::string());
        return response;
    }

    if (name == "GetMute") {
        response.body = soapResponse(name, serviceType,
                                     std::string("<CurrentMute>") + (muted_ ? "1" : "0") +
                                         "</CurrentMute>");
        return response;
    }

    if (name == "SetMute") {
        RemoteEvent event;
        event.command = RemoteCommand::SetMute;
        const std::string desired = action.childText("DesiredMute");
        event.mute = desired == "1" || core::toLower(desired) == "true";
        muted_ = event.mute;
        events_.push_back(event);
        response.body = soapResponse(name, serviceType, std::string());
        return response;
    }

    if (name == "GetProtocolInfo") {
        response.body = soapResponse(name, serviceType,
                                     std::string("<Source></Source><Sink>") + kSinkProtocolInfo +
                                         "</Sink>");
        return response;
    }

    if (name == "GetCurrentConnectionIDs") {
        response.body = soapResponse(name, serviceType, "<ConnectionIDs>0</ConnectionIDs>");
        return response;
    }

    if (name == "GetCurrentConnectionInfo") {
        response.body = soapResponse(
            name, serviceType,
            std::string("<RcsID>0</RcsID><AVTransportID>0</AVTransportID><ProtocolInfo>") +
                "http-get:*:*:*</ProtocolInfo><PeerConnectionManager></PeerConnectionManager>"
                "<PeerConnectionID>-1</PeerConnectionID><Direction>Input</Direction>"
                "<Status>OK</Status>");
        return response;
    }

    response.status = 501;
    response.body = soapFault(401, "Invalid Action");
    return response;
}

}  // namespace dlna
