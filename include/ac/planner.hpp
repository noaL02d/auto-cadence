#pragma once

#include <string>

#include "ac/driver.hpp"
#include "ac/model.hpp"
#include "ac/registry.hpp"

namespace ac {

struct PlanContext {
    const CapabilityRegistry* capabilities = nullptr;
    const AppRegistry* apps = nullptr;
    const DriverRegistry* drivers = nullptr;
    bool mock = false;
};

ExecutionPlan make_plan(const WorkflowDoc& document, const Json& params,
                        const PlanContext& context, const std::string& runId);

std::string format_plan_text(const ExecutionPlan& plan, bool explain_drivers);

}  // namespace ac
