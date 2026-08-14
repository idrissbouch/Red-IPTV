#include "core/json.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace core {
namespace {

const Json& nullJson() {
    static const Json kNull;
    return kNull;
}

class Parser {
public:
    explicit Parser(const std::string& text) : text_(text) {}

    Json parseValue() {
        skipWhitespace();
        if (pos_ >= text_.size() || depth_ > 64) return Json();
        switch (text_[pos_]) {
            case '{': return parseObject();
            case '[': return parseArray();
            case '"': {
                Json value;
                value.setString(parseString());
                return value;
            }
            case 't':
                if (text_.compare(pos_, 4, "true") == 0) {
                    pos_ += 4;
                    Json value;
                    value.setBool(true);
                    return value;
                }
                break;
            case 'f':
                if (text_.compare(pos_, 5, "false") == 0) {
                    pos_ += 5;
                    Json value;
                    value.setBool(false);
                    return value;
                }
                break;
            case 'n':
                if (text_.compare(pos_, 4, "null") == 0) {
                    pos_ += 4;
                    return Json();
                }
                break;
            default: break;
        }
        return parseNumber();
    }

private:
    void skipWhitespace() {
        while (pos_ < text_.size() &&
               (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\n' || text_[pos_] == '\r')) {
            ++pos_;
        }
    }

    Json parseObject() {
        Json value;
        value.setObject();
        ++pos_;  // '{'
        ++depth_;
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            --depth_;
            return value;
        }
        while (pos_ < text_.size()) {
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != '"') break;
            const std::string key = parseString();
            skipWhitespace();
            if (pos_ < text_.size() && text_[pos_] == ':') ++pos_;
            value.set(key, parseValue());
            skipWhitespace();
            if (pos_ < text_.size() && text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < text_.size() && text_[pos_] == '}') ++pos_;
            break;
        }
        --depth_;
        return value;
    }

    Json parseArray() {
        Json value = Json::makeArray();
        ++pos_;  // '['
        ++depth_;
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            --depth_;
            return value;
        }
        while (pos_ < text_.size()) {
            value.push(parseValue());
            skipWhitespace();
            if (pos_ < text_.size() && text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < text_.size() && text_[pos_] == ']') ++pos_;
            break;
        }
        --depth_;
        return value;
    }

    std::string parseString() {
        std::string out;
        ++pos_;  // opening quote
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') break;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) break;
            const char esc = text_[pos_++];
            switch (esc) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case '/': out.push_back('/'); break;
                case '\\': out.push_back('\\'); break;
                case '"': out.push_back('"'); break;
                case 'u': {
                    if (pos_ + 3 >= text_.size()) break;
                    unsigned cp = static_cast<unsigned>(strtoul(text_.substr(pos_, 4).c_str(), nullptr, 16));
                    pos_ += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 5 < text_.size() && text_[pos_] == '\\' &&
                        text_[pos_ + 1] == 'u') {
                        const unsigned low =
                            static_cast<unsigned>(strtoul(text_.substr(pos_ + 2, 4).c_str(), nullptr, 16));
                        if (low >= 0xDC00 && low <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            pos_ += 6;
                        }
                    }
                    appendUtf8(&out, cp);
                    break;
                }
                default: out.push_back(esc); break;
            }
        }
        return out;
    }

    static void appendUtf8(std::string* out, unsigned cp) {
        if (cp < 0x80) {
            out->push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    Json parseNumber() {
        const size_t start = pos_;
        while (pos_ < text_.size() && (isdigit(static_cast<unsigned char>(text_[pos_])) ||
                                       text_[pos_] == '-' || text_[pos_] == '+' || text_[pos_] == '.' ||
                                       text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
        }
        if (pos_ == start) {
            ++pos_;  // Skip an unexpected character to guarantee progress.
            return Json();
        }
        Json value;
        value.setNumber(atof(text_.substr(start, pos_ - start).c_str()));
        return value;
    }

    const std::string& text_;
    size_t pos_ = 0;
    int depth_ = 0;
};

}  // namespace

Json Json::parse(const std::string& text) {
    Parser parser(text);
    return parser.parseValue();
}

const Json& Json::at(size_t index) const {
    if (type_ != Type::Array || index >= array_.size()) return nullJson();
    return array_[index];
}

const Json& Json::operator[](const std::string& key) const {
    const auto it = object_.find(key);
    if (it == object_.end()) return nullJson();
    return it->second;
}

std::vector<std::string> Json::keys() const {
    std::vector<std::string> out;
    out.reserve(object_.size());
    for (const auto& entry : object_) out.push_back(entry.first);
    return out;
}

std::string Json::asString(const std::string& fallback) const {
    switch (type_) {
        case Type::String: return string_;
        case Type::Number: {
            char buf[32];
            if (number_ == static_cast<double>(static_cast<int64_t>(number_))) {
                snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(number_));
            } else {
                snprintf(buf, sizeof(buf), "%g", number_);
            }
            return buf;
        }
        case Type::Bool: return bool_ ? "true" : "false";
        default: return fallback;
    }
}

double Json::asNumber(double fallback) const {
    switch (type_) {
        case Type::Number: return number_;
        case Type::String: return string_.empty() ? fallback : atof(string_.c_str());
        case Type::Bool: return bool_ ? 1.0 : 0.0;
        default: return fallback;
    }
}

int64_t Json::asInt(int64_t fallback) const {
    if (type_ == Type::Null) return fallback;
    return static_cast<int64_t>(asNumber(static_cast<double>(fallback)));
}

bool Json::asBool(bool fallback) const {
    switch (type_) {
        case Type::Bool: return bool_;
        case Type::Number: return number_ != 0.0;
        case Type::String: return string_ == "true" || string_ == "1";
        default: return fallback;
    }
}

std::string Json::escape(const std::string& in) {
    std::string out;
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

std::string Json::dump() const {
    switch (type_) {
        case Type::Null: return "null";
        case Type::Bool: return bool_ ? "true" : "false";
        case Type::Number: {
            char buf[32];
            if (number_ == static_cast<double>(static_cast<int64_t>(number_))) {
                snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(number_));
            } else {
                snprintf(buf, sizeof(buf), "%.10g", number_);
            }
            return buf;
        }
        case Type::String: return "\"" + escape(string_) + "\"";
        case Type::Array: {
            std::string out = "[";
            for (size_t i = 0; i < array_.size(); ++i) {
                if (i != 0) out += ",";
                out += array_[i].dump();
            }
            return out + "]";
        }
        case Type::Object: {
            std::string out = "{";
            bool first = true;
            for (const auto& entry : object_) {
                if (!first) out += ",";
                first = false;
                out += "\"" + escape(entry.first) + "\":" + entry.second.dump();
            }
            return out + "}";
        }
    }
    return "null";
}

}  // namespace core
