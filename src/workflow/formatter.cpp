#include "ac/formatter.hpp"

#include <cmath>
#include <cstdio>
#include <sstream>

#include "ac/json.hpp"

namespace ac {
namespace {

int precedence(const Expr& expr) {
    if (expr.kind == ExprKind::Binary) {
        if (expr.text == "??") return 1;
        if (expr.text == "or") return 2;
        if (expr.text == "and") return 3;
        if (expr.text == "==" || expr.text == "!=" || expr.text == ">" ||
            expr.text == ">=" || expr.text == "<" || expr.text == "<=") {
            return 4;
        }
        if (expr.text == "+" || expr.text == "-") return 5;
        if (expr.text == "*" || expr.text == "/") return 6;
        return 5;
    }
    if (expr.kind == ExprKind::Unary) return 7;
    return 8;
}

std::string number_text(double value) {
    if (std::floor(value) == value && std::fabs(value) < 9.0e15) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(value));
        return buffer;
    }
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.10g", value);
    return buffer;
}

std::string duration_text(double milliseconds) {
    const long long ms = static_cast<long long>(std::llround(milliseconds));
    if (ms > 0 && ms % 3600000 == 0) return std::to_string(ms / 3600000) + "h";
    if (ms > 0 && ms % 60000 == 0) return std::to_string(ms / 60000) + "m";
    if (ms > 0 && ms % 1000 == 0) return std::to_string(ms / 1000) + "s";
    return std::to_string(ms) + "ms";
}

std::string fmt_expr(const Expr& expr, int parent_precedence = 0, bool right_child = false);

std::string wrap(const Expr& expr, int parent_precedence, bool right_child) {
    const int prec = precedence(expr);
    std::string text = fmt_expr(expr);
    const bool need_parens = prec < parent_precedence ||
                             (right_child && prec == parent_precedence &&
                              (expr.text == "-" || expr.text == "/" || expr.text == "??" ||
                               expr.text == "and" || expr.text == "or"));
    return need_parens ? "(" + text + ")" : text;
}

std::string fmt_expr(const Expr& expr, int, bool) {
    switch (expr.kind) {
    case ExprKind::Null:
        return "null";
    case ExprKind::Bool:
        return expr.boolean ? "true" : "false";
    case ExprKind::Number:
        return expr.duration ? duration_text(expr.number) : number_text(expr.number);
    case ExprKind::String:
        return "\"" + json_escape(expr.text) + "\"";
    case ExprKind::List: {
        std::string out = "[";
        for (std::size_t i = 0; i < expr.items.size(); ++i) {
            if (i) out += ", ";
            out += fmt_expr(expr.items[i]);
        }
        out += "]";
        return out;
    }
    case ExprKind::Variable:
        return expr.text;
    case ExprKind::Field: {
        std::string target = expr.target ? wrap(*expr.target, 8, false) : "";
        return target + "." + expr.text;
    }
    case ExprKind::Call: {
        std::string callee = expr.target ? wrap(*expr.target, 8, false) : "";
        std::string out = callee + "(";
        for (std::size_t i = 0; i < expr.args.size(); ++i) {
            if (i) out += ", ";
            if (i < expr.argNames.size() && !expr.argNames[i].empty()) {
                out += expr.argNames[i] + ": ";
            }
            out += fmt_expr(expr.args[i]);
        }
        out += ")";
        return out;
    }
    case ExprKind::Unary: {
        const std::string op = expr.text;
        std::string operand = expr.target ? wrap(*expr.target, 7, false) : "";
        if (op == "not") return "not " + operand;
        return op + operand;
    }
    case ExprKind::Binary: {
        const int prec = precedence(expr);
        const std::string left = expr.target ? wrap(*expr.target, prec, false) : "";
        const std::string right = expr.right ? wrap(*expr.right, prec, true) : "";
        return left + " " + expr.text + " " + right;
    }
    }
    return "null";
}

std::string indent_text(int level) {
    return std::string(static_cast<std::size_t>(level * 2), ' ');
}

std::string version_text(const std::string& version) {
    // "2.0.0" -> "2", "2.1.0" -> "2.1"
    std::istringstream stream(version);
    std::string major;
    std::string minor;
    std::string patch;
    std::getline(stream, major, '.');
    std::getline(stream, minor, '.');
    std::getline(stream, patch, '.');
    if (major.empty()) return "2";
    if (minor.empty() || minor == "0") return major;
    return major + "." + minor;
}

