#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ac/ast.hpp"
#include "ac/error.hpp"
#include "ac/json.hpp"

namespace ac {

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Capabilities
// ---------------------------------------------------------------------------

struct CapabilityPort {
    std::string name;
    std::string type = "string";
    bool required = false;
    bool hasDefault = false;
    Json defaultValue;
    std::vector<std::string> extensions;
};

struct CapabilityDriverSpec {
    std::string id;
    std::string kind;  // console, desktop, vision, cli, mock
    std::string action;
    std::string locator;
    int priority = 100;
    Json with = Json::object();
};

// Optional CLI surface declared by a capability. A capability without a
// command is still callable through `ac capability run <id>`.
struct CapabilityCli {
    std::vector<std::string> command;   // ["router", "autoroute"]
    std::vector<std::string> aliases;   // ["pcb gerber"]
    std::string summary;
    bool standalone = false;
    std::vector<std::string> positional;  // port names allowed as positionals
    bool hidden = false;

    bool declared() const { return !command.empty(); }
    std::string path() const;
};

struct Capability {
    std::string schemaVersion = "1.0";
    std::string uid;
    std::string id;
    std::string name;
    std::string version = "1.0.0";
    std::string app;
    std::vector<std::string> appVersions;
    std::vector<CapabilityPort> params;
    std::vector<CapabilityPort> outputs;
    std::vector<std::string> preconditions;
    std::vector<std::string> verify;
    std::vector<std::string> evidence;
    std::vector<CapabilityDriverSpec> drivers;
    CapabilityCli cli;
    Json raw = Json::object();
    fs::path pack_root;

    const CapabilityPort* param(const std::string& name) const;
    const CapabilityPort* output(const std::string& name) const;
};

// ---------------------------------------------------------------------------
// Apps and locators
// ---------------------------------------------------------------------------

struct AppWindow {
    std::string id;
    std::string titleRegex;
    std::string className;
    std::string process;
    std::string productDialog;
    std::string productStrategy = "highest";
};

struct AppProfile {
    std::string id;
    std::string name;
    std::vector<std::string> processes;
    std::vector<std::string> versions;
    std::vector<std::string> locales;
    std::vector<AppWindow> windows;
    std::map<std::string, bool> channels;
    std::string inputMode = "background";
    Json executables = Json::object();
    Json environment = Json::object();
    Json raw = Json::object();

    const AppWindow* window(const std::string& id) const;
    const AppWindow* main_window() const;
};

struct Locator {
    std::string id;
    std::string app;
    std::string screen;
    std::string strategy;
    std::string lastVerified;
    double confidence = 0.5;
    Json match = Json::object();
    Json variants = Json::array();
    Json raw = Json::object();
};

// ---------------------------------------------------------------------------
// Validation, plans and runs
// ---------------------------------------------------------------------------

struct ValidationReport {
    std::vector<Diagnostic> diagnostics;

    bool ok() const;
    bool has_warnings() const;
    void error(std::string code, std::string message, SourceSpan span = {});
    void warning(std::string code, std::string message, SourceSpan span = {});
    Json to_json() const;
};

struct PlanDriver {
    std::string id;
    std::string kind;
    std::string status;  // available, degraded, unavailable
    std::string detail;
};

struct PlanCall {
    std::string nodeId;
    std::string capability;
    std::string app;
    std::string selectedDriver;
    std::vector<PlanDriver> drivers;
    std::vector<std::string> outputs;
    std::vector<std::string> warnings;
};

struct ExecutionPlan {
    std::string workflowId;
    std::string runId;
    std::string createdAt;
    Json params = Json::object();
    std::vector<PlanCall> calls;
    std::vector<std::string> warnings;

    Json to_json() const;
};

struct RunInfo {
    std::string id;
    std::string workflowId;
    std::string workflowUid;
    std::string status;  // running, succeeded, failed, cancelled
    std::string startedAt;
    std::string finishedAt;
    fs::path dir;
    Json params = Json::object();
};

struct RunSummary {
    RunInfo info;
    int inputs = 0;
    int succeeded = 0;
    int failed = 0;
    std::vector<std::string> artifacts;
    Json errors = Json::array();

    Json to_json() const;
};

struct Config {
    std::string resultRoot = "runs";
    std::string resultPathMode = "relative";
    int defaultTimeoutMs = 180000;
    bool mock = false;
    Json raw = Json::object();

    Json to_json() const;
};

// ---------------------------------------------------------------------------
// Parsing helpers
// ---------------------------------------------------------------------------

Capability parse_capability(const Json& json, std::string* error = nullptr);
AppProfile parse_app(const Json& json, std::string* error = nullptr);
Locator parse_locator(const Json& json, std::string* error = nullptr);
Config parse_config(const Json& json, std::string* error = nullptr);

Json load_json_file(const fs::path& path);
Capability load_capability_file(const fs::path& path);
AppProfile load_app_file(const fs::path& path);
Locator load_locator_file(const fs::path& path);

}  // namespace ac
