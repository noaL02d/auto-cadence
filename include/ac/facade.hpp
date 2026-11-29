#pragma once

#include <filesystem>

#include "ac/json.hpp"
#include "ac/run_service.hpp"
#include "ac/workflow_service.hpp"
#include "ac/workspace.hpp"

namespace ac {

class ApplicationFacade {
public:
    explicit ApplicationFacade(const std::filesystem::path& home);

    Workspace& workspace() { return workspace_; }
    WorkflowService& workflows() { return workflows_; }
    RunService& runs() { return runs_; }

    Json doctor();

private:
    Workspace workspace_;
    WorkflowService workflows_;
    RunService runs_;
};

}  // namespace ac
