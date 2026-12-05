#include "ac/completion.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <set>

#include "ac/facade.hpp"
#include "ac/util.hpp"

namespace ac {
namespace {

const char* kGlobalOptions[] = {"--json",  "--mock",   "--verbose", "--home",
                                "--help",  "--version", "--explain-drivers",
                                "--yes",   "--plan",   "--dry-run"};

void add(std::vector<std::string>& out, std::set<std::string>& seen, const std::string& value) {
    if (value.empty()) return;
    if (seen.insert(value).second) out.push_back(value);
}

std::vector<std::string> split_words(const std::string& line, std::size_t cursor) {
    std::vector<std::string> words;
    std::string current;
    char quote = 0;
    for (std::size_t i = 0; i < cursor && i < line.size(); ++i) {
        const char c = line[i];
        if (quote) {
            if (c == quote) {
                quote = 0;
            } else {
                current.push_back(c);
            }
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            continue;
        }
        if (c == ' ' || c == '\t') {
            words.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(c);
    }
    words.push_back(current);
    return words;
}

std::string kebab(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (std::isupper(static_cast<unsigned char>(c))) {
            if (!out.empty()) out.push_back('-');
            out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::vector<std::string> core_commands() {
    return {"file",     "workflow", "run",     "exec",    "session", "capability", "app",
            "config",   "doctor",   "init",    "completion", "shell", "debug",
            "help",     "version",  "mcp",     "open",    "back",      "exit", "quit"};
}

std::vector<std::string> subcommands(const std::string& command) {
    if (command == "file") {
        return {"view", "list", "add", "del", "rm", "clear", "open"};
    }
    if (command == "workflow" || command == "wf") {
        return {"list", "cat", "view", "create", "rename", "delete", "fmt",
                "apply", "validate", "plan", "test", "step", "var", "open",
                "select", "close"};
    }
    if (command == "run") {
        return {"start", "suite", "list", "status", "events", "cancel", "resume",
                "artifacts", "artifact"};
    }
    if (command == "session") return {"list", "show", "close", "clean", "attach"};
    if (command == "capability" || command == "cap") {
        return {"list", "view", "health", "commands", "which", "run", "lint"};
    }
    if (command == "app") return {"list", "view", "probe", "locators"};
    if (command == "config") return {"list", "get", "set", "unset"};
    if (command == "completion") return {"bash", "zsh", "fish", "powershell"};
    if (command == "debug") return {"probe", "windows", "uia", "screenshot", "agent"};
    if (command == "mcp") return {"serve"};
    if (command == "doctor" || command == "init" || command == "shell") return {};
    return {};
}

}  // namespace

std::vector<std::string> CompletionEngine::option_candidates(const Capability* capability) const {
    std::vector<std::string> out;
    std::set<std::string> seen;
    for (const char* option : kGlobalOptions) add(out, seen, option);
    static const char* common[] = {"--force", "--check", "--strict", "--input",
                                   "--param", "--out",   "--follow", "--app",
                                   "--template", "--no-packs", "--hash", "--supported",
                                   "--ext", "--note", "--timeout", "--as", "--before",
                                   "--after", "--disable", "--enable", "--call", "--arg"};
    for (const char* option : common) add(out, seen, option);
    if (capability) {
        for (const auto& port : capability->params) {
            add(out, seen, "--" + kebab(port.name));
            if (port.type == "bool") add(out, seen, "--no-" + kebab(port.name));
        }
    }
    return out;
}

std::vector<std::string> CompletionEngine::path_candidates(const std::string& prefix) const {
    std::vector<std::string> out;
    std::error_code ec;
    std::filesystem::path base = prefix.empty() ? std::filesystem::path(".")
                                                : util::u8path(prefix);
    std::filesystem::path parent = base.has_parent_path() ? base.parent_path()
                                                          : std::filesystem::path(".");
    const std::string name_prefix = base.filename().string();
    if (!std::filesystem::is_directory(parent, ec)) return out;
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(parent, ec)) {
        const std::string name = util::path_to_utf8(entry.path().filename());
        if (!name_prefix.empty() && name.compare(0, name_prefix.size(), name_prefix) != 0) {
            continue;
        }
        std::string candidate = base.has_parent_path()
                                    ? util::path_to_utf8(base.parent_path() / name)
                                    : name;
        if (entry.is_directory(ec)) candidate += "/";
        names.push_back(candidate);
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::vector<std::string> CompletionEngine::candidates(const std::string& line,
                                                      std::size_t cursor) const {
    std::vector<std::string> words = split_words(line, cursor);
    if (words.empty()) return candidates({}, "");
    const std::string prefix = words.back();
    words.pop_back();
    return candidates(words, prefix);
}

std::vector<std::string> CompletionEngine::candidates(const std::vector<std::string>& words,
                                                      const std::string& prefix) const {
    std::vector<std::string> out;
    std::set<std::string> seen;

    if (!prefix.empty() && prefix.front() == '-') {
        const Capability* capability = nullptr;
        if (!words.empty()) {
            std::size_t consumed = 0;
            if (const CommandEntry* entry = index_.resolve(words, &consumed)) {
                capability = facade_.workspace().capabilities().find(entry->capabilityId);
            }
        }
        return option_candidates(capability);
    }

    if (words.empty()) {
        for (const auto& command : core_commands()) add(out, seen, command);
        std::set<std::string> groups;
        for (const auto* entry : index_.all()) {
            if (!entry->hidden && !entry->words.empty()) groups.insert(entry->words.front());
        }
        for (const auto& group : groups) add(out, seen, group);
        return out;
    }

    const std::string first = words.front();
    if (first == "open" || first == "use") {
        for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
        return out;
    }

    if (first == "exec") {
        for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
        return out;
    }

    if (first == "run") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands("run")) add(out, seen, sub);
            for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
            return out;
        }
        const std::string second = words[1];
        if (second == "start") {
            for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
          } else if (second == "suite") {
              if (words.size() == 2) {
                  for (const auto& id : facade_.workspace().suite_ids()) add(out, seen, id);
              }
        } else {
            for (const auto& run : facade_.runs().list_runs()) {
                add(out, seen, run.get_string("runId"));
            }
        }
        return out;
    }

    if (first == "workflow" || first == "wf") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands("workflow")) add(out, seen, sub);
            return out;
        }
        if (words[1] == "list") return out;
        if (words[1] == "open" || words[1] == "select") {
            for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
            return out;
        }
        if (words[1] == "close") return out;
        if (words[1] == "step" || words[1] == "var") {
            for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
            return out;
        }
        for (const auto& workflow : facade_.workflows().list()) add(out, seen, workflow.id);
        return out;
    }

    if (first == "capability" || first == "cap") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands("capability")) add(out, seen, sub);
            return out;
        }
        if (words[1] == "list" || words[1] == "health" || words[1] == "lint" ||
            words[1] == "commands") {
            return out;
        }
        if (words[1] == "which") {
            for (const auto& entry : index_.all()) add(out, seen, entry->command);
        }
        for (const Capability* capability : facade_.workspace().capabilities().all()) {
            add(out, seen, capability->id);
        }
        return out;
    }

    if (first == "app") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands("app")) add(out, seen, sub);
            return out;
        }
        for (const AppProfile* app : facade_.workspace().apps().all()) add(out, seen, app->id);
        return out;
    }

    if (first == "file") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands("file")) add(out, seen, sub);
            return out;
        }
        if (words[1] == "view" || words[1] == "list" || words[1] == "clear" ||
            words[1] == "del" || words[1] == "delete" || words[1] == "rm" ||
            words[1] == "remove") {
            return out;
        }
        return path_candidates(prefix);
    }

    if (first == "session") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands("session")) add(out, seen, sub);
        }
        return out;
    }

    if (first == "config" || first == "completion" || first == "debug" || first == "mcp") {
        if (words.size() == 1) {
            for (const auto& sub : subcommands(first)) add(out, seen, sub);
        }
        return out;
    }

    if (index_.is_group(first)) {
        std::size_t consumed = 0;
        const CommandEntry* entry = index_.resolve(words, &consumed);
        if (entry && consumed == words.size()) {
            return option_candidates(facade_.workspace().capabilities().find(entry->capabilityId));
        }
        if (words.size() == 1) {
            for (const auto* candidate : index_.in_group(first)) {
                std::string tail;
                for (std::size_t i = 1; i < candidate->words.size(); ++i) {
                    if (!tail.empty()) tail += " ";
                    tail += candidate->words[i];
                }
                if (!candidate->hidden) add(out, seen, tail);
            }
        }
        return out;
    }

    if (const CommandEntry* entry = index_.find_by_path(first)) {
        return option_candidates(facade_.workspace().capabilities().find(entry->capabilityId));
    }

    return path_candidates(prefix);
}

}  // namespace ac
