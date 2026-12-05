#include "ac/workspace.hpp"

#include <algorithm>
#include <set>

#include "ac/command_index.hpp"
#include "ac/util.hpp"
#include "ac/verification.hpp"

namespace ac {
namespace {

std::vector<fs::path> pack_directories(const fs::path& root) {
    std::vector<fs::path> result;
    if (!fs::is_directory(root)) return result;
    for (const auto& entry : fs::directory_iterator(root)) {
        if (entry.is_directory() && fs::is_regular_file(entry.path() / "pack.json")) {
            result.push_back(entry.path());
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

void require(bool condition, const std::string& reason) {
    if (!condition) throw AcError("pack", "PK001", reason);
}

void check_commands(const CapabilityRegistry& installed, const CapabilityRegistry& incoming) {
    CapabilityRegistry combined;
    for (const auto* item : installed.all()) combined.add(*item);
    for (const auto* item : incoming.all()) combined.add(*item);
    CommandIndex before, after;
    before.build(installed);
    after.build(combined);
    for (const auto& error : after.errors()) {
        require(std::find(before.errors().begin(), before.errors().end(), error) != before.errors().end(),
                error);
    }
}

}  // namespace

const SuiteDefinition* Workspace::suite(const std::string& id) const {
    const auto found = suites_.find(id);
    return found == suites_.end() ? nullptr : &found->second;
}

std::vector<std::string> Workspace::suite_ids() const {
    std::vector<std::string> ids;
    for (const auto& [id, suite] : suites_) {
        (void)suite;
        ids.push_back(id);
    }
    return ids;
}

void Workspace::load_packs() {
    for (const auto& path : pack_directories(home_ / "packs")) {
        try {
            const auto root = fs::canonical(path);
            const Json manifest = load_json_file(pack_file(root, "pack.json"));
            require(manifest.get_string("schemaVersion") == "1.0", "unsupported pack schemaVersion");
            const auto id = manifest.get_string("id");
            require(!id.empty() && id == util::path_to_utf8(path.filename()),
                    "pack id must match its directory");

            CapabilityRegistry capabilities;
            AppRegistry apps;
            LocatorStore locators;
            capabilities.load_dir(root / "capabilities");
            apps.load_dir(root / "apps");
            locators.load_dir(root / "apps");
            for (const auto& error : capabilities.errors()) require(false, error);
            for (const auto& error : apps.errors()) require(false, error);
            for (const auto& error : locators.errors()) require(false, error);

            for (const auto* app : apps.all()) {
                require(!apps_.find(app->id), "duplicate app id: " + app->id);
            }
            for (const auto* locator : locators.all()) {
                require(!locators_.find(locator->id), "duplicate locator id: " + locator->id);
                require(apps.find(locator->app) || apps_.find(locator->app),
                        "unknown app for locator: " + locator->id);
            }
            const auto locate = [&](const std::string& name) {
                return locators.find(name) || locators_.find(name);
            };

            for (const auto* item : capabilities.all()) {
                require(!capabilities_.find(item->id), "duplicate capability id: " + item->id);
                require(apps.find(item->app) || apps_.find(item->app), "unknown app: " + item->app);
                if (!is_verification(*item)) continue;
                auto capability = *item;
                capability.pack_root = root;
                const auto recipe = load_verification_recipe(capability);
                for (const auto& step : recipe["steps"].elements()) {
                    const auto locator = step.get_string("locator");
                    require(locator.empty() || locate(locator), "unknown locator: " + locator);
                }
            }
            check_commands(capabilities_, capabilities);

            const Json& suite_files = manifest["suites"];
            require(suite_files.is_null() || suite_files.is_array(), "suites must be an array");
            std::map<std::string, SuiteDefinition> pending;
            for (const auto& source : suite_files.elements()) {
                require(source.is_string(), "suite file must be a path");
                const Json definition = load_json_file(pack_file(root, source.as_string()));
                SuiteDefinition suite;
                suite.id = definition.get_string("id");
                require(definition.get_string("schemaVersion") == "1.0", "unsupported suite schema");
                require(!suite.id.empty() && suite.id.find_first_not_of(
                            "abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos,
                        "invalid suite id: " + suite.id);
                require(!suites_.contains(suite.id) && !pending.contains(suite.id),
                        "duplicate suite id: " + suite.id);
                std::set<std::string> checks;
                for (const auto& check : definition["checks"].elements()) {
                    const auto name = check.get_string("id");
                    const auto cap = check.get_string("capability");
                    const auto* item = capabilities.find(cap);
                    require(!name.empty() && checks.insert(name).second && item && is_verification(*item)
                                && item->raw.get_string("check") == name && item->param("input")
                                && item->param("out"),
                            "invalid suite check " + name + ": " + cap);
                    suite.checks.emplace_back(name, cap);
                }
                require(!suite.checks.empty(), "suite has no checks: " + suite.id);
                auto suite_id = suite.id;
                pending.emplace(std::move(suite_id), std::move(suite));
            }

            for (const auto* app : apps.all()) apps_.add(*app);
            for (const auto* locator : locators.all()) locators_.add(*locator);
            for (const auto* item : capabilities.all()) {
                auto capability = *item;
                capability.pack_root = root;
                capabilities_.add(std::move(capability));
            }
            suites_.merge(pending);
        } catch (const std::exception& error) {
            load_errors_.push_back("pack " + util::path_to_utf8(path.filename()) + ": " + error.what());
        }
    }
}

}  // namespace ac
