#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "ac/model.hpp"
#include "ac/registry.hpp"

namespace ac {

struct CommandEntry {
    std::string command;  // "router autoroute"
    std::vector<std::string> words;
    std::vector<std::string> aliases;
    std::string capabilityId;
    std::string summary;
    bool standalone = false;
    bool hidden = false;
    std::vector<std::string> positional;
};

// Flattens the `cli` blocks of all capabilities into a small command tree.
class CommandIndex {
public:
    void build(const CapabilityRegistry& registry);

    // Longest path match (3 then 2 words). Returns nullptr when nothing matches.
    const CommandEntry* resolve(const std::vector<std::string>& words,
                                std::size_t* consumed = nullptr) const;

    const CommandEntry* find_by_path(const std::string& path) const;
    const CommandEntry* find_by_capability(const std::string& id) const;

    bool is_group(const std::string& word) const;
    std::vector<const CommandEntry*> in_group(const std::string& group) const;
    std::vector<const CommandEntry*> all() const;

    const std::vector<std::string>& errors() const { return errors_; }

    static bool reserved(const std::string& word);
    static std::vector<std::string> split_path(const std::string& text);

private:
    void add_entry(CommandEntry entry, const std::string& key);
    void conflict(const std::string& key, const std::string& capability);

    std::vector<CommandEntry> entries_;
    std::map<std::string, std::size_t> by_key_;
    std::map<std::string, std::size_t> by_capability_;
    std::set<std::string> disabled_;
    std::vector<std::string> errors_;
};

}  // namespace ac
