#include "ac/scope.hpp"

namespace ac {

bool Scope::get(const std::string& name, Json& out) const {
    auto it = values_.find(name);
    if (it != values_.end()) {
        out = it->second;
        return true;
    }
    return parent_ ? parent_->get(name, out) : false;
}

bool Scope::has(const std::string& name) const {
    if (values_.find(name) != values_.end()) return true;
    return parent_ ? parent_->has(name) : false;
}

Json Scope::to_json() const {
    Json out = Json::object();
    if (parent_) out = parent_->to_json();
    for (const auto& [name, value] : values_) out[name] = value;
    return out;
}

}  // namespace ac
