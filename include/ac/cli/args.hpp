#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

namespace ac::cli {

struct ParsedArgs {
    std::vector<std::string> positional;
    std::map<std::string, std::vector<std::string>> options;
    std::set<std::string> flags;

    bool has(const std::string& name) const { return options.find(name) != options.end(); }
    bool flag(const std::string& name) const { return flags.find(name) != flags.end(); }
    std::string get(const std::string& name, const std::string& fallback = "") const;
    std::vector<std::string> all(const std::string& name) const;
    std::string positional_at(std::size_t index, const std::string& fallback = "") const;
};

ParsedArgs parse_cli_args(const std::vector<std::string>& args, std::string* error);

}  // namespace ac::cli
