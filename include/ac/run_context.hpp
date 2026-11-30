#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "ac/driver.hpp"
#include "ac/expression.hpp"
#include "ac/json.hpp"
#include "ac/model.hpp"
#include "ac/recorder.hpp"
#include "ac/registry.hpp"
#include "ac/scope.hpp"
#include "ac/session.hpp"

namespace ac {

namespace fs = std::filesystem;

struct RunContext {
    std::string runId;
    Json params = Json::object();
    // Selected files from the CLI file view; the workflow body runs once per
    // entry with INPUT bound to it.
    std::vector<std::string> inputs;
    fs::path runDir;
    fs::path artifactsDir;
    fs::path workflowDir;
    fs::path strategiesDir;
    bool mock = false;
    bool explain_drivers = false;
    int defaultTimeoutMs = 180000;

    const CapabilityRegistry* capabilities = nullptr;
    const AppRegistry* apps = nullptr;
    const LocatorStore* locators = nullptr;
    DriverRegistry* drivers = nullptr;
    class AppRuntimeRegistry* runtimes = nullptr;
    SessionManager* sessions = nullptr;
    RunRecorder* recorder = nullptr;
};

inline EvalEnvironment make_eval_environment(Scope& scope, RunContext& context) {
    EvalEnvironment env;
    env.lookup = [&scope](const std::string& name, Json& out) {
        return scope.get(name, out);
    };
    env.session_field = [&context](const Json& session, const std::string& field, Json& out) {
        return context.sessions && context.sessions->field(session, field, out);
    };
    env.session_call = [&context](const Json& session, const std::string& method,
                                  const std::vector<Json>& args,
                                  const std::vector<std::string>& argNames, Json& out) {
        return context.sessions && context.sessions->call(session, method, args, argNames, out);
    };
    env.workflowDir = context.workflowDir;
    env.runDir = context.runDir;
    return env;
}

}  // namespace ac
