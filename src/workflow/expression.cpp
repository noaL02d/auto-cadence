#include "ac/expression.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include "ac/error.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

[[noreturn]] void runtime_error(const std::string& code, const std::string& message) {
    throw AcError("runtime", code, message);
}

double as_number(const Json& value, const std::string& what) {
    if (!value.is_number()) runtime_error("R210", what + " must be a number");
    return value.as_number();
}

std::string as_string(const Json& value, const std::string& what) {
    if (!value.is_string()) runtime_error("R211", what + " must be a string");
    return value.as_string();
}

std::string number_to_string(double value) {
    if (std::floor(value) == value && std::fabs(value) < 9.0e15) {
        return std::to_string(static_cast<long long>(value));
    }
    std::ostringstream out;
    out.precision(15);
    out << value;
    return out.str();
}

std::string normalize_path(const std::string& text) {
    std::string value = text;
    std::replace(value.begin(), value.end(), '\\', '/');
    return value;
}

std::string path_join(const std::vector<Json>& args) {
    if (args.empty()) return "";
    fs::path result;
    for (const auto& arg : args) {
        const std::string part = value_to_string(arg);
        if (part.empty()) continue;
        if (result.empty()) {
            result = util::u8path(part);
        } else {
            result /= util::u8path(part);
        }
    }
    return normalize_path(util::path_to_utf8(result));
}

bool wildcard_match(std::string_view pattern, std::string_view text) {
    std::size_t pi = 0;
    std::size_t ti = 0;
    std::size_t star = std::string_view::npos;
    std::size_t mark = 0;
    while (ti < text.size()) {
        if (pi < pattern.size() && (pattern[pi] == '?' || pattern[pi] == text[ti])) {
            ++pi;
            ++ti;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star = pi++;
            mark = ti;
        } else if (star != std::string_view::npos) {
            pi = star + 1;
            ti = ++mark;
        } else {
            return false;
        }
    }
    while (pi < pattern.size() && pattern[pi] == '*') ++pi;
    return pi == pattern.size();
}

Json glob_paths(const std::string& pattern) {
    Json result = Json::array();
    const fs::path pattern_path = util::u8path(normalize_path(pattern));
    const std::string filename_pattern = util::path_to_utf8(pattern_path.filename());
    fs::path directory = pattern_path.parent_path();
    if (directory.empty()) directory = fs::current_path();
    std::error_code ec;
    if (!fs::is_directory(directory, ec)) return result;
    std::vector<std::string> matches;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        const std::string name = util::path_to_utf8(entry.path().filename());
        if (wildcard_match(filename_pattern, name)) {
            matches.push_back(normalize_path(util::path_to_utf8(entry.path())));
        }
    }
    std::sort(matches.begin(), matches.end());
    for (auto& match : matches) result.push(Json(match));
    return result;
}

bool is_session(const Json& value) {
    return value.is_object() && value.contains("__session");
}

Json eval(const Expr& expr, const EvalEnvironment& env);

