#include "ac/json.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <sstream>

namespace ac {
namespace {

const Json& null_json() {
    static const Json value;
    return value;
}

void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string format_number(double value) {
    if (!std::isfinite(value)) return "null";
    if (value == 0.0) return "0";
    const double integral = std::floor(value);
    if (integral == value && std::fabs(value) <= 9.0e15) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(value));
        return buffer;
    }
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.17g", value);
    return buffer;
}

class Parser {
public:
    Parser(std::string_view text, std::string* error) : text_(text), error_(error) {}

    Json parse() {
        // Skip a UTF-8 BOM if present.
        if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB &&
            static_cast<unsigned char>(text_[2]) == 0xBF) {
            pos_ = 3;
        }
        skip_ws();
        Json value = parse_value(0);
        skip_ws();
        if (ok_ && pos_ != text_.size()) fail("trailing characters after JSON value");
        return ok_ ? value : Json();
    }

private:
    void fail(const std::string& message) {
        if (!ok_) return;
        ok_ = false;
        if (error_) {
            std::size_t line = 1;
            std::size_t column = 1;
            for (std::size_t i = 0; i < pos_ && i < text_.size(); ++i) {
                if (text_[i] == '\n') {
                    ++line;
                    column = 1;
                } else {
                    ++column;
                }
            }
            std::ostringstream out;
            out << "line " << line << ", column " << column << ": " << message;
            *error_ = out.str();
        }
    }

    bool eof() const { return pos_ >= text_.size(); }
    char peek() const { return eof() ? '\0' : text_[pos_]; }
    char take() { return eof() ? '\0' : text_[pos_++]; }

    void skip_ws() {
        while (!eof()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool consume(char expected) {
        if (peek() == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    Json parse_value(int depth) {
        if (depth > 256) {
            fail("maximum nesting depth exceeded");
            return Json();
        }
        skip_ws();
        if (eof()) {
            fail("unexpected end of input");
            return Json();
        }
        char c = peek();
        if (c == '{') return parse_object(depth + 1);
        if (c == '[') return parse_array(depth + 1);
        if (c == '"') return Json(parse_string());
        if (c == 't') return parse_literal("true", Json(true));
        if (c == 'f') return parse_literal("false", Json(false));
        if (c == 'n') return parse_literal("null", Json());
        if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
        fail("unexpected character while parsing value");
        return Json();
    }

    Json parse_literal(std::string_view literal, Json value) {
        if (text_.substr(pos_, literal.size()) != literal) {
            fail("invalid literal");
            return Json();
        }
        pos_ += literal.size();
        return value;
    }

    Json parse_object(int depth) {
        consume('{');
        Json::Object object;
        skip_ws();
        if (consume('}')) return Json(std::move(object));
        while (ok_) {
            skip_ws();
            if (peek() != '"') {
                fail("expected object key string");
                return Json();
            }
            std::string key = parse_string();
            if (!ok_) return Json();
            skip_ws();
            if (!consume(':')) {
                fail("expected ':' after object key");
                return Json();
            }
            Json value = parse_value(depth);
            if (!ok_) return Json();
            object[key] = std::move(value);
            skip_ws();
            if (consume('}')) break;
            if (!consume(',')) {
                fail("expected ',' or '}' in object");
                return Json();
            }
        }
        return Json(std::move(object));
    }

    Json parse_array(int depth) {
        consume('[');
        Json::Array array;
        skip_ws();
        if (consume(']')) return Json(std::move(array));
        while (ok_) {
            array.push_back(parse_value(depth));
            if (!ok_) return Json();
            skip_ws();
            if (consume(']')) break;
            if (!consume(',')) {
                fail("expected ',' or ']' in array");
                return Json();
            }
        }
        return Json(std::move(array));
    }

    std::string parse_string() {
        consume('"');
        std::string out;
        while (ok_) {
            if (eof()) {
                fail("unterminated string");
                return {};
            }
            unsigned char c = static_cast<unsigned char>(take());
            if (c == '"') return out;
            if (c == '\\') {
                if (eof()) {
                    fail("unterminated escape");
                    return {};
                }
                char esc = take();
                switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = parse_hex4();
                    if (!ok_) return {};
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        // Surrogate pair.
                        if (pos_ + 1 < text_.size() && text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            std::uint32_t low = parse_hex4();
                            if (!ok_) return {};
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            } else {
                                append_utf8(out, 0xFFFD);
                                cp = low;
                            }
                        } else {
                            cp = 0xFFFD;
                        }
                    }
                    append_utf8(out, cp);
                    break;
                }
                default:
                    fail("invalid escape sequence");
                    return {};
                }
            } else if (c < 0x20) {
                fail("unescaped control character in string");
                return {};
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        return {};
    }

    std::uint32_t parse_hex4() {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            if (eof()) {
                fail("truncated \\u escape");
                return 0;
            }
            char c = take();
            value <<= 4;
            if (c >= '0' && c <= '9') value += static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value += static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value += static_cast<std::uint32_t>(c - 'A' + 10);
            else {
                fail("invalid \\u escape");
                return 0;
            }
        }
        return value;
    }

    Json parse_number() {
        std::size_t start = pos_;
        if (peek() == '-') ++pos_;
        if (eof()) {
            fail("truncated number");
            return Json();
        }
        if (peek() == '0') {
            ++pos_;
        } else if (peek() >= '1' && peek() <= '9') {
            while (!eof() && peek() >= '0' && peek() <= '9') ++pos_;
        } else {
            fail("invalid number");
            return Json();
        }
        if (!eof() && peek() == '.') {
            ++pos_;
            if (eof() || peek() < '0' || peek() > '9') {
                fail("invalid fraction in number");
                return Json();
            }
            while (!eof() && peek() >= '0' && peek() <= '9') ++pos_;
        }
        if (!eof() && (peek() == 'e' || peek() == 'E')) {
            ++pos_;
            if (!eof() && (peek() == '+' || peek() == '-')) ++pos_;
            if (eof() || peek() < '0' || peek() > '9') {
                fail("invalid exponent in number");
                return Json();
            }
            while (!eof() && peek() >= '0' && peek() <= '9') ++pos_;
        }
        std::string token(text_.substr(start, pos_ - start));
        char* end = nullptr;
        double value = std::strtod(token.c_str(), &end);
        if (end == nullptr || *end != '\0') {
            fail("invalid number token");
            return Json();
        }
        return Json(value);
    }

    std::string_view text_;
    std::string* error_ = nullptr;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

void dump_value(const Json& value, int indent, int depth, std::string& out) {
    auto newline = [&](int level) {
        if (indent < 0) return;
        out.push_back('\n');
        out.append(static_cast<std::size_t>(indent * level), ' ');
    };

    switch (value.type()) {
    case Json::Type::Null:
        out += "null";
        break;
    case Json::Type::Bool:
        out += value.as_bool() ? "true" : "false";
        break;
    case Json::Type::Number:
        out += format_number(value.as_number());
        break;
    case Json::Type::String:
        out += '"';
        out += json_escape(value.as_string());
        out += '"';
        break;
    case Json::Type::Array: {
        const auto& items = value.elements();
        if (items.empty()) {
            out += "[]";
            break;
        }
        out += '[';
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i) out += ',';
            newline(depth + 1);
            dump_value(items[i], indent, depth + 1, out);
        }
        newline(depth);
        out += ']';
        break;
    }
    case Json::Type::Object: {
        const auto& fields = value.fields();
        if (fields.empty()) {
            out += "{}";
            break;
        }
        out += '{';
        bool first = true;
        for (const auto& [key, item] : fields) {
            if (!first) out += ',';
            first = false;
            newline(depth + 1);
            out += '"';
            out += json_escape(key);
            out += indent < 0 ? "\":" : "\": ";
            dump_value(item, indent, depth + 1, out);
        }
        newline(depth);
        out += '}';
        break;
    }
    }
}

}  // namespace

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buffer[8];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                out += buffer;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    return out;
}

