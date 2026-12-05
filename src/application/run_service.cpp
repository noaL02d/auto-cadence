#include "ac/run_service.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

#include "ac/call_executor.hpp"
#include "ac/interpreter.hpp"
#include "ac/planner.hpp"
#include "ac/scope.hpp"
#include "ac/util.hpp"
#include "ac/verification.hpp"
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

bool path_type(const std::string& type) {
    return type == "file" || type == "path" || type == "image" || type == "directory";
}

std::string absolute_path_text(const std::string& text) {
    std::error_code ec;
    fs::path path = util::u8path(text);
    if (path.is_relative()) path = fs::absolute(path, ec);
    if (fs::exists(path, ec)) path = fs::weakly_canonical(path, ec);
    return util::path_to_utf8(path);
}

std::vector<std::string> string_values(const Json& value) {
    std::vector<std::string> out;
    if (value.is_string()) {
        out.push_back(value.as_string());
    } else if (value.is_array()) {
        for (const auto& item : value.elements()) {
            if (item.is_string()) out.push_back(item.as_string());
        }
    }
    return out;
}

std::string command_slug(const std::string& command, const std::string& fallback) {
    std::string slug;
    for (unsigned char c : command.empty() ? fallback : command) {
        if (std::isalnum(c)) {
            slug.push_back(static_cast<char>(std::tolower(c)));
        } else if (!slug.empty() && slug.back() != '-') {
            slug.push_back('-');
        }
    }
    while (!slug.empty() && slug.back() == '-') slug.pop_back();
    return slug.empty() ? "capability" : slug;
}

void apply_defaults(const Capability& capability, Json& params) {
    for (const auto& port : capability.params) {
        if (!params.contains(port.name) && port.hasDefault) params[port.name] = port.defaultValue;
    }
}

Error validate_params(const Capability& capability, Json& params) {
    for (const auto& port : capability.params) {
        if (port.required && !params.contains(port.name)) {
            return Error{"usage", "C120",
                         "missing required option --" + port.name + " for " + capability.id};
        }
        if (!params.contains(port.name)) continue;
        const Json& value = params[port.name];
        if (port.type == "number" && !value.is_number()) {
            return Error{"usage", "C123", "--" + port.name + " must be a number"};
        }
        if (port.type == "bool" && !value.is_bool()) {
            return Error{"usage", "C123", "--" + port.name + " must be true or false"};
        }
        if (port.type == "list" && !value.is_array()) {
            return Error{"usage", "C123", "--" + port.name + " must be a list"};
        }
        if (port.type == "map" && !value.is_object()) {
            return Error{"usage", "C123", "--" + port.name + " must be a JSON object"};
        }
        if (!path_type(port.type) && port.type != "string" && port.type != "number" &&
            port.type != "bool" && port.type != "list" && port.type != "map" &&
            port.type != "session") {
            continue;
        }
        if (port.type == "string" || port.type == "number" || port.type == "bool" ||
            port.type == "list" || port.type == "map" || port.type == "session") {
            continue;
        }
        for (const auto& text : string_values(value)) {
            if (!port.extensions.empty()) {
                const std::string ext = util::lower(util::path_to_utf8(util::u8path(text).extension()));
                bool accepted = false;
                for (const auto& allowed : port.extensions) {
                    if (ext == util::lower(allowed)) {
                        accepted = true;
                        break;
                    }
                }
                if (!accepted) {
                    return Error{"usage", "C121",
                                 "--" + port.name + " expects " + port.extensions.front() +
                                     ", got " + ext};
                }
            }
            if (port.name == "input" && port.type == "file") {
                std::error_code ec;
                if (!fs::exists(util::u8path(text), ec)) {
                    return Error{"io", "C122", "input file not found: " + text};
                }
            }
        }
    }
    return Error{};
}

