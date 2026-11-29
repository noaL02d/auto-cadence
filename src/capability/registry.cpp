#include "ac/registry.hpp"

#include <algorithm>

#include "ac/util.hpp"

namespace ac {
namespace {

std::vector<fs::path> candidate_files(const fs::path& directory, const std::string& filename) {
    std::vector<fs::path> files;
    std::error_code ec;
    if (!fs::is_directory(directory, ec)) return files;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        if (!entry.is_directory()) continue;
        const fs::path candidate = entry.path() / filename;
        if (fs::exists(candidate, ec)) files.push_back(candidate);
    }
    std::sort(files.begin(), files.end());
    return files;
}

}  // namespace

void CapabilityRegistry::load_dir(const fs::path& directory) {
    for (const auto& file : candidate_files(directory, "capability.json")) {
        try {
            Capability capability = load_capability_file(file);
            add(std::move(capability));
        } catch (const std::exception& error) {
            errors_.push_back(util::path_to_utf8(file) + ": " + error.what());
        }
    }
}

void CapabilityRegistry::add(Capability capability) {
    if (find(capability.id)) {
        errors_.push_back("duplicate capability id: " + capability.id);
        return;
    }
    capabilities_.push_back(std::move(capability));
}

const Capability* CapabilityRegistry::find(const std::string& id) const {
    for (const auto& capability : capabilities_) {
        if (capability.id == id) return &capability;
    }
    return nullptr;
}

std::vector<const Capability*> CapabilityRegistry::all() const {
    std::vector<const Capability*> out;
    out.reserve(capabilities_.size());
    for (const auto& capability : capabilities_) out.push_back(&capability);
    std::sort(out.begin(), out.end(),
              [](const Capability* a, const Capability* b) { return a->id < b->id; });
    return out;
}

std::vector<const Capability*> CapabilityRegistry::for_app(const std::string& app) const {
    std::vector<const Capability*> out;
    for (const auto& capability : capabilities_) {
        if (capability.app == app) out.push_back(&capability);
    }
    std::sort(out.begin(), out.end(),
              [](const Capability* a, const Capability* b) { return a->id < b->id; });
    return out;
}

void AppRegistry::load_dir(const fs::path& directory) {
    for (const auto& file : candidate_files(directory, "app.json")) {
        try {
            AppProfile app = load_app_file(file);
            add(std::move(app));
        } catch (const std::exception& error) {
            errors_.push_back(util::path_to_utf8(file) + ": " + error.what());
        }
    }
}

void AppRegistry::add(AppProfile app) {
    if (find(app.id)) {
        errors_.push_back("duplicate app id: " + app.id);
        return;
    }
    apps_.push_back(std::move(app));
}

const AppProfile* AppRegistry::find(const std::string& id) const {
    for (const auto& app : apps_) {
        if (app.id == id) return &app;
    }
    return nullptr;
}

std::vector<const AppProfile*> AppRegistry::all() const {
    std::vector<const AppProfile*> out;
    out.reserve(apps_.size());
    for (const auto& app : apps_) out.push_back(&app);
    std::sort(out.begin(), out.end(),
              [](const AppProfile* a, const AppProfile* b) { return a->id < b->id; });
    return out;
}

void LocatorStore::load_dir(const fs::path& directory) {
    std::error_code ec;
    if (!fs::is_directory(directory, ec)) return;
    for (const auto& entry : fs::recursive_directory_iterator(directory, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        if (entry.path().parent_path().filename() != "locators") continue;
        try {
            Locator locator = load_locator_file(entry.path());
            add(std::move(locator));
        } catch (const std::exception& error) {
            errors_.push_back(util::path_to_utf8(entry.path()) + ": " + error.what());
        }
    }
}

void LocatorStore::add(Locator locator) {
    if (find(locator.id)) {
        errors_.push_back("duplicate locator id: " + locator.id);
        return;
    }
    locators_.push_back(std::move(locator));
}

const Locator* LocatorStore::find(const std::string& id) const {
    for (const auto& locator : locators_) {
        if (locator.id == id) return &locator;
    }
    return nullptr;
}

std::vector<const Locator*> LocatorStore::all() const {
    std::vector<const Locator*> out;
    out.reserve(locators_.size());
    for (const auto& locator : locators_) out.push_back(&locator);
    std::sort(out.begin(), out.end(),
              [](const Locator* a, const Locator* b) { return a->id < b->id; });
    return out;
}

std::vector<const Locator*> LocatorStore::for_app(const std::string& app) const {
    std::vector<const Locator*> out;
    for (const auto& locator : locators_) {
        if (locator.app == app) out.push_back(&locator);
    }
    std::sort(out.begin(), out.end(),
              [](const Locator* a, const Locator* b) { return a->id < b->id; });
    return out;
}

}  // namespace ac
