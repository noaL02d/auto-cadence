#include "ac/validator.hpp"

#include <set>
#include <string>
#include <vector>

#include "ac/driver_chain.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

using ScopeSet = std::set<std::string>;

const std::set<std::string>& builtin_functions() {
    static const std::set<std::string> functions = {
        "join",       "parent",     "dirname",  "filename", "basename", "stem",
        "absolute",   "exists",     "file_exists", "file_size", "env",   "len",
        "lower",      "upper",      "replace",  "json",     "glob",     "contains",
        "starts_with", "ends_with"};
    return functions;
}

void collect_expr(const Expr& expr, const ScopeSet& scope, ValidationReport& report,
                  const std::string& context);

void collect_call_expr(const Expr& expr, const ScopeSet& scope, ValidationReport& report,
                       const std::string& context) {
    if (!expr.target) {
        report.error("V210", "call expression has no callee", expr.span);
        return;
    }
    const Expr& callee = *expr.target;
    if (callee.kind == ExprKind::Variable) {
        // Either a whitelisted function or a user variable holding a function.
        if (builtin_functions().find(callee.text) == builtin_functions().end() &&
            scope.find(callee.text) == scope.end()) {
            report.error("V211", "unknown function: " + callee.text, callee.span);
        }
    } else if (callee.kind == ExprKind::Field) {
        if (callee.target) collect_expr(*callee.target, scope, report, context);
    } else {
        collect_expr(callee, scope, report, context);
    }
    for (const auto& arg : expr.args) collect_expr(arg, scope, report, context);
}

void collect_expr(const Expr& expr, const ScopeSet& scope, ValidationReport& report,
                  const std::string& context) {
    switch (expr.kind) {
    case ExprKind::Null:
    case ExprKind::Bool:
    case ExprKind::Number:
    case ExprKind::String:
        return;
    case ExprKind::List:
        for (const auto& item : expr.items) collect_expr(item, scope, report, context);
        return;
    case ExprKind::Variable:
        if (scope.find(expr.text) == scope.end()) {
            report.error("V201", "undefined variable '" + expr.text + "' in " + context, expr.span);
        }
        return;
    case ExprKind::Field:
        if (!expr.target) {
            report.error("V202", "field access has no target", expr.span);
            return;
        }
        collect_expr(*expr.target, scope, report, context);
        return;
    case ExprKind::Call:
        collect_call_expr(expr, scope, report, context);
        return;
    case ExprKind::Unary:
        if (expr.target) collect_expr(*expr.target, scope, report, context);
        return;
    case ExprKind::Binary:
        if (expr.target) collect_expr(*expr.target, scope, report, context);
        if (expr.right) collect_expr(*expr.right, scope, report, context);
        return;
    }
}

std::string literal_type(const Expr& expr) {
    switch (expr.kind) {
    case ExprKind::String: return "string";
    case ExprKind::Number: return "number";
    case ExprKind::Bool: return "bool";
    case ExprKind::List: return "list";
    case ExprKind::Null: return "null";
    default: return "";
    }
}

bool path_like_argument(const std::string& name) {
    return name == "input" || name == "out" || name == "output" || name == "path" ||
           name == "file" || name == "dir" || name == "directory";
}

class Validator {
public:
    Validator(const WorkflowDoc& document, const ValidateContext& context)
        : document_(document), context_(context) {}

    ValidationReport run() {
        ValidationReport report;
        if (document_.uid.empty()) {
            report.warning("W001", "workflow has no uid; CLI editing and rename will be less stable");
        }
        if (document_.defaultOnError != "stop" && document_.defaultOnError != "continue" &&
            document_.defaultOnError != "pause") {
            report.error("V010", "defaults.on_error must be stop, continue, or pause");
        }
        if (document_.body.empty()) report.warning("W002", "workflow body is empty");

        ScopeSet scope = system_variables();
        for (const auto& param : document_.params) {
            if (scope.find(param.name) != scope.end()) {
                report.error("V011", "duplicate parameter: " + param.name, param.span);
            }
            scope.insert(param.name);
            if (param.hasDefault) collect_expr(param.defaultValue, scope, report, "parameter default");
        }
        for (const auto& [name, value] : document_.vars) {
            collect_expr(value, scope, report, "vars." + name);
            if (name == "INPUT") {
                report.error("V013", "cannot assign to system variable: INPUT", value.span);
            } else if (scope.find(name) != scope.end()) {
                report.warning("V012", "variable shadows an existing name: " + name);
            }
            scope.insert(name);
        }

        std::set<std::string> ids;
        check_nodes(document_.body, scope, report, ids);
        return report;
    }

private:
    static ScopeSet system_variables() {
        return ScopeSet{"INPUT", "RUN_DIR", "RUN_ID", "WORKFLOW_DIR", "ARTIFACTS_DIR",
                        "MOCK"};
    }

    void check_nodes(const std::vector<Node>& nodes, ScopeSet& scope, ValidationReport& report,
                     std::set<std::string>& ids) {
        for (const auto& node : nodes) check_node(node, scope, report, ids);
    }

