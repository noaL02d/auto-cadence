#include "ac/app_runtime.hpp"

namespace ac {

void AppRuntimeRegistry::add(std::unique_ptr<AppRuntime> runtime) {
    if (runtime) runtimes_.push_back(std::move(runtime));
}

AppRuntime* AppRuntimeRegistry::find(const std::string& app) const {
    for (const auto& runtime : runtimes_) {
        if (runtime->app() == app) return runtime.get();
    }
    return nullptr;
}

std::vector<AppRuntime*> AppRuntimeRegistry::all() const {
    std::vector<AppRuntime*> out;
    out.reserve(runtimes_.size());
    for (const auto& runtime : runtimes_) out.push_back(runtime.get());
    return out;
}

}  // namespace ac
