#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "ac/json.hpp"
#include "ac/registry.hpp"

namespace ac::cli {

// Persistent CLI state: selected input files and the selected workflow. This
// mirrors the original `file add/view/del` + `workflow select` model.
struct CliState {
    std::vector<std::string> files;
    std::string workflow;

    Json to_json() const;
    static CliState load(const std::filesystem::path& home);
    void save(const std::filesystem::path& home) const;
};

std::filesystem::path state_path(const std::filesystem::path& home);

std::vector<std::string> supported_input_extensions(const CapabilityRegistry& registry);

// Expands files, glob patterns and directories into absolute file paths.
// Directories only add files with a supported extension. Explicitly named
// files with an unsupported extension are reported through `warnings`.
// `recursive` descends into subdirectories.
std::vector<std::string> expand_input_paths(const std::vector<std::string>& raw,
                                            const std::vector<std::string>& extensions,
                                            std::vector<std::string>& warnings,
                                            bool recursive = false);

}  // namespace ac::cli
