#pragma once

#include "ac/driver.hpp"
#include "ac/model.hpp"
#include "ac/registry.hpp"

namespace ac {

struct ValidateContext {
    const CapabilityRegistry* capabilities = nullptr;
    const AppRegistry* apps = nullptr;
    const DriverRegistry* drivers = nullptr;
    const LocatorStore* locators = nullptr;
    bool check_drivers = true;
    bool mock = false;
};

ValidationReport validate_workflow(const WorkflowDoc& document, const ValidateContext& context);

}  // namespace ac
