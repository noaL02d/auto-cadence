#include "ac/model.hpp"

#include <sstream>

#include "ac/util.hpp"

namespace ac {
namespace {

std::vector<std::string> string_list(const Json& value) {
    std::vector<std::string> out;
    for (const auto& item : value.elements()) {
        if (item.is_string()) out.push_back(item.as_string());
    }
    return out;
}

CapabilityPort parse_port(const std::string& name, const Json& value) {
    CapabilityPort port;
    port.name = name;
    if (value.is_string()) {
        port.type = value.as_string();
        return port;
    }
    port.type = value.get_string("type", "string");
    port.required = value.get_bool("required", false);
    if (const Json* def = value.find("default")) {
        port.hasDefault = true;
        port.defaultValue = *def;
    }
    port.extensions = string_list(value["extensions"]);
    return port;
}

std::vector<CapabilityPort> parse_ports(const Json& object) {
    std::vector<CapabilityPort> ports;
    for (const auto& [name, value] : object.fields()) {
        ports.push_back(parse_port(name, value));
    }
    return ports;
}

}  // namespace

const CapabilityPort* Capability::param(const std::string& name) const {
    for (const auto& port : params) {
        if (port.name == name) return &port;
    }
    return nullptr;
}

std::string CapabilityCli::path() const {
    std::string out;
    for (const auto& part : command) {
        if (!out.empty()) out += " ";
        out += part;
    }
    return out;
}

const CapabilityPort* Capability::output(const std::string& name) const {
    for (const auto& port : outputs) {
        if (port.name == name) return &port;
    }
    return nullptr;
}

const AppWindow* AppProfile::window(const std::string& id) const {
    for (const auto& item : windows) {
        if (item.id == id) return &item;
    }
    return nullptr;
}

const AppWindow* AppProfile::main_window() const {
    if (windows.empty()) return nullptr;
    for (const auto& item : windows) {
        if (item.id == "main") return &item;
    }
    return &windows.front();
}

bool ValidationReport::ok() const {
    for (const auto& item : diagnostics) {
        if (item.severity == "error") return false;
    }
    return true;
}

bool ValidationReport::has_warnings() const {
    for (const auto& item : diagnostics) {
        if (item.severity == "warning") return true;
    }
    return false;
}

void ValidationReport::error(std::string code, std::string message, SourceSpan span) {
    diagnostics.push_back({"error", std::move(code), std::move(message), span});
}

void ValidationReport::warning(std::string code, std::string message, SourceSpan span) {
    diagnostics.push_back({"warning", std::move(code), std::move(message), span});
}

Json ValidationReport::to_json() const {
    Json out = Json::object();
    out["ok"] = ok();
    Json items = Json::array();
    for (const auto& item : diagnostics) {
        Json entry = Json::object();
        entry["severity"] = item.severity;
        entry["code"] = item.code;
        entry["message"] = item.message;
        if (item.span.line > 0) {
            entry["line"] = item.span.line;
            entry["column"] = item.span.column;
        }
        items.push(std::move(entry));
    }
    out["diagnostics"] = std::move(items);
    return out;
}

Json ExecutionPlan::to_json() const {
    Json out = Json::object();
    out["workflowId"] = workflowId;
    out["runId"] = runId;
    out["createdAt"] = createdAt;
    out["params"] = params;
    Json call_list = Json::array();
    for (const auto& call : calls) {
        Json entry = Json::object();
        entry["node"] = call.nodeId;
        entry["capability"] = call.capability;
        entry["app"] = call.app;
        entry["selectedDriver"] = call.selectedDriver;
        Json drivers = Json::array();
        for (const auto& driver : call.drivers) {
            Json d = Json::object();
            d["id"] = driver.id;
            d["kind"] = driver.kind;
            d["status"] = driver.status;
            if (!driver.detail.empty()) d["detail"] = driver.detail;
            drivers.push(std::move(d));
        }
        entry["drivers"] = std::move(drivers);
        Json outputs = Json::array();
        for (const auto& name : call.outputs) outputs.push(Json(name));
        entry["outputs"] = std::move(outputs);
        Json warnings = Json::array();
        for (const auto& warning : call.warnings) warnings.push(Json(warning));
        entry["warnings"] = std::move(warnings);
        call_list.push(std::move(entry));
    }
    out["calls"] = std::move(call_list);
    Json warning_list = Json::array();
    for (const auto& warning : warnings) warning_list.push(Json(warning));
    out["warnings"] = std::move(warning_list);
    return out;
}

Json Config::to_json() const {
    Json out = Json::object();
    out["resultRoot"] = resultRoot;
    out["resultPathMode"] = resultPathMode;
    out["defaultTimeoutMs"] = defaultTimeoutMs;
    out["mock"] = mock;
    return out;
}

Json RunSummary::to_json() const {
    Json out = Json::object();
    out["runId"] = info.id;
    out["workflowId"] = info.workflowId;
    out["workflowUid"] = info.workflowUid;
    out["status"] = info.status;
    out["startedAt"] = info.startedAt;
    out["finishedAt"] = info.finishedAt;
    out["inputs"] = inputs;
    out["succeeded"] = succeeded;
    out["failed"] = failed;
    out["params"] = info.params;
    Json artifact_list = Json::array();
    for (const auto& path : artifacts) artifact_list.push(Json(path));
    out["artifacts"] = std::move(artifact_list);
    out["errors"] = errors;
    return out;
}

Capability parse_capability(const Json& json, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return Capability{};
    };
    if (!json.is_object()) return fail("capability must be a JSON object");
    Capability capability;
    capability.raw = json;
    capability.schemaVersion = json.get_string("schemaVersion", "1.0");
    capability.uid = json.get_string("uid");
    capability.id = json.get_string("id");
    capability.name = json.get_string("name", capability.id);
    capability.version = json.get_string("version", "1.0.0");
    if (capability.id.empty()) return fail("capability.id is required");
    const Json& applies = json["appliesTo"];
    capability.app = applies.get_string("app", json.get_string("app"));
    capability.appVersions = string_list(applies["versions"]);
    if (capability.app.empty()) return fail("capability " + capability.id + " has no appliesTo.app");
    capability.params = parse_ports(json["params"]);
    capability.outputs = parse_ports(json["outputs"]);
    capability.preconditions = string_list(json["requires"]);
    capability.verify = string_list(json["verify"]);
    capability.evidence = string_list(json["evidence"]);
    const Json& drivers = json["drivers"];
    if (!drivers.is_array()) return fail("capability " + capability.id + " has no drivers[]");
    for (const auto& item : drivers.elements()) {
        CapabilityDriverSpec spec;
        spec.id = item.get_string("id");
        spec.kind = item.get_string("kind");
        spec.action = item.get_string("action");
        spec.locator = item.get_string("locator");
        spec.priority = static_cast<int>(item.get_int("priority", 100));
        if (const Json* with = item.find("with")) spec.with = *with;
        if (spec.id.empty()) return fail("capability " + capability.id + " has a driver without id");
        if (spec.kind.empty()) return fail("driver " + spec.id + " has no kind");
        capability.drivers.push_back(std::move(spec));
    }

