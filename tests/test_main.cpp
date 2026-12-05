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
#include "ac/cli/state.hpp"
#include "ac/command_index.hpp"
#include "ac/completion.hpp"
#include "ac/drivers.hpp"
#include "ac/expression.hpp"
#include "ac/facade.hpp"
#include "ac/file_tools.hpp"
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
#include "ac/sha256.hpp"
#include "ac/shell.hpp"
#include "ac/util.hpp"
#include "ac/validator.hpp"
#include "ac/verification.hpp"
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

void test_input_iteration() {
    const fs::path dir = temp_dir("ac_input_iter");
    const fs::path artifacts = dir / "artifacts";
    ac::util::ensure_dir(artifacts);

    ac::CapabilityRegistry capabilities;
    ac::AppRegistry apps;
    ac::DriverRegistry drivers;
    ac::AppRuntimeRegistry runtimes;
    ac::RunRecorder recorder(dir, "run-input");
    ac::SessionManager sessions(dir);

    const fs::path one = dir / "input-one.dsn";
    const fs::path two = dir / "input-two.dsn";
    ac::util::write_file(one, "one");
    ac::util::write_file(two, "two");

    ac::RunContext context;
    context.runId = "run-input";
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
    context.inputs = {ac::util::path_to_utf8(one), ac::util::path_to_utf8(two)};

    ac::CallExecutor executor(capabilities, apps, drivers, runtimes, sessions, recorder);
    ac::Interpreter interpreter(executor);

    auto count_of = [](const std::string& text, const std::string& needle) {
        std::size_t count = 0;
        for (std::size_t pos = 0; (pos = text.find(needle, pos)) != std::string::npos;
             pos += needle.size()) {
            ++count;
        }
        return count;
    };

    // The body runs once per selected file, INPUT is rebound each time, and
    // vars may depend on it.
    ac::ParseResult parsed = ac::parse_workflow_dsl(
        "workflow input-demo(version: 2) {\n"
        "  vars { CURRENT: INPUT }\n"
        "  emit CURRENT\n"
        "}\n");
    CHECK(parsed.ok);
    if (!parsed.ok) return;
    const ac::Json result = interpreter.run(parsed.document, context);
    CHECK_EQ(result.get_string("status"), std::string("succeeded"));
    const std::string events = ac::util::read_file(dir / "events.jsonl");
    CHECK_EQ(count_of(events, "input-one.dsn"), std::size_t(1));
    CHECK_EQ(count_of(events, "input-two.dsn"), std::size_t(1));

    // Legacy file params stay single-iteration per body execution.
    ac::RunContext legacy = context;
    legacy.params = ac::Json::Object{
        {"input", ac::util::path_to_utf8(one)},
        {"designs", ac::Json::Array{ac::util::path_to_utf8(one),
                                    ac::util::path_to_utf8(two)}}};
    parsed = ac::parse_workflow_dsl(
        "workflow legacy-demo(version: 2) {\n"
        "  params { designs: file required }\n"
        "  foreach design in designs {\n"
        "    emit design\n"
        "  }\n"
        "}\n");
    CHECK(parsed.ok);
    if (!parsed.ok) {
        fs::remove_all(dir);
        return;
    }
    interpreter.run(parsed.document, legacy);
    const std::string legacy_events = ac::util::read_file(dir / "events.jsonl");
    const std::string legacy_delta = legacy_events.substr(events.size());
    CHECK_EQ(count_of(legacy_delta, "input-one.dsn"), std::size_t(1));
    CHECK_EQ(count_of(legacy_delta, "input-two.dsn"), std::size_t(1));

    // INPUT cannot be rebound at runtime.
    parsed = ac::parse_workflow_dsl(
        "workflow bad-input(version: 2) {\n"
        "  let INPUT = \"x\"\n"
        "}\n");
    CHECK(parsed.ok);
    if (parsed.ok) {
        bool threw = false;
        try {
            interpreter.run(parsed.document, context);
        } catch (const ac::AcError& error) {
            threw = error.info().code == "R203";
        }
        CHECK(threw);
    }

    fs::remove_all(dir);
}

