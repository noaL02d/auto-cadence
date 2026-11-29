#pragma once

#include <string>

#include "ac/ast.hpp"

namespace ac {

// Render the canonical AST as human-readable DSL. The formatter is idempotent:
// Format(Parse(Format(ast))) == Format(ast).
std::string format_workflow(const WorkflowDoc& document);
std::string format_expression(const Expr& expression);

}  // namespace ac
