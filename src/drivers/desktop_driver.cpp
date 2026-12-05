#include "ac/drivers.hpp"

#include <chrono>
#include <cstdlib>

#include "ac/expression.hpp"
#include "ac/util.hpp"
#include "ac/verification.hpp"

namespace ac {
namespace {

std::string arg_string(const DriverRequest& request, const std::string& key,
                       const std::string& fallback = "") {
    const Json* value = request.args.find(key);
    if (!value) return fallback;
    if (value->is_string()) return value->as_string();
    if (value->is_number()) return value_to_string(*value);
    if (value->is_bool()) return value->as_bool() ? "true" : "false";
    return fallback;
}

[[maybe_unused]] std::string handle_value(const DriverRequest& request) {
    if (const Json* value = request.args.find("hwnd")) {
        if (value->is_number()) return std::to_string(value->as_int());
        if (value->is_string()) return value->as_string();
    }
    if (request.session.contains("handle")) {
        const Json& value = request.session["handle"];
        return value.is_number() ? std::to_string(value.as_int()) : value.as_string();
    }
    if (request.session.contains("hwnd")) {
        const Json& value = request.session["hwnd"];
        return value.is_number() ? std::to_string(value.as_int()) : value.as_string();
    }
    return "";
}

[[maybe_unused]] std::string resolve_executable(const DriverRequest& request) {
    std::string exe = arg_string(request, "exe");
    if (!exe.empty()) return util::expand_env(exe);

    if (request.appProfile) {
        std::vector<std::string> keys;
        const std::string key = arg_string(request, "exeKey");
        if (!key.empty()) keys.push_back(key);
        keys.push_back(request.appProfile->id);
        keys.push_back("editor");
        for (const auto& candidate : keys) {
            if (const Json* value = request.appProfile->executables.find(candidate)) {
                if (value->is_string()) return util::expand_env(value->as_string());
            }
        }
        if (!request.appProfile->processes.empty()) {
            const std::string process = request.appProfile->processes.front();
            const std::string root = util::get_env("CADENCE_ROOT");
            if (!root.empty()) {
                for (const fs::path& candidate :
                     {util::u8path(root) / "tools" / "bin" / process,
                      util::u8path(root) / "tools" / "bin" / "32bit" / process}) {
                    std::error_code ec;
                    if (fs::exists(candidate, ec)) return util::path_to_utf8(candidate);
                }
            }
        }
    }
    return "";
}

[[maybe_unused]] std::string default_title(const DriverRequest& request) {
    if (request.appProfile) {
        if (const AppWindow* window = request.appProfile->main_window()) {
            if (!window->titleRegex.empty()) return window->titleRegex;
        }
    }
    return "";
}

DriverAttempt make_attempt(const DriverRequest& request, bool ok, const std::string& message,
                           long long duration_ms) {
    return DriverAttempt{"desktop", "desktop", request.locator, ok ? "ok" : "failed", message, 1.0,
                         duration_ms, ""};
}

}  // namespace

DriverProbe DesktopDriver::probe(const AppProfile*) {
#ifdef _WIN32
    if (!client_.available()) {
        return DriverProbe{DriverProbe::Status::Unavailable,
                           "ac-agent.exe not found; build the agent target or set AC_AGENT"};
    }
    return DriverProbe{DriverProbe::Status::Available, "Win32/UIA agent at " + client_.path().string()};
#else
    return DriverProbe{DriverProbe::Status::Unavailable, "desktop driver requires Windows"};
#endif
}

DriverResult DesktopDriver::execute(const DriverRequest& request) {
    DriverResult result;
    const auto started = std::chrono::steady_clock::now();
    auto finish = [&](bool ok, const std::string& message) {
        result.ok = ok;
        result.message = message;
        if (!ok && result.error.code.empty()) {
            result.error = Error{"desktop", "D100", message};
        }
        result.attempts.push_back(make_attempt(
            request, ok, message,
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started)
                .count()));
    };

#ifdef _WIN32
    if (!client_.available()) {
        result.error = Error{"desktop", "D001", "ac-agent.exe is not available"};
        finish(false, result.error.message);
        return result;
    }

    const std::string action = request.action.empty() ? "capture" : request.action;
    if (action == "verification") return execute_verification(request, &client_);
    Error agent_error;
    Json args = Json::object();

