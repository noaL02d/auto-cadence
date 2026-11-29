#pragma once

#include <string>
#include <vector>

#include "ac/cli/args.hpp"

namespace ac {
class ApplicationFacade;
}

namespace ac::cli {

int file_command(ApplicationFacade& facade, const ParsedArgs& args,
                 const std::vector<std::string>& rest);
int init_command(const ParsedArgs& args, const std::vector<std::string>& rest);
int capability_command(ApplicationFacade& facade, const ParsedArgs& args,
                       const std::vector<std::string>& rest,
                       const std::vector<std::string>& raw);
int capability_dynamic_command(ApplicationFacade& facade, const ParsedArgs& args,
                               const std::vector<std::string>& raw);
int completion_command(const ParsedArgs& args, const std::vector<std::string>& rest);
int complete_command(ApplicationFacade& facade, const std::vector<std::string>& raw);

// Prints help for a core or capability command path. Returns false when the
// path is unknown.
bool print_command_help(ApplicationFacade& facade, const std::vector<std::string>& path);
void print_core_help(const std::string& command);

}  // namespace ac::cli
