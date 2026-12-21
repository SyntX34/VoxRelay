#include "core/Json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <sstream>

namespace voxrelay {

namespace {

const Json kNullJson{};

void EscapeString(const std::string& s, std::string& out) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

class Parser {
public:
    explicit Parser(const std::string& src) : src_(src), pos_(0) {}

    Json ParseRoot() {
        SkipWhitespace();
        Json val = ParseValue();
        SkipWhitespace();
        if (pos_ != src_.size()) {
            throw std::runtime_error("Unexpected trailing characters in JSON");
        }
        return val;
    }

private:
    const std::string& src_;
    size_t pos_;

    void SkipWhitespace() {
        while (pos_ < src_.size()) {
            char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char Peek() const {
        if (pos_ >= src_.size()) {
            throw std::runtime_error("Unexpected end of JSON input");
        }
        return src_[pos_];
    }

    Json ParseValue() {
        SkipWhitespace();
        char c = Peek();
        if (c == 'n') return ParseNull();
        if (c == 't' || c == 'f') return ParseBool();
        if (c == '"') return Json(ParseString());
        if (c == '[') return ParseArray();
        if (c == '{') return ParseObject();
        if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber();
        throw std::runtime_error(std::string("Unexpected token in JSON: ") + c);
    }

    Json ParseNull() {
        if (src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            return Json(nullptr);
        }
        throw std::runtime_error("Invalid literal in JSON");
    }

    Json ParseBool() {
        if (src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            return Json(true);
        }
        if (src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            return Json(false);
        }
        throw std::runtime_error("Invalid boolean in JSON");
    }

    static void AppendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    uint32_t ParseHex4() {
        if (pos_ + 4 > src_.size()) {
            throw std::runtime_error("Truncated unicode escape in JSON");
        }
        uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            char h = src_[pos_++];
            val <<= 4;
            if (h >= '0' && h <= '9') val |= static_cast<uint32_t>(h - '0');
            else if (h >= 'a' && h <= 'f') val |= static_cast<uint32_t>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') val |= static_cast<uint32_t>(h - 'A' + 10);
            else throw std::runtime_error("Invalid hex digit in unicode escape");
        }
        return val;
    }

    std::string ParseString() {
        if (Peek() != '"') throw std::runtime_error("Expected '\"'");
        ++pos_;
        std::string out;
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (pos_ >= src_.size()) throw std::runtime_error("Unterminated escape");
                char esc = src_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = ParseHex4();
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 2 <= src_.size() &&
                            src_[pos_] == '\\' && src_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            uint32_t low = ParseHex4();
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                        AppendUtf8(out, cp);
                        break;
                    }
                    default:
                        throw std::runtime_error("Invalid escape sequence in JSON");
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("Unterminated string in JSON");
    }

    Json ParseNumber() {
        size_t start = pos_;
        bool isFloat = false;
        if (src_[pos_] == '-') ++pos_;
        while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') ++pos_;
        }
        std::string token = src_.substr(start, pos_ - start);
        if (isFloat) {
            return Json(std::stod(token));
        }
        try {
            return Json(static_cast<int64_t>(std::stoll(token)));
        } catch (...) {
            return Json(std::stod(token));
        }
    }

    Json ParseArray() {
        ++pos_;
        Json::Array arr;
        SkipWhitespace();
        if (Peek() == ']') {
            ++pos_;
            return Json(std::move(arr));
        }
        while (true) {
            arr.push_back(ParseValue());
            SkipWhitespace();
            char c = Peek();
            if (c == ']') {
                ++pos_;
                return Json(std::move(arr));
            }
            if (c != ',') throw std::runtime_error("Expected ',' or ']' in array");
            ++pos_;
        }
    }

