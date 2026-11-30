#include "ac/interpreter.hpp"

#include <chrono>
#include <thread>

#include "ac/expression.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

Json error_value(const AcError& error) {
    const Error& info = error.info();
    Json out = info.to_json();
    return out;
}

}  // namespace

Json Interpreter::run(const WorkflowDoc& document, RunContext& context) {
    on_error_ = document.defaultOnError;
    Scope global;

    global.set("RUN_DIR", util::path_to_utf8(context.runDir));
    global.set("RUN_ID", context.runId);
    global.set("WORKFLOW_DIR", util::path_to_utf8(context.workflowDir));
    global.set("ARTIFACTS_DIR", util::path_to_utf8(context.artifactsDir));
    global.set("MOCK", context.mock);
    // Keep INPUT visible while parameter defaults are evaluated; each file
    // rebinds it in a child scope below.
    if (const Json* input = context.params.find("input")) {
        global.set("INPUT", *input);
    } else if (!context.inputs.empty()) {
        global.set("INPUT", Json(context.inputs.front()));
    }

    for (const auto& param : document.params) {
        if (context.params.contains(param.name)) {
            global.set(param.name, context.params[param.name]);
            continue;
        }
        if (param.hasDefault) {
            global.set(param.name, eval(param.defaultValue, global, context));
            continue;
        }
        if (param.required) {
            throw AcError("validation", "V302",
                          "missing required parameter: " + param.name);
        }
        global.set(param.name, Json());
    }

    // A file param bound to the whole selection is rebound to the current file
    // so legacy `foreach board in boards` bodies still run once per input.
    const ParamDecl* input_param = nullptr;
    for (const auto& param : document.params) {
        if (param.type != "file") continue;
        const Json* value = context.params.find(param.name);
        if (value && value->is_array()) {
            input_param = &param;
            break;
        }
    }
    if (!input_param) {
        for (const auto& param : document.params) {
            if (param.type != "list") continue;
            const Json* value = context.params.find(param.name);
            if (value && value->is_array()) {
                input_param = &param;
                break;
            }
        }
    }

    auto exec_once = [&](const Json& input) {
        Scope scope(&global);
        if (!input.is_null()) {
            scope.set("INPUT", input);
            if (input_param) scope.set(input_param->name, input);
        }
        for (const auto& [name, value] : document.vars) {
            if (name == "INPUT") {
                throw AcError("runtime", "R203", "INPUT is read-only");
            }
            scope.set(name, eval(value, scope, context));
        }
        exec_nodes(document.body, scope, context);
    };

    if (context.inputs.empty()) {
        const Json* input = context.params.find("input");
        exec_once(input ? *input : Json());
    } else {
        for (const auto& path : context.inputs) exec_once(Json(path));
    }

    if (context.sessions && context.recorder) {
        context.recorder->session(context.sessions->snapshot());
    }

    Json result = Json::object();
    result["status"] = "succeeded";
    Json artifacts = Json::array();
    if (context.recorder) {
        for (const auto& path : context.recorder->artifacts()) artifacts.push(Json(path));
    }
    result["artifacts"] = std::move(artifacts);
    return result;
}

void Interpreter::exec_nodes(const std::vector<Node>& nodes, Scope& scope, RunContext& context) {
    for (const auto& node : nodes) {
        if (node.disabled) {
            if (context.recorder) {
                context.recorder->event("skip", "debug",
                                        "skipped node " + (node.id.empty() ? to_string(node.kind)
                                                                           : node.id));
            }
            continue;
        }
        const std::string label = node.id.empty() ? to_string(node.kind) : node.id;
        try {
            exec_node(node, scope, context);
        } catch (const AcError& error) {
            if (on_error_ != "continue") throw;
            if (context.recorder) {
                context.recorder->event("error", "error",
                                        "continued after node " + label + ": " + error.what());
            }
        }
    }
}

