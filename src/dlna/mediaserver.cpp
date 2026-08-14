#include "dlna/mediaserver.h"

#include <cstdlib>

#include "core/log.h"
#include "core/util.h"
#include "core/xml.h"
#include "dlna/ssdp.h"
#include "net/http.h"

namespace dlna {
namespace {

constexpr char kContentDirectory[] = "urn:schemas-upnp-org:service:ContentDirectory:1";

std::string soapCall(const MediaServer& server, const std::string& action,
                     const std::string& arguments) {
    const std::string envelope =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" +
        action + " xmlns:u=\"" + kContentDirectory + "\">" + arguments + "</u:" + action +
        "></s:Body></s:Envelope>";

    const net::HttpHeaders headers = {
        {"SOAPACTION", std::string("\"") + kContentDirectory + "#" + action + "\""},
        {"Accept", "*/*"},
    };
    const net::HttpResponse response = net::HttpClient::instance().post(
        server.controlUrl, envelope, "text/xml; charset=\"utf-8\"", headers);
    if (!response.ok()) {
        LOGW("dlna: %s failed on %s (status %d %s)", action.c_str(), server.controlUrl.c_str(),
             response.status, response.error.c_str());
        return std::string();
    }
    return response.body;
}

// SOAP responses embed the DIDL document as escaped XML inside <Result>.
std::string resultPayload(const std::string& soapResponse, int* totalMatches) {
    core::XmlNode root;
    if (!core::xmlParse(soapResponse, &root)) return std::string();
    if (totalMatches != nullptr) {
        const core::XmlNode* total = root.find("TotalMatches");
        if (total != nullptr) *totalMatches = atoi(total->text.c_str());
    }
    const core::XmlNode* result = root.find("Result");
    return result == nullptr ? std::string() : result->text;
}

}  // namespace

bool describeMediaServer(const std::string& location, MediaServer* out) {
    if (out == nullptr) return false;
    const net::HttpResponse response = net::HttpClient::instance().get(location);
    if (!response.ok()) return false;

    core::XmlNode root;
    if (!core::xmlParse(response.body, &root)) return false;

    const core::XmlNode* device = root.find("device");
    if (device == nullptr) return false;

    out->location = location;
    out->friendlyName = device->childText("friendlyName");
    out->manufacturer = device->childText("manufacturer");
    out->modelName = device->childText("modelName");
    out->uuid = device->childText("UDN");
    if (out->friendlyName.empty()) out->friendlyName = "Media server";

    const core::XmlNode* base = root.find("URLBase");
    const std::string baseUrl = base != nullptr && !base->text.empty() ? base->text : location;

    for (const core::XmlNode* service : root.findAll("service")) {
        if (service->childText("serviceType") != kContentDirectory) continue;
        out->controlUrl = core::urlResolve(baseUrl, service->childText("controlURL"));
        break;
    }
    return !out->controlUrl.empty();
}

std::vector<MediaServer> discoverMediaServers(int timeoutMs) {
    std::vector<MediaServer> servers;
    const std::vector<SsdpDevice> found =
        ssdpSearch("urn:schemas-upnp-org:device:MediaServer:1", timeoutMs);
    for (const SsdpDevice& device : found) {
        MediaServer server;
        if (!describeMediaServer(device.location, &server)) continue;
        server.address = device.address;
        servers.push_back(server);
    }
    return servers;
}

std::vector<DidlItem> parseDidl(const std::string& xml) {
    std::vector<DidlItem> items;
    core::XmlNode root;
    if (!core::xmlParse(xml, &root)) return items;

    const auto append = [&items](const core::XmlNode* node, bool container) {
        DidlItem item;
        item.isContainer = container;
        item.id = node->attribute("id");
        item.parentId = node->attribute("parentID");
        item.childCount = atoi(node->attribute("childCount", "0").c_str());
        item.title = node->childText("title");
        item.upnpClass = node->childText("class");
        item.thumbnail = node->childText("albumArtURI");

        for (const core::XmlNode& child : node->children) {
            if (child.name != "res" || child.text.empty()) continue;
            const std::string protocolInfo = child.attribute("protocolInfo");
            const std::vector<std::string> parts = core::split(protocolInfo, ':');
            const std::string mime = parts.size() > 2 ? parts[2] : std::string();
            // Prefer the first resource, but upgrade to one that carries a
            // recognisable video/audio mime type.
            if (item.url.empty() || core::startsWith(mime, "video/") ||
                core::startsWith(mime, "audio/")) {
                item.url = child.text;
                item.mimeType = mime;
                item.duration = child.attribute("duration");
                item.size = atoll(child.attribute("size", "0").c_str());
            }
        }
        if (item.title.empty()) item.title = container ? "Folder" : core::fileName(item.url);
        items.push_back(item);
    };

    for (const core::XmlNode* node : root.findAll("container")) append(node, true);
    for (const core::XmlNode* node : root.findAll("item")) append(node, false);
    return items;
}

bool browseServer(const MediaServer& server, const std::string& objectId, int startIndex,
                  int requestedCount, std::vector<DidlItem>* items, int* totalMatches) {
    if (items == nullptr || server.controlUrl.empty()) return false;

    const std::string arguments =
        "<ObjectID>" + core::xmlEscape(objectId.empty() ? "0" : objectId) +
        "</ObjectID><BrowseFlag>BrowseDirectChildren</BrowseFlag><Filter>*</Filter><StartingIndex>" +
        std::to_string(startIndex) + "</StartingIndex><RequestedCount>" +
        std::to_string(requestedCount) + "</RequestedCount><SortCriteria></SortCriteria>";

    const std::string response = soapCall(server, "Browse", arguments);
    if (response.empty()) return false;

    const std::string didl = resultPayload(response, totalMatches);
    if (didl.empty()) return false;

    *items = parseDidl(didl);
    return true;
}

bool searchServer(const MediaServer& server, const std::string& containerId,
                  const std::string& query, std::vector<DidlItem>* items) {
    if (items == nullptr || server.controlUrl.empty() || query.empty()) return false;

    const std::string criteria =
        "(upnp:class derivedfrom \"object.item\") and (dc:title contains \"" + query + "\")";
    const std::string arguments =
        "<ContainerID>" + core::xmlEscape(containerId.empty() ? "0" : containerId) +
        "</ContainerID><SearchCriteria>" + core::xmlEscape(criteria) +
        "</SearchCriteria><Filter>*</Filter><StartingIndex>0</StartingIndex><RequestedCount>200</"
        "RequestedCount><SortCriteria></SortCriteria>";

    const std::string response = soapCall(server, "Search", arguments);
    if (response.empty()) return false;

    const std::string didl = resultPayload(response, nullptr);
    if (didl.empty()) return false;

    *items = parseDidl(didl);
    return true;
}

}  // namespace dlna