Json eval_call(const Expr& expr, const EvalEnvironment& env) {
    if (!expr.target) runtime_error("R220", "call expression has no callee");
    const Expr& callee = *expr.target;

    // Session method: app.ready(...), app.state(...)
    if (callee.kind == ExprKind::Field && callee.target) {
        Json receiver = eval(*callee.target, env);
        if (is_session(receiver)) {
            std::vector<Json> args;
            std::vector<std::string> names;
            for (std::size_t i = 0; i < expr.args.size(); ++i) {
                args.push_back(eval(expr.args[i], env));
                names.push_back(i < expr.argNames.size() ? expr.argNames[i] : "");
            }
            Json out;
            if (env.session_call && env.session_call(receiver, callee.text, args, names, out)) {
                return out;
            }
            runtime_error("R221", "session method failed: " + callee.text);
        }
    }

    const std::string name = expr.name();
    std::vector<Json> args;
    for (const auto& arg : expr.args) args.push_back(eval(arg, env));

    if (name == "join") return Json(path_join(args));
    if (name == "parent" || name == "dirname") {
        if (args.size() != 1) runtime_error("R230", name + " expects one argument");
        return Json(normalize_path(
            util::path_to_utf8(util::u8path(as_string(args[0], name)).parent_path())));
    }
    if (name == "filename" || name == "basename") {
        if (args.size() != 1) runtime_error("R231", name + " expects one argument");
        return Json(util::path_to_utf8(util::u8path(as_string(args[0], name)).filename()));
    }
    if (name == "stem") {
        if (args.size() != 1) runtime_error("R232", "stem expects one argument");
        return Json(util::path_to_utf8(util::u8path(as_string(args[0], name)).stem()));
    }
    if (name == "absolute") {
        if (args.size() != 1) runtime_error("R233", "absolute expects one argument");
        std::error_code ec;
        auto path = fs::weakly_canonical(util::u8path(as_string(args[0], name)), ec);
        if (ec) path = fs::absolute(util::u8path(as_string(args[0], name)));
        return Json(normalize_path(util::path_to_utf8(path)));
    }
    if (name == "exists" || name == "file_exists") {
        if (args.size() != 1) runtime_error("R234", name + " expects one argument");
        std::error_code ec;
        return Json(fs::exists(util::u8path(as_string(args[0], name)), ec));
    }
    if (name == "file_size") {
        if (args.size() != 1) runtime_error("R235", "file_size expects one argument");
        std::error_code ec;
        const auto size = fs::file_size(util::u8path(as_string(args[0], name)), ec);
        return Json(ec ? 0.0 : static_cast<double>(size));
    }
    if (name == "env") {
        if (args.size() != 1) runtime_error("R236", "env expects one argument");
        const std::string value = util::get_env(as_string(args[0], name));
        return value.empty() ? Json() : Json(value);
    }
    if (name == "len") {
        if (args.size() != 1) runtime_error("R237", "len expects one argument");
        return Json(static_cast<long long>(args[0].size()));
    }
    if (name == "lower") {
        if (args.size() != 1) runtime_error("R238", "lower expects one argument");
        return Json(util::lower(value_to_string(args[0])));
    }
    if (name == "upper") {
        if (args.size() != 1) runtime_error("R239", "upper expects one argument");
        return Json(util::upper(value_to_string(args[0])));
    }
    if (name == "replace") {
        if (args.size() != 3) runtime_error("R240", "replace expects three arguments");
        return Json(util::replace_all(value_to_string(args[0]), value_to_string(args[1]),
                                      value_to_string(args[2])));
    }
    if (name == "json") {
        if (args.size() != 1) runtime_error("R241", "json expects one argument");
        return Json(args[0].dump(-1));
    }
    if (name == "glob") {
        if (args.size() != 1) runtime_error("R242", "glob expects one argument");
        return glob_paths(value_to_string(args[0]));
    }
    if (name == "contains") {
        if (args.size() != 2) runtime_error("R243", "contains expects two arguments");
        return Json(value_to_string(args[0]).find(value_to_string(args[1])) != std::string::npos);
    }
    if (name == "starts_with") {
        if (args.size() != 2) runtime_error("R244", "starts_with expects two arguments");
        return Json(util::starts_with(value_to_string(args[0]), value_to_string(args[1])));
    }
    if (name == "ends_with") {
        if (args.size() != 2) runtime_error("R245", "ends_with expects two arguments");
        return Json(util::ends_with(value_to_string(args[0]), value_to_string(args[1])));
    }
    runtime_error("R222", "unknown function: " + name);
}

