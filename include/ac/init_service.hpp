#pragma once

#include <filesystem>
#include <string>

#include "ac/json.hpp"

namespace ac {

// Creates a workspace skeleton and optionally copies bundled capability packs.
Json init_workspace(const std::filesystem::path& directory, bool force,
                    const std::string& template_name, bool no_packs);

}  // namespace ac
