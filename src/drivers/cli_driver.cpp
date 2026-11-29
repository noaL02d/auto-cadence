#include "ac/drivers.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>

#include "ac/expression.hpp"
#include "ac/process.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

bool wildcard_match(std::string_view pattern, std::string_view text) {
    std::size_t pi = 0;
    std::size_t ti = 0;
    std::size_t star = std::string_view::npos;
    std::size_t mark = 0;
    while (ti < text.size()) {
        if (pi < pattern.size() && (pattern[pi] == '?' || pattern[pi] == text[ti])) {
            ++pi;
            ++ti;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star = pi++;
            mark = ti;
        } else if (star != std::string_view::npos) {
            pi = star + 1;
            ti = ++mark;
        } else {
            return false;
        }
    }
    while (pi < pattern.size() && pattern[pi] == '*') ++pi;
    return pi == pattern.size();
}

std::string expand_placeholders(std::string text, const Json& args) {
    for (const auto& [key, value] : args.fields()) {
        if (key == "args" || key == "env") continue;
        text = util::replace_all(text, "{" + key + "}", value_to_string(value));
    }
    return util::expand_env(text);
}

std::string resolve_tool(const DriverRequest& request) {
    std::string tool = request.args.get_string("tool");
    if (tool.empty()) tool = request.args.get_string("exe");
    if (tool.empty()) tool = request.capabilityId;
    tool = expand_placeholders(tool, request.args);
    if (util::is_absolute_u8(tool)) return tool;

    if (request.appProfile) {
        if (const Json* value = request.appProfile->executables.find(tool)) {
            if (value->is_string()) return util::expand_env(value->as_string());
        }
        if (const Json* value = request.appProfile->executables.find(request.appProfile->id)) {
            if (value->is_string()) return util::expand_env(value->as_string());
        }
        if (const Json* value = request.appProfile->executables.find("editor")) {
            if (value->is_string()) {
                const std::string base = util::expand_env(value->as_string());
                const fs::path candidate = util::u8path(base).parent_path() / tool;
                if (fs::exists(candidate)) return util::path_to_utf8(candidate);
            }
        }
    }
    const std::string root = util::get_env("CADENCE_ROOT");
    if (!root.empty()) {
        const fs::path base = util::u8path(root);
        for (const fs::path& candidate :
             {base / "tools" / "bin" / tool, base / "tools" / "bin" / "32bit" / tool,
              base / "tools" / "bin" / "64bit" / tool}) {
            std::error_code ec;
            if (fs::exists(candidate, ec)) return util::path_to_utf8(candidate);
        }
    }
    return tool;
}

bool expected_file_exists(const std::string& raw_pattern, const fs::path& cwd) {
    fs::path pattern = util::u8path(raw_pattern);
    if (pattern.is_relative()) pattern = cwd / pattern;
    const std::string filename = util::path_to_utf8(pattern.filename());
    if (filename.find('*') == std::string::npos && filename.find('?') == std::string::npos) {
        std::error_code ec;
        return fs::exists(pattern, ec);
    }
    std::error_code ec;
    if (!fs::is_directory(pattern.parent_path(), ec)) return false;
    for (const auto& entry : fs::directory_iterator(pattern.parent_path(), ec)) {
        if (wildcard_match(filename, util::path_to_utf8(entry.path().filename()))) return true;
    }
    return false;
}

std::vector<std::string> string_array(const Json& value) {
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

}  // namespace

DriverProbe CliDriver::probe(const AppProfile*) {
    return DriverProbe{DriverProbe::Status::Available, "process execution"};
}

