#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "ac/model.hpp"
#include "ac/workspace.hpp"

namespace ac {

namespace fs = std::filesystem;

struct RunRequest {
    std::string workflow_id;
    std::vector<std::string> inputs;
    Json params = Json::object();
    fs::path output_root;
    bool mock = false;
    bool explain_drivers = false;
};

// Maps CLI --input values onto the workflow's file/list parameter.
Json map_run_params(const WorkflowDoc& document, const Json& base,
                    const std::vector<std::string>& inputs);

class RunService {
public:
    explicit RunService(Workspace& workspace) : workspace_(workspace) {}

    RunSummary start(const RunRequest& request);
    Json status(const std::string& run_id) const;
    Json events(const std::string& run_id) const;
    std::vector<Json> list_runs() const;
    Json cancel(const std::string& run_id) const;

    fs::path locate_run(const std::string& run_id) const;

private:
    Workspace& workspace_;
};

}  // namespace ac
