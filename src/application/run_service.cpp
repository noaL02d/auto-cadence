#include "ac/run_service.hpp"

#include <algorithm>
#include <sstream>

#include "ac/call_executor.hpp"
#include "ac/interpreter.hpp"
#include "ac/util.hpp"
#include "ac/workflow_service.hpp"

namespace ac {
namespace {

std::string absolute_input(const std::string& input) {
    std::error_code ec;
    fs::path path = util::u8path(input);
    if (path.is_relative()) path = fs::absolute(path, ec);
    path = fs::weakly_canonical(path, ec);
    return util::path_to_utf8(path);
}

std::string join_validation_errors(const ValidationReport& report) {
    std::ostringstream out;
    bool first = true;
    for (const auto& item : report.diagnostics) {
        if (item.severity != "error") continue;
        if (!first) out << "; ";
        first = false;
        out << item.code << " " << item.message;
    }
    return out.str();
}

Json read_json_lines(const fs::path& path) {
    Json out = Json::array();
    std::error_code ec;
    if (!fs::exists(path, ec)) return out;
    const std::string text = util::read_file(path);
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.empty()) continue;
        std::string error;
        Json entry = Json::parse(line, &error);
        if (error.empty()) out.push(std::move(entry));
    }
    return out;
}

}  // namespace

Json map_run_params(const WorkflowDoc& document, const Json& base,
                    const std::vector<std::string>& raw_inputs) {
    Json params = base;
    if (raw_inputs.empty()) return params;

    std::vector<std::string> inputs;
    inputs.reserve(raw_inputs.size());
    for (const auto& input : raw_inputs) inputs.push_back(absolute_input(input));

    params["input"] = inputs.front();
    params["INPUT"] = inputs.front();

    const bool multiple = inputs.size() > 1;
    const ParamDecl* chosen = nullptr;
    if (multiple) {
        for (const auto& param : document.params) {
            if (param.type == "list" || param.name == "boards" || param.name == "inputs") {
                chosen = &param;
                break;
            }
        }
    }
    if (!chosen) {
        for (const auto& param : document.params) {
            if (param.type == "file") {
                chosen = &param;
                break;
            }
        }
    }
    if (!chosen) {
        for (const auto& param : document.params) {
            if (param.type == "list" || param.name == "boards" || param.name == "inputs") {
                chosen = &param;
                break;
            }
        }
    }
    if (chosen) {
        if (chosen->type == "list" || chosen->name == "boards" || chosen->name == "inputs") {
            Json list = Json::array();
            for (const auto& input : inputs) list.push(Json(input));
            params[chosen->name] = std::move(list);
        } else {
            params[chosen->name] = inputs.front();
        }
    }
    return params;
}

