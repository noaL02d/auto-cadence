#pragma once

#include <string>
#include <vector>

namespace ac::cli {

int run(const std::vector<std::string>& argv);
void print_help();

}  // namespace ac::cli
