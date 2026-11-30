#include "ac/command_index.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <sstream>

namespace ac {
namespace {

const std::set<std::string>& reserved_words() {
    static const std::set<std::string> words = {
        "file",   "workflow", "wf",        "run",  "session", "capability", "cap",
        "app",    "config",   "doctor",    "init", "completion", "debug",  "help",
        "version", "mcp",     "artifact",  "shell", "exec"};
    return words;
}

bool valid_segment(const std::string& text) {
    if (text.empty()) return false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (std::islower(c) || std::isdigit(c)) continue;
        if (c == '-' && i > 0) continue;
        return false;
    }
    return true;
}

bool valid_path(const std::vector<std::string>& words, std::string* why) {
    if (words.size() < 2 || words.size() > 3) {
        if (why) *why = "command must have 2 or 3 segments";
        return false;
    }
    for (const auto& word : words) {
        if (!valid_segment(word)) {
            if (why) *why = "invalid command segment '" + word + "' (use lowercase and '-')";
            return false;
        }
    }
    if (CommandIndex::reserved(words.front())) {
        if (why) *why = "command group '" + words.front() + "' is reserved";
        return false;
    }
    return true;
}

std::string join(const std::vector<std::string>& words) {
    std::string out;
    for (const auto& word : words) {
        if (!out.empty()) out += " ";
        out += word;
    }
    return out;
}

}  // namespace

std::vector<std::string> CommandIndex::split_path(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream stream(text);
    std::string word;
    while (stream >> word) out.push_back(word);
    return out;
}

bool CommandIndex::reserved(const std::string& word) {
    return reserved_words().find(word) != reserved_words().end();
}

void CommandIndex::conflict(const std::string& key, const std::string& capability) {
    errors_.push_back("command conflict on '" + key + "' (capability " + capability + ")");
}

void CommandIndex::build(const CapabilityRegistry& registry) {
    entries_.clear();
    by_key_.clear();
    by_capability_.clear();
    disabled_.clear();
    errors_.clear();

    std::vector<CommandEntry> candidates;
    std::map<std::string, std::vector<std::string>> owners;

    for (const Capability* capability : registry.all()) {
        const CapabilityCli& cli = capability->cli;
        if (cli.command.empty()) {
            if (cli.standalone) {
                errors_.push_back("capability " + capability->id +
                                  " is standalone but has no cli.command");
            }
            continue;
        }
        std::string why;
        if (!valid_path(cli.command, &why)) {
            errors_.push_back("capability " + capability->id + ": " + why);
            continue;
        }

        CommandEntry entry;
        entry.command = cli.path();
        entry.words = cli.command;
        entry.capabilityId = capability->id;
        entry.summary = cli.summary.empty() ? capability->name : cli.summary;
        entry.standalone = cli.standalone;
        entry.hidden = cli.hidden;
        entry.positional = cli.positional;

        for (const auto& port : cli.positional) {
            const CapabilityPort* declared = capability->param(port);
            if (!declared) {
                errors_.push_back("capability " + capability->id + " positional port not found: " +
                                  port);
                continue;
            }
            if (declared->type == "list" || declared->type == "map" ||
                declared->type == "session") {
                errors_.push_back("capability " + capability->id +
                                  " positional port must be scalar: " + port);
            }
        }

        std::set<std::string> keys;
        keys.insert(entry.command);
        for (const auto& alias : cli.aliases) {
            const auto words = split_path(alias);
            std::string alias_why;
            if (!valid_path(words, &alias_why)) {
                errors_.push_back("capability " + capability->id + " alias '" + alias +
                                  "': " + alias_why);
                continue;
            }
            entry.aliases.push_back(join(words));
            keys.insert(join(words));
        }

        for (const auto& key : keys) owners[key].push_back(capability->id);
        candidates.push_back(std::move(entry));
    }

    std::set<std::string> conflicted;
    for (const auto& [key, ids] : owners) {
        std::set<std::string> unique(ids.begin(), ids.end());
        if (unique.size() > 1) {
            conflicted.insert(key);
            std::string message = "command conflict on '" + key + "':";
            for (const auto& id : unique) message += " " + id;
            errors_.push_back(message);
        }
    }

    for (auto& entry : candidates) {
        bool bad = conflicted.count(entry.command) > 0;
        for (const auto& alias : entry.aliases) {
            if (conflicted.count(alias)) bad = true;
        }
        if (bad) {
            disabled_.insert(entry.capabilityId);
            continue;
        }
        const std::size_t index = entries_.size();
        by_key_[entry.command] = index;
        for (const auto& alias : entry.aliases) by_key_[alias] = index;
        by_capability_[entry.capabilityId] = index;
        entries_.push_back(std::move(entry));
    }
}

const CommandEntry* CommandIndex::resolve(const std::vector<std::string>& words,
                                          std::size_t* consumed) const {
    for (std::size_t length = 3; length >= 2; --length) {
        if (words.size() < length) continue;
        std::vector<std::string> prefix(words.begin(), words.begin() + length);
        auto it = by_key_.find(join(prefix));
        if (it != by_key_.end()) {
            if (consumed) *consumed = length;
            return &entries_[it->second];
        }
    }
    if (consumed) *consumed = 0;
    return nullptr;
}

const CommandEntry* CommandIndex::find_by_path(const std::string& path) const {
    auto it = by_key_.find(path);
    return it == by_key_.end() ? nullptr : &entries_[it->second];
}

const CommandEntry* CommandIndex::find_by_capability(const std::string& id) const {
    auto it = by_capability_.find(id);
    return it == by_capability_.end() ? nullptr : &entries_[it->second];
}

bool CommandIndex::is_group(const std::string& word) const {
    for (const auto& entry : entries_) {
        if (!entry.words.empty() && entry.words.front() == word) return true;
    }
    return false;
}

std::vector<const CommandEntry*> CommandIndex::in_group(const std::string& group) const {
    std::vector<const CommandEntry*> out;
    for (const auto& entry : entries_) {
        if (!entry.words.empty() && entry.words.front() == group) out.push_back(&entry);
    }
    std::sort(out.begin(), out.end(), [](const CommandEntry* a, const CommandEntry* b) {
        return a->command < b->command;
    });
    return out;
}

std::vector<const CommandEntry*> CommandIndex::all() const {
    std::vector<const CommandEntry*> out;
    out.reserve(entries_.size());
    for (const auto& entry : entries_) out.push_back(&entry);
    std::sort(out.begin(), out.end(), [](const CommandEntry* a, const CommandEntry* b) {
        return a->command < b->command;
    });
    return out;
}

}  // namespace ac