DriverResult CliDriver::execute(const DriverRequest& request) {
    DriverResult result;
    const auto started = std::chrono::steady_clock::now();
    DriverAttempt attempt{"cli", "cli", request.locator, "failed", "", 1.0, 0, ""};
    auto finish = [&](bool ok, const std::string& message) {
        attempt.status = ok ? "ok" : "failed";
        attempt.message = message;
        attempt.durationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();
        result.attempts.push_back(attempt);
        result.ok = ok;
        result.message = message;
    };

    if (!request.capability) {
        result.error = Error{"capability", "C001", "cli driver needs a capability manifest"};
        finish(false, result.error.message);
        return result;
    }

    const std::string tool = resolve_tool(request);
    if (tool.empty()) {
        result.error = Error{"cli", "C002", "no tool configured for " + request.capabilityId};
        finish(false, result.error.message);
        return result;
    }
    if (tool.find("${") != std::string::npos) {
        result.error = Error{"environment", "C008",
                             "unresolved environment variable in tool path: " + tool +
                                 " (set CADENCE_ROOT or the app executables)"};
        finish(false, result.error.message);
        return result;
    }

    std::vector<std::string> argv{tool};
    for (const auto& arg : string_array(request.args["args"])) {
        argv.push_back(expand_placeholders(arg, request.args));
    }

    fs::path cwd =
        util::u8path(expand_placeholders(request.args.get_string("cwd"), request.args));
    if (cwd.empty()) cwd = util::u8path(tool).parent_path();
    if (cwd.empty()) cwd = request.runDir;
    util::ensure_dir(cwd);

    ProcessOptions options;
    options.cwd = cwd;
    options.timeoutMs = request.timeoutMs > 0 ? request.timeoutMs : 30000;
    for (const auto& [key, value] : request.args["env"].fields()) {
        options.env.emplace_back(key, value_to_string(value));
    }
    if (const Json* stdin_value = request.args.find("stdin")) {
        if (stdin_value->is_string()) options.stdinText = stdin_value->as_string();
    }

    const ProcessResult process = run_process(argv, options);
    if (!process.started) {
        result.error = Error{"cli", "C003", "cannot start " + tool + ": " + process.error};
        finish(false, result.error.message);
        return result;
    }
    if (process.timedOut) {
        result.error = Error{"timeout", "C004",
                             "process timed out after " + std::to_string(options.timeoutMs) + "ms"};
    } else if (process.exitCode != 0) {
        result.error = Error{"cli", "C005",
                             "process exited with code " + std::to_string(process.exitCode)};
    }

    const fs::path stdout_path = util::u8path(
        request.args.get_string("stdoutFile", util::path_to_utf8(request.artifactsDir / "stdout.txt")));
    const fs::path stderr_path = util::u8path(
        request.args.get_string("stderrFile", util::path_to_utf8(request.artifactsDir / "stderr.txt")));
    try {
        util::write_file(stdout_path, process.stdoutText);
        util::write_file(stderr_path, process.stderrText);
    } catch (const std::exception&) {
        // Output capture is best effort; process failure is the primary signal.
    }

    Json outputs = Json::object();
    outputs["stdout"] = util::path_to_utf8(stdout_path);
    outputs["stderr"] = util::path_to_utf8(stderr_path);
    outputs["exitCode"] = process.exitCode;
    outputs["command"] = [&] {
        std::string line;
        for (const auto& item : argv) {
            if (!line.empty()) line += " ";
            line += item;
        }
        return line;
    }();

    bool missing = false;
    std::string missing_pattern;
    for (const auto& pattern : string_array(request.args["expect"])) {
        if (!expected_file_exists(expand_placeholders(pattern, request.args), cwd)) {
            missing = true;
            missing_pattern = pattern;
            break;
        }
    }
    if (missing && result.error.code.empty()) {
        result.error = Error{"cli", "C006", "expected output missing: " + missing_pattern};
    }

    for (const auto& port : request.capability->outputs) {
        if (const Json* value = request.args.find(port.name)) {
            if (value->is_string() && outputs.find(port.name) == nullptr) {
                outputs[port.name] = expand_placeholders(value->as_string(), request.args);
            }
        }
    }

    result.outputs = std::move(outputs);
    result.confidence = process.exitCode == 0 ? 1.0 : 0.2;
    const bool ok = result.error.code.empty();
    finish(ok, ok ? "process completed" : result.error.message);
    return result;
}

Json CliDriver::health(const AppProfile* app) {
    Json out = Json::object();
    out["driver"] = "cli";
    out["available"] = true;
    if (app) out["app"] = app->id;
    return out;
}

}  // namespace ac
