#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <thread>

#include "ac/agent_client.hpp"
#include "ac/app_runtime.hpp"
#include "ac/process.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

struct RouterCompileResult {
    std::string doText;
    std::string statusFile = "router_status.sts";
    std::string routeFile = "final.rte";
    std::vector<std::string> warnings;
};

std::vector<std::string> string_list(const Json& value) {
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

std::string param(const Json& stage, const std::string& key, const std::string& fallback) {
    const Json& params = stage["params"];
    if (params.contains(key)) {
        const Json& value = params[key];
        if (value.is_string()) return value.as_string();
        if (value.is_number()) return std::to_string(value.as_int());
        if (value.is_bool()) return value.as_bool() ? "true" : "false";
    }
    return fallback;
}

RouterCompileResult compile_router(const Json& strategy) {
    RouterCompileResult result;
    const Json& stages = strategy["stages"];
    if (!stages.is_array() || stages.elements().empty()) {
        throw AcError("router", "R010", "router strategy has no stages");
    }
    const std::string unit = strategy.get_string("unit", "mil");
    std::vector<std::string> lines = {"bestsave on best.wir", "status_file router_status.sts",
                                      "unit " + unit};
    const std::set<std::string> known = {"setup", "fanout", "seed-vias", "wirebond", "bus", "route",
                                         "clean", "critic", "shield", "filter", "center", "spread",
                                         "testpoints", "miter", "read", "write", "report", "output",
                                         "raw"};
    bool has_output = false;
    for (const auto& stage : stages.elements()) {
        if (stage.get_bool("enabled", true) == false) continue;
        const std::string kind = stage.get_string("kind");
        const std::string id = stage.get_string("id", kind);
        if (known.find(kind) == known.end()) {
            throw AcError("router", "R011", "unknown router stage: " + kind);
        }
        if (kind == "setup") {
            if (stage["params"].contains("clearance")) {
                lines.push_back("rule pcb (clearance " + param(stage, "clearance", "7") +
                                " (type wire_wire))");
            }
            if (stage["params"].contains("width")) {
                lines.push_back("rule pcb (width " + param(stage, "width", "7") + ")");
            }
            if (param(stage, "grid", "smart") == "smart") lines.push_back("grid smart (via 1) (wire 1)");
        } else if (kind == "fanout") {
            lines.push_back("fanout " + param(stage, "passes", "5"));
        } else if (kind == "route") {
            if (param(stage, "mode", "iterative") == "smart") {
                lines.push_back("smart_route");
            } else {
                const std::string effort = param(stage, "effort", "");
                lines.push_back(effort.empty()
                                    ? "route " + param(stage, "passes", "25")
                                    : "route " + param(stage, "passes", "25") + " " + effort);
            }
        } else if (kind == "clean") {
            lines.push_back("clean " + param(stage, "passes", "2"));
        } else if (kind == "bus") {
            lines.push_back("bus " + param(stage, "mode", "diagonal"));
        } else if (kind == "read") {
            lines.push_back("read " + param(stage, "what", "routes") + " " +
                            param(stage, "file", "input.rte"));
        } else if (kind == "write") {
            lines.push_back("write " + param(stage, "what", "routes") + " " +
                            param(stage, "file", "output.rte"));
        } else if (kind == "report") {
            lines.push_back("report " + param(stage, "what", "status") + " " +
                            param(stage, "file", "router_status.sts"));
        } else if (kind == "output") {
            result.routeFile = param(stage, "routes", "final.rte");
            result.statusFile = param(stage, "status", "final.sts");
            lines.push_back("write routes " + result.routeFile);
            lines.push_back("report status " + result.statusFile);
            has_output = true;
        } else if (kind == "raw") {
            for (const auto& line : string_list(stage["raw"])) lines.push_back(line);
            result.warnings.push_back("raw stage " + id + " uses unverified syntax");
        } else {
            const auto raw = string_list(stage["raw"]);
            if (raw.empty()) {
                throw AcError("router", "R012",
                              "stage " + kind + "/" + id + " requires raw lines");
            }
            for (const auto& line : raw) lines.push_back(line);
            result.warnings.push_back("stage " + kind + "/" + id + " uses unverified syntax");
        }
    }
    if (!has_output) {
        lines.push_back("write routes " + result.routeFile);
        lines.push_back("report status " + result.statusFile);
    }
    std::ostringstream text;
    for (const auto& line : lines) text << line << "\n";
    result.doText = text.str();
    return result;
}

fs::path resolve_strategy_path(const DriverRequest& request, const std::string& name,
                               std::string& error) {
    std::error_code ec;
    const fs::path given = util::u8path(name);
    std::vector<fs::path> candidates;
    if (given.is_absolute()) {
        candidates.push_back(given);
    } else {
        candidates.push_back(fs::current_path(ec) / given);
        candidates.push_back(request.strategiesDir / given);
    }
    if (given.extension() != ".json") {
        fs::path with_ext = given;
        with_ext += ".json";
        if (with_ext.is_absolute()) {
            candidates.push_back(with_ext);
        } else {
            candidates.push_back(fs::current_path(ec) / with_ext);
            candidates.push_back(request.strategiesDir / with_ext);
        }
    }
    for (const auto& candidate : candidates) {
        if (fs::is_regular_file(candidate, ec)) return fs::weakly_canonical(candidate, ec);
    }

    std::string available;
    for (const auto& entry : fs::directory_iterator(request.strategiesDir, ec)) {
        if (entry.path().extension() != ".json") continue;
        if (!available.empty()) available += ", ";
        available += util::path_to_utf8(entry.path().stem());
    }
    error = "router strategy not found: " + name;
    if (!available.empty()) error += " (available: " + available + ")";
    return {};
}

bool looks_like_path(const std::string& value) {
    return value.find('/') != std::string::npos || value.find('\\') != std::string::npos ||
           (value.size() > 1 && value[1] == ':');
}

std::string join_candidates(const std::vector<std::string>& values) {
    std::string out;
    for (const auto& value : values) {
        if (!out.empty()) out += ", ";
        out += value;
    }
    return out;
}

// Resolves the specctra executable. Returns an empty string when an explicit
// path is invalid. When nothing exists, `hint` records what was tried; the
// resolved value may still be a bare name so the OS can search PATH.
std::string resolve_specctra(const DriverRequest& request, std::string& hint) {
    hint.clear();
    std::vector<std::string> tried;
    std::string unset_variable;

    auto remember = [&](const std::string& value) {
        std::string display = value;
        if (value.find("${") == std::string::npos && looks_like_path(value)) {
            display = util::path_to_utf8(util::u8path(value).make_preferred());
        }
        for (const auto& existing : tried) {
#ifdef _WIN32
            if (util::lower(existing) == util::lower(display)) return display;
#else
            if (existing == display) return display;
#endif
        }
        tried.push_back(display);
        return display;
    };

    auto consider = [&](const std::string& raw) -> std::string {
        const std::string value = util::expand_env(raw);
        if (value.find("${") != std::string::npos) {
            if (unset_variable.empty()) unset_variable = raw;
            remember(value);
            return {};
        }
        const std::string display = remember(value);
        if (!looks_like_path(display)) {
            hint = "using bare name '" + display + "' (searching PATH)";
            return display;
        }
        std::error_code ec;
        if (fs::is_regular_file(util::u8path(display), ec)) return display;
        return {};
    };

    const std::string configured = request.args.get_string("exe");
    if (!configured.empty()) {
        const std::string exe = util::expand_env(configured);
        if (exe.find("${") != std::string::npos) {
            hint = "unresolved environment variable in specctra path: " + exe +
                   " (set CADENCE_ROOT or pass an absolute exe)";
            return {};
        }
        if (looks_like_path(exe)) {
            const std::string display = remember(exe);
            std::error_code ec;
            if (!fs::is_regular_file(util::u8path(display), ec)) {
                hint = "specctra not found at " + display;
                return {};
            }
            return display;
        }
        hint = "using bare name '" + exe + "' (searching PATH)";
        return exe;
    }

    if (request.appProfile) {
        for (const char* key : {"specctra", "router"}) {
            if (const Json* value = request.appProfile->executables.find(key)) {
                if (value->is_string()) {
                    if (std::string found = consider(value->as_string()); !found.empty())
                        return found;
                }
            }
        }
        if (!request.appProfile->processes.empty()) {
            const std::string process = request.appProfile->processes.front();
            const std::string root = util::get_env("CADENCE_ROOT");
            if (!root.empty()) {
                for (const fs::path& candidate :
                     {util::u8path(root) / "tools" / "bin" / "32bit" / process,
                      util::u8path(root) / "tools" / "bin" / process}) {
                    if (std::string found = consider(util::path_to_utf8(candidate));
                        !found.empty())
                        return found;
                }
            }
        }
    }

    const std::string root = util::get_env("CADENCE_ROOT");
    if (!root.empty()) {
        for (const fs::path& candidate :
             {util::u8path(root) / "tools" / "bin" / "32bit" / "specctra.exe",
              util::u8path(root) / "tools" / "bin" / "specctra.exe"}) {
            if (std::string found = consider(util::path_to_utf8(candidate)); !found.empty())
                return found;
        }
    }

    if (!unset_variable.empty()) {
        hint = "specctra path uses an unset environment variable: " + unset_variable +
               " (set CADENCE_ROOT)";
    } else if (root.empty()) {
        hint = "CADENCE_ROOT is not set";
    } else {
        hint = "specctra not found under CADENCE_ROOT=" + root;
    }
    if (!tried.empty()) hint += "; tried: " + join_candidates(tried);
    return "specctra.exe";  // last resort: let the OS search PATH
}

double find_double(const std::string& text, const std::string& pattern, double fallback) {
    std::smatch match;
    const std::regex regex(pattern, std::regex::icase);
    if (std::regex_search(text, match, regex) && match.size() > 1) {
        try {
            return std::stod(match[1].str());
        } catch (...) {
            return fallback;
        }
    }
    return fallback;
}

std::string find_selected_product(const fs::path& workdir) {
    std::error_code ec;
    fs::path newest;
    std::filesystem::file_time_type newest_time{};
    for (const auto& entry : fs::directory_iterator(workdir, ec)) {
        if (entry.path().extension() != ".did") continue;
        const auto time = entry.last_write_time(ec);
        if (newest.empty() || time > newest_time) {
            newest = entry.path();
            newest_time = time;
        }
    }
    if (newest.empty()) return "";
    const std::string text = util::read_file(newest);
    const std::string lower = util::lower(text);
    const std::size_t pos = lower.find("select_product");
    if (pos == std::string::npos) return "";
    std::size_t start = pos + std::string("select_product").size();
    while (start < text.size() && (text[start] == ' ' || text[start] == '\t')) ++start;
    std::size_t end = start;
    while (end < text.size() && text[end] != '\n' && text[end] != '\r') ++end;
    return util::trim(text.substr(start, end - start));
}

class RouterRuntime final : public AppRuntime {
public:
    std::string app() const override { return "router"; }

    bool handles(const std::string& capability_id) const override {
        return capability_id == "cadence.router.autoroute" || capability_id == "router.autoroute";
    }

    DriverResult execute(const Capability& capability, const AppProfile* app,
                         const DriverRequest& request, DriverRegistry&, SessionManager&) override {
        DriverResult result;
        const auto started = std::chrono::steady_clock::now();
        auto finish = [&](bool ok, const std::string& message) {
            result.ok = ok;
            result.message = message;
            result.attempts.push_back(DriverAttempt{
                "router", "cli", "router/process", ok ? "ok" : "failed", message, ok ? 1.0 : 0.2,
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - started)
                    .count(),
                ""});
            return result;
        };

        const std::string input = request.args.get_string("input");
        if (input.empty()) {
            result.error = Error{"router", "R020", "router capability needs an input .dsn"};
            return finish(false, result.error.message);
        }
        std::error_code ec;
        if (!fs::exists(util::u8path(input), ec)) {
            result.error = Error{"router", "R021", "input file not found: " + input};
            return finish(false, result.error.message);
        }

        std::string out = request.args.get_string("out");
        if (out.empty()) out = util::path_to_utf8(request.artifactsDir / "router");
        util::ensure_dir(util::u8path(out));

        const std::string strategy_name =
            request.args.get_string("strategy", "router-autoroute");
        std::string strategy_error;
        const fs::path strategy_path = resolve_strategy_path(request, strategy_name, strategy_error);
        if (strategy_path.empty()) {
            result.error = Error{"router", "R022", strategy_error};
            return finish(false, result.error.message);
        }

        RouterCompileResult compiled;
        try {
            compiled = compile_router(load_json_file(strategy_path));
        } catch (const std::exception& error) {
            result.error = Error{"router", "R023", error.what()};
            return finish(false, result.error.message);
        }

        const fs::path workdir = util::u8path(out);
        const fs::path do_path = workdir / "router.do";
        util::write_file(do_path, compiled.doText);

        std::string specctra_hint;
        const std::string exe = resolve_specctra(request, specctra_hint);
        if (exe.empty()) {
            result.error = Error{"router", "R027", specctra_hint};
            return finish(false, result.error.message);
        }
        std::vector<std::string> argv{exe, util::path_to_utf8(fs::absolute(util::u8path(input), ec)),
                                     "-do", "router.do", "-quit", "-s", "monitor.sts"};

        ProcessOptions options;
        options.cwd = workdir;
        options.timeoutMs = request.timeoutMs > 0 ? request.timeoutMs : 600000;

        std::thread product_thread;
        std::string selected_product_from_ui;
        std::string product_error;
        AgentClient agent;
        if (agent.available() && app) {
            if (const AppWindow* window = app->main_window()) {
                if (!window->productDialog.empty()) {
                    const std::string pattern = window->productDialog;
                    product_thread = std::thread(
                        [&agent, &selected_product_from_ui, &product_error, pattern] {
                            Json args = Json::object();
                            args["title"] = pattern;
                            args["highest"] = true;
                            args["item"] = "Router";
                            args["mode"] = "background";
                            // specctra shows the product dialog one to three
                            // seconds after launch; the agent waits for it.
                            args["waitMs"] = 30000;
                            Error error;
                            const Json response =
                                agent.call("select-product", args, 35000, &error);
                            if (!error.code.empty()) {
                                product_error = error.message;
                                return;
                            }
                            for (const auto& item : response.elements()) {
                                if (!item.is_object()) continue;
                                const std::string name = item.get_string("name");
                                if (!name.empty()) {
                                    selected_product_from_ui = name;
                                    return;
                                }
                            }
                            product_error = "product dialog exposed no selectable item";
                        });
                }
            }
        }

        const ProcessResult process = run_process(argv, options);
        if (product_thread.joinable()) product_thread.join();

        Json outputs = Json::object();
        outputs["stdout"] = util::path_to_utf8(workdir / "router.stdout.txt");
        outputs["stderr"] = util::path_to_utf8(workdir / "router.stderr.txt");
        try {
            util::write_file(util::u8path(outputs["stdout"].as_string()), process.stdoutText);
            util::write_file(util::u8path(outputs["stderr"].as_string()), process.stderrText);
        } catch (...) {
        }
        outputs["exitCode"] = process.exitCode;
        outputs["doFile"] = util::path_to_utf8(do_path);
        outputs["workdir"] = out;

        if (!process.started) {
            std::string message = "cannot start specctra: " + process.error;
            if (!specctra_hint.empty()) message += " (" + specctra_hint + ")";
            result.error = Error{"router", "R024", message};
            return finish(false, result.error.message);
        }
        if (process.timedOut) {
            result.error = Error{"timeout", "R025", "specctra timed out"};
            return finish(false, result.error.message);
        }

        fs::path status_path = workdir / compiled.statusFile;
        if (!fs::exists(status_path, ec)) status_path = workdir / "router_status.sts";
        if (!fs::exists(status_path, ec)) {
            result.error = Error{"router", "R026", "router status file was not produced"};
            return finish(false, result.error.message);
        }
        const std::string status_text = util::read_file(status_path);
        const double completion =
            find_double(status_text, R"(Completion\s*=\s*([0-9.]+)%)", 0.0);
        const double unconnected =
            find_double(status_text, R"(Unconnections\s*=\s*(\d+))", 0.0);
        const double vias = find_double(status_text, R"(Total Vias\s*=\s*(\d+))", 0.0);
        const double ratio =
            find_double(status_text, R"(Ratio\s+Actual\s*/\s*Manhattan\s*=\s*([0-9.]+))", 0.0);
        std::string selected_product = find_selected_product(workdir);
        if (selected_product.empty()) selected_product = selected_product_from_ui;

        outputs["status"] = util::path_to_utf8(status_path);
        outputs["route"] = util::path_to_utf8(workdir / compiled.routeFile);
        outputs["completion"] = completion;
        outputs["unconnected"] = static_cast<long long>(unconnected);
        outputs["vias"] = static_cast<long long>(vias);
        outputs["manhattanRatio"] = ratio;
        outputs["selectedProduct"] = selected_product;
        Json warnings = Json::array();
        for (const auto& warning : compiled.warnings) warnings.push(Json(warning));
        if (selected_product.empty()) {
            std::string warning = "product selection was not confirmed";
            if (!product_error.empty()) warning += ": " + product_error;
            warnings.push(Json(warning));
        }
        outputs["warnings"] = warnings;

        Json report = Json::object();
        report["capability"] = capability.id;
        report["status"] = completion >= 99.999 ? "success" : "partial";
        report["completion"] = completion;
        report["unconnected"] = static_cast<long long>(unconnected);
        report["vias"] = static_cast<long long>(vias);
        report["manhattanRatio"] = ratio;
        report["selectedProduct"] = selected_product;
        report["exitCode"] = process.exitCode;
        util::write_file(workdir / "router-result.json", report.dump(2) + "\n");

        result.outputs = std::move(outputs);
        result.confidence = completion >= 99.999 ? 1.0 : 0.6;
        return finish(true, "router completed: completion=" + std::to_string(completion) +
                                ", unconnected=" + std::to_string(static_cast<long long>(unconnected)));
    }
};

}  // namespace

AppRuntimeRegistry make_default_runtimes() {
    AppRuntimeRegistry registry;
    registry.add(std::make_unique<RouterRuntime>());
    return registry;
}

}  // namespace ac
