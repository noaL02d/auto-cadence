#include "ac/facade.hpp"

#include "ac/command_index.hpp"
#include "ac/util.hpp"

#ifndef AC_VERSION
#define AC_VERSION "0.1.0"
#endif

namespace ac {

ApplicationFacade::ApplicationFacade(const std::filesystem::path& home)
    : workspace_(Workspace::discover(home)),
      workflows_(workspace_),
      runs_(workspace_) {}

Json ApplicationFacade::doctor() {
    Json out = Json::object();
    out["version"] = AC_VERSION;
    out["home"] = util::path_to_utf8(workspace_.home());
#ifdef _WIN32
    out["platform"] = "windows";
#elif defined(__APPLE__)
    out["platform"] = "macos";
#else
    out["platform"] = "linux";
#endif

    std::error_code ec;
    Json checks = Json::array();
    bool ok = true;
    auto check = [&](const std::string& name, bool passed, const std::string& detail) {
        Json entry = Json::object();
        entry["check"] = name;
        entry["ok"] = passed;
        entry["detail"] = detail;
        checks.push(std::move(entry));
        if (!passed) ok = false;
    };

    check("home", fs::is_directory(workspace_.home(), ec),
          util::path_to_utf8(workspace_.home()));
    check("workflows", fs::is_directory(workspace_.workflows_dir(), ec),
          util::path_to_utf8(workspace_.workflows_dir()));
    check("capabilities", fs::is_directory(workspace_.capabilities_dir(), ec),
          util::path_to_utf8(workspace_.capabilities_dir()));
    check("apps", fs::is_directory(workspace_.apps_dir(), ec),
          util::path_to_utf8(workspace_.apps_dir()));
    const std::size_t capability_count = workspace_.capabilities().all().size();
    const std::size_t app_count = workspace_.apps().all().size();
    check("capability-registry", capability_count > 0,
          std::to_string(capability_count) + " capabilities");
    check("app-registry", app_count > 0, std::to_string(app_count) + " apps");
    check("manifest-load", workspace_.load_errors().empty(),
          std::to_string(workspace_.load_errors().size()) + " load errors");

    CommandIndex commands;
    commands.build(workspace_.capabilities());
    std::size_t runnable = 0;
    for (const auto* entry : commands.all()) {
        if (entry->standalone && !entry->hidden) ++runnable;
    }
    check("command-table", commands.errors().empty(),
          std::to_string(runnable) + " runnable, " +
              std::to_string(commands.errors().size()) + " conflicts");

    Json drivers = Json::object();
    for (IDriver* driver : workspace_.drivers().all()) {
        const DriverProbe probe = driver->probe(nullptr);
        Json entry = driver->health(nullptr);
        entry["status"] = probe.text();
        entry["detail"] = probe.detail;
        drivers[driver->id()] = std::move(entry);
    }

    Json errors = Json::array();
    for (const auto& error : workspace_.load_errors()) errors.push(Json(error));

    out["ok"] = ok;
    out["checks"] = std::move(checks);
    out["drivers"] = std::move(drivers);
    out["errors"] = std::move(errors);
    out["capabilities"] = capability_count;
    out["apps"] = app_count;
    out["workflows"] = workflows_.list().size();
    out["locators"] = workspace_.locators().all().size();
    out["commands"] = runnable;
    Json command_errors = Json::array();
    for (const auto& error : commands.errors()) command_errors.push(Json(error));
    out["commandErrors"] = std::move(command_errors);
    out["config"] = workspace_.config().to_json();
    return out;
}

}  // namespace ac
