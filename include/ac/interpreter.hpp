#pragma once

#include <string>
#include <vector>

#include "ac/call_executor.hpp"
#include "ac/run_context.hpp"
#include "ac/scope.hpp"

namespace ac {

class Interpreter {
public:
    explicit Interpreter(CallExecutor& executor) : executor_(executor) {}

    // Executes the workflow and returns diagnostics (artifact list, status).
    // Throws AcError on failure.
    Json run(const WorkflowDoc& document, RunContext& context);

private:
    void exec_nodes(const std::vector<Node>& nodes, Scope& scope, RunContext& context);
    void exec_node(const Node& node, Scope& scope, RunContext& context);
    Json eval(const Expr& expression, Scope& scope, RunContext& context);

    CallExecutor& executor_;
    std::string on_error_ = "stop";
};

}  // namespace ac
