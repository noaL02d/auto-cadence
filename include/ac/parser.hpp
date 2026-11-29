#pragma once

#include <string>
#include <string_view>

#include "ac/ast.hpp"
#include "ac/error.hpp"

namespace ac {

struct ParseResult {
    bool ok = false;
    WorkflowDoc document;
    Expr expression;
    std::string error;
    SourceSpan span;
};

ParseResult parse_workflow_dsl(std::string_view source);
ParseResult parse_expression_dsl(std::string_view source);

// Throws DslError. Used by the CLI where the caller wants to surface the error.
Expr parse_expression_or_throw(std::string_view source);

}  // namespace ac
