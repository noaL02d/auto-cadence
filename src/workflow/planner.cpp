#include "ac/planner.hpp"

#include <sstream>

#include "ac/driver_chain.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

class Planner {
public:
    Planner(const PlanContext& context, ExecutionPlan& plan)
        : context_(context), plan_(plan) {}

    void walk(const std::vector<Node>& nodes) {
        for (const auto& node : nodes) {
            if (node.disabled) continue;
            switch (node.kind) {
            case NodeKind::Call:
                plan_call(node);
                break;
            case NodeKind::If:
                walk(node.body);
                walk(node.elseBody);
                break;
            case NodeKind::Foreach:
                walk(node.body);
                break;
            case NodeKind::Try:
                walk(node.body);
                walk(node.onError);
                break;
            default:
                break;
            }
        }
    }

private:
    void plan_call(const Node& node) {
        PlanCall call;
        call.nodeId = node.id.empty() ? "call-" + std::to_string(++counter_) : node.id;
        call.capability = node.capability;

        const Capability* capability = nullptr;
        if (context_.capabilities) capability = context_.capabilities->find(node.capability);
        if (!capability) {
            call.warnings.push_back("capability not found: " + node.capability);
            plan_.calls.push_back(std::move(call));
            return;
        }
        call.app = capability->app;
        for (const auto& output : capability->outputs) call.outputs.push_back(output.name);

        const AppProfile* app = nullptr;
        if (context_.apps) app = context_.apps->find(capability->app);
        if (!app) call.warnings.push_back("app profile not found: " + capability->app);

        if (context_.drivers) {
            const DriverChain chain =
                resolve_driver_chain(*capability, app, *context_.drivers, context_.mock);
            call.selectedDriver = chain.selected;
            for (const auto& entry : chain.entries) {
                PlanDriver driver;
                driver.id = entry.spec.id;
                driver.kind = entry.spec.kind;
                driver.status = entry.probe.text();
                driver.detail = entry.probe.detail;
                call.drivers.push_back(std::move(driver));
            }
            for (const auto& warning : chain.warnings) call.warnings.push_back(warning);
        }

        for (const auto& warning : call.warnings) {
            plan_.warnings.push_back(call.nodeId + ": " + warning);
        }
        plan_.calls.push_back(std::move(call));
    }

    const PlanContext& context_;
    ExecutionPlan& plan_;
    int counter_ = 0;
};

}  // namespace

ExecutionPlan make_plan(const WorkflowDoc& document, const Json& params,
                        const PlanContext& context, const std::string& runId) {
    ExecutionPlan plan;
    plan.workflowId = document.id;
    plan.runId = runId;
    plan.createdAt = util::now_iso8601();
    plan.params = params;
    Planner planner(context, plan);
    planner.walk(document.body);
    return plan;
}

std::string format_plan_text(const ExecutionPlan& plan, bool explain_drivers) {
    std::ostringstream out;
    out << "workflow: " << plan.workflowId << "\n";
    out << "run: " << plan.runId << "\n";
    out << "params: " << plan.params.dump(-1) << "\n";
    out << "calls:\n";
    for (const auto& call : plan.calls) {
        out << "  [" << call.nodeId << "] " << call.capability;
        if (!call.app.empty()) out << " (" << call.app << ")";
        out << "\n";
        out << "    selected: " << (call.selectedDriver.empty() ? "<none>" : call.selectedDriver)
            << "\n";
        if (explain_drivers) {
            out << "    drivers: ";
            for (std::size_t i = 0; i < call.drivers.size(); ++i) {
                if (i) out << " -> ";
                const auto& driver = call.drivers[i];
                out << driver.id << "=" << driver.status;
                if (!driver.detail.empty()) out << " (" << driver.detail << ")";
            }
            out << "\n";
        }
        if (!call.outputs.empty()) {
            out << "    outputs: ";
            for (std::size_t i = 0; i < call.outputs.size(); ++i) {
                if (i) out << ", ";
                out << call.outputs[i];
            }
            out << "\n";
        }
        for (const auto& warning : call.warnings) out << "    warning: " << warning << "\n";
    }
    if (!plan.warnings.empty()) {
        out << "warnings:\n";
        for (const auto& warning : plan.warnings) out << "  - " << warning << "\n";
    }
    return out.str();
}

}  // namespace ac