std::string format_node(const Node& node, int level);

void format_body(const std::vector<Node>& body, int level, std::ostringstream& out) {
    for (const auto& node : body) out << format_node(node, level);
}

std::string format_node(const Node& node, int level) {
    std::ostringstream out;
    const std::string pad = indent_text(level);
    if (!node.note.empty()) out << pad << "# " << node.note << "\n";
    out << pad;
    if (node.disabled) out << "disable ";
    if (!node.id.empty()) out << "[" << node.id << "] ";

    switch (node.kind) {
    case NodeKind::Call: {
        out << "call " << node.capability << "(";
        for (std::size_t i = 0; i < node.args.size(); ++i) {
            if (i) out << ", ";
            if (!node.args[i].first.empty()) out << node.args[i].first << ": ";
            out << fmt_expr(node.args[i].second);
        }
        out << ")";
        if (!node.asSession.empty()) out << " as " << node.asSession;
        out << "\n";
        break;
    }
    case NodeKind::Let:
        out << "let " << node.name << " = " << fmt_expr(node.value) << "\n";
        break;
    case NodeKind::If:
        out << "if " << fmt_expr(node.value) << " {\n";
        format_body(node.body, level + 1, out);
        out << pad << "}";
        if (!node.elseBody.empty()) {
            out << " else {\n";
            format_body(node.elseBody, level + 1, out);
            out << pad << "}";
        }
        out << "\n";
        break;
    case NodeKind::Foreach:
        out << "foreach " << node.name << " in " << fmt_expr(node.in) << " {\n";
        format_body(node.body, level + 1, out);
        out << pad << "}\n";
        break;
    case NodeKind::Try:
        out << "try {\n";
        format_body(node.body, level + 1, out);
        out << pad << "} on error " << node.name << " {\n";
        format_body(node.onError, level + 1, out);
        out << pad << "}\n";
        break;
    case NodeKind::Wait:
        out << "wait " << fmt_expr(node.value);
        if (node.timeoutMs > 0) out << " timeout " << duration_text(node.timeoutMs);
        out << "\n";
        break;
    case NodeKind::Assert:
        out << "assert " << fmt_expr(node.value);
        if (!node.message.empty()) out << ", \"" << json_escape(node.message) << "\"";
        out << "\n";
        break;
    case NodeKind::Fail:
        out << "fail " << fmt_expr(node.value) << "\n";
        break;
    case NodeKind::Emit:
        out << "emit " << fmt_expr(node.value) << "\n";
        break;
    }
    return out.str();
}

}  // namespace

std::string format_expression(const Expr& expression) {
    return fmt_expr(expression);
}

std::string format_workflow(const WorkflowDoc& document) {
    std::ostringstream out;
    out << "workflow " << document.id << "(version: " << version_text(document.version);
    if (!document.name.empty() && document.name != document.id) {
        out << ", name: \"" << json_escape(document.name) << "\"";
    }
    out << ") {\n";

    if (!document.params.empty()) {
        out << indent_text(1) << "params {\n";
        for (const auto& param : document.params) {
            out << indent_text(2) << param.name << ": " << param.type;
            if (!param.extensions.empty()) {
                out << "[";
                for (std::size_t i = 0; i < param.extensions.size(); ++i) {
                    if (i) out << ", ";
                    out << param.extensions[i];
                }
                out << "]";
            }
            if (param.required) out << " required";
            if (param.hasDefault) out << " = " << fmt_expr(param.defaultValue);
            out << "\n";
        }
        out << indent_text(1) << "}\n";
    }

    if (!document.vars.empty()) {
        out << indent_text(1) << "vars {\n";
        for (const auto& [name, value] : document.vars) {
            out << indent_text(2) << name << ": " << fmt_expr(value) << "\n";
        }
        out << indent_text(1) << "}\n";
    }

    out << indent_text(1) << "defaults {\n";
    out << indent_text(2) << "timeout: " << duration_text(document.defaultTimeoutMs) << "\n";
    out << indent_text(2) << "on_error: " << document.defaultOnError << "\n";
    out << indent_text(1) << "}\n";

    if (!document.body.empty()) out << "\n";
    format_body(document.body, 1, out);

    out << "}\n";
    return out.str();
}

}  // namespace ac