RunSummary RunService::start(const RunRequest& request) {
    WorkflowService workflows(workspace_);
    const WorkflowDoc document = workflows.load(request.workflow_id);

    const ValidationReport validation = workflows.validate(request.workflow_id, request.mock);
    if (!validation.ok()) {
        throw AcError("validation", "R010", join_validation_errors(validation));
    }

    const Json params = map_run_params(document, request.params, request.inputs);
    for (const auto& param : document.params) {
        if (param.required && !param.hasDefault && !params.contains(param.name)) {
            throw AcError("validation", "V302", "missing required parameter: " + param.name);
        }
    }

    const std::string run_id =
        util::timestamp_compact() + "_" + request.workflow_id + "_" + util::random_hex(3);
    fs::path root = request.output_root.empty() ? workspace_.runs_dir() : request.output_root;
    const fs::path run_dir = root / run_id;
    util::ensure_dir(run_dir);

    RunRecorder recorder(run_dir, run_id);
    SessionManager sessions(run_dir);

    const ExecutionPlan plan =
        workflows.plan(request.workflow_id, params, request.mock, run_id);
    recorder.plan(plan);

    RunInfo info;
    info.id = run_id;
    info.workflowId = document.id;
    info.workflowUid = document.uid;
    info.status = "running";
    info.startedAt = util::now_iso8601();
    info.dir = run_dir;
    info.params = params;

    recorder.event("run", "info", "run started",
                   Json::Object{{"workflow", document.id}, {"mock", request.mock}});

    RunContext context;
    context.runId = run_id;
    context.params = params;
    context.runDir = run_dir;
    context.artifactsDir = recorder.artifacts_dir();
    context.workflowDir = workflows.workflow_dir(request.workflow_id);
    context.strategiesDir = workspace_.strategies_dir();
    context.mock = request.mock;
    context.explain_drivers = request.explain_drivers;
    context.defaultTimeoutMs = workspace_.config().defaultTimeoutMs;
    context.capabilities = &workspace_.capabilities();
    context.apps = &workspace_.apps();
    context.locators = &workspace_.locators();
    context.drivers = &workspace_.drivers();
    context.runtimes = &workspace_.runtimes();
    context.sessions = &sessions;
    context.recorder = &recorder;

    RunSummary summary;
    summary.info = info;
    summary.inputs = request.inputs.empty() ? 1 : static_cast<int>(request.inputs.size());
    summary.failed = 0;
    summary.succeeded = 0;

    try {
        CallExecutor executor(workspace_.capabilities(), workspace_.apps(), workspace_.drivers(),
                              workspace_.runtimes(), sessions, recorder);
        Interpreter interpreter(executor);
        const Json result = interpreter.run(document, context);
        summary.info.status = "succeeded";
        summary.succeeded = summary.inputs;
        recorder.event("run", "info", "run succeeded");
        (void)result;
    } catch (const AcError& error) {
        summary.info.status = "failed";
        summary.failed = summary.inputs;
        summary.errors.push(error.info().to_json());
        recorder.event("run", "error", error.what());
    } catch (const std::exception& error) {
        summary.info.status = "failed";
        summary.failed = summary.inputs;
        Json entry = Json::object();
        entry["category"] = "runtime";
        entry["code"] = "R399";
        entry["message"] = error.what();
        summary.errors.push(std::move(entry));
        recorder.event("run", "error", error.what());
    }

    summary.info.finishedAt = util::now_iso8601();
    summary.artifacts = recorder.artifacts();
    recorder.session(sessions.snapshot());
    recorder.complete(summary);
    return summary;
}

fs::path RunService::locate_run(const std::string& run_id) const {
    std::error_code ec;
    const fs::path direct = util::u8path(run_id);
    if (direct.is_absolute() && fs::is_directory(direct, ec)) return direct;
    const fs::path root = workspace_.runs_dir();
    if (fs::is_directory(root / run_id, ec)) return root / run_id;
    if (!fs::is_directory(root, ec)) {
        throw AcError("io", "R020", "run not found: " + run_id);
    }
    for (const auto& entry : fs::directory_iterator(root, ec)) {
        if (!entry.is_directory()) continue;
        const std::string name = entry.path().filename().string();
        if (name == run_id || util::starts_with(name, run_id)) return entry.path();
    }
    throw AcError("io", "R020", "run not found: " + run_id);
}

Json RunService::status(const std::string& run_id) const {
    const fs::path dir = locate_run(run_id);
    std::error_code ec;
    const fs::path run_json = dir / "run.json";
    if (fs::exists(run_json, ec)) return load_json_file(run_json);
    Json out = Json::object();
    out["runId"] = dir.filename().string();
    out["status"] = "unknown";
    out["path"] = util::path_to_utf8(dir);
    if (fs::exists(dir / "plan.json", ec)) out["plan"] = load_json_file(dir / "plan.json");
    return out;
}

Json RunService::events(const std::string& run_id) const {
    const fs::path dir = locate_run(run_id);
    return read_json_lines(dir / "events.jsonl");
}

std::vector<Json> RunService::list_runs() const {
    std::vector<Json> runs;
    std::error_code ec;
    const fs::path root = workspace_.runs_dir();
    if (!fs::is_directory(root, ec)) return runs;
    for (const auto& entry : fs::directory_iterator(root, ec)) {
        if (!entry.is_directory()) continue;
        const fs::path run_json = entry.path() / "run.json";
        if (!fs::exists(run_json, ec)) continue;
        try {
            runs.push_back(load_json_file(run_json));
        } catch (const std::exception&) {
        }
    }
    std::sort(runs.begin(), runs.end(), [](const Json& a, const Json& b) {
        return a.get_string("runId") > b.get_string("runId");
    });
    return runs;
}

Json RunService::cancel(const std::string& run_id) const {
    const fs::path dir = locate_run(run_id);
    util::atomic_write(dir / "cancel.requested", util::now_iso8601() + "\n");
    Json out = Json::object();
    out["runId"] = dir.filename().string();
    out["status"] = "cancel-requested";
    out["note"] = "runs are synchronous; this marker is checked between nodes in detached runs";
    return out;
}

}  // namespace ac
