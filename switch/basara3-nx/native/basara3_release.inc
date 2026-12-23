// What GitHub says about the newest release (the "Update game" screen): a small
// JSON reader, the version compare and the choice of file. Tested on a PC
// (tools/tests/frontend/).
#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace b3release {

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    std::string text;  // string, number, "true"/"false"
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> fields;
    const Json& operator[](const char* name) const {
        static const Json none;
        for (const auto& field : fields) {
            if (field.first == name) {
                return field.second;
            }
        }
        return none;
    }
    std::string str() const { return type == Type::String ? text : std::string(); }
    uint64_t num() const { return type == Type::Number ? std::strtoull(text.c_str(), nullptr, 10) : 0; }
};

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}
    bool parse(Json& out) { return value(out, 0) && (space(), at_ == s_.size()); }

private:
    const std::string& s_;
    size_t at_ = 0;
    void space() {
        while (at_ < s_.size() && (s_[at_] == ' ' || s_[at_] == '\n' || s_[at_] == '\r' || s_[at_] == '\t')) {
            ++at_;
        }
    }
    bool take(char c) {
        space();
        if (at_ < s_.size() && s_[at_] == c) {
            ++at_;
            return true;
        }
        return false;
    }
    bool string(std::string& out) {
        if (!take('"')) {
            return false;
        }
        while (at_ < s_.size()) {
            char c = s_[at_++];
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (at_ >= s_.size()) {
                    return false;
                }
                c = s_[at_++];
                if (c == 'u') {
                    if (at_ + 4 > s_.size()) {
                        return false;
                    }
                    const unsigned long code = std::strtoul(s_.substr(at_, 4).c_str(), nullptr, 16);
                    at_ += 4;
                    out += code < 128 ? static_cast<char>(code) : '?';  // (the screen shows ASCII)
                    continue;
                }
                c = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
            }
            out += c;
        }
        return false;
    }
    bool value(Json& out, int depth) {
        space();
        if (at_ >= s_.size() || depth > 32) {
            return false;
        }
        const char c = s_[at_];
        if (c == '"') {
            out.type = Json::Type::String;
            return string(out.text);
        }
        if (c == '{') {
            ++at_;
            out.type = Json::Type::Object;
            if (take('}')) {
                return true;
            }
            do {
                std::string name;
                Json item;
                if (!string(name) || !take(':') || !value(item, depth + 1)) {
                    return false;
                }
                out.fields.emplace_back(std::move(name), std::move(item));
            } while (take(','));
            return take('}');
        }
        if (c == '[') {
            ++at_;
            out.type = Json::Type::Array;
            if (take(']')) {
                return true;
            }
            do {
                Json item;
                if (!value(item, depth + 1)) {
                    return false;
                }
                out.items.push_back(std::move(item));
            } while (take(','));
            return take(']');
        }
        const size_t start = at_;
        while (at_ < s_.size() && std::string(",}] \n\r\t").find(s_[at_]) == std::string::npos) {
            ++at_;
        }
        out.text = s_.substr(start, at_ - start);
        if (out.text == "null") {
            out.type = Json::Type::Null;
        } else if (out.text == "true" || out.text == "false") {
            out.type = Json::Type::Bool;
        } else {
            out.type = Json::Type::Number;
        }
        return !out.text.empty();
    }
};

// "v0.10.2" -> {0, 10, 2}
inline std::vector<unsigned long> Numbers(const std::string& version) {
    std::vector<unsigned long> out;
    const char* p = version.c_str();
    while (*p != '\0') {
        if (*p >= '0' && *p <= '9') {
            char* end = nullptr;
            out.push_back(std::strtoul(p, &end, 10));
            p = end;
        } else {
            ++p;
        }
    }
    return out;
}

inline bool Newer(const std::string& candidate, const std::string& current) {
    std::vector<unsigned long> a = Numbers(candidate), b = Numbers(current);
    const size_t n = a.size() > b.size() ? a.size() : b.size();
    a.resize(n, 0);
    b.resize(n, 0);
    return a > b;
}

struct Release {
    std::string tag, assetName, assetUrl, sha256;
    uint64_t size = 0;
};

// the newest release's .nro, from GET /repos/{repo}/releases/latest
inline bool Read(const std::string& body, Release& out) {
    Json root;
    if (!Parser(body).parse(root)) {
        return false;
    }
    out.tag = root["tag_name"].str();
    for (const Json& asset : root["assets"].items) {
        const std::string name = asset["name"].str();
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".nro") == 0) {
            out.assetName = name;
            out.assetUrl = asset["url"].str();
            out.size = asset["size"].num();
            const std::string digest = asset["digest"].str();
            if (digest.rfind("sha256:", 0) == 0) {
                out.sha256 = digest.substr(7);
            }
            break;
        }
    }
    return !out.tag.empty();
}

// "name = value" lines; '#' starts a comment
inline std::string Setting(const std::string& file, const std::string& name) {
    size_t at = 0;
    while (at < file.size()) {
        size_t end = file.find('\n', at);
        end = end == std::string::npos ? file.size() : end;
        std::string line = file.substr(at, end - at);
        at = end + 1;
        const size_t equals = line.find('=');
        if (equals == std::string::npos || line[0] == '#') {
            continue;
        }
        const auto trim = [](std::string s) {
            const size_t a = s.find_first_not_of(" \t\r\""), b = s.find_last_not_of(" \t\r\"");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        std::string key = line.substr(0, equals);
        if (key.rfind("\xEF\xBB\xBF", 0) == 0) {
            key.erase(0, 3);  // (Notepad's byte order mark)
        }
        if (trim(key) == name) {
            return trim(line.substr(equals + 1));
        }
    }
    return {};
}

}  // namespace b3release
