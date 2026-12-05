#include "ac/cli/cli.hpp"

#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

#include "ac/agent_client.hpp"
#include "ac/app_runtime.hpp"
#include "ac/cli/args.hpp"
#include "ac/cli/commands_extra.hpp"
#include "ac/cli/output.hpp"
#include "ac/cli/state.hpp"
#include "ac/command_index.hpp"
#include "ac/driver_chain.hpp"
#include "ac/facade.hpp"
#include "ac/formatter.hpp"
#include "ac/lexer.hpp"
#include "ac/parser.hpp"
#include "ac/planner.hpp"
#include "ac/run_service.hpp"
#include "ac/shell.hpp"
#include "ac/tui.hpp"
#include "ac/util.hpp"
#include "ac/workflow_service.hpp"

#ifndef AC_VERSION
#define AC_VERSION "0.1.0"
#endif

namespace ac::cli {
namespace {

[[noreturn]] void usage_error(const std::string& message) {
    throw AcError("usage", "U001", message);
}

std::string require_at(const std::vector<std::string>& rest, std::size_t index,
                       const std::string& name) {
    if (index >= rest.size() || rest[index].empty()) {
        usage_error("missing " + name);
    }
    return rest[index];
}

fs::path home_from(const ParsedArgs& args) {
    const std::string home = args.get("home");
    return home.empty() ? fs::path{} : util::u8path(home);
}

Json params_from(const ParsedArgs& args) {
    Json params = Json::object();
    for (const auto& entry : args.all("param")) {
        const std::size_t equals = entry.find('=');
        if (equals == std::string::npos) {
            usage_error("--param expects name=value, got: " + entry);
        }
        const std::string name = util::trim(entry.substr(0, equals));
        const std::string raw = entry.substr(equals + 1);
        if (name.empty()) usage_error("--param has an empty name");
        const std::string trimmed = util::trim(raw);
        bool parsed = false;
        if (!trimmed.empty() && (trimmed.front() == '{' || trimmed.front() == '[' ||
                                 trimmed.front() == '"' || trimmed.front() == '-' ||
                                 std::isdigit(static_cast<unsigned char>(trimmed.front())) ||
                                 trimmed == "true" || trimmed == "false" || trimmed == "null")) {
            std::string error;
            Json value = Json::parse(trimmed, &error);
            if (error.empty()) {
                params[name] = std::move(value);
                parsed = true;
            }
        }
        if (!parsed) params[name] = raw;
    }
    return params;
}

int parse_duration_ms(const std::string& text) {
    try {
        Expr expr = parse_expression_or_throw(text);
        if (expr.kind == ExprKind::Number) {
            return static_cast<int>(expr.duration ? expr.number : expr.number * 1000.0);
        }
    } catch (const DslError&) {
    }
    usage_error("invalid duration: " + text + " (use ms, s, m or h)");
}

std::vector<std::pair<std::string, std::string>> named_args(const ParsedArgs& args) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& entry : args.all("arg")) {
        const std::size_t equals = entry.find('=');
        if (equals == std::string::npos) {
            out.emplace_back("", entry);
        } else {
            out.emplace_back(util::trim(entry.substr(0, equals)), entry.substr(equals + 1));
        }
    }
    return out;
}

void print_diff(const std::string& diff) {
    if (diff.empty()) {
        print_line("no changes");
    } else {
        std::cout << diff;
    }
}

