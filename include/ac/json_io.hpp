#pragma once

#include <string>

#include "ac/ast.hpp"
#include "ac/json.hpp"

namespace ac {

// Canonical AST <-> JSON projection. The JSON form is the on-disk source of
// truth; the DSL is generated from it and parsed back into it.
Json expr_to_json(const Expr& expr);
Expr expr_from_json(const Json& json, std::string* error = nullptr);

Json node_to_json(const Node& node);
Node node_from_json(const Json& json, std::string* error = nullptr);

Json workflow_to_json(const WorkflowDoc& doc);
WorkflowDoc workflow_from_json(const Json& json, std::string* error = nullptr);

}  // namespace ac
