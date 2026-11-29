#include <algorithm>
#include <filesystem>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "ac/app_runtime.hpp"
#include "ac/call_executor.hpp"
#include "ac/cli/args.hpp"
#include "ac/drivers.hpp"
#include "ac/expression.hpp"
#include "ac/formatter.hpp"
#include "ac/interpreter.hpp"
#include "ac/json.hpp"
#include "ac/json_io.hpp"
#include "ac/lexer.hpp"
#include "ac/parser.hpp"
#include "ac/planner.hpp"
#include "ac/recorder.hpp"
#include "ac/registry.hpp"
#include "ac/run_context.hpp"
#include "ac/run_service.hpp"
#include "ac/scope.hpp"
#include "ac/session.hpp"
#include "ac/util.hpp"
#include "ac/validator.hpp"
#include "ac/workflow_service.hpp"
#include "ac/workspace.hpp"

namespace fs = std::filesystem;

namespace ac {
int g_checks = 0;
int g_failures = 0;

void check_impl(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << file << ":" << line << " CHECK failed: " << expression << "\n";
    }
}
}  // namespace ac

namespace {

#define CHECK(condition) ::ac::check_impl((condition), #condition, __FILE__, __LINE__)
#define CHECK_EQ(a, b) ::ac::check_impl((a) == (b), #a " == " #b, __FILE__, __LINE__)
#define CHECK_THROWS(statement)                                                     \
    do {                                                                            \
        bool threw_ = false;                                                        \
        try {                                                                       \
            statement;                                                              \
        } catch (...) {                                                             \
            threw_ = true;                                                          \
        }                                                                           \
        ::ac::check_impl(threw_, #statement " throws", __FILE__, __LINE__);          \
    } while (0)

template <typename F>
void run_test(const std::string& name, F fn) {
    try {
        fn();
    } catch (const std::exception& error) {
        ++ac::g_failures;
        std::cerr << "FAIL " << name << ": " << error.what() << "\n";
    }
}

fs::path temp_dir(const std::string& prefix) {
    const fs::path path = fs::temp_directory_path() / (prefix + "_" + ac::util::random_hex(4));
    ac::util::ensure_dir(path);
    return path;
}

ac::Capability make_demo_capability() {
    ac::Capability capability;
    capability.uid = "cap-demo-make";
    capability.id = "demo.make";
    capability.name = "Demo make";
    capability.app = "demo";
    capability.appVersions = {"1.0"};
    ac::CapabilityPort out;
    out.name = "out";
    out.type = "file";
    out.extensions = {".txt"};
    capability.params.push_back(out);
    ac::CapabilityPort file;
    file.name = "file";
    file.type = "file";
    file.required = true;
    file.extensions = {".txt"};
    capability.outputs.push_back(file);
    ac::CapabilityDriverSpec mock;
    mock.id = "mock";
    mock.kind = "mock";
    mock.priority = 10;
    capability.drivers.push_back(mock);
    return capability;
}

ac::AppProfile make_demo_app() {
    ac::AppProfile app;
    app.id = "demo";
    app.name = "Demo app";
    app.processes = {"demo.exe"};
    app.versions = {"1.0"};
    return app;
}

void test_json() {
    const std::string source = R"({
        "name": "a\nb",
        "n": -12.5,
        "flag": true,
        "items": [1, 2, null, {"x": "y"}],
        "unicode": "中文"
    })";
    std::string error;
    ac::Json value = ac::Json::parse(source, &error);
    CHECK(error.empty());
    CHECK(value.is_object());
    CHECK_EQ(value.get_string("name"), std::string("a\nb"));
    CHECK_EQ(value.get_number("n"), -12.5);
    CHECK(value.get_bool("flag"));
    CHECK_EQ(value["items"].size(), std::size_t(4));
    CHECK_EQ(value["unicode"].as_string(), std::string("中文"));

    const std::string dumped = value.dump();
    ac::Json again = ac::Json::parse(dumped, &error);
    CHECK(error.empty());
    CHECK(again == value);

    error.clear();
    ac::Json bad = ac::Json::parse("{ nope }", &error);
    CHECK(!error.empty());
    CHECK(bad.is_null());

