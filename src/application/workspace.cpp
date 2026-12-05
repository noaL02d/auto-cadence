#include "ac/workspace.hpp"

#include <cstdlib>

#include "ac/drivers.hpp"
#include "ac/util.hpp"

namespace ac {

Workspace::Workspace(fs::path home) : home_(std::move(home)) {
    load();
}

fs::path Workspace::discover(const fs::path& explicit_home) {
    std::error_code ec;
    if (!explicit_home.empty()) return fs::weakly_canonical(explicit_home, ec);
    const std::string ac_home = util::get_env("AC_HOME");
    if (!ac_home.empty()) {
        fs::path candidate = util::u8path(ac_home);
        if (fs::is_directory(candidate, ec)) return fs::weakly_canonical(candidate, ec);
    }
    const fs::path cwd = fs::current_path(ec);
    fs::path candidate = cwd;
    for (int depth = 0; depth < 8 && !candidate.empty(); ++depth) {
        if (fs::is_directory(candidate / "workflows", ec) ||
            fs::is_directory(candidate / "capabilities", ec) ||
            fs::is_directory(candidate / "packs", ec)) {
            return fs::weakly_canonical(candidate, ec);
        }
        const fs::path parent = candidate.parent_path();
        if (parent == candidate) break;
        candidate = parent;
    }
    return fs::weakly_canonical(cwd, ec);
}

fs::path Workspace::runs_dir() const {
    fs::path root = util::u8path(config_.resultRoot);
    if (root.is_absolute()) return root;
    return home_ / root;
}

void Workspace::load() {
    util::ensure_dir(home_);
    const fs::path config_path = home_ / "config.json";
    std::error_code ec;
    if (fs::exists(config_path, ec)) {
        try {
            config_ = parse_config(load_json_file(config_path));
        } catch (const std::exception& error) {
            load_errors_.push_back(std::string("config.json: ") + error.what());
            config_ = Config{};
        }
    }

    capabilities_.load_dir(capabilities_dir());
    apps_.load_dir(apps_dir());
    locators_.load_dir(apps_dir());
    load_packs();
    drivers_ = make_default_drivers();
    runtimes_ = make_default_runtimes();

    for (const auto& error : capabilities_.errors()) load_errors_.push_back("capability: " + error);
    for (const auto& error : apps_.errors()) load_errors_.push_back("app: " + error);
    for (const auto& error : locators_.errors()) load_errors_.push_back("locator: " + error);
}

void Workspace::save_config(const Config& config) {
    config_ = config;
    util::atomic_write(home_ / "config.json", config_.to_json().dump(2) + "\n");
}

}  // namespace ac