    if (action == "launch") {
        const std::string exe = resolve_executable(request);
        if (exe.empty() || exe.find("${") != std::string::npos) {
            result.error = Error{"environment", "D010",
                                 "cannot resolve executable for " + request.app +
                                     (exe.empty() ? "" : ": " + exe) +
                                     " (set CADENCE_ROOT or pass exe)"};
            finish(false, result.error.message);
            return result;
        }
        std::string cwd = arg_string(request, "cwd");
        if (cwd.empty()) cwd = util::path_to_utf8(util::u8path(exe).parent_path());
        args["exe"] = exe;
        args["cwd"] = cwd;
        if (const Json* input = request.args.find("input"); input && input->is_string()) {
            args["args"] = Json::Array{*input};
        } else if (const Json* input_args = request.args.find("args")) {
            args["args"] = *input_args;
        }
        args["waitTitle"] = arg_string(request, "waitTitle", default_title(request));
        if (request.appProfile) {
            if (const AppWindow* window = request.appProfile->main_window()) {
                args["productDialog"] = arg_string(request, "productDialog", window->productDialog);
                args["productStrategy"] =
                    arg_string(request, "productStrategy", window->productStrategy);
            }
        }
        args["timeoutMs"] = request.timeoutMs;
        Json response = client_.call("launch", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        if (response.is_object() && response.contains("ok") && !response.get_bool("ok", true)) {
            result.error = Error{"desktop", "D011", response.get_string("message", "launch failed")};
            finish(false, result.error.message);
            return result;
        }
        const std::string session_id = "sess-" + util::random_hex(5);
        Json session = Json::object();
        session["__session"] = session_id;
        session["app"] = request.app;
        session["state"] = "ready";
        session["handle"] = response.contains("handle") ? response["handle"] : Json();
        session["pid"] = response.contains("pid") ? response["pid"] : Json();
        session["title"] = response.get_string("title", arg_string(request, "waitTitle"));
        result.sessionId = session_id;
        result.state = "ready";
        result.outputs["session"] = session;
        result.outputs["window"] = response;
        finish(true, "launched " + exe);
        return result;
    }

    if (action == "capture" || action == "snapshot") {
        std::string hwnd = handle_value(request);
        if (hwnd.empty()) {
            const std::string title = arg_string(request, "window", arg_string(request, "title"));
            if (!title.empty()) {
                Json find_args = Json::object();
                find_args["title"] = title;
                find_args["waitMs"] = request.timeoutMs;
                Json window = client_.call("find-window", find_args, request.timeoutMs, &agent_error);
                if (!agent_error.code.empty()) {
                    result.error = agent_error;
                    finish(false, result.error.message);
                    return result;
                }
                if (window.contains("handle")) {
                    hwnd = window["handle"].is_number()
                               ? std::to_string(window["handle"].as_int())
                               : window["handle"].as_string();
                }
            }
        }
        if (hwnd.empty()) {
            result.error = Error{"desktop", "D020", "capture needs a window handle, title or session"};
            finish(false, result.error.message);
            return result;
        }
        std::string out = arg_string(request, "out");
        if (out.empty()) out = util::path_to_utf8(request.artifactsDir / "capture.png");
        util::ensure_dir(util::u8path(out).parent_path());
        args["hwnd"] = hwnd;
        args["out"] = out;
        args["source"] = arg_string(request, "source", "window");
        Json response = client_.call("capture", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        result.outputs["image"] = out;
        result.outputs["screenshot"] = out;
        result.outputs["window"] = response;
        finish(true, "captured " + out);
        return result;
    }

    if (action == "close") {
        const std::string hwnd = handle_value(request);
        if (hwnd.empty()) {
            result.error = Error{"desktop", "D030", "close needs a window handle or session"};
            finish(false, result.error.message);
            return result;
        }
        args["hwnd"] = hwnd;
        Json response = client_.call("close-window", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        result.state = "closed";
        result.outputs["closed"] = true;
        result.outputs["window"] = response;
        finish(true, "closed window");
        return result;
    }

    if (action == "wait") {
        args["title"] = arg_string(request, "title", default_title(request));
        args["process"] = arg_string(request, "process");
        args["waitMs"] = request.timeoutMs;
        Json response = client_.call("find-window", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        result.outputs["window"] = response;
        finish(true, "window matched");
        return result;
    }

    if (action == "menu") {
        const std::string hwnd = handle_value(request);
        if (hwnd.empty()) {
            result.error = Error{"desktop", "D040", "menu needs a window handle or session"};
            finish(false, result.error.message);
            return result;
        }
        args["hwnd"] = hwnd;
        args["path"] = arg_string(request, "path");
        Json response = client_.call("click-menu", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        result.outputs["window"] = response;
        finish(true, "menu clicked");
        return result;
    }

    if (action == "type") {
        const std::string hwnd = handle_value(request);
        args["hwnd"] = hwnd;
        args["text"] = arg_string(request, "text");
        Json response = client_.call("type", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        finish(true, "text typed");
        return result;
    }

    if (action == "uia") {
        const std::string hwnd = handle_value(request);
        if (hwnd.empty()) {
            result.error = Error{"desktop", "D050", "uia action needs a window handle or session"};
            finish(false, result.error.message);
            return result;
        }
        args["hwnd"] = hwnd;
        for (const auto& key : {"name", "id", "type", "path", "index", "mode", "afterId",
                                "includeOffscreen", "editable"}) {
            if (const Json* value = request.args.find(key)) args[key] = *value;
        }
        Json response = client_.call("uia-click", args, request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        result.outputs["element"] = response;
        finish(true, "uia action completed");
        return result;
    }

    if (action == "probe") {
        Json response = client_.call("probe", Json::object(), request.timeoutMs, &agent_error);
        if (!agent_error.code.empty()) {
            result.error = agent_error;
            finish(false, result.error.message);
            return result;
        }
        result.outputs["probe"] = response;
        finish(true, "agent probe");
        return result;
    }

    result.error = Error{"desktop", "D060", "unknown desktop action: " + action};
    finish(false, result.error.message);
    return result;
#else
    (void)request;
    result.error = Error{"desktop", "D001", "desktop driver requires Windows"};
    finish(false, result.error.message);
    return result;
#endif
}

Json DesktopDriver::health(const AppProfile* app) {
    Json out = Json::object();
    out["driver"] = "desktop";
    out["available"] = probe(app).usable();
    out["agent"] = util::path_to_utf8(client_.path());
    return out;
}

}  // namespace ac
