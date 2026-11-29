#include "ac/agent_client.hpp"

#include <cstdlib>
#include <vector>

#include "ac/process.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

std::string kebab_case(const std::string& name) {
    std::string out;
    out.reserve(name.size() + 4);
    for (char c : name) {
        if (c >= 'A' && c <= 'Z') {
            if (!out.empty() && out.back() != '-') out.push_back('-');
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

}  // namespace

AgentClient::AgentClient(fs::path path) : path_(std::move(path)) {
    if (path_.empty()) path_ = locate();
}

fs::path AgentClient::locate() {
    const std::string ac_agent = util::get_env("AC_AGENT");
    if (!ac_agent.empty()) {
        fs::path path = util::u8path(ac_agent);
        if (fs::exists(path)) return path;
    }
    const std::string legacy_agent = util::get_env("CADENCE_AGENT_PATH");
    if (!legacy_agent.empty()) {
        fs::path path = util::u8path(legacy_agent);
        if (fs::exists(path)) return path;
    }
    std::error_code ec;
    std::vector<fs::path> candidates;
    const fs::path exe = util::executable_path();
    if (!exe.empty()) {
        const fs::path dir = exe.parent_path();
        candidates.push_back(dir / "ac-agent.exe");
        candidates.push_back(dir / "ac-agent");
        candidates.push_back(dir.parent_path() / "ac-agent.exe");
        candidates.push_back(dir.parent_path() / "ac-agent");
    }
    const fs::path cwd = fs::current_path(ec);
#ifdef _WIN32
    candidates.push_back(cwd / "ac-agent.exe");
    candidates.push_back(cwd / "bin" / "ac-agent.exe");
    candidates.push_back(cwd / ".." / "bin" / "ac-agent.exe");
    candidates.push_back(cwd / ".." / ".." / "bin" / "ac-agent.exe");
#else
    candidates.push_back(cwd / "ac-agent");
    candidates.push_back(cwd / "bin" / "ac-agent");
#endif
    for (const auto& candidate : candidates) {
        if (fs::exists(candidate, ec)) return fs::weakly_canonical(candidate, ec);
    }
    return {};
}

bool AgentClient::available() const {
    std::error_code ec;
    return !path_.empty() && fs::is_regular_file(path_, ec);
}

Json AgentClient::call(const std::string& command, const Json& args, int timeoutMs, Error* error) {
    if (error) *error = Error{};
    if (!available()) {
        if (error) {
            error->category = "desktop";
            error->code = "D001";
            error->message = "ac-agent.exe not found; set AC_AGENT or build the agent target";
        }
        return Json();
    }

    std::vector<std::string> argv;
    argv.push_back(util::path_to_utf8(path_));
    argv.push_back(command);
    for (const auto& [key, value] : args.fields()) {
        const std::string flag = "--" + kebab_case(key);
        if (value.is_array()) {
            for (const auto& item : value.elements()) {
                argv.push_back(flag);
                argv.push_back(item.is_string() ? item.as_string() : item.dump(-1));
            }
        } else if (value.is_bool()) {
            argv.push_back(flag);
            argv.push_back(value.as_bool() ? "true" : "false");
        } else if (!value.is_null()) {
            argv.push_back(flag);
            argv.push_back(value.is_string() ? value.as_string() : value.dump(-1));
        }
    }

    ProcessOptions options;
    options.timeoutMs = timeoutMs;
    const ProcessResult result = run_process(argv, options);
    if (!result.started) {
        if (error) {
            error->category = "desktop";
            error->code = "D002";
            error->message = "cannot start agent: " + result.error;
        }
        return Json();
    }
    if (result.timedOut) {
        if (error) {
            error->category = "timeout";
            error->code = "D003";
            error->message = "agent command timed out: " + command;
        }
        return Json();
    }
    if (result.exitCode != 0) {
        if (error) {
            error->category = "desktop";
            error->code = "D004";
            error->message = "agent " + command + " failed (" + std::to_string(result.exitCode) + "): " +
                             util::trim(result.stderrText.empty() ? result.stdoutText
                                                                  : result.stderrText);
        }
        return Json();
    }

    const std::string output = util::trim(result.stdoutText);
    if (output.empty()) return Json::object();
    std::string parse_error;
    Json parsed = Json::parse(output, &parse_error);
    if (!parse_error.empty()) {
        Json wrapped = Json::object();
        wrapped["text"] = output;
        return wrapped;
    }
    return parsed;
}

}  // namespace ac