    if (const Json* cli = json.find("cli")) {
        if (!cli->is_object()) return fail("capability " + capability.id + " cli must be an object");
        capability.cli.command = string_list((*cli)["command"]);
        capability.cli.aliases = string_list((*cli)["aliases"]);
        capability.cli.summary = cli->get_string("summary", capability.name);
        capability.cli.standalone = cli->get_bool("standalone", false);
        capability.cli.positional = string_list((*cli)["positional"]);
        capability.cli.hidden = cli->get_bool("hidden", false);
    } else {
        capability.cli.summary = capability.name;
    }
    return capability;
}

AppProfile parse_app(const Json& json, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return AppProfile{};
    };
    if (!json.is_object()) return fail("app profile must be a JSON object");
    AppProfile app;
    app.raw = json;
    app.id = json.get_string("id");
    app.name = json.get_string("name", app.id);
    if (app.id.empty()) return fail("app.id is required");
    app.processes = string_list(json["processes"]);
    app.versions = string_list(json["versions"]);
    app.locales = string_list(json["locales"]);
    app.inputMode = json.get_string("inputMode", "background");
    app.executables = json.get_object("executables");
    app.environment = json.get_object("environment");
    for (const auto& [name, value] : json["channels"].fields()) {
        app.channels[name] = value.as_bool();
    }
    for (const auto& item : json["windows"].elements()) {
        AppWindow window;
        window.id = item.get_string("id", "main");
        window.titleRegex = item.get_string("titleRegex");
        window.className = item.get_string("className");
        window.process = item.get_string("process");
        window.productDialog = item.get_string("productDialog");
        window.productStrategy = item.get_string("productStrategy", "highest");
        app.windows.push_back(std::move(window));
    }
    return app;
}

Locator parse_locator(const Json& json, std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return Locator{};
    };
    if (!json.is_object()) return fail("locator must be a JSON object");
    Locator locator;
    locator.raw = json;
    locator.id = json.get_string("id");
    locator.app = json.get_string("app");
    locator.screen = json.get_string("screen", "main");
    locator.strategy = json.get_string("strategy");
    locator.lastVerified = json.get_string("lastVerified");
    locator.confidence = json.get_number("confidence", 0.5);
    locator.match = json.get_object("match");
    locator.variants = json.get_array("variants");
    if (locator.id.empty()) return fail("locator.id is required");
    if (locator.strategy.empty()) return fail("locator " + locator.id + " has no strategy");
    return locator;
}

Config parse_config(const Json& json, std::string* error) {
    Config config;
    if (!json.is_object()) {
        if (error) *error = "config must be a JSON object";
        return config;
    }
    config.raw = json;
    config.resultRoot = json.get_string("resultRoot", "runs");
    config.resultPathMode = json.get_string("resultPathMode", "relative");
    config.defaultTimeoutMs = static_cast<int>(json.get_int("defaultTimeoutMs", 180000));
    config.mock = json.get_bool("mock", false);
    return config;
}

Json load_json_file(const fs::path& path) {
    const std::string text = util::read_file(path);
    std::string error;
    Json json = Json::parse(text, &error);
    if (!error.empty()) {
        throw AcError("io", "IO010", "invalid JSON in " + util::path_to_utf8(path) + ": " + error);
    }
    return json;
}

Capability load_capability_file(const fs::path& path) {
    std::string error;
    Capability capability = parse_capability(load_json_file(path), &error);
    if (!error.empty()) {
        throw AcError("validation", "V100",
                      util::path_to_utf8(path) + ": " + error);
    }
    return capability;
}

AppProfile load_app_file(const fs::path& path) {
    std::string error;
    AppProfile app = parse_app(load_json_file(path), &error);
    if (!error.empty()) {
        throw AcError("validation", "V101", util::path_to_utf8(path) + ": " + error);
    }
    return app;
}

Locator load_locator_file(const fs::path& path) {
    std::string error;
    Locator locator = parse_locator(load_json_file(path), &error);
    if (!error.empty()) {
        throw AcError("validation", "V102", util::path_to_utf8(path) + ": " + error);
    }
    return locator;
}

}  // namespace ac
