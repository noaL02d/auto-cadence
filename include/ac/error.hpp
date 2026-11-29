#pragma once

#include <stdexcept>
#include <string>

#include "ac/json.hpp"

namespace ac {

struct SourceSpan {
    int line = 0;
    int column = 0;
};

struct Diagnostic {
    std::string severity;  // "error" or "warning"
    std::string code;
    std::string message;
    SourceSpan span;
};

// Transport-independent error shape. Every failure crossing a layer boundary
// should carry one of these instead of a bare string.
struct Error {
    std::string category;  // validation, runtime, capability, driver, io, timeout, cancelled, ...
    std::string code;
    std::string message;
    std::string driver;
    std::string locator;

    Error() = default;
    Error(std::string category_value, std::string code_value, std::string message_value)
        : category(std::move(category_value)),
          code(std::move(code_value)),
          message(std::move(message_value)) {}

    Json to_json() const {
        Json out = Json::object();
        out["category"] = category;
        out["code"] = code;
        out["message"] = message;
        if (!driver.empty()) out["driver"] = driver;
        if (!locator.empty()) out["locator"] = locator;
        return out;
    }
};

class AcError : public std::runtime_error {
public:
    explicit AcError(Error error)
        : std::runtime_error(error.message), error_(std::move(error)) {}
    AcError(std::string category, std::string code, std::string message)
        : std::runtime_error(message) {
        error_.category = std::move(category);
        error_.code = std::move(code);
        error_.message = std::move(message);
    }

    const Error& info() const { return error_; }

private:
    Error error_;
};

}  // namespace ac
