#include "ac/cli/args.hpp"

namespace ac::cli {
namespace {

bool boolean_option(const std::string& name) {
    static const std::set<std::string> flags = {
        "json",      "mock",       "check",      "explain-drivers", "help",
        "version",   "verbose",    "force",      "strict",          "all",
        "quiet",     "disabled",   "enabled",    "detached",        "allow-warnings",
        "raw",       "follow",     "hash",       "supported",       "no-packs",
        "plan",      "dry-run",    "yes",        "active",          "recursive",
    };
    return flags.find(name) != flags.end();
}

}  // namespace

std::string ParsedArgs::get(const std::string& name, const std::string& fallback) const {
    auto it = options.find(name);
    if (it == options.end() || it->second.empty()) return fallback;
    return it->second.back();
}

std::vector<std::string> ParsedArgs::all(const std::string& name) const {
    auto it = options.find(name);
    return it == options.end() ? std::vector<std::string>{} : it->second;
}

std::string ParsedArgs::positional_at(std::size_t index, const std::string& fallback) const {
    return index < positional.size() ? positional[index] : fallback;
}

ParsedArgs parse_cli_args(const std::vector<std::string>& args, std::string* error) {
    ParsedArgs parsed;
    bool options_done = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& token = args[i];
        if (!options_done && token == "--") {
            options_done = true;
            continue;
        }
        if (!options_done && token.size() > 1 && token[0] == '-' && token != "-") {
            if (token == "-h") {
                parsed.flags.insert("help");
                continue;
            }
            if (token == "-V") {
                parsed.flags.insert("version");
                continue;
            }
            if (token.rfind("--", 0) != 0) {
                if (error) *error = "unknown short option: " + token;
                return parsed;
            }
            const std::string body = token.substr(2);
            const std::size_t equals = body.find('=');
            if (equals != std::string::npos) {
                parsed.options[body.substr(0, equals)].push_back(body.substr(equals + 1));
                continue;
            }
            if (boolean_option(body)) {
                parsed.flags.insert(body);
                continue;
            }
            if (i + 1 < args.size() && args[i + 1] != "--" && args[i + 1].rfind("--", 0) != 0) {
                parsed.options[body].push_back(args[++i]);
            } else {
                parsed.flags.insert(body);
            }
            continue;
        }
        parsed.positional.push_back(token);
    }
    return parsed;
}

}  // namespace ac::cli
