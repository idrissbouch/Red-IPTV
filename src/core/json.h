#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace core {

// Minimal DOM-style JSON value. Xtream Codes portals return either an object
// or an array at the top level, and numeric fields are frequently delivered as
// strings, so the accessors below coerce between the two representations.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;

    static Json parse(const std::string& text);
    static std::string escape(const std::string& in);
    static Json makeArray() {
        Json out;
        out.type_ = Type::Array;
        return out;
    }
    static Json makeObject() {
        Json out;
        out.type_ = Type::Object;
        return out;
    }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    size_t size() const { return type_ == Type::Array ? array_.size() : object_.size(); }
    const Json& at(size_t index) const;
    const Json& operator[](const std::string& key) const;
    bool has(const std::string& key) const { return object_.count(key) != 0; }
    std::vector<std::string> keys() const;
    const std::vector<Json>& items() const { return array_; }

    std::string asString(const std::string& fallback = std::string()) const;
    double asNumber(double fallback = 0.0) const;
    int64_t asInt(int64_t fallback = 0) const;
    bool asBool(bool fallback = false) const;

    // Convenience helpers for the string-or-number fields of Xtream payloads.
    std::string str(const std::string& key, const std::string& fallback = std::string()) const {
        return (*this)[key].asString(fallback);
    }
    int64_t num(const std::string& key, int64_t fallback = 0) const {
        return (*this)[key].asInt(fallback);
    }

    void setObject() { type_ = Type::Object; }
    void setString(const std::string& value) {
        type_ = Type::String;
        string_ = value;
    }
    void setNumber(double value) {
        type_ = Type::Number;
        number_ = value;
    }
    void setBool(bool value) {
        type_ = Type::Bool;
        bool_ = value;
    }
    void set(const std::string& key, Json value) {
        type_ = Type::Object;
        object_[key] = std::move(value);
    }
    void push(Json value) {
        type_ = Type::Array;
        array_.push_back(std::move(value));
    }
    std::string dump() const;

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Json> array_;
    std::map<std::string, Json> object_;
};

}  // namespace core
