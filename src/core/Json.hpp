#pragma once

#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace voxrelay {

class Json {
public:
    using Array = std::vector<Json>;
    using Object = std::vector<std::pair<std::string, Json>>;

    enum class Type {
        Null,
        Bool,
        Int,
        Double,
        String,
        Array,
        Object
    };

    Json() : data_(std::monostate{}) {}
    Json(std::nullptr_t) : data_(std::monostate{}) {}
    Json(bool v) : data_(v) {}
    Json(int v) : data_(static_cast<int64_t>(v)) {}
    Json(int64_t v) : data_(v) {}
    Json(uint64_t v) : data_(static_cast<int64_t>(v)) {}
    Json(double v) : data_(v) {}
    Json(const char* v) : data_(std::string(v ? v : "")) {}
    Json(std::string v) : data_(std::move(v)) {}
    Json(Array v) : data_(std::move(v)) {}
    Json(Object v) : data_(std::move(v)) {}

    static Json MakeObject() { return Json(Object{}); }
    static Json MakeArray() { return Json(Array{}); }

    Type GetType() const;
    bool IsNull() const { return std::holds_alternative<std::monostate>(data_); }
    bool IsBool() const { return std::holds_alternative<bool>(data_); }
    bool IsInt() const { return std::holds_alternative<int64_t>(data_); }
    bool IsDouble() const { return std::holds_alternative<double>(data_); }
    bool IsNumber() const { return IsInt() || IsDouble(); }
    bool IsString() const { return std::holds_alternative<std::string>(data_); }
    bool IsArray() const { return std::holds_alternative<Array>(data_); }
    bool IsObject() const { return std::holds_alternative<Object>(data_); }

    bool AsBool(bool def = false) const;
    int64_t AsInt(int64_t def = 0) const;
    double AsDouble(double def = 0.0) const;
    std::string AsString(const std::string& def = "") const;

    const Array& AsArray() const;
    Array& AsArray();
    const Object& AsObject() const;
    Object& AsObject();

    bool Contains(const std::string& key) const;
    const Json& At(const std::string& key) const;
    Json& operator[](const std::string& key);
    const Json& Get(const std::string& key) const;

    void PushBack(Json val);
    size_t Size() const;
    bool Empty() const;

    std::string Dump(int indent = -1, bool useTabs = false) const;
    static Json Parse(const std::string& input);

private:
    std::variant<std::monostate, bool, int64_t, double, std::string, Array, Object> data_;
    void DumpImpl(std::string& out, int indent, int depth, bool useTabs) const;
};

}
