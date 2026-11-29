#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace ac {

// Small, dependency-free JSON value. Objects keep keys sorted for deterministic
// serialization; arrays keep insertion order. This is deliberately the only
// JSON implementation in the project so every contract round-trips identically.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json, std::less<>>;

    Json() = default;
    Json(std::nullptr_t) {}
    Json(bool value) : type_(Type::Bool), bool_(value) {}
    Json(int value) : type_(Type::Number), number_(static_cast<double>(value)) {}
    Json(unsigned value) : type_(Type::Number), number_(static_cast<double>(value)) {}
    Json(long long value) : type_(Type::Number), number_(static_cast<double>(value)) {}
    Json(std::size_t value) : type_(Type::Number), number_(static_cast<double>(value)) {}
    Json(double value) : type_(Type::Number), number_(value) {}
    Json(const char* value) : type_(Type::String), string_(value ? value : "") {}
    Json(std::string value) : type_(Type::String), string_(std::move(value)) {}
    Json(Array value) : type_(Type::Array), array_(std::move(value)) {}
    Json(Object value) : type_(Type::Object), object_(std::move(value)) {}

    static Json array() { return Json(Array{}); }
    static Json object() { return Json(Object{}); }

    // Returns a null value on failure and fills *error when supplied.
    static Json parse(std::string_view text, std::string* error = nullptr);

    Type type() const { return type_; }
    bool is_null() const { return type_ == Type::Null; }
    bool is_bool() const { return type_ == Type::Bool; }
    bool is_number() const { return type_ == Type::Number; }
    bool is_string() const { return type_ == Type::String; }
    bool is_array() const { return type_ == Type::Array; }
    bool is_object() const { return type_ == Type::Object; }

    bool as_bool(bool fallback = false) const;
    double as_number(double fallback = 0.0) const;
    long long as_int(long long fallback = 0) const;
    const std::string& as_string() const;

    const Array& elements() const;
    Array& elements();
    const Object& fields() const;
    Object& fields();

    bool contains(std::string_view key) const;
    const Json* find(std::string_view key) const;
    Json* find(std::string_view key);

    // Creates a member (and turns this into an object) when missing.
    Json& operator[](std::string key);
    // Returns a shared null value when the key is absent or this is not an object.
    const Json& operator[](std::string_view key) const;

    std::string get_string(std::string_view key, std::string fallback = "") const;
    double get_number(std::string_view key, double fallback = 0.0) const;
    long long get_int(std::string_view key, long long fallback = 0) const;
    bool get_bool(std::string_view key, bool fallback = false) const;
    Json get_array(std::string_view key) const;
    Json get_object(std::string_view key) const;

    Json& push(Json value);
    std::size_t size() const;
    bool empty() const;

    std::string dump(int indent = -1) const;

    bool operator==(const Json& other) const;
    bool operator!=(const Json& other) const { return !(*this == other); }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    Array array_;
    Object object_;
};

// Escape arbitrary bytes for embedding inside a JSON string literal.
std::string json_escape(std::string_view text);

}  // namespace ac