Json Json::parse(std::string_view text, std::string* error) {
    if (error) error->clear();
    Parser parser(text, error);
    return parser.parse();
}

bool Json::as_bool(bool fallback) const {
    return type_ == Type::Bool ? bool_ : fallback;
}

double Json::as_number(double fallback) const {
    return type_ == Type::Number ? number_ : fallback;
}

long long Json::as_int(long long fallback) const {
    return type_ == Type::Number ? static_cast<long long>(number_) : fallback;
}

const std::string& Json::as_string() const {
    static const std::string empty;
    return type_ == Type::String ? string_ : empty;
}

const Json::Array& Json::elements() const {
    static const Array empty;
    return type_ == Type::Array ? array_ : empty;
}

Json::Array& Json::elements() {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        array_.clear();
    }
    return array_;
}

const Json::Object& Json::fields() const {
    static const Object empty;
    return type_ == Type::Object ? object_ : empty;
}

Json::Object& Json::fields() {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        object_.clear();
    }
    return object_;
}

bool Json::contains(std::string_view key) const {
    return type_ == Type::Object && object_.find(key) != object_.end();
}

const Json* Json::find(std::string_view key) const {
    if (type_ != Type::Object) return nullptr;
    auto it = object_.find(key);
    return it == object_.end() ? nullptr : &it->second;
}