void test_input_is_readonly() {
    ac::CapabilityRegistry capabilities;
    ac::AppRegistry apps;
    ac::DriverRegistry drivers;
    ac::ValidateContext context;
    context.capabilities = &capabilities;
    context.apps = &apps;
    context.drivers = &drivers;

    auto has_code = [](const ac::ValidationReport& report, const std::string& code) {
        for (const auto& item : report.diagnostics) {
            if (item.code == code) return true;
        }
        return false;
    };

    ac::ParseResult parsed = ac::parse_workflow_dsl(
        "workflow var-input(version: 2) {\n"
        "  vars { INPUT: \"x\" }\n"
        "  emit INPUT\n"
        "}\n");
    CHECK(parsed.ok);
    if (parsed.ok) CHECK(has_code(ac::validate_workflow(parsed.document, context), "V013"));

    parsed = ac::parse_workflow_dsl(
        "workflow foreach-input(version: 2) {\n"
        "  foreach INPUT in [\"a\", \"b\"] {\n"
        "    emit INPUT\n"
        "  }\n"
        "}\n");
    CHECK(parsed.ok);
    if (parsed.ok) CHECK(has_code(ac::validate_workflow(parsed.document, context), "V013"));

    parsed = ac::parse_workflow_dsl(
        "workflow let-input(version: 2) {\n"
        "  let INPUT = \"x\"\n"
        "}\n");
    CHECK(parsed.ok);
    if (parsed.ok) CHECK(has_code(ac::validate_workflow(parsed.document, context), "V021"));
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

void test_sha256() {
    ac::Sha256 hash;
    hash.update(std::string_view("abc"));
    CHECK_EQ(hash.hex_digest(),
             std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    ac::Sha256 empty;
    CHECK_EQ(empty.hex_digest(),
             std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
}

void test_command_index() {
    {
        ac::CapabilityRegistry registry;
        ac::Capability one;
        one.id = "demo.one";
        one.name = "Demo one";
        one.app = "demo";
        one.cli.command = {"demo", "one"};
        one.cli.standalone = true;
        registry.add(one);
        ac::Capability two;
        two.id = "demo.two";
        two.name = "Demo two";
        two.app = "demo";
        two.cli.command = {"demo", "two"};
        two.cli.aliases = {"demo uno"};
        registry.add(two);

        ac::CommandIndex index;
        index.build(registry);
        CHECK(index.errors().empty());
        CHECK(index.resolve({"demo", "one"}) != nullptr);
        CHECK(index.find_by_path("demo uno") != nullptr);
        CHECK(index.is_group("demo"));
        CHECK_EQ(index.in_group("demo").size(), std::size_t(2));
        CHECK_EQ(index.find_by_capability("demo.two")->command, std::string("demo two"));
    }
    {
        ac::CapabilityRegistry registry;
        ac::Capability a;
        a.id = "demo.a";
        a.app = "demo";
        a.cli.command = {"demo", "same"};
        registry.add(a);
        ac::Capability b;
        b.id = "demo.b";
        b.app = "demo";
        b.cli.command = {"demo", "same"};
        registry.add(b);
        ac::CommandIndex index;
        index.build(registry);
        CHECK(!index.errors().empty());
        CHECK(index.resolve({"demo", "same"}) == nullptr);
    }
    {
        ac::CapabilityRegistry registry;
        ac::Capability reserved;
        reserved.id = "demo.reserved";
        reserved.app = "demo";
        reserved.cli.command = {"run", "x"};
        reserved.cli.standalone = true;
        registry.add(reserved);
        ac::CommandIndex index;
        index.build(registry);
        CHECK(!index.errors().empty());
        CHECK(index.resolve({"run", "x"}) == nullptr);
    }
}

void test_shell_translation() {
    using V = std::vector<std::string>;
    const std::string workflow = "pcb-review";
    CHECK(ac::cli::translate_shell_command("", {"run"}) == V({"run"}));
    CHECK(ac::cli::translate_shell_command(workflow, {"run"}) ==
          V({"run", "start", workflow}));
    CHECK(ac::cli::translate_shell_command(workflow, {"run", "--mock"}) ==
          V({"run", "start", workflow, "--mock"}));
    CHECK(ac::cli::translate_shell_command(workflow, {"run", "status", "r1"}) ==
          V({"run", "status", "r1"}));
    CHECK(ac::cli::translate_shell_command(workflow, {"validate", "--mock"}) ==
          V({"workflow", "validate", workflow, "--mock"}));
    CHECK(ac::cli::translate_shell_command(workflow, {"step", "add", "s1"}) ==
          V({"workflow", "step", "add", workflow, "s1"}));
    CHECK(ac::cli::translate_shell_command(workflow, {"var", "set", "V", "1"}) ==
          V({"workflow", "var", "set", workflow, "V", "1"}));
    CHECK(ac::cli::translate_shell_command(workflow, {"rename", "new-id"}) ==
          V({"workflow", "rename", workflow, "new-id"}));
}

void test_shell_tokenize() {
    using V = std::vector<std::string>;
    std::vector<std::string> out;
    std::string error;

    out.clear();
    error.clear();
    CHECK(ac::cli::tokenize_shell_line("file add \"D:/a b/c.dsn\"", out, error));
    CHECK_EQ(out, V({"file", "add", "D:/a b/c.dsn"}));

    out.clear();
    error.clear();
    CHECK(!ac::cli::tokenize_shell_line("file add \"unterminated", out, error));
    CHECK_EQ(error, std::string("unterminated quote"));

#ifdef _WIN32
    out.clear();
    error.clear();
    CHECK(ac::cli::tokenize_shell_line("file add D:\\work\\a.dsn", out, error));
    CHECK_EQ(out, V({"file", "add", "D:\\work\\a.dsn"}));

    out.clear();
    error.clear();
    CHECK(ac::cli::tokenize_shell_line("file add \"D:\\work dir\\a.dsn\"", out, error));
    CHECK_EQ(out, V({"file", "add", "D:\\work dir\\a.dsn"}));
#else
    out.clear();
    error.clear();
    CHECK(ac::cli::tokenize_shell_line("file add D:\\work\\a.dsn", out, error));
    CHECK_EQ(out, V({"file", "add", "D:worka.dsn"}));
#endif
}

void test_file_tools() {
    ac::Capability capability;
    capability.id = "demo.board";
    capability.app = "demo";
    ac::CapabilityPort input;
    input.name = "input";
    input.type = "file";
    input.extensions = {".brd"};
    capability.params.push_back(input);
    ac::CapabilityRegistry registry;
    registry.add(capability);
    CHECK(ac::capability_accepts_extension(capability, ".brd"));
    CHECK(!ac::capability_accepts_extension(capability, ".dsn"));
    CHECK_EQ(ac::capabilities_accepting(registry, "brd").size(), std::size_t(1));

    const fs::path dir = temp_dir("ac_files");
    const fs::path file = dir / "board.brd";
    ac::util::write_file(file, "binary-ish content");
    const ac::Json info = ac::file_info_json(file, true, registry);
    CHECK(info.get_bool("exists"));
    CHECK_EQ(info.get_string("extension"), std::string(".brd"));
    CHECK_EQ(info.get_string("sha256").size(), std::size_t(64));
    CHECK_EQ(info["acceptedBy"].elements().size(), std::size_t(1));
    fs::remove_all(dir);
}

void test_cli_state() {
    const fs::path home = temp_dir("ac_state");
    ac::util::ensure_dir(home);

    ac::cli::CliState state;
    state.files = {"/tmp/a.brd", "/tmp/b.dsn"};
    state.workflow = "pcb-review";
    state.save(home);

    const ac::cli::CliState loaded = ac::cli::CliState::load(home);
    CHECK_EQ(loaded.files.size(), std::size_t(2));
    CHECK_EQ(loaded.workflow, std::string("pcb-review"));

    ac::util::write_file(home / ".ac-state.json", "{not json");
    const ac::cli::CliState broken = ac::cli::CliState::load(home);
    CHECK(broken.files.empty());
    CHECK(broken.workflow.empty());

    const fs::path inputs = home / "inputs";
    ac::util::ensure_dir(inputs);
    ac::util::write_file(inputs / "a.brd", "x");
    ac::util::write_file(inputs / "b.dsn", "x");
    ac::util::write_file(inputs / "c.txt", "x");

    std::vector<std::string> warnings;
    const auto directory_files = ac::cli::expand_input_paths(
        {ac::util::path_to_utf8(inputs)}, {".brd", ".dsn"}, warnings);
    CHECK_EQ(directory_files.size(), std::size_t(2));

    const auto globbed = ac::cli::expand_input_paths(
        {ac::util::path_to_utf8(inputs / "*.brd")}, {".brd", ".dsn"}, warnings);
    CHECK_EQ(globbed.size(), std::size_t(1));
    CHECK(globbed.front().find("a.brd") != std::string::npos);

    const auto missing = ac::cli::expand_input_paths(
        {ac::util::path_to_utf8(inputs / "nope.brd")}, {".brd"}, warnings);
    CHECK(missing.empty());
    CHECK(!warnings.empty());

    warnings.clear();
    const auto explicit_txt = ac::cli::expand_input_paths(
        {ac::util::path_to_utf8(inputs / "c.txt")}, {".brd", ".dsn"}, warnings);
    CHECK_EQ(explicit_txt.size(), std::size_t(1));
    CHECK(!warnings.empty());

    const fs::path nested = inputs / "nested";
    ac::util::ensure_dir(nested);
    ac::util::write_file(nested / "d.brd", "x");
    warnings.clear();
    const auto shallow = ac::cli::expand_input_paths(
        {ac::util::path_to_utf8(inputs)}, {".brd", ".dsn"}, warnings);
    CHECK_EQ(shallow.size(), std::size_t(2));
    const auto deep = ac::cli::expand_input_paths(
        {ac::util::path_to_utf8(inputs)}, {".brd", ".dsn"}, warnings, true);
    CHECK_EQ(deep.size(), std::size_t(3));

    fs::remove_all(home);
}


#ifdef AC_TEST_HOME
void test_repo_capability_run() {
    const fs::path home = AC_TEST_HOME;
    if (!fs::exists(home / "capabilities")) {
        std::cerr << "skip capability run test: capabilities not found\n";
        return;
    }
    const fs::path output = temp_dir("ac_cap_runs");
    ac::Workspace workspace(home);
    ac::RunService runs(workspace);

    ac::CapabilityRunRequest router;
    router.capability_id = "cadence.router.autoroute";
    router.command = "router autoroute";
    router.params["input"] = ac::util::path_to_utf8(home / "testdata" / "lesson1.dsn");
    router.mock = true;
    router.output_root = output;
    const ac::CapabilityRunResult router_result = runs.start_capability(router);
    CHECK(router_result.ok());
    CHECK_EQ(router_result.outputs.get_number("completion"), 100.0);
    CHECK(fs::exists(router_result.summary.info.dir / "plan.json"));
    CHECK(fs::exists(router_result.summary.info.dir / "capability-result.json"));
    CHECK(!router_result.summary.artifacts.empty());

    ac::CapabilityRunRequest gerber;
    gerber.capability_id = "allegro.export.gerber";
    gerber.command = "allegro gerber";
    gerber.params["input"] = ac::util::path_to_utf8(home / "testdata" / "board_a.brd");
    gerber.mock = true;
    gerber.output_root = output;
    const ac::CapabilityRunResult gerber_result = runs.start_capability(gerber);
    CHECK(gerber_result.ok());
    CHECK(gerber_result.outputs.contains("log"));
    CHECK(fs::exists(ac::util::u8path(gerber_result.outputs.get_string("log"))));

#ifndef _WIN32
    // A custom strategy file is accepted; the fake specctra exits without a
    // status file, so the failure is R026 rather than "strategy not found".
    ac::CapabilityRunRequest custom;
    custom.capability_id = "cadence.router.autoroute";
    custom.command = "router autoroute";
    custom.params["input"] = ac::util::path_to_utf8(home / "testdata" / "lesson1.dsn");
    custom.params["out"] = ac::util::path_to_utf8(output / "custom_out");
    custom.params["strategy"] =
        ac::util::path_to_utf8(home / "strategies" / "router-autoroute.json");
    custom.params["exe"] = "/bin/true";
    custom.mock = false;
    custom.output_root = output;
    const ac::CapabilityRunResult custom_result = runs.start_capability(custom);
    CHECK(!custom_result.ok());
    CHECK_EQ(custom_result.error.code, std::string("R026"));
#endif

    ac::CapabilityRunRequest workflow_only;
    workflow_only.capability_id = "allegro.open";
    workflow_only.command = "allegro open";
    workflow_only.params["input"] = ac::util::path_to_utf8(home / "testdata" / "board_a.brd");
    workflow_only.mock = true;
    workflow_only.output_root = output;
    CHECK_THROWS(runs.start_capability(workflow_only));

    fs::remove_all(output);
}

void test_completion_repo() {
    const fs::path home = AC_TEST_HOME;
    if (!fs::exists(home / "capabilities")) return;
    ac::ApplicationFacade facade(home);
    ac::CommandIndex index;
    index.build(facade.workspace().capabilities());
    ac::CompletionEngine engine(facade, index);

    auto has = [](const std::vector<std::string>& values, const std::string& value) {
        return std::find(values.begin(), values.end(), value) != values.end();
    };
    const auto root = engine.candidates({}, "");
    CHECK(has(root, "workflow"));
    CHECK(has(root, "router"));
    CHECK(has(root, "allegro"));
    const auto group = engine.candidates({"allegro"}, "");
    CHECK(has(group, "gerber"));
    const auto workflows = engine.candidates({"run", "start"}, "");
    CHECK(has(workflows, "pcb-review"));
    const auto options = engine.candidates({"router", "autoroute"}, "--st");
    CHECK(has(options, "--strategy"));
}

void test_repo_run_service() {
    const fs::path home = AC_TEST_HOME;
    const std::string router_id = fs::exists(home / "workflows" / "router-autoroute" / "workflow.json")
        ? "router-autoroute" : "default-router";
    if (!fs::exists(home / "workflows" / router_id / "workflow.json")) {
        std::cerr << "skip repo run test: workflows not found at " << home << "\n";
        return;
    }
    const fs::path output = temp_dir("ac_runs");
    ac::Workspace workspace(home);
    ac::RunService runs(workspace);

    ac::RunRequest request;
    request.workflow_id = router_id;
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

void test_run_param_mapping() {
    ac::WorkflowDoc document;
    ac::ParamDecl designs;
    designs.name = "designs";
    designs.type = "file";
    designs.required = true;
    document.params.push_back(designs);

    const ac::Json base = ac::Json::object();
    const ac::Json single = ac::map_run_params(document, base, {"a.dsn"});
    CHECK(single["designs"].is_string());

    const ac::Json multiple = ac::map_run_params(document, base, {"a.dsn", "b.dsn"});
    CHECK(multiple["designs"].is_array());
    CHECK_EQ(multiple["designs"].elements().size(), std::size_t(2));
    CHECK_EQ(fs::path(multiple["designs"].elements()[0].as_string()).filename().string(),
             std::string("a.dsn"));
    CHECK_EQ(fs::path(multiple["designs"].elements()[1].as_string()).filename().string(),
             std::string("b.dsn"));

    ac::WorkflowDoc listed;
    ac::ParamDecl boards;
    boards.name = "boards";
    boards.type = "list";
    listed.params.push_back(boards);
    const ac::Json three = ac::map_run_params(listed, base, {"a.brd", "b.brd", "c.brd"});
    CHECK_EQ(three["boards"].elements().size(), std::size_t(3));
}

void test_verification_suite() {
    const fs::path home = temp_dir("ac_verify_test");
    const fs::path source = fs::path(AC_TEST_HOME) / "packs" / "pcb-verification";
    ac::util::ensure_dir(home / "packs");
    fs::copy(source, home / "packs" / "pcb-verification", fs::copy_options::recursive);
    ac::Workspace workspace(home);
    CHECK(workspace.load_errors().empty());
    CHECK(workspace.suite("pcb-verification") != nullptr);
    CHECK(workspace.capabilities().find("cadence.verify.pspice") != nullptr);

    const ac::Json::Object all_cases{
        {"schemaVersion", "1.0"},
        {"cases", ac::Json::Array{"a/board.acverify", "missing.acverify", "b/board.acverify"}}};
    const auto write_json = [](const auto& path, const ac::Json& json) {
        ac::util::ensure_dir(path.parent_path());
        ac::util::write_file(path, json.dump(2));
    };
    write_json(home / "jobs.json", all_cases);
    ac::Json board = ac::Json::Object{{"schemaVersion", "1.0"}, {"id", "same id"},
        {"checks", ac::Json::Array{"impedance", "crosstalk", "drc"}},
        {"limits", ac::Json::Object{{"impedance", ac::Json::Object{{"maxOhms",
            ac::Json::Object{{"max", 45}}}}}}}};
    write_json(home / "a" / "board.acverify", board);
    board["checks"] = ac::Json::Array{"drc"};
    board["limits"] = ac::Json::object();
    write_json(home / "b" / "board.acverify", board);
    ac::RunService service(workspace);
    ac::SuiteRunRequest suite{"pcb-verification", home / "jobs.json", home / "runs", true};
    const auto result = service.start_suite(suite);
    CHECK_EQ(result.info.status, "failed");
    CHECK_EQ(result.inputs, 3);
    CHECK_EQ(result.failed, 2);
    CHECK_EQ(result.succeeded, 1);
    const auto detail = ac::load_json_file(result.info.dir / "suite-result.json");
    CHECK_EQ(detail["counts"].get_int("pass"), 2);
    CHECK_EQ(detail["counts"].get_int("fail"), 1);
    CHECK_EQ(detail["counts"].get_int("error"), 1);
    CHECK_EQ(detail["counts"].get_int("not_evaluated"), 1);
    CHECK_EQ(detail["cases"].elements().size(), std::size_t(3));
    CHECK(detail["cases"].elements()[0]["checks"].elements()[0].get_string("report") !=
          detail["cases"].elements()[2]["checks"].elements()[0].get_string("report"));
    for (const auto* file : {"plan.json", "run.json", "events.jsonl", "ui-trace.jsonl", "session.json"}) {
        CHECK(fs::is_regular_file(result.info.dir / file));
    }

    ac::CapabilityRunRequest direct;
    direct.capability_id = "cadence.verify.impedance";
    direct.command = "verify impedance";
    direct.params["input"] = ac::util::path_to_utf8(home / "a" / "board.acverify");
    direct.output_root = home / "runs";
    direct.mock = true;
    auto rejected = service.start_capability(direct);
    CHECK(!rejected.ok());
    CHECK_EQ(rejected.outputs.get_string("verdict"), "fail");

    ac::Json unknown_bound = ac::Json::Object{{"missing", ac::Json::Object{{"max", 1}}}};
    CHECK_THROWS(ac::assess_verification(ac::Json::Object{{"maxOhms", 51.2}}, unknown_bound));

    // A rejected pack must never displace commands or registrations from a prior pack.
    const auto bad = home / "packs" / "zz-conflict";
    fs::copy(source, bad, fs::copy_options::recursive);
    write_json(bad / "pack.json", ac::Json::Object{{"schemaVersion", "1.0"}, {"id", "zz-conflict"}});
    ac::Workspace with_conflict(home);
    CHECK_EQ(with_conflict.load_errors().size(), std::size_t(1));
    CHECK_EQ(with_conflict.capabilities().all().size(), workspace.capabilities().all().size());
    fs::remove_all(home);
}

void test_verification_report_and_desktop_cleanup() {
    const fs::path root = temp_dir("ac_verify_desktop");
    const auto output = root / "results.csv";
    auto mapping = ac::Json::parse(R"json({
        "kind":"csv","columns":{
            "maxOhms":{"header":"Impedance","aggregate":"max"},
            "minOhms":{"header":"Impedance","aggregate":"min"}
        }
    })json");
    ac::util::write_file(output, "\"Net, label\",Impedance\r\nclk,48.2\r\ndata,51.4\r\n");
    const auto metrics = ac::parse_verification_metrics(output, mapping);
    CHECK_EQ(metrics.get_number("maxOhms"), 51.4);
    CHECK_EQ(metrics.get_number("minOhms"), 48.2);
    ac::util::write_file(output, "Net,Impedance\r\nclk,\r\n");
    CHECK_THROWS(ac::parse_verification_metrics(output, mapping));

    ac::AppProfile app;
    app.executables["editor"] = ac::util::path_to_utf8(output);
    app.raw["licenseEvidence"] = "Enterprise";
    app.windows.push_back(ac::AppWindow{"main", "Cadence", "", "", "", "highest"});
    const ac::Json values = ac::Json::Object{{"work", ac::util::path_to_utf8(root)},
                                             {"report", ac::util::path_to_utf8(output)}};
    const auto recipe = ac::Json::parse(R"json({"steps":[{"op":"menu","path":"Tools/Update"}]})json");
    ac::DriverResult result;
    std::vector<std::string> calls;
    bool running = false;
    const ac::DesktopCall fake = [&](const auto& command, const auto& args, int, ac::Error* error)
            -> ac::Json {
        calls.push_back(command);
        if (command == "probe") return ac::Json::Object{{"interactive", true}};
        CHECK(!args.get_string("job").empty());
        if (command == "launch") {
            running = true;
            return ac::Json::Object{{"handle", 41}, {"licenseVerified", true}, {"title", "Cadence"}};
        }
        if (command == "click-menu") {
            *error = ac::Error{"desktop", "TEST", "menu blocked"};
            return {};
        }
        if (command == "close-window") running = false;
        if (command == "list-windows" && running)
            return ac::Json::Array{ac::Json::Object{{"handle", 41}, {"visible", true}}};
        if (command == "capture")
            ac::util::write_file(ac::util::u8path(args.get_string("out")), "mock screenshot");
        return ac::Json::array();
    };
    CHECK_THROWS(ac::execute_desktop_recipe(fake, recipe, app, values, root, 7000, result));
    CHECK(std::find(calls.begin(), calls.end(), "launch") == calls.end());
    // Use an independently existing executable path in the fake app profile.
    const auto exe = root / "program.exe";
    ac::util::write_file(exe, "");
    app.executables["editor"] = ac::util::path_to_utf8(exe);
    fs::remove(output);
    CHECK_THROWS(ac::execute_desktop_recipe(fake, recipe, app, values, root, 7000, result));
    CHECK(std::find(calls.begin(), calls.end(), "close-window") != calls.end());
    CHECK(fs::is_regular_file(root / "failure.png"));

    calls.clear();
    app.executables["detachedCompanion"] = ac::util::path_to_utf8(exe);
    const ac::DesktopCall preexisting = [&](const auto& command, const auto&, int, ac::Error*)
            -> ac::Json {
        calls.push_back(command);
        if (command == "probe") return ac::Json::Object{{"interactive", true}};
        if (command == "companion-baseline")
            return ac::Json::Object{{"existing", true}, {"start", "123"}};
        return ac::Json::array();
    };
    CHECK_THROWS(ac::execute_desktop_recipe(preexisting, recipe, app, values, root, 7000, result));
    CHECK(std::find(calls.begin(), calls.end(), "launch") == calls.end());
    CHECK(std::find(calls.begin(), calls.end(), "adopt-companion") == calls.end());
    fs::remove_all(root);
}

}  // namespace

int main() {
    run_test("json", test_json);
    run_test("ast-json-roundtrip", test_ast_json_roundtrip);
    run_test("dsl-formatter", test_dsl_formatter_idempotent);
    run_test("expressions", test_expressions);
    run_test("expression-session", test_expression_session_and_errors);
    run_test("validator-planner", test_validator_and_planner);
    run_test("interpreter", test_interpreter);
    run_test("input-iteration", test_input_iteration);
    run_test("input-readonly", test_input_is_readonly);
    run_test("workflow-service", test_workflow_service);
    run_test("cli-args", test_cli_args);
    run_test("diff", test_diff);
    run_test("sha256", test_sha256);
    run_test("command-index", test_command_index);
    run_test("shell-translation", test_shell_translation);
    run_test("shell-tokenize", test_shell_tokenize);
    run_test("file-tools", test_file_tools);
    run_test("cli-state", test_cli_state);
    run_test("run-param-mapping", test_run_param_mapping);
#ifdef AC_TEST_HOME
    run_test("repo-capability-run", test_repo_capability_run);
    run_test("repo-completion", test_completion_repo);
    run_test("repo-run-service", test_repo_run_service);
    run_test("verification-suite", test_verification_suite);
    run_test("verification-desktop-cleanup", test_verification_report_and_desktop_cleanup);
#endif

    if (ac::g_failures == 0) {
        std::cout << "PASS " << ac::g_checks << " checks\n";
        return 0;
    }
    std::cerr << "FAIL " << ac::g_failures << " of " << ac::g_checks << " checks\n";
    return 1;
}
