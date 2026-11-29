#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "ac/app_runtime.hpp"
#include "ac/driver.hpp"
#include "ac/model.hpp"
#include "ac/registry.hpp"

namespace ac {

namespace fs = std::filesystem;

// A workspace is a directory with workflows/, capabilities/, apps/,
// strategies/, schemas/ and runs/. Discovery order: explicit path, AC_HOME,
// current directory, executable-relative parent directories.
class Workspace {
public:
    explicit Workspace(fs::path home);

    static fs::path discover(const fs::path& explicit_home = {});

    const fs::path& home() const { return home_; }
    fs::path workflows_dir() const { return home_ / "workflows"; }
    fs::path capabilities_dir() const { return home_ / "capabilities"; }
    fs::path apps_dir() const { return home_ / "apps"; }
    fs::path strategies_dir() const { return home_ / "strategies"; }
    fs::path schemas_dir() const { return home_ / "schemas"; }
    fs::path runs_dir() const;

    Config config() const { return config_; }
    void save_config(const Config& config);

    CapabilityRegistry& capabilities() { return capabilities_; }
    AppRegistry& apps() { return apps_; }
    LocatorStore& locators() { return locators_; }
    DriverRegistry& drivers() { return drivers_; }
    AppRuntimeRegistry& runtimes() { return runtimes_; }
    const std::vector<std::string>& load_errors() const { return load_errors_; }

private:
    void load();

    fs::path home_;
    Config config_;
    CapabilityRegistry capabilities_;
    AppRegistry apps_;
    LocatorStore locators_;
    DriverRegistry drivers_;
    AppRuntimeRegistry runtimes_;
    std::vector<std::string> load_errors_;
};

}  // namespace ac