    ac::Json object = ac::Json::object();
    object["k"] = 1;
    CHECK_EQ(object.get_int("k"), 1);
    CHECK(object.contains("k"));
    CHECK(!object.contains("missing"));
}

void test_ast_json_roundtrip() {
    const std::string source =
        "workflow all-nodes(version: 2, name: \"All nodes\") {\n"
        "  params {\n"
        "    boards: file[.brd, .dsn] required\n"
        "    strategy: string = \"x\"\n"
        "  }\n"
        "  vars {\n"
        "    OUT: join(RUN_DIR, \"out\")\n"
        "  }\n"
        "  defaults {\n"
        "    timeout: 90s\n"
        "    on_error: continue\n"
        "  }\n"
        "  # open comment\n"
        "  [open] call demo.make(out: join(OUT, \"a.txt\")) as made\n"
        "  disable [skip] emit \"no\"\n"
        "  let x = 1 + 2 * 3\n"
        "  if x > 2 {\n"
        "    emit \"yes\"\n"
        "  } else {\n"
        "    emit \"no\"\n"
        "  }\n"
        "  foreach board in boards {\n"
        "    emit board\n"
        "  }\n"
        "  try {\n"
        "    assert x == 7, \"math\"\n"
        "  } on error e {\n"
        "    emit e.code\n"
        "  }\n"
        "  wait true timeout 1s\n"
        "  fail \"done\"\n"
        "}\n";
    ac::ParseResult first = ac::parse_workflow_dsl(source);
    CHECK(first.ok);
    if (!first.ok) {
        std::cerr << first.error << "\n";
        return;
    }
    const std::string formatted = ac::format_workflow(first.document);
    ac::ParseResult second = ac::parse_workflow_dsl(formatted);
    CHECK(second.ok);
    if (second.ok) CHECK_EQ(ac::format_workflow(second.document), formatted);

    const ac::Json json = ac::workflow_to_json(first.document);
    std::string error;
    ac::WorkflowDoc round = ac::workflow_from_json(ac::Json::parse(json.dump(), &error), &error);
    CHECK(error.empty());
    CHECK_EQ(ac::format_workflow(round), formatted);

    // Expression-level roundtrip.
    ac::Expr expr = ac::parse_expression_or_throw("app.ready(timeout: 90s)");
    ac::Expr decoded = ac::expr_from_json(ac::expr_to_json(expr), &error);
    CHECK(error.empty());
    CHECK_EQ(ac::format_expression(decoded), std::string("app.ready(timeout: 90s)"));
}

void test_dsl_formatter_idempotent() {
    const std::string source =
        "workflow fmt-demo(version: 2) {\n"
        "  params { boards: file[.brd] required }\n"
        "  defaults { timeout: 300s; on_error: stop }\n"
        "  # note\n"
        "  [a] call demo.make(out: join(RUN_DIR, \"x.txt\"))\n"
        "}\n";
    ac::ParseResult parsed = ac::parse_workflow_dsl(source);
    CHECK(parsed.ok);
    if (!parsed.ok) return;
    const std::string formatted = ac::format_workflow(parsed.document);
    CHECK(formatted.find("[a] call demo.make") != std::string::npos);
    CHECK(formatted.find("# note") != std::string::npos);
    CHECK(formatted.find("timeout: 5m") != std::string::npos);
    ac::ParseResult reparsed = ac::parse_workflow_dsl(formatted);
    CHECK(reparsed.ok);
    if (reparsed.ok) CHECK_EQ(ac::format_workflow(reparsed.document), formatted);
}