Json* Json::find(std::string_view key) {
    if (type_ != Type::Object) return nullptr;
    auto it = object_.find(key);
    return it == object_.end() ? nullptr : &it->second;
}

Json& Json::operator[](std::string key) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        object_.clear();
    }
    return object_[std::move(key)];
}

const Json& Json::operator[](std::string_view key) const {
    const Json* found = find(key);
    return found ? *found : null_json();
}

std::string Json::get_string(std::string_view key, std::string fallback) const {
    const Json* found = find(key);
    return found && found->is_string() ? found->as_string() : std::move(fallback);
}

double Json::get_number(std::string_view key, double fallback) const {
    const Json* found = find(key);
    return found && found->is_number() ? found->as_number() : fallback;
}

long long Json::get_int(std::string_view key, long long fallback) const {
    const Json* found = find(key);
    return found && found->is_number() ? found->as_int() : fallback;
}

bool Json::get_bool(std::string_view key, bool fallback) const {
    const Json* found = find(key);
    return found && found->is_bool() ? found->as_bool() : fallback;
}

Json Json::get_array(std::string_view key) const {
    const Json* found = find(key);
    return found && found->is_array() ? *found : Json::array();
}

Json Json::get_object(std::string_view key) const {
    const Json* found = find(key);
    return found && found->is_object() ? *found : Json::object();
}

Json& Json::push(Json value) {
    elements().push_back(std::move(value));
    return array_.back();
}

std::size_t Json::size() const {
    if (type_ == Type::Array) return array_.size();
    if (type_ == Type::Object) return object_.size();
    if (type_ == Type::String) return string_.size();
    return 0;
}

bool Json::empty() const {
    return size() == 0;
}

std::string Json::dump(int indent) const {
    std::string out;
    dump_value(*this, indent, 0, out);
    return out;
}

bool Json::operator==(const Json& other) const {
    if (type_ != other.type_) return false;
    switch (type_) {
    case Type::Null: return true;
    case Type::Bool: return bool_ == other.bool_;
    case Type::Number: return number_ == other.number_;
    case Type::String: return string_ == other.string_;
    case Type::Array: return array_ == other.array_;
    case Type::Object: return object_ == other.object_;
    }
    return false;
}

}  // namespace ac
