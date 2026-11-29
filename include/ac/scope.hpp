#pragma once

#include <map>
#include <string>

#include "ac/json.hpp"

namespace ac {

class Scope {
public:
    explicit Scope(const Scope* parent = nullptr) : parent_(parent) {}

    void set(const std::string& name, Json value) { values_[name] = std::move(value); }
    bool get(const std::string& name, Json& out) const;
    bool has(const std::string& name) const;
    const Scope* parent() const { return parent_; }
    Json to_json() const;

private:
    std::map<std::string, Json> values_;
    const Scope* parent_ = nullptr;
};

}  // namespace ac
