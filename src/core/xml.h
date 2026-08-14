#pragma once

#include <map>
#include <string>
#include <vector>

namespace core {

// Small forgiving XML tree used for UPnP device descriptions, SOAP responses
// and DIDL-Lite metadata. Namespace prefixes are stripped from element names so
// `didl:item` and `item` both match "item".
struct XmlNode {
    std::string name;
    std::string text;
    std::map<std::string, std::string> attributes;
    std::vector<XmlNode> children;

    const XmlNode* child(const std::string& name) const;
    std::vector<const XmlNode*> childrenNamed(const std::string& name) const;
    // Depth-first search for the first descendant with the given name.
    const XmlNode* find(const std::string& name) const;
    std::vector<const XmlNode*> findAll(const std::string& name) const;
    std::string childText(const std::string& name) const;
    std::string attribute(const std::string& name,
                          const std::string& fallback = std::string()) const;
};

bool xmlParse(const std::string& text, XmlNode* out);

}  // namespace core
