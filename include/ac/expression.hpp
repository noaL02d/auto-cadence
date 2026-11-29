#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "ac/ast.hpp"
#include "ac/json.hpp"

namespace ac {

namespace fs = std::filesystem;

// The evaluator is pure with respect to the outside world except for the
// callbacks below and the explicitly whitelisted functions (exists, glob, env).
struct EvalEnvironment {
    std::function<bool(const std::string& name, Json& out)> lookup;
    std::function<bool(const Json& session, const std::string& field, Json& out)> session_field;
    std::function<bool(const Json& session, const std::string& method,
                       const std::vector<Json>& args, const std::vector<std::string>& argNames,
                       Json& out)> session_call;
    fs::path workflowDir;
    fs::path runDir;
};

Json evaluate_expression(const Expr& expression, const EvalEnvironment& env);

bool truthy(const Json& value);
std::string value_to_string(const Json& value);

}  // namespace ac