void test_expressions() {
    const fs::path dir = temp_dir("ac_expr");
    const fs::path file = dir / "x.txt";
    ac::util::write_file(file, "hello");

    ac::EvalEnvironment env;
    env.runDir = dir;
    env.workflowDir = dir;
    env.lookup = [dir](const std::string& name, ac::Json& out) {
        if (name == "RUN_DIR") {
            out = ac::Json(ac::util::path_to_utf8(dir));
            return true;
        }
        if (name == "x") {
            out = ac::Json(3);
            return true;
        }
        if (name == "items") {
            out = ac::Json::Array{ac::Json(1), ac::Json(2)};
            return true;
        }
        return false;
    };
    auto eval = [&](const std::string& text) {
        return ac::evaluate_expression(ac::parse_expression_or_throw(text), env);
    };
    CHECK_EQ(eval("1 + 2 * 3").as_number(), 7.0);
    CHECK_EQ(eval("x > 2").as_bool(), true);
    CHECK_EQ(eval("\"abc\" + 1").as_string(), std::string("abc1"));
    CHECK_EQ(eval("null ?? \"fallback\"").as_string(), std::string("fallback"));
    CHECK_EQ(eval("false and (1 / 0)").as_bool(), false);
    CHECK_EQ(eval("join(\"a\", \"b\")").as_string(), std::string("a/b"));
    CHECK_EQ(eval("stem(\"/tmp/a.txt\")").as_string(), std::string("a"));
    CHECK_EQ(eval("len(items)").as_int(), 2);
    CHECK_EQ(eval("lower(\"ABC\")").as_string(), std::string("abc"));
    CHECK_EQ(eval("replace(\"a-b\", \"-\", \"_\")").as_string(), std::string("a_b"));
    CHECK_EQ(eval("exists(join(RUN_DIR, \"x.txt\"))").as_bool(), true);
}

void test_expression_session_and_errors() {
    ac::EvalEnvironment env;
    ac::Json session = ac::Json::Object{{"__session", "s1"}, {"state", "ready"}};
    env.lookup = [&](const std::string& name, ac::Json& out) {
        if (name == "app") {
            out = session;
            return true;
        }
        return false;
    };
    env.session_field = [](const ac::Json& value, const std::string& field, ac::Json& out) {
        if (!value.contains("__session")) return false;
        if (field == "state") {
            out = ac::Json("ready");
            return true;
        }
        return false;
    };
    env.session_call = [](const ac::Json&, const std::string& method,
                          const std::vector<ac::Json>&, const std::vector<std::string>&,
                          ac::Json& out) {
        if (method == "ready") {
            out = ac::Json(true);
            return true;
        }
        return false;
    };
    CHECK_EQ(ac::evaluate_expression(ac::parse_expression_or_throw("app.state"), env).as_string(),
             std::string("ready"));
    CHECK_EQ(ac::evaluate_expression(ac::parse_expression_or_throw("app.ready(timeout: 90s)"), env)
                 .as_bool(),
             true);

    bool threw = false;
    try {
        ac::evaluate_expression(ac::parse_expression_or_throw("missing"), env);
    } catch (const ac::AcError&) {
        threw = true;
    }
    CHECK(threw);

    threw = false;
    try {
        ac::evaluate_expression(ac::parse_expression_or_throw("1 / 0"), env);
    } catch (const ac::AcError&) {
        threw = true;
    }
    CHECK(threw);
}

void test_validator_and_planner() {
    ac::CapabilityRegistry capabilities;
    capabilities.add(make_demo_capability());
    ac::AppRegistry apps;
    apps.add(make_demo_app());
    ac::DriverRegistry drivers;
    drivers.add(std::make_unique<ac::MockDriver>());

    ac::ValidateContext context;
    context.capabilities = &capabilities;
    context.apps = &apps;
    context.drivers = &drivers;

    const std::string good =
        "workflow good(version: 2) {\n"
        "  params { boards: list required }\n"
        "  [make] call demo.make(out: join(RUN_DIR, \"x.txt\")) as made\n"
        "  assert exists(made.file), \"missing\"\n"
        "}\n";
    ac::ParseResult parsed = ac::parse_workflow_dsl(good);
    CHECK(parsed.ok);
    if (parsed.ok) {
        const ac::ValidationReport report = ac::validate_workflow(parsed.document, context);
        CHECK(report.ok());
    }

    const std::string bad =
        "workflow bad(version: 2) {\n"
        "  [make] call missing.cap()\n"
        "  [emit] emit not_defined\n"
        "}\n";
    parsed = ac::parse_workflow_dsl(bad);
    CHECK(parsed.ok);
    if (parsed.ok) {
        const ac::ValidationReport report = ac::validate_workflow(parsed.document, context);
        CHECK(!report.ok());
        bool has_missing = false;
        bool has_undefined = false;
        for (const auto& item : report.diagnostics) {
            if (item.code == "V301") has_missing = true;
            if (item.code == "V201") has_undefined = true;
        }
        CHECK(has_missing);
        CHECK(has_undefined);
    }

    if (!parsed.ok) return;
    const std::string plan_source =
        "workflow planned(version: 2) {\n"
        "  [make] call demo.make(out: join(RUN_DIR, \"x.txt\"))\n"
        "}\n";
    ac::ParseResult plan_parsed = ac::parse_workflow_dsl(plan_source);
    CHECK(plan_parsed.ok);
    if (!plan_parsed.ok) return;
    ac::PlanContext plan_context;
    plan_context.capabilities = &capabilities;
    plan_context.apps = &apps;
    plan_context.drivers = &drivers;
    plan_context.mock = true;
    const ac::ExecutionPlan plan =
        ac::make_plan(plan_parsed.document, ac::Json::object(), plan_context, "run-test");
    CHECK_EQ(plan.calls.size(), std::size_t(1));
    if (!plan.calls.empty()) {
        CHECK_EQ(plan.calls.front().selectedDriver, std::string("mock"));
        CHECK_EQ(plan.calls.front().capability, std::string("demo.make"));
    }
}

