#include "ac/call_executor.hpp"

#include "ac/driver_chain.hpp"
#include "ac/expression.hpp"
#include "ac/parser.hpp"
#include "ac/util.hpp"
#include "ac/verification.hpp"

namespace ac {
namespace {

void add_session_from_args(DriverRequest& request) {
    for (const auto& [name, value] : request.args.fields()) {
        (void)name;
        if (value.is_object() && value.contains("__session")) {
            request.session = value;
            request.sessionId = value.get_string("__session");
            return;
        }
    }
}

Json expand_templates(Json value, const Json& args) {
    if (value.is_string()) {
        std::string text = value.as_string();
        for (const auto& [key, arg] : args.fields()) {
            if (arg.is_string() || arg.is_number() || arg.is_bool()) {
                text = util::replace_all(text, "{" + key + "}", value_to_string(arg));
            }
        }
        return Json(text);
    }
    if (value.is_array()) {
        Json out = Json::array();
        for (const auto& item : value.elements()) out.push(expand_templates(item, args));
        return out;
    }
    if (value.is_object()) {
        Json out = Json::object();
        for (const auto& [key, item] : value.fields()) out[key] = expand_templates(item, args);
        return out;
    }
    return value;
}

bool output_is_file_path(const Json& value) {
    if (!value.is_string()) return false;
    const std::string text = value.as_string();
    if (text.empty()) return false;
    std::error_code ec;
    return fs::exists(util::u8path(text), ec);
}

}  // namespace

CallExecutor::CallExecutor(const CapabilityRegistry& capabilities, const AppRegistry& apps,
                           DriverRegistry& drivers, AppRuntimeRegistry& runtimes,
                           SessionManager& sessions, RunRecorder& recorder)
    : capabilities_(capabilities),
      apps_(apps),
      drivers_(drivers),
      runtimes_(runtimes),
      sessions_(sessions),
      recorder_(recorder) {}

Json CallExecutor::with_defaults(const Capability& capability, Json args) const {
    for (const auto& port : capability.params) {
        if (args.contains(port.name)) continue;
        if (port.hasDefault) args[port.name] = port.defaultValue;
    }
    return args;
}

bool CallExecutor::check_preconditions(const Capability& capability, const Json& args, Scope& scope,
                                       RunContext& context, Error& error) {
    for (const auto& condition : capability.preconditions) {
        ParseResult parsed = parse_expression_dsl(condition);
        if (!parsed.ok) {
            error = Error{"capability", "C105",
                          "invalid precondition in " + capability.id + ": " + parsed.error};
            return false;
        }
        Scope temp(&scope);
        for (const auto& [name, value] : args.fields()) temp.set(name, value);
        if (!truthy(evaluate_expression(parsed.expression, make_eval_environment(temp, context)))) {
            error = Error{"capability", "C101",
                          "precondition failed for " + capability.id + ": " + condition};
            return false;
        }
    }
    return true;
}

bool CallExecutor::verify(const Capability& capability, const Json& outputs, Scope& scope,
                          RunContext& context, Error& error) {
    for (const auto& condition : capability.verify) {
        ParseResult parsed = parse_expression_dsl(condition);
        if (!parsed.ok) {
            error = Error{"capability", "C104",
                          "invalid verify rule in " + capability.id + ": " + parsed.error};
            return false;
        }
        Scope temp(&scope);
        temp.set("outputs", outputs);
        for (const auto& [name, value] : outputs.fields()) temp.set(name, value);
        if (!truthy(evaluate_expression(parsed.expression, make_eval_environment(temp, context)))) {
            error = Error{"capability", "C103",
                          "postcondition failed for " + capability.id + ": " + condition};
            return false;
        }
    }
    return true;
}

Json CallExecutor::merge_with(const CapabilityDriverSpec& spec, const Json& args) const {
    Json merged = args;
    for (const auto& [key, value] : spec.with.fields()) {
        if (!merged.contains(key)) merged[key] = expand_templates(value, args);
    }
    return merged;
}

DriverRequest CallExecutor::build_request(const Node& node, const Capability& capability,
                                          const AppProfile* app, const CapabilityDriverSpec& spec,
                                          const Json& args, RunContext& context) const {
    DriverRequest request;
    request.capabilityId = capability.id;
    request.app = capability.app;
    request.action = spec.action;
    if (request.action.empty()) {
        if (spec.kind == "cli") request.action = "exec";
        else if (spec.kind == "desktop") request.action = "capture";
        else if (spec.kind == "console") request.action = "command";
        else if (spec.kind == "vision") request.action = "pipeline";
    }
    request.locator = spec.locator;
    request.args = merge_with(spec, args);
    request.with = spec.with;
    request.capability = &capability;
    request.appProfile = app;
    request.locators = context.locators;
    request.runDir = context.runDir;
    request.artifactsDir = context.artifactsDir;
    request.strategiesDir = context.strategiesDir;
    request.timeoutMs = context.defaultTimeoutMs;
    request.mock = context.mock;
    (void)node;
    add_session_from_args(request);
    return request;
}

DriverResult CallExecutor::execute(const Node& node, const Json& raw_args, Scope& scope,
                                   RunContext& context) {
    DriverResult result;
    const Capability* capability = capabilities_.find(node.capability);
    if (!capability) {
        result.error = Error{"capability", "C100", "capability not found: " + node.capability};
        result.message = result.error.message;
        return result;
    }
    const AppProfile* app = apps_.find(capability->app);
    Json args = with_defaults(*capability, raw_args);

    for (const auto& port : capability->params) {
        if (port.required && !port.hasDefault && !args.contains(port.name)) {
            result.error = Error{"capability", "C102",
                                 "missing required argument '" + port.name + "' for " +
                                     capability->id};
            result.message = result.error.message;
            return result;
        }
    }

    // Create declared output directories before the driver runs so batch tools
    // and screenshots can write into a new run tree.
    for (const auto& port : capability->params) {
        if (port.name != "out" && port.name != "output") continue;
        const Json* value = args.find(port.name);
        if (!value || !value->is_string()) continue;
        try {
            const fs::path path = util::u8path(value->as_string());
            if (port.type == "directory") util::ensure_dir(path);
            else util::ensure_dir(path.parent_path());
        } catch (const std::exception&) {
        }
    }

    Error error;
    if (!check_preconditions(*capability, args, scope, context, error)) {
        result.error = error;
        result.message = error.message;
        recorder_.event("call", "error", error.message,
                        Json::Object{{"capability", capability->id}});
        return result;
    }

    bool runtime_handled = false;
    Json attempt_list = Json::array();
    auto record_attempts = [&](const DriverResult& candidate) {
        for (const auto& attempt : candidate.attempts) {
            recorder_.ui_attempt(node.id, capability->id, attempt);
            attempt_list.push(attempt.to_json());
        }
    };

    // App runtimes are used for capabilities that need orchestration beyond a
    // single driver action (currently the router). Mock mode always bypasses
    // them so workflows can run without Cadence installed.
    if (!context.mock && context.runtimes) {
        if (AppRuntime* runtime = context.runtimes->find(capability->app)) {
            if (runtime->handles(capability->id)) {
                runtime_handled = true;
                DriverRequest request;
                request.capabilityId = capability->id;
                request.app = capability->app;
                request.args = args;
                request.capability = capability;
                request.appProfile = app;
                request.runDir = context.runDir;
                request.artifactsDir = context.artifactsDir;
                request.strategiesDir = context.strategiesDir;
                request.timeoutMs = context.defaultTimeoutMs;
                request.mock = context.mock;
                add_session_from_args(request);
                result = runtime->execute(*capability, app, request, drivers_, sessions_);
                record_attempts(result);
                if (result.ok && !verify(*capability, result.outputs, scope, context, error)) {
                    result.ok = false;
                    result.error = error;
                    result.message = error.message;
                }
            }
        }
    }

    std::string requested_session;
    for (const auto& [name, value] : args.fields()) {
        (void)name;
        if (value.is_object() && value.contains("__session")) {
            requested_session = value.get_string("__session");
            break;
        }
    }

    if (!result.ok && !runtime_handled) {
        const DriverChain chain =
            resolve_driver_chain(*capability, app, drivers_, context.mock);
        if (chain.entries.empty()) {
            result.error = Error{"capability", "C106",
                                 "no driver configured for " + capability->id};
        } else {
            bool any_usable = false;
            for (const auto& entry : chain.entries) {
                if (!context.mock && entry.spec.kind == "mock") continue;
                if (!entry.probe.usable()) continue;
                any_usable = true;
                DriverRequest request =
                    build_request(node, *capability, app, entry.spec, args, context);
                DriverResult candidate = entry.driver->execute(request);
                record_attempts(candidate);
                if (candidate.ok) {
                    Error verify_error;
                    if (verify(*capability, candidate.outputs, scope, context, verify_error)) {
                        result = std::move(candidate);
                        break;
                    }
                    result.error = verify_error;
                    result.message = verify_error.message;
                } else {
                    result.error = candidate.error;
                    result.message = candidate.message;
                }
            }
            if (!any_usable) {
                result.error = Error{"capability", "C107",
                                     "no usable driver for " + capability->id};
            }
        }
    }

    result.attempts.clear();
    for (const auto& entry : attempt_list.elements()) {
        DriverAttempt attempt;
        attempt.driver = entry.get_string("driver");
        attempt.kind = entry.get_string("kind");
        attempt.locator = entry.get_string("locator");
        attempt.status = entry.get_string("status");
        attempt.message = entry.get_string("message");
        attempt.confidence = entry.get_number("confidence", 0.0);
        attempt.durationMs = entry.get_int("durationMs", 0);
        attempt.screenshotHash = entry.get_string("screenshotHash");
        result.attempts.push_back(std::move(attempt));
    }

    if (result.ok) {
        const std::string session_id = result.sessionId;
        if (session_id.empty() && !requested_session.empty() && !result.state.empty()) {
            sessions_.update(requested_session, result.state);
        }
        if (!session_id.empty()) {
            const Json* session_value = result.outputs.find("session");
            if (session_value && session_value->is_object()) {
                sessions_.create(capability->app, *session_value,
                                 result.state.empty() ? "ready" : result.state, "driver");
            }
        } else {
            const Json* session_value = nullptr;
            for (const auto& [name, value] : result.outputs.fields()) {
                (void)name;
                if (value.is_object() && value.contains("__session")) {
                    session_value = &value;
                    break;
                }
            }
            if (session_value) {
                sessions_.create(capability->app, *session_value, "ready", "driver");
            }
        }
        if (is_verification(*capability)) {
            const auto& report = result.outputs["report"];
            if (output_is_file_path(report)) recorder_.artifact(report.as_string());
            for (const auto& artifact : result.outputs["artifacts"].elements()) {
                if (output_is_file_path(artifact)) recorder_.artifact(artifact.as_string());
            }
        } else {
            for (const auto& [name, value] : result.outputs.fields()) {
                (void)name;
                if (output_is_file_path(value)) recorder_.artifact(value.as_string());
            }
        }
        recorder_.event("call", "info", capability->id + " completed",
                        Json::Object{{"capability", capability->id}});
    } else {
        if (result.error.code.empty()) {
            result.error = Error{"capability", "C108", "capability failed: " + capability->id};
        }
        if (result.message.empty()) result.message = result.error.message;
        recorder_.event("call", "error", result.error.message,
                        Json::Object{{"capability", capability->id}});
    }
    return result;
}

}  // namespace ac