void absolutize_params(const Capability& capability, Json& params) {
    for (const auto& port : capability.params) {
        if (!path_type(port.type)) continue;
        if (!params.contains(port.name)) continue;
        Json& value = params[port.name];
        if (value.is_string()) {
            value = Json(absolute_path_text(value.as_string()));
        } else if (value.is_array()) {
            Json::Array items;
            for (const auto& item : value.elements()) {
                items.push_back(item.is_string() ? Json(absolute_path_text(item.as_string())) : item);
            }
            value = Json(std::move(items));
        }
    }
}

Json capability_result_json(const Capability& capability, const CapabilityRunRequest& request,
                            const CapabilityRunResult& result) {
    Json out = Json::object();
    out["capability"] = capability.id;
    out["command"] = request.command;
    out["runId"] = result.summary.info.id;
    out["status"] = result.summary.info.status;
    out["outputs"] = result.outputs;
    if (!result.error.code.empty()) out["error"] = result.error.to_json();
    return out;
}

RunContext make_run_context(Workspace& workspace, const std::string& run_id, const fs::path& run_dir,
                            const Json& params, const std::vector<std::string>& inputs,
                            bool mock, bool explain_drivers,
                            const fs::path& workflow_dir, RunRecorder& recorder,
                            SessionManager& sessions) {
    RunContext context;
    context.runId = run_id;
    context.params = params;
    context.inputs = inputs;
    context.runDir = run_dir;
    context.artifactsDir = recorder.artifacts_dir();
    context.workflowDir = workflow_dir;
    context.strategiesDir = workspace.strategies_dir();
    context.mock = mock;
    context.explain_drivers = explain_drivers;
    context.defaultTimeoutMs = workspace.config().defaultTimeoutMs;
    context.capabilities = &workspace.capabilities();
    context.apps = &workspace.apps();
    context.locators = &workspace.locators();
    context.drivers = &workspace.drivers();
    context.runtimes = &workspace.runtimes();
    context.sessions = &sessions;
    context.recorder = &recorder;
    return context;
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
        // `file[.ext]` parameters are iterated by workflows (foreach), so
        // multiple --input values bind as a list even when the declared type
        // is "file" rather than "list".
        const bool listy = chosen->type == "list" || chosen->type == "file" ||
                           chosen->name == "boards" || chosen->name == "inputs";
        if (multiple && listy) {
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

    std::vector<std::string> input_paths;
    input_paths.reserve(request.inputs.size());
    for (const auto& input : request.inputs) input_paths.push_back(absolute_input(input));

    RunContext context =
        make_run_context(workspace_, run_id, run_dir, params, input_paths, request.mock,
                         request.explain_drivers, workflows.workflow_dir(request.workflow_id),
                         recorder, sessions);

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

CapabilityRunResult RunService::start_capability(const CapabilityRunRequest& request) {
    CapabilityRunResult outcome;
    const Capability* capability = workspace_.capabilities().find(request.capability_id);
    if (!capability) {
        throw AcError("capability", "C100", "capability not found: " + request.capability_id);
    }
    if (!capability->cli.standalone) {
        throw AcError("usage", "C110",
                      "'" + (request.command.empty() ? capability->id : request.command) +
                          "' requires a live session and is workflow-only");
    }

    Json params = request.params;
    apply_defaults(*capability, params);

    const std::string slug = command_slug(request.command, capability->id);
    const fs::path root =
        request.output_root.empty() ? workspace_.runs_dir() : request.output_root;
    const std::string run_id =
        (request.plan_only ? "plan-" : "") + util::timestamp_compact() + "_cli-" + slug + "_" +
        util::random_hex(3);
    const fs::path run_dir = root / run_id;

    const CapabilityPort* out_port = capability->param("out");
    if (out_port && !params.contains("out")) {
        if (out_port->type == "directory") {
            params["out"] = Json(util::path_to_utf8(run_dir / "out"));
        } else {
            const std::string ext =
                out_port->extensions.empty() ? ".out" : out_port->extensions.front();
            params["out"] = Json(util::path_to_utf8(run_dir / "out" / (slug + ext)));
        }
    }

    Error validation = validate_params(*capability, params);
    if (!validation.code.empty()) throw AcError(validation);
    absolutize_params(*capability, params);

    WorkflowDoc document;
    document.schemaVersion = "2.0";
    document.id = "cli-" + slug;
    document.uid = "cli-" + util::random_hex(8);
    document.name = capability->name;
    document.version = "2.0.0";
    Node node;
    node.kind = NodeKind::Call;
    node.id = "call";
    node.capability = capability->id;
    document.body.push_back(node);

    PlanContext plan_context;
    plan_context.capabilities = &workspace_.capabilities();
    plan_context.apps = &workspace_.apps();
    plan_context.drivers = &workspace_.drivers();
    plan_context.mock = request.mock;
    outcome.plan = make_plan(document, params, plan_context, run_id);
    if (request.plan_only) return outcome;

    if (!request.output_root.empty()) {
        std::error_code ec;
        if (!fs::is_directory(request.output_root, ec)) util::ensure_dir(request.output_root);
    }
    util::ensure_dir(run_dir);
    if (out_port) {
        const Json* out_value = params.find("out");
        if (out_value && out_value->is_string()) {
            const fs::path out_path = util::u8path(out_value->as_string());
            if (out_port->type == "directory") util::ensure_dir(out_path);
            else util::ensure_dir(out_path.parent_path());
        }
    }

    RunRecorder recorder(run_dir, run_id);
    SessionManager sessions(run_dir);
    recorder.plan(outcome.plan);

    RunInfo info;
    info.id = run_id;
    info.workflowId = document.id;
    info.workflowUid = document.uid;
    info.status = "running";
    info.startedAt = util::now_iso8601();
    info.dir = run_dir;
    info.params = params;

    outcome.summary.info = info;
    outcome.summary.inputs = 1;
    outcome.summary.succeeded = 0;
    outcome.summary.failed = 0;

    RunContext context = make_run_context(workspace_, run_id, run_dir, params, {}, request.mock,
                                          false, workspace_.home(), recorder, sessions);

    recorder.event("run", "info", "capability run started",
                   Json::Object{{"capability", capability->id},
                                {"command", request.command},
                                {"mock", request.mock}});

    Scope scope;
    scope.set("RUN_DIR", util::path_to_utf8(run_dir));
    scope.set("RUN_ID", run_id);
    scope.set("WORKFLOW_DIR", util::path_to_utf8(workspace_.home()));
    scope.set("ARTIFACTS_DIR", util::path_to_utf8(recorder.artifacts_dir()));
    scope.set("MOCK", request.mock);
    for (const auto& [name, value] : params.fields()) scope.set(name, value);

    try {
        CallExecutor executor(workspace_.capabilities(), workspace_.apps(), workspace_.drivers(),
                              workspace_.runtimes(), sessions, recorder);
        DriverResult result = executor.execute(node, params, scope, context);
        if (result.ok) {
            outcome.outputs = result.outputs;
            const bool rejected = is_verification(*capability) && rejected_verdict(result.outputs);
            outcome.summary.info.status = rejected ? "failed" : "succeeded";
            outcome.summary.succeeded = rejected ? 0 : 1;
            outcome.summary.failed = rejected ? 1 : 0;
            if (rejected) {
                const auto supplied = result.outputs.get_object("error");
                outcome.error = Error{supplied.get_string("category", "verification"),
                                      supplied.get_string("code", "PV006"),
                                      supplied.get_string("message", result.message)};
                outcome.summary.errors.push(outcome.error.to_json());
            }
            recorder.event("run", rejected ? "error" : "info", result.message);
        } else {
            outcome.error = result.error.code.empty()
                                ? Error{"capability", "C108", "capability failed: " + capability->id}
                                : result.error;
            outcome.summary.info.status = "failed";
            outcome.summary.failed = 1;
            outcome.summary.errors.push(outcome.error.to_json());
            recorder.event("run", "error", outcome.error.message);
        }
    } catch (const AcError& error) {
        outcome.error = error.info();
        outcome.summary.info.status = "failed";
        outcome.summary.failed = 1;
        outcome.summary.errors.push(outcome.error.to_json());
        recorder.event("run", "error", error.what());
    } catch (const std::exception& error) {
        outcome.error = Error{"runtime", "R399", error.what()};
        outcome.summary.info.status = "failed";
        outcome.summary.failed = 1;
        outcome.summary.errors.push(outcome.error.to_json());
        recorder.event("run", "error", error.what());
    }

    outcome.summary.info.finishedAt = util::now_iso8601();
    outcome.summary.artifacts = recorder.artifacts();
    try {
        util::atomic_write(run_dir / "capability-result.json",
                           capability_result_json(*capability, request, outcome).dump(2) + "\n");
    } catch (const std::exception&) {
    }
    recorder.session(sessions.snapshot());
    recorder.complete(outcome.summary);
    return outcome;
}

RunSummary RunService::start_suite(const SuiteRunRequest& request) {
    const auto* suite = workspace_.suite(request.suite_id);
    if (!suite) throw AcError("suite", "PV010", "suite not found: " + request.suite_id);
    const auto manifest_path = fs::canonical(request.manifest);
    const auto manifest = load_json_file(manifest_path);
    if (manifest.get_string("schemaVersion") != "1.0" ||
        !manifest["cases"].is_array() || manifest["cases"].empty()) {
        throw AcError("suite", "PV010", "suite manifest requires schemaVersion 1.0 and a cases array");
    }

    struct CaseRun {
        fs::path path;
        std::string name;
        std::vector<std::pair<std::string, Node>> checks;
        Error error;
    };
    std::vector<CaseRun> cases;
    WorkflowDoc document;
    document.id = suite->id;
    document.name = suite->id;
    const auto run_id = util::timestamp_compact() + "_suite-" + suite->id + "_" + util::random_hex(3);
    const auto root = request.output_root.empty() ? workspace_.runs_dir() : request.output_root;
    const auto run_dir = fs::absolute(root / run_id);

    for (const auto& entry : manifest["cases"].elements()) {
        CaseRun item;
        try {
            if (!entry.is_string() || entry.as_string().empty()) {
                throw AcError("suite", "PV011", "case entry must be an .acverify path");
            }
            item.path = manifest_path.parent_path() / util::u8path(entry.as_string());
            const auto job = load_verification_case(item.path);
            item.path = job.file;
            item.name = job.id;
            for (const auto& check : job.checks) {
                if (std::none_of(suite->checks.begin(), suite->checks.end(),
                                 [&](const auto& listed) { return listed.first == check; })) {
                    throw AcError("suite", "PV011", "unknown check " + check + " in " + job.id);
                }
            }
            for (const auto& [check, capability] : suite->checks) {
                if (std::find(job.checks.begin(), job.checks.end(), check) == job.checks.end()) continue;
                Node node;
                node.kind = NodeKind::Call;
                node.id = "case-" + std::to_string(cases.size() + 1) + "-" + check;
                node.capability = capability;
                node.args.emplace_back("input", Expr::string_lit(util::path_to_utf8(item.path)));
                node.args.emplace_back("out", Expr::string_lit(util::path_to_utf8(
                    run_dir / "artifacts" / ("case-" + std::to_string(cases.size() + 1)))));
                item.checks.emplace_back(check, node);
                document.body.push_back(std::move(node));
            }
        } catch (const AcError& error) {
            item.error = error.info();
        } catch (const std::exception& error) {
            item.error = Error{"suite", "PV011", error.what()};
        }
        cases.push_back(std::move(item));
    }

    RunRecorder recorder(run_dir, run_id);
    SessionManager sessions(run_dir);
    PlanContext planning;
    planning.capabilities = &workspace_.capabilities();
    planning.apps = &workspace_.apps();
    planning.drivers = &workspace_.drivers();
    planning.mock = request.mock;
    const Json params = Json::Object{{"manifest", util::path_to_utf8(manifest_path)}};
    recorder.plan(make_plan(document, params, planning, run_id));
    auto context = make_run_context(workspace_, run_id, run_dir, params, {}, request.mock,
                                    false, manifest_path.parent_path(), recorder, sessions);
    RunSummary summary;
    summary.info = RunInfo{run_id, suite->id, suite->id, "running", util::now_iso8601(), "",
                           run_dir, params};
    summary.inputs = static_cast<int>(cases.size());
    Json results = Json::array();
    Json counts = Json::Object{{"pass", 0}, {"fail", 0}, {"error", 0}, {"not_evaluated", 0}};
    recorder.event("suite", "info", "suite started", params);
    CallExecutor executor(workspace_.capabilities(), workspace_.apps(), workspace_.drivers(),
                          workspace_.runtimes(), sessions, recorder);

    std::unique_ptr<DesktopLease> desktop;
    Error desktop_error;
    if (!request.mock) {
        try {
            desktop = std::make_unique<DesktopLease>(context.defaultTimeoutMs);
        } catch (const AcError& error) {
            desktop_error = error.info();
        }
    }

    bool cancelled = false;
    for (auto& item : cases) {
        if (fs::exists(run_dir / "cancel.requested")) {
            cancelled = true;
            break;
        }
        Json row = Json::Object{{"id", item.name}, {"input", util::path_to_utf8(item.path)}};
        Json checks = Json::array();
        if (!item.error.code.empty()) {
            summary.errors.push(item.error.to_json());
            row["error"] = item.error.to_json();
            row["status"] = "error";
            row["checks"] = std::move(checks);
            counts["error"] = counts.get_int("error") + 1;
            ++summary.failed;
            recorder.event("verification", "error", "could not load suite case", row);
            results.push(std::move(row));
            continue;
        }
        bool rejected = false;
        for (const auto& [name, node] : item.checks) {
            if (fs::exists(run_dir / "cancel.requested")) {
                cancelled = true;
                break;
            }
            Json args = Json::object();
            for (const auto& [key, value] : node.args) args[key] = value.text;
            DriverResult step;
            try {
                if (!desktop_error.code.empty()) throw AcError(desktop_error);
                Scope scope;
                step = executor.execute(node, args, scope, context);
            } catch (const AcError& error) {
                step.error = error.info();
            } catch (const std::exception& error) {
                step.error = Error{"suite", "PV012", error.what()};
            }
            Json result = step.outputs;
            result["check"] = name;
            if (!step.ok) {
                result["verdict"] = "error";
                result["error"] = step.error.to_json();
            }
            const auto verdict = result.get_string("verdict", "error");
            counts[verdict] = counts.get_int(verdict) + 1;
            if (verdict == "fail" || verdict == "error") {
                rejected = true;
                Json error = result.get_object("error");
                if (error.empty()) error = Error{"verification", "PV006", "limits not met"}.to_json();
                error["caseId"] = item.name;
                error["check"] = name;
                summary.errors.push(std::move(error));
            }
            recorder.event("verification", rejected_verdict(result) ? "error" : "info",
                           item.name + " " + name + " " + verdict, result);
            checks.push(std::move(result));
        }
        row["checks"] = std::move(checks);
        row["status"] = cancelled ? "cancelled" : (rejected ? "failed" : "completed");
        results.push(std::move(row));
        if (cancelled) break;
        if (rejected) ++summary.failed;
        else ++summary.succeeded;
    }

    summary.info.status = cancelled ? "cancelled" : (summary.failed ? "failed" : "succeeded");
    summary.info.finishedAt = util::now_iso8601();
    const auto report = run_dir / "suite-result.json";
    util::atomic_write(report, Json(Json::Object{{"suite", suite->id}, {"runId", run_id},
        {"status", summary.info.status}, {"counts", counts}, {"cases", results}}).dump(2) + "\n");
    recorder.artifact(util::path_to_utf8(report));
    if (!fs::exists(run_dir / "ui-trace.jsonl")) util::write_file(run_dir / "ui-trace.jsonl", "");
    summary.artifacts = recorder.artifacts();
    recorder.event("suite", summary.info.status == "succeeded" ? "info" : "error",
                   "suite " + summary.info.status, counts);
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
    out["note"] = "suite runs check this marker between checks; other runs are synchronous";
    return out;
}

}  // namespace ac