Json eval(const Expr& expr, const EvalEnvironment& env) {
    switch (expr.kind) {
    case ExprKind::Null:
        return Json();
    case ExprKind::Bool:
        return Json(expr.boolean);
    case ExprKind::Number:
        return Json(expr.number);
    case ExprKind::String:
        return Json(expr.text);
    case ExprKind::List: {
        Json out = Json::array();
        for (const auto& item : expr.items) out.push(eval(item, env));
        return out;
    }
    case ExprKind::Variable: {
        Json value;
        if (!env.lookup || !env.lookup(expr.text, value)) {
            runtime_error("R201", "undefined variable: " + expr.text);
        }
        return value;
    }
    case ExprKind::Field: {
        if (!expr.target) runtime_error("R202", "field access has no target");
        Json receiver = eval(*expr.target, env);
        if (is_session(receiver) && env.session_field) {
            Json out;
            if (env.session_field(receiver, expr.text, out)) return out;
        }
        if (receiver.is_object() && receiver.contains(expr.text)) {
            return receiver[expr.text];
        }
        runtime_error("R203", "field not found: " + expr.text);
    }
    case ExprKind::Call:
        return eval_call(expr, env);
    case ExprKind::Unary: {
        if (!expr.target) runtime_error("R204", "unary expression has no operand");
        if (expr.text == "not" || expr.text == "!") {
            return Json(!truthy(eval(*expr.target, env)));
        }
        if (expr.text == "-") {
            return Json(-as_number(eval(*expr.target, env), "unary -"));
        }
        runtime_error("R205", "unknown unary operator: " + expr.text);
    }
    case ExprKind::Binary: {
        if (!expr.target || !expr.right) runtime_error("R206", "binary expression is incomplete");
        if (expr.text == "??") {
            Json left = eval(*expr.target, env);
            return left.is_null() ? eval(*expr.right, env) : left;
        }
        if (expr.text == "and") {
            Json left = eval(*expr.target, env);
            return Json(truthy(left) && truthy(eval(*expr.right, env)));
        }
        if (expr.text == "or") {
            Json left = eval(*expr.target, env);
            return Json(truthy(left) || truthy(eval(*expr.right, env)));
        }
        const Json left = eval(*expr.target, env);
        const Json right = eval(*expr.right, env);
        if (expr.text == "==") return Json(left == right);
        if (expr.text == "!=") return Json(!(left == right));
        if (expr.text == "+") {
            if (left.is_number() && right.is_number()) {
                return Json(left.as_number() + right.as_number());
            }
            if (left.is_array() && right.is_array()) {
                Json::Array copy = left.elements();
                for (const auto& item : right.elements()) copy.push_back(item);
                return Json(std::move(copy));
            }
            return Json(value_to_string(left) + value_to_string(right));
        }
        if (expr.text == "-" || expr.text == "*" || expr.text == "/") {
            const double a = as_number(left, expr.text);
            const double b = as_number(right, expr.text);
            if (expr.text == "-") return Json(a - b);
            if (expr.text == "*") return Json(a * b);
            if (b == 0.0) runtime_error("R207", "division by zero");
            return Json(a / b);
        }
        if (expr.text == ">" || expr.text == ">=" || expr.text == "<" || expr.text == "<=") {
            double a = 0;
            double b = 0;
            if (left.is_number() && right.is_number()) {
                a = left.as_number();
                b = right.as_number();
            } else {
                const std::string sa = value_to_string(left);
                const std::string sb = value_to_string(right);
                const int cmp = sa.compare(sb);
                a = static_cast<double>(cmp);
                b = 0;
            }
            if (expr.text == ">") return Json(a > b);
            if (expr.text == ">=") return Json(a >= b);
            if (expr.text == "<") return Json(a < b);
            return Json(a <= b);
        }
        runtime_error("R208", "unknown binary operator: " + expr.text);
    }
    }
    return Json();
}

}  // namespace

bool truthy(const Json& value) {
    switch (value.type()) {
    case Json::Type::Null: return false;
    case Json::Type::Bool: return value.as_bool();
    case Json::Type::Number: return value.as_number() != 0.0;
    case Json::Type::String: return !value.as_string().empty();
    case Json::Type::Array: return !value.elements().empty();
    case Json::Type::Object: return !value.fields().empty();
    }
    return false;
}

std::string value_to_string(const Json& value) {
    switch (value.type()) {
    case Json::Type::Null: return "";
    case Json::Type::Bool: return value.as_bool() ? "true" : "false";
    case Json::Type::Number: return number_to_string(value.as_number());
    case Json::Type::String: return value.as_string();
    default: return value.dump(-1);
    }
}

Json evaluate_expression(const Expr& expression, const EvalEnvironment& env) {
    return eval(expression, env);
}

}  // namespace ac
