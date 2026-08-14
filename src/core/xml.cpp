#include "core/xml.h"

#include <cctype>

#include "core/util.h"

namespace core {
namespace {

std::string stripNamespace(const std::string& name) {
    const size_t colon = name.rfind(':');
    return colon == std::string::npos ? name : name.substr(colon + 1);
}

class XmlParser {
public:
    explicit XmlParser(const std::string& text) : text_(text) {}

    bool parse(XmlNode* root) {
        skipProlog();
        return parseElement(root);
    }

private:
    void skipSpace() {
        while (pos_ < text_.size() && isspace(static_cast<unsigned char>(text_[pos_]))) ++pos_;
    }

    void skipProlog() {
        while (true) {
            skipSpace();
            if (text_.compare(pos_, 4, "<!--") == 0) {
                const size_t end = text_.find("-->", pos_);
                if (end == std::string::npos) {
                    pos_ = text_.size();
                    return;
                }
                pos_ = end + 3;
                continue;
            }
            if (text_.compare(pos_, 2, "<?") == 0 || text_.compare(pos_, 2, "<!") == 0) {
                const size_t end = text_.find('>', pos_);
                if (end == std::string::npos) {
                    pos_ = text_.size();
                    return;
                }
                pos_ = end + 1;
                continue;
            }
            return;
        }
    }

    bool parseElement(XmlNode* node) {
        skipProlog();
        if (pos_ >= text_.size() || text_[pos_] != '<' || depth_ > 64) return false;
        ++pos_;  // '<'
        const size_t nameStart = pos_;
        while (pos_ < text_.size() && text_[pos_] != '>' && text_[pos_] != '/' &&
               !isspace(static_cast<unsigned char>(text_[pos_]))) {
            ++pos_;
        }
        node->name = stripNamespace(text_.substr(nameStart, pos_ - nameStart));

        bool selfClosing = false;
        while (pos_ < text_.size()) {
            skipSpace();
            if (pos_ >= text_.size()) return false;
            if (text_[pos_] == '/') {
                selfClosing = true;
                ++pos_;
                continue;
            }
            if (text_[pos_] == '>') {
                ++pos_;
                break;
            }
            const size_t attrStart = pos_;
            while (pos_ < text_.size() && text_[pos_] != '=' && text_[pos_] != '>' &&
                   !isspace(static_cast<unsigned char>(text_[pos_]))) {
                ++pos_;
            }
            const std::string attrName = stripNamespace(text_.substr(attrStart, pos_ - attrStart));
            skipSpace();
            std::string attrValue;
            if (pos_ < text_.size() && text_[pos_] == '=') {
                ++pos_;
                skipSpace();
                if (pos_ < text_.size() && (text_[pos_] == '"' || text_[pos_] == '\'')) {
                    const char quote = text_[pos_++];
                    const size_t valueStart = pos_;
                    while (pos_ < text_.size() && text_[pos_] != quote) ++pos_;
                    attrValue = decodeEntities(text_.substr(valueStart, pos_ - valueStart));
                    if (pos_ < text_.size()) ++pos_;
                }
            }
            if (!attrName.empty()) node->attributes[attrName] = attrValue;
        }
        if (selfClosing) return true;

        std::string text;
        while (pos_ < text_.size()) {
            if (text_.compare(pos_, 9, "<![CDATA[") == 0) {
                const size_t end = text_.find("]]>", pos_);
                if (end == std::string::npos) break;
                text += text_.substr(pos_ + 9, end - pos_ - 9);
                pos_ = end + 3;
                continue;
            }
            if (text_.compare(pos_, 4, "<!--") == 0) {
                const size_t end = text_.find("-->", pos_);
                if (end == std::string::npos) break;
                pos_ = end + 3;
                continue;
            }
            if (text_[pos_] == '<') {
                if (pos_ + 1 < text_.size() && text_[pos_ + 1] == '/') {
                    const size_t end = text_.find('>', pos_);
                    pos_ = end == std::string::npos ? text_.size() : end + 1;
                    break;
                }
                XmlNode child;
                ++depth_;
                const bool ok = parseElement(&child);
                --depth_;
                if (!ok) break;
                node->children.push_back(std::move(child));
                continue;
            }
            const size_t next = text_.find('<', pos_);
            const size_t end = next == std::string::npos ? text_.size() : next;
            text += decodeEntities(text_.substr(pos_, end - pos_));
            pos_ = end;
        }
        node->text = trim(text);
        return true;
    }

    const std::string& text_;
    size_t pos_ = 0;
    int depth_ = 0;
};

}  // namespace

const XmlNode* XmlNode::child(const std::string& name) const {
    for (const XmlNode& node : children) {
        if (node.name == name) return &node;
    }
    return nullptr;
}

std::vector<const XmlNode*> XmlNode::childrenNamed(const std::string& name) const {
    std::vector<const XmlNode*> out;
    for (const XmlNode& node : children) {
        if (node.name == name) out.push_back(&node);
    }
    return out;
}

const XmlNode* XmlNode::find(const std::string& name) const {
    if (this->name == name) return this;
    for (const XmlNode& node : children) {
        const XmlNode* found = node.find(name);
        if (found != nullptr) return found;
    }
    return nullptr;
}

std::vector<const XmlNode*> XmlNode::findAll(const std::string& name) const {
    std::vector<const XmlNode*> out;
    if (this->name == name) out.push_back(this);
    for (const XmlNode& node : children) {
        for (const XmlNode* found : node.findAll(name)) out.push_back(found);
    }
    return out;
}

std::string XmlNode::childText(const std::string& name) const {
    const XmlNode* node = child(name);
    return node == nullptr ? std::string() : node->text;
}

std::string XmlNode::attribute(const std::string& name, const std::string& fallback) const {
    const auto it = attributes.find(name);
    return it == attributes.end() ? fallback : it->second;
}

bool xmlParse(const std::string& text, XmlNode* out) {
    XmlParser parser(text);
    return parser.parse(out);
}

}  // namespace core