void test_interpreter() {
    const fs::path dir = temp_dir("ac_interp");
    const fs::path artifacts = dir / "artifacts";
    ac::util::ensure_dir(artifacts);

    ac::CapabilityRegistry capabilities;
    capabilities.add(make_demo_capability());
    ac::AppRegistry apps;
    apps.add(make_demo_app());
    ac::DriverRegistry drivers;
    drivers.add(std::make_unique<ac::MockDriver>());
    ac::AppRuntimeRegistry runtimes;

    ac::RunRecorder recorder(dir, "run-test");
    ac::SessionManager sessions(dir);
    ac::RunContext context;
    context.runId = "run-test";
    context.params = ac::Json::Object{{"items", ac::Json::Array{ac::Json(1), ac::Json(2)}}};
    context.runDir = dir;
    context.artifactsDir = artifacts;
    context.workflowDir = dir;
    context.strategiesDir = dir;
    context.mock = true;
    context.capabilities = &capabilities;
    context.apps = &apps;
    context.drivers = &drivers;
    context.runtimes = &runtimes;
    context.sessions = &sessions;
    context.recorder = &recorder;

    const std::string source =
        "workflow demo(version: 2) {\n"
        "  params { items: list required }\n"
        "  vars { OUT: join(RUN_DIR, \"out\") }\n"
        "  defaults { timeout: 5s; on_error: stop }\n"
        "  foreach item in items {\n"
        "    if item > 1 {\n"
        "      emit \"big\"\n"
        "    } else {\n"
        "      emit \"small\"\n"
        "    }\n"
        "  }\n"
        "  [make] call demo.make(out: join(OUT, \"made.txt\")) as made\n"
        "  assert exists(made.file), \"missing file\"\n"
        "  try {\n"
        "    fail \"boom\"\n"
        "  } on error e {\n"
        "    assert e.code == \"W001\", \"wrong error code\"\n"
        "  }\n"
        "  wait true timeout 1s\n"
        "}\n";
    ac::ParseResult parsed = ac::parse_workflow_dsl(source);
    CHECK(parsed.ok);
    if (!parsed.ok) {
        std::cerr << parsed.error << "\n";
        return;
    }

    ac::CallExecutor executor(capabilities, apps, drivers, runtimes, sessions, recorder);
    ac::Interpreter interpreter(executor);
    const ac::Json result = interpreter.run(parsed.document, context);
    CHECK_EQ(result.get_string("status"), std::string("succeeded"));
    CHECK(fs::exists(dir / "out" / "made.txt"));
    CHECK(fs::exists(dir / "events.jsonl"));
    CHECK(fs::exists(dir / "ui-trace.jsonl"));
    CHECK(fs::exists(dir / "session.json"));

    const std::string events = ac::util::read_file(dir / "events.jsonl");
    CHECK(events.find("\"type\":\"call\"") != std::string::npos);
    CHECK(events.find("big") != std::string::npos);
    CHECK(events.find("small") != std::string::npos);

    // on_error: continue skips the failing node and keeps going.
    const std::string continue_source =
        "workflow continue-demo(version: 2) {\n"
        "  defaults { timeout: 5s; on_error: continue }\n"
        "  fail \"skip me\"\n"
        "  emit \"after failure\"\n"
        "}\n";
    parsed = ac::parse_workflow_dsl(continue_source);
    CHECK(parsed.ok);
    if (parsed.ok) {
        const ac::Json continued = interpreter.run(parsed.document, context);
        CHECK_EQ(continued.get_string("status"), std::string("succeeded"));
        const std::string continued_events = ac::util::read_file(dir / "events.jsonl");
        CHECK(continued_events.find("after failure") != std::string::npos);
        CHECK(continued_events.find("continued after node") != std::string::npos);
    }

    // Failure path.
    ac::RunContext failing = context;
    const std::string fail_source =
        "workflow failing(version: 2) {\n"
        "  assert false, \"expected failure\"\n"
        "}\n";
    parsed = ac::parse_workflow_dsl(fail_source);
    CHECK(parsed.ok);
    bool threw = false;
    try {
        interpreter.run(parsed.document, failing);
    } catch (const ac::AcError& error) {
        threw = error.info().code == "A001";
    }
    CHECK(threw);

    fs::remove_all(dir);
}

