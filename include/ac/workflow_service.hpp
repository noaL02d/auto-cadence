#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "ac/model.hpp"
#include "ac/workspace.hpp"

namespace ac {

namespace fs = std::filesystem;

struct WorkflowEntry {
    std::string id;
    std::string name;
    std::string uid;
    std::string version;
    fs::path dir;

    Json to_json() const;
};

struct StepPatch {
    bool has_timeout = false;
    int timeout_ms = 0;
    bool has_note = false;
    std::string note;
    bool has_disabled = false;
    bool disabled = false;
    bool has_as = false;
    std::string as_session;
    bool has_capability = false;
    std::string capability;
};

class WorkflowService {
public:
    explicit WorkflowService(Workspace& workspace) : workspace_(workspace) {}

    std::vector<WorkflowEntry> list() const;
    WorkflowEntry info(const std::string& id) const;
    bool exists(const std::string& id) const;
    WorkflowDoc load(const std::string& id) const;
    fs::path workflow_dir(const std::string& id) const;

    std::string dsl(const std::string& id) const;
    std::string create(const std::string& id, const std::string& name = "");
    std::string rename(const std::string& id, const std::string& new_id,
                       const std::string& new_name = "");
    void remove(const std::string& id);

    std::string apply(const std::string& id, const std::string& source);
    ValidationReport validate(const std::string& id, bool mock = false) const;
    ExecutionPlan plan(const std::string& id, const Json& params, bool mock,
                       const std::string& run_id) const;
    Json view(const std::string& id, bool mock = false) const;

    std::string step_add(const std::string& id, const std::string& step_id,
                         const std::string& capability,
                         const std::vector<std::pair<std::string, std::string>>& args,
                         const std::string& as_session, const std::string& after);
    std::string step_modify(const std::string& id, const std::string& step_id,
                            const StepPatch& patch,
                            const std::vector<std::pair<std::string, std::string>>& args);
    std::string step_move(const std::string& id, const std::string& step_id,
                          const std::string& anchor, bool before);
    std::string step_delete(const std::string& id, const std::string& step_id);
    std::string step_enable(const std::string& id, const std::string& step_id, bool enabled);

    std::string var_set(const std::string& id, const std::string& name,
                        const std::string& expression);
    std::string var_delete(const std::string& id, const std::string& name);

    bool fmt(const std::string& id, bool check);

private:
    WorkflowDoc load_document(const std::string& id) const;
    void save_document(const WorkflowDoc& document) const;
    void save_checked(const WorkflowDoc& document) const;
    std::string save_and_diff(const WorkflowDoc& before, const WorkflowDoc& after) const;

    Workspace& workspace_;
};

// Line-oriented unified diff (no external dependency).
std::string unified_diff(const std::string& before, const std::string& after,
                         const std::string& before_name = "before",
                         const std::string& after_name = "after");

}  // namespace ac