    Json ParseObject() {
        ++pos_;
        Json::Object obj;
        SkipWhitespace();
        if (Peek() == '}') {
            ++pos_;
            return Json(std::move(obj));
        }
        while (true) {
            SkipWhitespace();
            std::string key = ParseString();
            SkipWhitespace();
            if (Peek() != ':') throw std::runtime_error("Expected ':' in object");
            ++pos_;
            Json val = ParseValue();
            bool replaced = false;
            for (auto& kv : obj) {
                if (kv.first == key) {
                    kv.second = std::move(val);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                obj.emplace_back(std::move(key), std::move(val));
            }
            SkipWhitespace();
            char c = Peek();
            if (c == '}') {
                ++pos_;
                return Json(std::move(obj));
            }
            if (c != ',') throw std::runtime_error("Expected ',' or '}' in object");
            ++pos_;
        }
    }
};

}

Json::Type Json::GetType() const {
    return static_cast<Type>(data_.index());
}

bool Json::AsBool(bool def) const {
    if (auto* v = std::get_if<bool>(&data_)) return *v;
    if (auto* v = std::get_if<int64_t>(&data_)) return *v != 0;
    return def;
}

int64_t Json::AsInt(int64_t def) const {
    if (auto* v = std::get_if<int64_t>(&data_)) return *v;
    if (auto* v = std::get_if<double>(&data_)) return static_cast<int64_t>(*v);
    if (auto* v = std::get_if<bool>(&data_)) return *v ? 1 : 0;
    return def;
}

double Json::AsDouble(double def) const {
    if (auto* v = std::get_if<double>(&data_)) return *v;
    if (auto* v = std::get_if<int64_t>(&data_)) return static_cast<double>(*v);
    return def;
}

std::string Json::AsString(const std::string& def) const {
    if (auto* v = std::get_if<std::string>(&data_)) return *v;
    return def;
}

const Json::Array& Json::AsArray() const {
    if (auto* v = std::get_if<Array>(&data_)) return *v;
    throw std::runtime_error("Json value is not an array");
}

Json::Array& Json::AsArray() {
    if (auto* v = std::get_if<Array>(&data_)) return *v;
    throw std::runtime_error("Json value is not an array");
}

const Json::Object& Json::AsObject() const {
    if (auto* v = std::get_if<Object>(&data_)) return *v;
    throw std::runtime_error("Json value is not an object");
}

Json::Object& Json::AsObject() {
    if (auto* v = std::get_if<Object>(&data_)) return *v;
    throw std::runtime_error("Json value is not an object");
}

bool Json::Contains(const std::string& key) const {
    if (auto* obj = std::get_if<Object>(&data_)) {
        for (const auto& kv : *obj) {
            if (kv.first == key) return true;
        }
    }
    return false;
}

const Json& Json::At(const std::string& key) const {
    if (auto* obj = std::get_if<Object>(&data_)) {
        for (const auto& kv : *obj) {
            if (kv.first == key) return kv.second;
        }
    }
    throw std::out_of_range("Key not found in Json object: " + key);
}

Json& Json::operator[](const std::string& key) {
    if (IsNull()) {
        data_ = Object{};
    }
    auto& obj = AsObject();
    for (auto& kv : obj) {
        if (kv.first == key) return kv.second;
    }
    obj.emplace_back(key, Json{});
    return obj.back().second;
}

const Json& Json::Get(const std::string& key) const {
    if (auto* obj = std::get_if<Object>(&data_)) {
        for (const auto& kv : *obj) {
            if (kv.first == key) return kv.second;
        }
    }
    return kNullJson;
}

void Json::PushBack(Json val) {
    if (IsNull()) {
        data_ = Array{};
    }
    AsArray().push_back(std::move(val));
}

size_t Json::Size() const {
    if (auto* a = std::get_if<Array>(&data_)) return a->size();
    if (auto* o = std::get_if<Object>(&data_)) return o->size();
    if (auto* s = std::get_if<std::string>(&data_)) return s->size();
    return 0;
}

bool Json::Empty() const {
    return Size() == 0;
}

std::string Json::Dump(int indent, bool useTabs) const {
    std::string out;
    DumpImpl(out, indent, 0, useTabs);
    return out;
}

void Json::DumpImpl(std::string& out, int indent, int depth, bool useTabs) const {
    auto writeIndent = [&](int d) {
        if (indent < 0) return;
        if (useTabs) {
            out.append(static_cast<size_t>(d), '\t');
        } else {
            out.append(static_cast<size_t>(d * indent), ' ');
        }
    };

    if (IsNull()) {
        out += "null";
    } else if (auto* b = std::get_if<bool>(&data_)) {
        out += (*b ? "true" : "false");
    } else if (auto* i = std::get_if<int64_t>(&data_)) {
        out += std::to_string(*i);
    } else if (auto* d = std::get_if<double>(&data_)) {
        if (std::isfinite(*d)) {
            std::ostringstream oss;
            oss << std::setprecision(15) << *d;
            out += oss.str();
        } else {
            out += "null";
        }
    } else if (auto* s = std::get_if<std::string>(&data_)) {
        EscapeString(*s, out);
    } else if (auto* arr = std::get_if<Array>(&data_)) {
        out.push_back('[');
        for (size_t idx = 0; idx < arr->size(); ++idx) {
            if (idx > 0) out.push_back(',');
            if (indent >= 0) {
                out.push_back('\n');
                writeIndent(depth + 1);
            }
            (*arr)[idx].DumpImpl(out, indent, depth + 1, useTabs);
        }
        if (!arr->empty() && indent >= 0) {
            out.push_back('\n');
            writeIndent(depth);
        }
        out.push_back(']');
    } else if (auto* obj = std::get_if<Object>(&data_)) {
        out.push_back('{');
        for (size_t idx = 0; idx < obj->size(); ++idx) {
            if (idx > 0) out.push_back(',');
            if (indent >= 0) {
                out.push_back('\n');
                writeIndent(depth + 1);
            }
            EscapeString((*obj)[idx].first, out);
            out += (indent >= 0 ? ": " : ":");
            (*obj)[idx].second.DumpImpl(out, indent, depth + 1, useTabs);
        }
        if (!obj->empty() && indent >= 0) {
            out.push_back('\n');
            writeIndent(depth);
        }
        out.push_back('}');
    }
}

Json Json::Parse(const std::string& input) {
    Parser parser(input);
    return parser.ParseRoot();
}

}