void test_workflow_service() {
    const fs::path home = temp_dir("ac_ws");
    ac::util::ensure_dir(home / "workflows");
    ac::util::ensure_dir(home / "capabilities" / "demo.make");
    ac::util::ensure_dir(home / "apps" / "demo" / "locators");
    ac::util::ensure_dir(home / "strategies");

    ac::Capability capability = make_demo_capability();
    ac::util::write_file(home / "capabilities" / "demo.make" / "capability.json",
                         [&] {
                             ac::Json json = ac::Json::object();
                             json["schemaVersion"] = "1.0";
                             json["uid"] = capability.uid;
                             json["id"] = capability.id;
                             json["name"] = capability.name;
                             json["version"] = capability.version;
                             json["appliesTo"] = ac::Json::Object{{"app", "demo"}, {"versions", ac::Json::Array{ac::Json("1.0")}}};
                             json["params"] = ac::Json::Object{{"out", ac::Json::Object{{"type", "file"}}}};
                             json["outputs"] = ac::Json::Object{{"file", ac::Json::Object{{"type", "file"}, {"required", true}}}};
                             json["drivers"] = ac::Json::Array{ac::Json::Object{{"id", "mock"}, {"kind", "mock"}, {"priority", 10}}};
                             json["verify"] = ac::Json::Array{};
                             return json.dump(2) + "\n";
                         }());
    ac::util::write_file(home / "apps" / "demo" / "app.json",
                         [&] {
                             ac::Json json = ac::Json::object();
                             json["id"] = "demo";
                             json["name"] = "Demo";
                             json["processes"] = ac::Json::Array{ac::Json("demo.exe")};
                             json["versions"] = ac::Json::Array{ac::Json("1.0")};
                             json["windows"] = ac::Json::Array{ac::Json::Object{{"id", "main"}, {"titleRegex", "Demo"}}};
                             return json.dump(2) + "\n";
                         }());

    ac::Workspace workspace(home);
    ac::WorkflowService workflows(workspace);
    workflows.create("edit-demo", "Edit demo");
    const std::string dsl =
        "workflow edit-demo(version: 2, name: \"Edit demo\") {\n"
        "  params { board: file[.brd] required }\n"
        "  defaults { timeout: 60s; on_error: stop }\n"
        "}\n";
    workflows.apply("edit-demo", dsl);
    workflows.step_add("edit-demo", "make", "demo.make",
                       {{"out", "join(RUN_DIR, \"x.txt\")"}}, "made", "");
    workflows.var_set("edit-demo", "OUT", "join(RUN_DIR, \"out\")");
    const std::string text = workflows.dsl("edit-demo");
    CHECK(text.find("call demo.make") != std::string::npos);
    CHECK(text.find("vars") != std::string::npos);

    const ac::ValidationReport report = workflows.validate("edit-demo", true);
    CHECK(report.ok());
    CHECK(workflows.fmt("edit-demo", true));

    const ac::ExecutionPlan plan =
        workflows.plan("edit-demo", ac::Json::object(), true, "plan-test");
    CHECK_EQ(plan.calls.size(), std::size_t(1));

    workflows.step_modify("edit-demo", "make", ac::StepPatch{}, {{"out", "join(RUN_DIR, \"y.txt\")"}});
    workflows.step_move("edit-demo", "make", "", false);
    workflows.step_enable("edit-demo", "make", false);
    CHECK(workflows.dsl("edit-demo").find("disable [make]") != std::string::npos);
    workflows.step_enable("edit-demo", "make", true);
    workflows.step_delete("edit-demo", "make");

    fs::remove_all(home);
}