void Interpreter::exec_node(const Node& node, Scope& scope, RunContext& context) {
    const std::string label = node.id.empty() ? to_string(node.kind) : node.id;
    switch (node.kind) {
    case NodeKind::Call: {
        Json args = Json::object();
        for (const auto& [name, value] : node.args) {
            if (name.empty()) continue;
            args[name] = eval(value, scope, context);
        }
        // Positional arguments map, in order, to declared parameters.
        std::size_t position = 0;
        for (const auto& [name, value] : node.args) {
            if (!name.empty()) continue;
            const Capability* capability =
                context.capabilities ? context.capabilities->find(node.capability) : nullptr;
            if (capability && position < capability->params.size()) {
                args[capability->params[position].name] = eval(value, scope, context);
            }
            ++position;
        }
        DriverResult result = executor_.execute(node, args, scope, context);
        if (!result.ok) {
            AcError error(result.error.code.empty()
                              ? Error{"runtime", "R300", "capability failed: " + node.capability}
                              : result.error);
            throw error;
        }
        if (!node.asSession.empty()) {
            const Json* session_value = result.outputs.find("session");
            scope.set(node.asSession, session_value ? *session_value : result.outputs);
        }
        break;
    }
    case NodeKind::Let:
        if (node.name == "INPUT") {
            throw AcError("runtime", "R203", "INPUT is read-only");
        }
        scope.set(node.name, eval(node.value, scope, context));
        break;
    case NodeKind::If: {
        if (truthy(eval(node.value, scope, context))) {
            Scope child(&scope);
            exec_nodes(node.body, child, context);
        } else {
            Scope child(&scope);
            exec_nodes(node.elseBody, child, context);
        }
        break;
    }
    case NodeKind::Foreach: {
        if (node.name == "INPUT") {
            throw AcError("runtime", "R203", "INPUT is read-only");
        }
        const Json source = eval(node.in, scope, context);
        Json items = Json::array();
        if (source.is_array()) {
            items = source;
        } else if (source.is_null()) {
            // no iterations
        } else if (source.is_object()) {
            for (const auto& [key, value] : source.fields()) items.push(value);
        } else {
            items.push(source);
        }
        std::size_t index = 0;
        for (const auto& item : items.elements()) {
            Scope child(&scope);
            child.set(node.name, item);
            child.set("INDEX", static_cast<long long>(index));
            exec_nodes(node.body, child, context);
            ++index;
        }
        break;
    }
    case NodeKind::Try: {
        if (node.name == "INPUT") {
            throw AcError("runtime", "R203", "INPUT is read-only");
        }
        try {
            Scope child(&scope);
            exec_nodes(node.body, child, context);
        } catch (const AcError& error) {
            Scope child(&scope);
            child.set(node.name.empty() ? "e" : node.name, error_value(error));
            exec_nodes(node.onError, child, context);
        } catch (const std::exception& error) {
            Scope child(&scope);
            Json value = Json::object();
            value["category"] = "runtime";
            value["code"] = "R399";
            value["message"] = error.what();
            child.set(node.name.empty() ? "e" : node.name, std::move(value));
            exec_nodes(node.onError, child, context);
        }
        break;
    }
    case NodeKind::Wait: {
        const int timeout_ms = node.timeoutMs > 0 ? node.timeoutMs : context.defaultTimeoutMs;
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
        while (true) {
            if (truthy(eval(node.value, scope, context))) break;
            if (std::chrono::steady_clock::now() >= deadline) {
                throw AcError("timeout", "W100",
                              "wait condition timed out after " + std::to_string(timeout_ms) +
                                  "ms at node " + label);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        break;
    }
    case NodeKind::Assert: {
        if (!truthy(eval(node.value, scope, context))) {
            throw AcError("assertion", "A001",
                          node.message.empty() ? "assertion failed at node " + label
                                               : node.message);
        }
        break;
    }
    case NodeKind::Fail: {
        const std::string message = value_to_string(eval(node.value, scope, context));
        throw AcError("workflow", "W001", message.empty() ? "workflow failed" : message);
    }
    case NodeKind::Emit: {
        const std::string message = value_to_string(eval(node.value, scope, context));
        if (context.recorder) context.recorder->event("emit", "info", message);
        break;
    }
    }
}

Json Interpreter::eval(const Expr& expression, Scope& scope, RunContext& context) {
    return evaluate_expression(expression, make_eval_environment(scope, context));
}

}  // namespace ac
