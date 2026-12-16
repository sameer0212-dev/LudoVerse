// Json.h - a very small JSON value class (parse + dump) so the project needs no
// external library. Supports null, bool, number, string, array and object.
#ifndef LUDOVERSE_JSON_H
#define LUDOVERSE_JSON_H
#include <string>
#include <vector>
#include <cstdio>
#include <utility>
#include <cstdlib>

class Json {
public:
    enum Type { Null, Bool, Number, String, Array, Object };

private:
    Type type;
    bool boolValue;
    double numberValue;
    std::string stringValue;
    std::vector<Json> items;                           // for arrays
    std::vector<std::pair<std::string, Json>> fields;  // for objects

    // ---------- parser helpers ----------
    static void skipSpaces(const std::string& t, size_t& i) {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\n' || t[i] == '\t' || t[i] == '\r')) i++;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    }

    static bool parseString(const std::string& t, size_t& i, std::string& out) {
        if (i >= t.size() || t[i] != '"') return false;
        i++;
        out.clear();
        while (i < t.size()) {
            char c = t[i++];
            if (c == '"') return true;
            if (c != '\\') { out += c; continue; }
            if (i >= t.size()) return false;
            char e = t[i++];
            switch (e) {
                case '"': out += '"'; break;   case '\\': out += '\\'; break;
                case '/': out += '/'; break;   case 'n': out += '\n'; break;
                case 't': out += '\t'; break;  case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;  case 'f': out += '\f'; break;
                case 'u': {
                    if (i + 4 > t.size()) return false;
                    unsigned cp = 0;
                    for (int k = 0; k < 4; k++) {
                        char h = t[i++]; cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= h - '0';
                        else if (h >= 'a' && h <= 'f') cp |= h - 'a' + 10;
                        else if (h >= 'A' && h <= 'F') cp |= h - 'A' + 10;
                        else return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: return false;
            }
        }
        return false;  // no closing quote
    }

    static bool parseValue(const std::string& t, size_t& i, Json& out, int depth) {
        if (depth > 20) return false;                  // protects against deeply nested input
        skipSpaces(t, i);
        if (i >= t.size()) return false;
        char c = t[i];
        if (c == '{') {
            out = Json::object(); i++; skipSpaces(t, i);
            if (i < t.size() && t[i] == '}') { i++; return true; }
            while (true) {
                skipSpaces(t, i);
                std::string key;
                if (!parseString(t, i, key)) return false;
                skipSpaces(t, i);
                if (i >= t.size() || t[i] != ':') return false;
                i++;
                Json v;
                if (!parseValue(t, i, v, depth + 1)) return false;
                out.set(key, v);
                skipSpaces(t, i);
                if (i < t.size() && t[i] == ',') { i++; continue; }
                if (i < t.size() && t[i] == '}') { i++; return true; }
                return false;
            }
        }
        if (c == '[') {
            out = Json::array(); i++; skipSpaces(t, i);
            if (i < t.size() && t[i] == ']') { i++; return true; }
            while (true) {
                Json v;
                if (!parseValue(t, i, v, depth + 1)) return false;
                out.push(v);
                skipSpaces(t, i);
                if (i < t.size() && t[i] == ',') { i++; continue; }
                if (i < t.size() && t[i] == ']') { i++; return true; }
                return false;
            }
        }
        if (c == '"') { std::string s; if (!parseString(t, i, s)) return false; out = Json(s); return true; }
        if (t.compare(i, 4, "true") == 0) { out = Json(true); i += 4; return true; }
        if (t.compare(i, 5, "false") == 0) { out = Json(false); i += 5; return true; }
        if (t.compare(i, 4, "null") == 0) { out = Json(); i += 4; return true; }
        // number
        size_t start = i;
        if (i < t.size() && (t[i] == '-' || t[i] == '+')) i++;
        while (i < t.size() && ((t[i] >= '0' && t[i] <= '9') || t[i] == '.' || t[i] == 'e' || t[i] == 'E' || t[i] == '-' || t[i] == '+')) i++;
        if (i == start) return false;
        out = Json(atof(t.substr(start, i - start).c_str()));
        return true;
    }

    static void dumpString(const std::string& s, std::string& out) {
        out += '"';
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;  case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;  case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) { char buf[8]; snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
                    else out += (char)c;
            }
        }
        out += '"';
    }

public:
    Json() : type(Null), boolValue(false), numberValue(0) {}
    Json(bool v) : type(Bool), boolValue(v), numberValue(0) {}
    Json(int v) : type(Number), boolValue(false), numberValue(v) {}
    Json(double v) : type(Number), boolValue(false), numberValue(v) {}
    Json(const char* v) : type(String), boolValue(false), numberValue(0), stringValue(v) {}
    Json(const std::string& v) : type(String), boolValue(false), numberValue(0), stringValue(v) {}

    static Json array() { Json j; j.type = Array; return j; }
    static Json object() { Json j; j.type = Object; return j; }

    Type getType() const { return type; }
    bool isObject() const { return type == Object; }
    bool isString() const { return type == String; }

    // ---- building ----
    Json& set(const std::string& key, const Json& value) {
        type = Object;
        for (auto& f : fields) if (f.first == key) { f.second = value; return *this; }
        fields.push_back(std::make_pair(key, value));
        return *this;
    }
    Json& push(const Json& value) { type = Array; items.push_back(value); return *this; }

    // ---- reading (safe: a missing key gives Null/defaults, never a crash) ----
    bool has(const std::string& key) const {
        for (const auto& f : fields) if (f.first == key) return true;
        return false;
    }
    const Json& get(const std::string& key) const {
        static const Json nullJson;
        for (const auto& f : fields) if (f.first == key) return f.second;
        return nullJson;
    }
    size_t size() const { return type == Array ? items.size() : fields.size(); }
    const Json& at(size_t i) const { static const Json nullJson; return i < items.size() ? items[i] : nullJson; }
    std::string asString(const std::string& def = "") const { return type == String ? stringValue : def; }
    int asInt(int def = 0) const { return type == Number ? (int)numberValue : def; }
    bool asBool(bool def = false) const { return type == Bool ? boolValue : def; }

    // ---- text <-> JSON ----
    std::string dump() const {
        std::string out;
        switch (type) {
            case Null: out = "null"; break;
            case Bool: out = boolValue ? "true" : "false"; break;
            case Number: {
                char buf[32];
                if (numberValue == (long long)numberValue) snprintf(buf, sizeof buf, "%lld", (long long)numberValue);
                else snprintf(buf, sizeof buf, "%g", numberValue);
                out = buf; break;
            }
            case String: dumpString(stringValue, out); break;
            case Array:
                out = "[";
                for (size_t i = 0; i < items.size(); i++) { if (i) out += ','; out += items[i].dump(); }
                out += "]"; break;
            case Object:
                out = "{";
                for (size_t i = 0; i < fields.size(); i++) {
                    if (i) out += ',';
                    dumpString(fields[i].first, out); out += ':'; out += fields[i].second.dump();
                }
                out += "}"; break;
        }
        return out;
    }

    // parse: returns false for malformed JSON (the server answers with an ERROR).
    static bool parse(const std::string& text, Json& out) {
        size_t i = 0;
        if (!parseValue(text, i, out, 0)) return false;
        skipSpaces(text, i);
        return i == text.size();
    }
};

#endif