int workflow_command(ApplicationFacade& facade, const ParsedArgs& args,
                     const std::vector<std::string>& rest) {
    if (rest.empty()) {
        print_core_help("workflow");
        return 0;
    }
    WorkflowService& workflows = facade.workflows();
    const bool mock_mode = args.flag("mock") || facade.workspace().config().mock;
    const std::string& sub = rest.front();
    if (sub == "select") {
        const std::string id = require_at(rest, 1, "workflow id");
        if (!workflows.exists(id)) throw AcError("io", "W404", "workflow not found: " + id);
        CliState state = CliState::load(facade.workspace().home());
        state.workflow = id;
        state.save(facade.workspace().home());
        if (json_output()) print_json(envelope_ok(Json::Object{{"workflow", id}}));
        else print_line("selected workflow=" + id);
        return 0;
    }
    if (sub == "open") {
        CliState state = CliState::load(facade.workspace().home());
        std::string id = rest.size() > 1 ? rest[1] : state.workflow;
        if (id.empty()) usage_error("no workflow selected; use 'ac workflow open <id>'");
        if (!workflows.exists(id)) throw AcError("io", "W404", "workflow not found: " + id);
        state.workflow = id;
        state.save(facade.workspace().home());
        if (!tui::stdin_is_tty() || !tui::stdout_is_tty()) {
            throw AcError("usage", "W405", "workflow open needs an interactive terminal");
        }
        return run_shell(facade.workspace().home(), id);
    }
    if (sub == "close" || sub == "deactivate") {
        CliState state = CliState::load(facade.workspace().home());
        state.workflow.clear();
        state.save(facade.workspace().home());
        if (json_output()) print_json(envelope_ok(Json::Object{{"workflow", ""}}));
        else print_line("workflow selection cleared");
        return 0;
    }

    if (sub == "list") {
        Json list = Json::array();
        for (const auto& entry : workflows.list()) list.push(entry.to_json());
        if (json_output()) {
            print_json(envelope_ok(list));
        } else {
            for (const auto& entry : workflows.list()) {
                print_line(entry.id + "  " + entry.name + "  (" + entry.version + ", " + entry.uid +
                           ")");
            }
        }
        return 0;
    }
    if (sub == "cat" || sub == "show") {
        const std::string id = require_at(rest, 1, "workflow id");
        const std::string text = workflows.dsl(id);
        if (json_output()) {
            print_json(envelope_ok(Json::Object{{"id", id}, {"dsl", text}}));
        } else {
            std::cout << text;
        }
        return 0;
    }
    if (sub == "view" || sub == "get") {
        const std::string id = require_at(rest, 1, "workflow id");
        const Json view = workflows.view(id, mock_mode);
        if (json_output()) {
            print_json(envelope_ok(view));
        } else {
            print_line("workflow: " + id);
            const Json& validation = view["validation"];
            for (const auto& item : validation["diagnostics"].elements()) {
                print_line(item.get_string("severity") + " " + item.get_string("code") + " " +
                           item.get_string("message"));
            }
            std::cout << view.get_string("dsl");
        }
        return 0;
    }
    if (sub == "create") {
        const std::string id = require_at(rest, 1, "workflow id");
        const std::string dsl = workflows.create(id, args.get("name"));
        if (json_output()) {
            print_json(envelope_ok(Json::Object{{"id", id}, {"dsl", dsl}}));
        } else {
            print_line("created workflow " + id);
        }
        return 0;
    }
    if (sub == "rename") {
        const std::string id = require_at(rest, 1, "workflow id");
        const std::string new_id = require_at(rest, 2, "new workflow id");
        const std::string diff = workflows.rename(id, new_id, args.get("name"));
        if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
        else print_diff(diff);
        return 0;
    }
    if (sub == "delete" || sub == "remove") {
        const std::string id = require_at(rest, 1, "workflow id");
        if (!args.flag("force")) {
            usage_error("refusing to delete without --force: " + id);
        }
        workflows.remove(id);
        if (json_output()) print_json(envelope_ok(Json::Object{{"deleted", id}}));
        else print_line("deleted workflow " + id);
        return 0;
    }
    if (sub == "fmt") {
        const std::string id = require_at(rest, 1, "workflow id");
        const bool check = args.flag("check");
        const bool ok = workflows.fmt(id, check);
        if (json_output()) print_json(envelope_ok(Json::Object{{"formatted", ok}}));
        else print_line(ok ? (check ? "formatted" : "workflow formatted")
                           : "workflow is not formatted");
        return ok ? 0 : 10;
    }
    if (sub == "apply") {
        const std::string id = require_at(rest, 1, "workflow id");
        const std::string source_name = rest.size() > 2 ? rest[2] : "-";
        std::string source;
        if (source_name == "-") {
            std::ostringstream buffer;
            buffer << std::cin.rdbuf();
            source = buffer.str();
        } else {
            source = util::read_file(util::u8path(source_name));
        }
        const std::string diff = workflows.apply(id, source);
        if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
        else print_diff(diff);
        return 0;
    }
    if (sub == "validate") {
        const std::string id = require_at(rest, 1, "workflow id");
        const ValidationReport report = workflows.validate(id, mock_mode);
        if (json_output()) {
            print_json(envelope_ok(report.to_json()));
        } else {
            for (const auto& item : report.diagnostics) {
                print_line(item.severity + " " + item.code + " " + item.message);
            }
            if (report.diagnostics.empty()) print_line("no diagnostics");
        }
        if (!report.ok()) return 10;
        if (args.flag("strict") && report.has_warnings()) return 10;
        return 0;
    }
    if (sub == "plan") {
        const std::string id = require_at(rest, 1, "workflow id");
        const WorkflowDoc document = workflows.load(id);
        const Json params = map_run_params(document, params_from(args), args.all("input"));
        ExecutionPlan plan =
            workflows.plan(id, params, mock_mode, "plan-" + util::timestamp_compact());
        const ValidationReport report = workflows.validate(id, mock_mode);
        for (const auto& item : report.diagnostics) {
            plan.warnings.push_back(item.severity + " " + item.code + " " + item.message);
        }
        if (json_output()) {
            print_json(envelope_ok(plan.to_json()));
        } else {
            std::cout << format_plan_text(plan, args.flag("explain-drivers"));
        }
        return report.ok() ? 0 : 10;
    }
    if (sub == "test") {
        const std::string id = require_at(rest, 1, "workflow id");
        RunRequest request;
        request.workflow_id = id;
        request.inputs = args.all("input");
        request.params = params_from(args);
        request.mock = true;
        request.output_root = facade.workspace().home() / ".test-runs";
        const RunSummary summary = facade.runs().start(request);
        if (json_output()) {
            print_json(envelope_ok(summary.to_json()));
        } else {
            print_line("test " + summary.info.id + ": " + summary.info.status);
            for (const auto& artifact : summary.artifacts) print_line("  artifact: " + artifact);
        }
        return summary.info.status == "succeeded" ? 0 : 20;
    }
    if (sub == "step") {
        if (rest.size() < 2) {
            usage_error("workflow step needs add|modify|move|delete|enable|disable");
        }
        const std::string action = rest[1];
        const std::string id = require_at(rest, 2, "workflow id");
        if (action == "add") {
            const std::string step_id = require_at(rest, 3, "step id");
            const std::string capability = args.get("call");
            if (capability.empty()) usage_error("--call <capability> is required");
            const std::string diff =
                workflows.step_add(id, step_id, capability, named_args(args), args.get("as"),
                                   args.get("after"));
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        const std::string step_id = require_at(rest, 3, "step id");
        if (action == "modify") {
            StepPatch patch;
            if (args.has("timeout")) {
                patch.has_timeout = true;
                patch.timeout_ms = parse_duration_ms(args.get("timeout"));
            }
            if (args.has("note")) {
                patch.has_note = true;
                patch.note = args.get("note");
            }
            if (args.flag("disable")) {
                patch.has_disabled = true;
                patch.disabled = true;
            }
            if (args.flag("enable")) {
                patch.has_disabled = true;
                patch.disabled = false;
            }
            if (args.has("as")) {
                patch.has_as = true;
                patch.as_session = args.get("as");
            }
            if (args.has("call")) {
                patch.has_capability = true;
                patch.capability = args.get("call");
            }
            const std::string diff = workflows.step_modify(id, step_id, patch, named_args(args));
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        if (action == "move") {
            const bool before = args.has("before");
            const bool after = args.has("after");
            if (before == after) usage_error("step move needs exactly one of --before or --after");
            const std::string diff =
                workflows.step_move(id, step_id, before ? args.get("before") : args.get("after"),
                                    before);
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        if (action == "delete") {
            const std::string diff = workflows.step_delete(id, step_id);
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        if (action == "enable" || action == "disable") {
            const std::string diff = workflows.step_enable(id, step_id, action == "enable");
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        usage_error("unknown step action: " + action);
    }
    if (sub == "var") {
        if (rest.size() < 2) usage_error("workflow var needs set|delete|list");
        const std::string action = rest[1];
        const std::string id = require_at(rest, 2, "workflow id");
        if (action == "set") {
            const std::string name = require_at(rest, 3, "variable name");
            std::string expression;
            for (std::size_t i = 4; i < rest.size(); ++i) {
                if (!expression.empty()) expression += " ";
                expression += rest[i];
            }
            if (expression.empty()) usage_error("missing variable expression");
            const std::string diff = workflows.var_set(id, name, expression);
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        if (action == "delete") {
            const std::string name = require_at(rest, 3, "variable name");
            const std::string diff = workflows.var_delete(id, name);
            if (json_output()) print_json(envelope_ok(Json::Object{{"diff", diff}}));
            else print_diff(diff);
            return 0;
        }
        if (action == "list") {
            const WorkflowDoc document = workflows.load(id);
            Json vars = Json::object();
            for (const auto& [name, value] : document.vars) {
                vars[name] = format_expression(value);
            }
            if (json_output()) print_json(envelope_ok(vars));
            else {
                for (const auto& [name, value] : document.vars) {
                    print_line(name + ": " + format_expression(value));
                }
            }
            return 0;
        }
        usage_error("unknown var action: " + action);
    }
    if (sub == "migrate") {
        usage_error("v1 profile.json is not supported; author a v2 workflow with [ids] and call nodes");
    }
    usage_error("unknown workflow subcommand: " + sub);
}

int read_artifact(ApplicationFacade& facade, const std::string& run_id,
                  const std::string& name) {
    const fs::path dir = facade.runs().locate_run(run_id);
    fs::path path = util::u8path(name);
    if (path.is_relative()) {
        std::error_code ec;
        if (fs::exists(dir / "artifacts" / name, ec)) path = dir / "artifacts" / name;
        else if (fs::exists(dir / name, ec)) path = dir / name;
        else path = dir / "artifacts" / name;
    }
    if (!fs::exists(path)) throw AcError("io", "A410", "artifact not found: " + name);
    const std::string text = util::read_file(path);
    bool binary = false;
    for (unsigned char c : text) {
        if (c == 0) {
            binary = true;
            break;
        }
    }
    if (json_output() || binary || text.size() > 2 * 1024 * 1024) {
        Json out = Json::Object{{"path", util::path_to_utf8(path)},
                                {"size", static_cast<long long>(text.size())},
                                {"binary", binary}};
        if (json_output()) print_json(envelope_ok(out));
        else print_line(util::path_to_utf8(path));
    } else {
        std::cout << text;
        if (!text.empty() && text.back() != '\n') std::cout << "\n";
    }
    return 0;
}

int run_command(ApplicationFacade& facade, const ParsedArgs& args,
                const std::vector<std::string>& rest) {
    if (rest.empty()) {
        print_core_help("run");
        return 0;
    }
    std::string sub = rest[0];
    if (sub == "suite") {
        const auto id = require_at(rest, 1, "suite id");
        const auto manifest = util::u8path(require_at(rest, 2, "job manifest"));
        if (rest.size() != 3) usage_error("usage: ac run suite <id> <jobs.json> [--out DIR] [--mock]");
        const auto summary = facade.runs().start_suite(SuiteRunRequest{
            id, manifest, util::u8path(args.get("out")), args.flag("mock") || facade.workspace().config().mock});
        if (json_output()) print_json(envelope_ok(summary.to_json()));
        else {
            print_line("run " + summary.info.id + ": " + summary.info.status);
            print_line("  cases: " + std::to_string(summary.inputs) + "  completed: " +
                       std::to_string(summary.succeeded) + "  failed: " + std::to_string(summary.failed));
            print_line("  report: " + util::path_to_utf8(summary.info.dir / "suite-result.json"));
        }
        return summary.info.status == "succeeded" ? 0 : 20;
    }
    if (sub == "list") {
        Json runs = Json::array();
        for (const auto& run : facade.runs().list_runs()) runs.push(run);
        if (json_output()) print_json(envelope_ok(runs));
        else {
            for (const auto& run : facade.runs().list_runs()) {
                print_line(run.get_string("runId") + "  " + run.get_string("status") + "  " +
                           run.get_string("workflowId"));
            }
        }
        return 0;
    }
    if (sub == "status") {
        const std::string run_id = require_at(rest, 1, "run id");
        const Json status = facade.runs().status(run_id);
        if (json_output()) {
            print_json(envelope_ok(status));
        } else {
            print_line("run: " + status.get_string("runId", run_id));
            print_line("status: " + status.get_string("status"));
            print_line("workflow: " + status.get_string("workflowId"));
            print_line("started: " + status.get_string("startedAt"));
            print_line("finished: " + status.get_string("finishedAt"));
            print_line("succeeded: " + std::to_string(status.get_int("succeeded")) +
                       "  failed: " + std::to_string(status.get_int("failed")));
            for (const auto& artifact : status["artifacts"].elements()) {
                if (artifact.is_string()) print_line("artifact: " + artifact.as_string());
            }
            for (const auto& error : status["errors"].elements()) {
                print_stderr("error: " + error.get_string("message"));
            }
        }
        return 0;
    }
    if (sub == "events") {
        const std::string run_id = require_at(rest, 1, "run id");
        const Json events = facade.runs().events(run_id);
        if (json_output()) {
            print_json(envelope_ok(events));
        } else {
            for (const auto& event : events.elements()) {
                print_line(event.get_string("ts") + " " + event.get_string("level") + " " +
                           event.get_string("type") + " " + event.get_string("message"));
            }
        }
        return 0;
    }
    if (sub == "cancel") {
        const std::string run_id = require_at(rest, 1, "run id");
        const Json result = facade.runs().cancel(run_id);
        if (json_output()) print_json(envelope_ok(result));
        else print_line("cancel requested for " + run_id);
        return 0;
    }
    if (sub == "artifacts") {
        const std::string run_id = require_at(rest, 1, "run id");
        const Json status = facade.runs().status(run_id);
        const Json& artifacts = status["artifacts"];
        if (json_output()) {
            print_json(envelope_ok(artifacts));
        } else {
            for (const auto& item : artifacts.elements()) {
                if (item.is_string()) print_line(item.as_string());
            }
        }
        return 0;
    }
    if (sub == "artifact") {
        const std::string run_id = require_at(rest, 1, "run id");
        const std::string name = require_at(rest, 2, "artifact name or path");
        return read_artifact(facade, run_id, name);
    }
    if (sub == "resume") {
        usage_error("run resume is not implemented; re-run the workflow with the same inputs");
    }

    // "run <workflow-id>" is an alias for "run start <workflow-id>".
    const std::size_t index = sub == "start" ? 1 : 0;
    const std::string workflow_id = require_at(rest, index, "workflow id");

    RunRequest request;
    request.workflow_id = workflow_id;
    request.inputs = args.all("input");
    request.params = params_from(args);
    request.mock = args.flag("mock") || facade.workspace().config().mock;
    request.explain_drivers = args.flag("explain-drivers");
    const std::string out = args.get("out");
    if (!out.empty()) request.output_root = util::u8path(out);

    const RunSummary summary = facade.runs().start(request);
    if (json_output()) {
        print_json(envelope_ok(summary.to_json()));
    } else {
        print_line("run " + summary.info.id + ": " + summary.info.status);
        print_line("  inputs: " + std::to_string(summary.inputs) + "  succeeded: " +
                   std::to_string(summary.succeeded) + "  failed: " +
                   std::to_string(summary.failed));
        for (const auto& artifact : summary.artifacts) print_line("  artifact: " + artifact);
        for (const auto& error : summary.errors.elements()) {
            print_stderr("  error " + error.get_string("code") + ": " +
                         error.get_string("message"));
        }
    }
    return summary.info.status == "succeeded" ? 0 : 20;
}

int exec_command(ApplicationFacade& facade, const ParsedArgs& args,
                 const std::vector<std::string>& rest) {
    CliState state = CliState::load(facade.workspace().home());
    std::string workflow = args.get("workflow");
    if (workflow.empty() && !rest.empty() && !rest.front().empty() && rest.front()[0] != '-') {
        workflow = rest.front();
    }
    if (workflow.empty()) workflow = state.workflow;
    if (workflow.empty()) {
        usage_error("no workflow selected; use 'ac workflow open <id>', "
                    "'ac workflow select <id>' or 'ac exec <workflow>'");
    }
    if (state.files.empty()) {
        usage_error("no input files selected; use 'ac file add <path|dir|glob>', "
                    "'ac file add' to paste paths, or 'ac file open'");
    }

    RunRequest request;
    request.workflow_id = workflow;
    request.inputs = state.files;
    request.params = params_from(args);
    request.mock = args.flag("mock") || facade.workspace().config().mock;
    request.explain_drivers = args.flag("explain-drivers");
    const std::string out = args.get("out");
    if (!out.empty()) request.output_root = util::u8path(out);

    const RunSummary summary = facade.runs().start(request);
    if (json_output()) {
        print_json(envelope_ok(summary.to_json()));
    } else {
        print_line("run " + summary.info.id + ": " + summary.info.status);
        print_line("  workflow: " + summary.info.workflowId);
        print_line("  inputs: " + std::to_string(summary.inputs) + "  succeeded: " +
                   std::to_string(summary.succeeded) + "  failed: " +
                   std::to_string(summary.failed));
        for (const auto& artifact : summary.artifacts) print_line("  artifact: " + artifact);
        for (const auto& error : summary.errors.elements()) {
            print_stderr("  error " + error.get_string("code") + ": " +
                         error.get_string("message"));
        }
    }
    return summary.info.status == "succeeded" ? 0 : 20;
}

int app_command(ApplicationFacade& facade, const ParsedArgs&, const std::vector<std::string>& rest) {
    const std::string sub = rest.empty() ? "list" : rest[0];
    AppRegistry& registry = facade.workspace().apps();
    if (sub == "list") {
        Json list = Json::array();
        for (const AppProfile* app : registry.all()) {
            Json entry = Json::object();
            entry["id"] = app->id;
            entry["name"] = app->name;
            Json processes = Json::array();
            for (const auto& process : app->processes) processes.push(Json(process));
            entry["processes"] = std::move(processes);
            entry["versions"] = [&] {
                Json versions = Json::array();
                for (const auto& version : app->versions) versions.push(Json(version));
                return versions;
            }();
            list.push(std::move(entry));
        }
        if (json_output()) print_json(envelope_ok(list));
        else {
            for (const AppProfile* app : registry.all()) print_line(app->id + "  " + app->name);
        }
        return 0;
    }
    if (sub == "view" || sub == "get") {
        const std::string id = require_at(rest, 1, "app id");
        const AppProfile* app = registry.find(id);
        if (!app) throw AcError("io", "A404", "app not found: " + id);
        if (json_output()) print_json(envelope_ok(app->raw));
        else print_line(app->raw.dump(2));
        return 0;
    }
    if (sub == "probe") {
        const std::string id = require_at(rest, 1, "app id");
        const AppProfile* app = registry.find(id);
        if (!app) throw AcError("io", "A404", "app not found: " + id);
        Json out = Json::object();
        out["app"] = id;
        Json drivers = Json::array();
        for (IDriver* driver : facade.workspace().drivers().all()) {
            const DriverProbe probe = driver->probe(app);
            drivers.push(Json::Object{{"id", driver->id()},
                                      {"status", probe.text()},
                                      {"detail", probe.detail}});
        }
        out["drivers"] = std::move(drivers);
        if (json_output()) print_json(envelope_ok(out));
        else {
            for (const auto& driver : out["drivers"].elements()) {
                print_line(driver.get_string("id") + "  " + driver.get_string("status") + "  " +
                           driver.get_string("detail"));
            }
        }
        return 0;
    }
    if (sub == "locators") {
        const std::string id = require_at(rest, 1, "app id");
        const AppProfile* app = registry.find(id);
        if (!app) throw AcError("io", "A404", "app not found: " + id);
        Json list = Json::array();
        for (const Locator* locator : facade.workspace().locators().for_app(id)) {
            list.push(Json::Object{{"id", locator->id},
                                   {"screen", locator->screen},
                                   {"strategy", locator->strategy},
                                   {"confidence", locator->confidence},
                                   {"lastVerified", locator->lastVerified}});
        }
        if (json_output()) print_json(envelope_ok(list));
        else {
            for (const auto& locator : list.elements()) {
                std::ostringstream confidence;
                confidence << std::fixed << std::setprecision(2)
                           << locator.get_number("confidence");
                print_line(locator.get_string("id") + "  " + locator.get_string("strategy") +
                           "  " + locator.get_string("screen") + "  confidence=" +
                           confidence.str());
            }
        }
        return 0;
    }
    usage_error("unknown app subcommand: " + sub);
}

Json all_sessions(ApplicationFacade& facade) {
    Json out = Json::array();
    for (const auto& run : facade.runs().list_runs()) {
        const std::string run_id = run.get_string("runId");
        try {
            const fs::path dir = facade.runs().locate_run(run_id);
            std::error_code ec;
            if (!fs::exists(dir / "session.json", ec)) continue;
            const Json data = load_json_file(dir / "session.json");
            for (const auto& session : data["sessions"].elements()) {
                Json entry = session;
                entry["runId"] = run_id;
                entry["runStatus"] = run.get_string("status");
                out.push(std::move(entry));
            }
        } catch (const std::exception&) {
        }
    }
    return out;
}

Json* find_session(Json& sessions, const std::string& id, std::size_t& matches) {
    matches = 0;
    Json* found = nullptr;
    for (auto& session : sessions.elements()) {
        const std::string candidate = session.get_string("id");
        if (candidate == id || (!id.empty() && candidate.rfind(id, 0) == 0)) {
            ++matches;
            found = &session;
        }
    }
    return matches == 1 ? found : nullptr;
}

void mark_session_closed(ApplicationFacade& facade, const std::string& run_id,
                         const std::string& id) {
    try {
        const fs::path dir = facade.runs().locate_run(run_id);
        const fs::path path = dir / "session.json";
        std::error_code ec;
        if (!fs::exists(path, ec)) return;
        Json data = load_json_file(path);
        for (auto& session : data["sessions"].elements()) {
            if (session.get_string("id") == id) {
                session["state"] = "closed";
                session["updatedAt"] = util::now_iso8601();
            }
        }
        util::atomic_write(path, data.dump(2) + "\n");
    } catch (const std::exception&) {
    }
}

int session_command(ApplicationFacade& facade, const ParsedArgs& args,
                    const std::vector<std::string>& rest) {
    const std::string sub = rest.empty() ? "list" : rest[0];
    if (sub == "list") {
        const Json sessions = all_sessions(facade);
        Json filtered = Json::array();
        for (const auto& session : sessions.elements()) {
            if (args.has("run") && session.get_string("runId") != args.get("run")) continue;
            if (args.has("app") && session.get_string("app") != args.get("app")) continue;
            if (args.flag("active") && session.get_string("state") == "closed") continue;
            filtered.push(session);
        }
        if (json_output()) {
            print_json(envelope_ok(filtered));
        } else {
            for (const auto& session : filtered.elements()) {
                const std::string state = session.get_string("state");
                print_line(session.get_string("id") + "  " + session.get_string("app") + "  " +
                           (state == "closed" ? dim(state) : green(state)) + "  " +
                           session.get_string("runId"));
            }
        }
        return 0;
    }
    if (sub == "show") {
        const std::string id = require_at(rest, 1, "session id");
        Json sessions = all_sessions(facade);
        std::size_t matches = 0;
        Json* session = find_session(sessions, id, matches);
        if (!session) {
            if (matches > 1) usage_error("session id is ambiguous: " + id);
            throw AcError("io", "S404", "session not found: " + id);
        }
        if (json_output()) print_json(envelope_ok(*session));
        else {
            print_line("id:        " + session->get_string("id"));
            print_line("app:       " + session->get_string("app"));
            print_line("state:     " + session->get_string("state"));
            print_line("run:       " + session->get_string("runId"));
            print_line("updated:   " + session->get_string("updatedAt"));
            const Json& data = (*session)["data"];
            if (data.contains("title")) print_line("title:     " + data.get_string("title"));
            if (data.contains("hwnd")) print_line("hwnd:      " + data.get_string("hwnd"));
        }
        return 0;
    }
    if (sub == "close") {
        const std::string id = require_at(rest, 1, "session id");
        Json sessions = all_sessions(facade);
        std::size_t matches = 0;
        Json* session = find_session(sessions, id, matches);
        if (!session) {
            if (matches > 1) usage_error("session id is ambiguous: " + id);
            throw AcError("io", "S404", "session not found: " + id);
        }
        const std::string session_id = session->get_string("id");
        const std::string run_id = session->get_string("runId");
        if (session->get_string("state") == "closed") {
            print_line("session already closed");
            return 0;
        }
        if (!args.flag("force")) {
            const std::string hwnd = (*session)["data"].get_string("hwnd");
            if (hwnd.empty()) {
                throw AcError("environment", "S405",
                              "session has no window handle; use --force to mark it closed");
            }
            AgentClient agent;
            if (!agent.available()) {
                throw AcError("environment", "S406",
                              "ac-agent is not available; use --force to mark it closed");
            }
            Json request = Json::object();
            request["hwnd"] = hwnd;
            Error error;
            agent.call("close-window", request, 15000, &error);
            if (!error.code.empty()) throw AcError(error);
        }
        mark_session_closed(facade, run_id, session_id);
        print_line("closed " + session_id);
        return 0;
    }
    if (sub == "clean") {
        const Json sessions = all_sessions(facade);
        Json candidates = Json::array();
        for (const auto& session : sessions.elements()) {
            if (session.get_string("state") == "closed") continue;
            const std::string status = session.get_string("runStatus");
            if (status == "failed" || status == "cancelled") candidates.push(session);
        }
        if (args.flag("force")) {
            for (const auto& session : candidates.elements()) {
                mark_session_closed(facade, session.get_string("runId"),
                                    session.get_string("id"));
            }
            if (json_output()) print_json(envelope_ok(candidates));
            else print_line("closed " + std::to_string(candidates.elements().size()) +
                            " stale session(s)");
            return 0;
        }
        if (json_output()) print_json(envelope_ok(candidates));
        else {
            for (const auto& session : candidates.elements()) {
                print_line("stale " + session.get_string("id") + "  " +
                           session.get_string("app"));
            }
            if (!candidates.elements().empty()) {
                print_line(dim("run 'ac session clean --force' to mark them closed"));
            }
        }
        return 0;
    }
    if (sub == "attach") {
        usage_error("session attach is planned; open a new run instead");
    }
    usage_error("unknown session subcommand: " + sub);
}

int artifact_command(ApplicationFacade& facade, const ParsedArgs&,
                     const std::vector<std::string>& rest) {
    const std::string sub = rest.empty() ? "list" : rest[0];
    const std::string run_id = require_at(rest, 1, "run id");
    const Json status = facade.runs().status(run_id);
    if (sub == "list") {
        Json artifacts = status["artifacts"];
        if (json_output()) print_json(envelope_ok(artifacts));
        else {
            for (const auto& item : artifacts.elements()) {
                if (item.is_string()) print_line(item.as_string());
            }
        }
        return 0;
    }
    if (sub == "read") {
        const std::string name = require_at(rest, 2, "artifact name or path");
        return read_artifact(facade, run_id, name);
    }
    usage_error("unknown artifact subcommand: " + sub);
}

int config_command(ApplicationFacade& facade, const ParsedArgs&,
                   const std::vector<std::string>& rest) {
    const std::string sub = rest.empty() ? "list" : rest[0];
    Config config = facade.workspace().config();
    if (sub == "list" || sub == "view") {
        if (json_output()) print_json(envelope_ok(config.to_json()));
        else print_line(config.to_json().dump(2));
        return 0;
    }
    if (sub == "get") {
        const std::string key = require_at(rest, 1, "config key");
        const Json all = config.to_json();
        const Json* value = all.find(key);
        if (!value) throw AcError("usage", "C400", "unknown config key: " + key);
        if (json_output()) print_json(envelope_ok(*value));
        else print_line(value->is_string() ? value->as_string() : value->dump(-1));
        return 0;
    }
    if (sub == "set") {
        const std::string key = require_at(rest, 1, "config key");
        const std::string value = require_at(rest, 2, "config value");
        if (key == "resultRoot") config.resultRoot = value;
        else if (key == "resultPathMode") {
            if (value != "relative" && value != "absolute") {
                usage_error("resultPathMode must be relative or absolute");
            }
            config.resultPathMode = value;
        } else if (key == "defaultTimeoutMs") {
            bool digits = !value.empty();
            for (unsigned char c : value) {
                if (!std::isdigit(c)) {
                    digits = false;
                    break;
                }
            }
            config.defaultTimeoutMs = digits ? std::stoi(value) : parse_duration_ms(value);
        } else if (key == "mock") {
            config.mock = value == "true" || value == "1" || value == "on";
        } else {
            throw AcError("usage", "C400", "unknown config key: " + key);
        }
        config.raw = config.to_json();
        facade.workspace().save_config(config);
        if (json_output()) print_json(envelope_ok(config.to_json()));
        else print_line(key + " = " + value);
        return 0;
    }
    if (sub == "unset") {
        const std::string key = require_at(rest, 1, "config key");
        const Config defaults;
        if (key == "resultRoot") config.resultRoot = defaults.resultRoot;
        else if (key == "resultPathMode") config.resultPathMode = defaults.resultPathMode;
        else if (key == "defaultTimeoutMs") config.defaultTimeoutMs = defaults.defaultTimeoutMs;
        else if (key == "mock") config.mock = defaults.mock;
        else throw AcError("usage", "C400", "unknown config key: " + key);
        config.raw = config.to_json();
        facade.workspace().save_config(config);
        if (json_output()) print_json(envelope_ok(config.to_json()));
        else print_line(key + " restored to default");
        return 0;
    }
    usage_error("unknown config subcommand: " + sub);
}

int debug_command(const ParsedArgs& args, const std::vector<std::string>& rest) {
    AgentClient agent;
    if (!agent.available()) {
        throw AcError("environment", "D001",
                      "ac-agent is not available; build the agent target or set AC_AGENT");
    }
    const std::string sub = rest.empty() ? "probe" : rest[0];
    Error error;
    Json response;
    if (sub == "probe") {
        response = agent.call("probe", Json::object(), 15000, &error);
    } else if (sub == "windows") {
        Json request = Json::object();
        if (args.has("filter")) request["filter"] = args.get("filter");
        response = agent.call("list-windows", request, 15000, &error);
    } else if (sub == "uia") {
        Json request = Json::object();
        request["hwnd"] = require_at(rest, 1, "window handle");
        if (args.has("type")) request["type"] = args.get("type");
        if (args.has("max")) request["max"] = args.get("max");
        response = agent.call("uia-dump", request, 30000, &error);
    } else if (sub == "screenshot") {
        Json request = Json::object();
        request["hwnd"] = require_at(rest, 1, "window handle");
        request["out"] = require_at(rest, 2, "output path");
        response = agent.call("capture", request, 30000, &error);
    } else if (sub == "agent") {
        const std::string command = require_at(rest, 1, "agent command");
        Json request = Json::object();
        for (const auto& entry : args.all("arg")) {
            const std::size_t equals = entry.find('=');
            if (equals == std::string::npos) {
                request[entry] = true;
            } else {
                request[util::trim(entry.substr(0, equals))] = entry.substr(equals + 1);
            }
        }
        response = agent.call(command, request, 30000, &error);
    } else {
        usage_error("unknown debug subcommand: " + sub);
    }
    if (!error.code.empty()) throw AcError(error);
    if (json_output()) print_json(envelope_ok(response));
    else print_line(response.is_object() || response.is_array() ? response.dump(2)
                                                                : response.dump(-1));
    return 0;
}

int doctor_command(ApplicationFacade& facade) {
    const Json report = facade.doctor();
    if (json_output()) {
        print_json(envelope_ok(report));
    } else {
        print_line("auto-cadence " + report.get_string("version") + "  [" +
                   report.get_string("platform") + "]");
        print_line("home: " + report.get_string("home"));
        for (const auto& check : report["checks"].elements()) {
            print_line((check.get_bool("ok") ? green("ok  ") : red("fail")) + "  " +
                       check.get_string("check") + "  " + check.get_string("detail"));
        }
        for (const auto& [driver, info] : report["drivers"].fields()) {
            print_line("driver " + driver + ": " + info.get_string("status") + "  " +
                       info.get_string("detail"));
        }
        print_line("capabilities: " + std::to_string(report.get_int("capabilities")) +
                   "  apps: " + std::to_string(report.get_int("apps")) +
                   "  workflows: " + std::to_string(report.get_int("workflows")) +
                   "  commands: " + std::to_string(report.get_int("commands")));
    }
    return report.get_bool("ok") ? 0 : 30;
}

int dispatch(ApplicationFacade& facade, const ParsedArgs& args,
             const std::vector<std::string>& raw) {
    const auto& positional = args.positional;
    if (positional.empty()) {
        print_help();
        return 0;
    }
    const std::string command = positional[0];
    const std::vector<std::string> rest(positional.begin() + 1, positional.end());

    if (command == "help") {
        if (rest.empty() || !print_command_help(facade, rest)) print_help();
        return 0;
    }
    if (command == "version") {
        print_line("auto-cadence " AC_VERSION);
        return 0;
    }
    if (command == "file") return file_command(facade, args, rest);
    if (command == "workflow" || command == "wf") return workflow_command(facade, args, rest);
    if (command == "run") return run_command(facade, args, rest);
    if (command == "exec") return exec_command(facade, args, rest);
    if (command == "capability" || command == "cap") {
        return capability_command(facade, args, rest, raw);
    }
    if (command == "app") return app_command(facade, args, rest);
    if (command == "session") return session_command(facade, args, rest);
    if (command == "artifact") return artifact_command(facade, args, rest);
    if (command == "config") return config_command(facade, args, rest);
    if (command == "doctor") return doctor_command(facade);
    if (command == "init") return init_command(args, rest);
    if (command == "shell") return run_shell(facade.workspace().home());
    if (command == "completion") return completion_command(args, rest);
    if (command == "__complete") return complete_command(facade, raw);
    if (command == "debug") return debug_command(args, rest);
    return capability_dynamic_command(facade, args, raw);
}

}  // namespace

void print_help() {
    print_line(bold("auto-cadence " AC_VERSION) + " - intent-first Cadence automation");
    print_line("");
    print_line(bold("Input & authoring"));
    print_line("  " + cyan("file") + "        select inputs (add/batch/open/view/del); then 'exec <workflow>'");
    print_line("  " + cyan("workflow") + "    create, validate and edit; 'workflow open <id>' enters a session");
    print_line("");
    print_line(bold("Business actions"));
    print_line("  " + cyan("<app>") + "       capability commands, e.g. 'router autoroute', 'allegro gerber'");
    print_line("");
    print_line(bold("Execution & state"));
    print_line("  " + cyan("exec") + "        run the selected workflow with selected files");
    print_line("  " + cyan("run") + "         start a workflow with explicit --input");
    print_line("  " + cyan("session") + "     list, show and close live software sessions");
    print_line("");
    print_line(bold("Catalog & environment"));
    print_line("  " + cyan("capability") + "  list, view, health, commands, which, run, lint");
    print_line("  " + cyan("app") + "         list, view, probe and locators");
    print_line("  " + cyan("config") + "      workspace configuration");
    print_line("  " + cyan("doctor") + "      environment diagnostics");
    print_line("  " + cyan("init") + "        initialize a workspace");
    print_line("  " + cyan("completion") + "  print shell completion");
    print_line("  " + cyan("shell") + "       open the interactive CLI");
    print_line("");
    print_line(dim("Developer: ac debug ..."));
    print_line("");
    print_line(bold("Global options"));
    print_line("  --home <dir>       workspace root (defaults to AC_HOME or cwd)");
    print_line("  --json             machine-readable output");
    print_line("  --mock             use the mock driver chain");
    print_line("  --explain-drivers  show every driver candidate in plan output");
    print_line("  --verbose");
    print_line("  -h, --help");
    print_line("  -V, --version");
}

int run(const std::vector<std::string>& argv) {
    std::string error;
    ParsedArgs args = parse_cli_args(argv, &error);
    if (!error.empty()) {
        print_stderr(red("usage: ") + error);
        return 2;
    }
    set_json_output(args.flag("json"));
    set_verbose(args.flag("verbose"));
    try {
        if (args.flag("help")) {
            if (args.positional.empty()) {
                print_help();
                return 0;
            }
            ApplicationFacade facade(home_from(args));
            if (!print_command_help(facade, args.positional)) print_help();
            return 0;
        }
        if (args.flag("version")) {
            print_line("auto-cadence " AC_VERSION);
            return 0;
        }
        ApplicationFacade facade(home_from(args));
        if (args.positional.empty() && !args.flag("json") && tui::stdin_is_tty() &&
            tui::stdout_is_tty()) {
            return run_shell(facade.workspace().home());
        }
        return dispatch(facade, args, argv);
    } catch (const AcError& caught) {
        print_error(caught);
        return exit_code_for(caught);
    } catch (const std::exception& caught) {
        Error info{"runtime", "R500", caught.what()};
        print_error(AcError(info));
        return 20;
    }
}

}  // namespace ac::cli