void test_cli_args() {
    std::string error;
    const auto args = ac::cli::parse_cli_args(
        {"run", "start", "wf", "--input", "a.brd", "--input", "b.brd", "--json", "--mock",
         "--arg", "out=join(x, \"y\")"},
        &error);
    CHECK(error.empty());
    CHECK_EQ(args.positional.size(), std::size_t(3));
    CHECK_EQ(args.positional_at(2), std::string("wf"));
    CHECK_EQ(args.all("input").size(), std::size_t(2));
    CHECK(args.flag("json"));
    CHECK(args.flag("mock"));
    CHECK_EQ(args.all("arg").size(), std::size_t(1));

    error.clear();
    const auto bad = ac::cli::parse_cli_args({"-z"}, &error);
    CHECK(!error.empty());
    (void)bad;
}

void test_diff() {
    CHECK_EQ(ac::unified_diff("a\nb\n", "a\nb\n"), std::string(""));
    const std::string diff = ac::unified_diff("a\nb\n", "a\nc\n");
    CHECK(diff.find("-b") != std::string::npos);
    CHECK(diff.find("+c") != std::string::npos);
}

#ifdef AC_TEST_HOME
void test_repo_run_service() {
    const fs::path home = AC_TEST_HOME;
    if (!fs::exists(home / "workflows" / "router-autoroute" / "workflow.json")) {
        std::cerr << "skip repo run test: workflows not found at " << home << "\n";
        return;
    }
    const fs::path output = temp_dir("ac_runs");
    ac::Workspace workspace(home);
    ac::RunService runs(workspace);

    ac::RunRequest request;
    request.workflow_id = "router-autoroute";
    request.inputs = {ac::util::path_to_utf8(home / "testdata" / "lesson1.dsn")};
    request.mock = true;
    request.output_root = output;
    const ac::RunSummary summary = runs.start(request);
    CHECK_EQ(summary.info.status, std::string("succeeded"));
    CHECK(!summary.artifacts.empty());
    CHECK(fs::exists(summary.info.dir / "plan.json"));
    CHECK(fs::exists(summary.info.dir / "events.jsonl"));
    CHECK(fs::exists(summary.info.dir / "ui-trace.jsonl"));
    CHECK(fs::exists(summary.info.dir / "session.json"));
    CHECK(fs::exists(summary.info.dir / "run.json"));

    const ac::Json events = runs.events(ac::util::path_to_utf8(summary.info.dir));
    CHECK(events.is_array());
    CHECK(!events.elements().empty());

    ac::RunRequest pcb;
    pcb.workflow_id = "pcb-review";
    pcb.inputs = {ac::util::path_to_utf8(home / "testdata" / "board_a.brd")};
    pcb.mock = true;
    pcb.output_root = output;
    const ac::RunSummary pcb_summary = runs.start(pcb);
    CHECK_EQ(pcb_summary.info.status, std::string("succeeded"));

    fs::remove_all(output);
}
#endif

}  // namespace

int main() {
    run_test("json", test_json);
    run_test("ast-json-roundtrip", test_ast_json_roundtrip);
    run_test("dsl-formatter", test_dsl_formatter_idempotent);
    run_test("expressions", test_expressions);
    run_test("expression-session", test_expression_session_and_errors);
    run_test("validator-planner", test_validator_and_planner);
    run_test("interpreter", test_interpreter);
    run_test("workflow-service", test_workflow_service);
    run_test("cli-args", test_cli_args);
    run_test("diff", test_diff);
#ifdef AC_TEST_HOME
    run_test("repo-run-service", test_repo_run_service);
#endif

    if (ac::g_failures == 0) {
        std::cout << "PASS " << ac::g_checks << " checks\n";
        return 0;
    }
    std::cerr << "FAIL " << ac::g_failures << " of " << ac::g_checks << " checks\n";
    return 1;
}
