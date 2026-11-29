#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "ac/model.hpp"

namespace ac {

namespace fs = std::filesystem;

class CapabilityRegistry {
public:
    void load_dir(const fs::path& directory);
    void add(Capability capability);

    const Capability* find(const std::string& id) const;
    std::vector<const Capability*> all() const;
    std::vector<const Capability*> for_app(const std::string& app) const;
    const std::vector<std::string>& errors() const { return errors_; }

private:
    std::vector<Capability> capabilities_;
    std::vector<std::string> errors_;
};

class AppRegistry {
public:
    void load_dir(const fs::path& directory);
    void add(AppProfile app);

    const AppProfile* find(const std::string& id) const;
    std::vector<const AppProfile*> all() const;
    const std::vector<std::string>& errors() const { return errors_; }

private:
    std::vector<AppProfile> apps_;
    std::vector<std::string> errors_;
};

class LocatorStore {
public:
    void load_dir(const fs::path& directory);
    void add(Locator locator);

    const Locator* find(const std::string& id) const;
    std::vector<const Locator*> all() const;
    std::vector<const Locator*> for_app(const std::string& app) const;
    const std::vector<std::string>& errors() const { return errors_; }

private:
    std::vector<Locator> locators_;
    std::vector<std::string> errors_;
};

}  // namespace ac