    void check_node(const Node& node, ScopeSet& scope, ValidationReport& report,
                    std::set<std::string>& ids) {
        if (!node.id.empty()) {
            if (!ids.insert(node.id).second) {
                report.error("V020", "duplicate node id: " + node.id, node.span);
            }
        } else if (node.kind == NodeKind::Call) {
            report.warning("W020", "call node has no id; add [id] to make CLI editing stable",
                           node.span);
        }

        switch (node.kind) {
        case NodeKind::Call:
            check_call(node, scope, report);
            if (!node.asSession.empty()) scope.insert(node.asSession);
            break;
        case NodeKind::Let:
            collect_expr(node.value, scope, report, "let " + node.name);
            if (scope.find(node.name) != scope.end()) {
                report.error("V021", "let redefines '" + node.name + "'", node.span);
            }
            scope.insert(node.name);
            break;
        case NodeKind::If: {
            collect_expr(node.value, scope, report, "if condition");
            ScopeSet then_scope = scope;
            check_nodes(node.body, then_scope, report, ids);
            ScopeSet else_scope = scope;
            check_nodes(node.elseBody, else_scope, report, ids);
            break;
        }
        case NodeKind::Foreach: {
            collect_expr(node.in, scope, report, "foreach source");
            if (node.name == "INPUT") {
                report.error("V013", "cannot assign to system variable: INPUT", node.span);
            }
            ScopeSet child = scope;
            child.insert(node.name);
            check_nodes(node.body, child, report, ids);
            break;
        }
        case NodeKind::Try: {
            if (node.name == "INPUT") {
                report.error("V013", "cannot assign to system variable: INPUT", node.span);
            }
            ScopeSet body_scope = scope;
            check_nodes(node.body, body_scope, report, ids);
            ScopeSet error_scope = scope;
            error_scope.insert(node.name.empty() ? "e" : node.name);
            check_nodes(node.onError, error_scope, report, ids);
            break;
        }
        case NodeKind::Wait:
            collect_expr(node.value, scope, report, "wait condition");
            break;
        case NodeKind::Assert:
            collect_expr(node.value, scope, report, "assert condition");
            break;
        case NodeKind::Fail:
        case NodeKind::Emit:
            collect_expr(node.value, scope, report, "message");
            break;
        }
    }

    void check_call(const Node& node, const ScopeSet& scope, ValidationReport& report) {
        std::set<std::string> arg_names;
        for (const auto& [name, value] : node.args) {
            collect_expr(value, scope, report, "call " + node.capability);
            if (!name.empty() && !arg_names.insert(name).second) {
                report.error("V030", "duplicate argument '" + name + "'", node.span);
            }
            if (path_like_argument(name) && value.kind == ExprKind::String &&
                !value.text.empty() && !util::is_absolute_u8(value.text) &&
                !util::starts_with(value.text, "${")) {
                report.warning("W501", "path argument '" + name + "' should be absolute: " + value.text,
                               node.span);
            }
        }

        const Capability* capability = nullptr;
        if (context_.capabilities) capability = context_.capabilities->find(node.capability);
        if (!capability) {
            report.error("V301", "capability not found: " + node.capability, node.span);
            return;
        }

        for (const auto& port : capability->params) {
            bool provided = false;
            const Expr* provided_expr = nullptr;
            for (const auto& [name, value] : node.args) {
                if (name == port.name) {
                    provided = true;
                    provided_expr = &value;
                }
            }
            if (!provided && port.required && !port.hasDefault) {
                report.error("V302", "missing required argument '" + port.name + "' for " +
                                         node.capability,
                             node.span);
            }
            if (provided_expr) {
                const std::string actual = literal_type(*provided_expr);
                if (!actual.empty() && port.type != "path" && port.type != "file" &&
                    port.type != "directory" && port.type != "list" && port.type != "map" &&
                    port.type != "session" && actual != port.type) {
                    report.warning("W303", "argument '" + port.name + "' expects " + port.type +
                                              ", got " + actual,
                                   provided_expr->span);
                }
            }
        }
        for (const auto& [name, value] : node.args) {
            if (!name.empty() && !capability->param(name)) {
                report.warning("W304", "argument '" + name + "' is not declared by " +
                                          node.capability,
                               value.span);
            }
        }

        const AppProfile* app = nullptr;
        if (context_.apps) app = context_.apps->find(capability->app);
        if (!app) {
            report.warning("W302", "app profile not found: " + capability->app, node.span);
        }
        if (context_.check_drivers && context_.drivers) {
            const DriverChain chain =
                resolve_driver_chain(*capability, app, *context_.drivers, context_.mock);
            for (const auto& warning : chain.warnings) {
                report.warning("W401", warning, node.span);
            }
        }
    }

    const WorkflowDoc& document_;
    const ValidateContext& context_;
};

}  // namespace

ValidationReport validate_workflow(const WorkflowDoc& document, const ValidateContext& context) {
    Validator validator(document, context);
    return validator.run();
}

}  // namespace ac
